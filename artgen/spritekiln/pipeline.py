"""Engine-neutral SpriteKiln -> (optional Stylize) -> Aseprite -> 23x4 sheet pipeline."""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Iterable

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ENGINE_CLIPS: list[tuple[str, int]] = [
    ("idle", 2),
    ("walk", 4),
    ("attack", 4),
    ("cast", 4),
    ("harvest", 4),
    ("jump", 3),
    ("hurt", 2),
]
ENGINE_DIRS: list[tuple[str, str]] = [
    ("down", "s"),
    ("left", "w"),
    ("right", "e"),
    ("up", "n"),
]
TOTAL_COLS = sum(count for _, count in ENGINE_CLIPS)  # 23


def _resolve_spritekiln_exe() -> str:
    """Locate the spritekiln CLI executable next to the running Python interpreter."""
    scripts_dir = Path(sys.executable).resolve().parent
    for name in ("spritekiln.exe", "spritekiln"):
        cand = scripts_dir / name
        if cand.is_file():
            return str(cand)
    found = shutil.which("spritekiln")
    if found:
        return found
    raise FileNotFoundError("Could not find spritekiln executable in venv or PATH")


def render_kiln(
    spec_path: Path,
    staging_dir: Path,
    *,
    size: int = 64,
    jobs: int = 4,
    force: bool = False,
) -> Path:
    """Run `spritekiln render` for the 4 cardinal directions into `staging_dir` and return its JSON metadata path."""
    staging_dir.mkdir(parents=True, exist_ok=True)
    exe = _resolve_spritekiln_exe()
    cmd = [
        exe,
        "render",
        str(spec_path),
        "-o",
        str(staging_dir),
        "--dirs",
        "s,w,e,n",
        "--size",
        str(size),
        "--jobs",
        str(jobs),
    ]
    if force:
        cmd.append("--force")
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(
            f"spritekiln render failed ({res.returncode}):\n{res.stdout}\n{res.stderr}"
        )

    jsons = sorted(
        p for p in staging_dir.glob("*.json")
        if p.name not in ("qa.json", "review.json")
    )
    if not jsons:
        raise FileNotFoundError(f"No metadata JSON written by spritekiln in {staging_dir}")
    for candidate in jsons:
        data = json.loads(candidate.read_text(encoding="utf-8"))
        if "meta" in data and "spritekiln" in data:
            return candidate
    return jsons[0]


def stylize_frames(
    staging_dir: Path,
    meta_path: Path,
    *,
    mode: str = "none",
    comfyui_url: str = "http://127.0.0.1:8188",
    style_prompt: str = "",
    denoise: float = 0.48,
    seed: int = 42,
) -> Path:
    """Optional Option-B stylization stage hook (default 'none' passes frames through unchanged)."""
    if mode == "none":
        return meta_path
    if mode == "comfyui":
        import comfyui_stylize

        return comfyui_stylize.stylize_atlas(
            staging_dir,
            meta_path,
            base_url=comfyui_url,
            style_prompt=style_prompt,
            denoise=denoise,
            seed=seed,
        )
    raise ValueError(f"Unsupported stylize mode: {mode!r}")


def _sample_indices(available: int, needed: int) -> list[int]:
    """Select `needed` evenly spaced indices from `range(available)`."""
    if available <= 0:
        raise ValueError("Animation has 0 frames")
    if available == needed:
        return list(range(available))
    if needed == 1:
        return [0]
    if available < needed:
        return [min(available - 1, (i * available) // needed) for i in range(needed)]
    return [int(round(i * (available - 1) / (needed - 1))) for i in range(needed)]


def _ground_foot_y(frames: Iterable[Image.Image], target_foot_y: int) -> list[Image.Image]:
    """Shift frames vertically as a group if needed so the lowest opaque pixel sits cleanly at `target_foot_y`."""
    frames_list = list(frames)
    bottoms = []
    for im in frames_list:
        bbox = im.getbbox()
        if bbox is not None:
            bottoms.append(bbox[3] - 1)
    if not bottoms:
        return frames_list
    median_bottom = sorted(bottoms)[len(bottoms) // 2]
    dy = target_foot_y - median_bottom
    if dy == 0:
        return frames_list
    shifted = []
    for im in frames_list:
        out = Image.new("RGBA", im.size, (0, 0, 0, 0))
        out.paste(im, (0, dy))
        shifted.append(out)
    return shifted


def pack_engine_sheet(
    staging_dir: Path,
    meta_path: Path,
    out_png: Path,
    *,
    frame_size: int = 64,
    ground_y: int | None = None,
) -> tuple[Image.Image, int]:
    """Pack SpriteKiln's atlas into Morgana Engine's 23x4 (`1472x256`) sprite sheet and return `(image, ui_height)`."""
    meta = json.loads(meta_path.read_text(encoding="utf-8"))
    atlas_name = meta["meta"]["image"]
    atlas = Image.open(staging_dir / atlas_name).convert("RGBA")
    frames_meta = meta["frames"]
    anims_meta = meta["spritekiln"]["animations"]

    sheet = Image.new("RGBA", (TOTAL_COLS * frame_size, 4 * frame_size), (0, 0, 0, 0))
    all_crops: list[Image.Image] = []
    positions: list[tuple[int, int]] = []

    col_offset = 0
    for clip_name, needed in ENGINE_CLIPS:
        if clip_name not in anims_meta:
            raise KeyError(
                f"SpriteKiln spec is missing required animation {clip_name!r}; "
                f"found {sorted(anims_meta.keys())}"
            )
        dirs_meta = anims_meta[clip_name]["directions"]
        for row_idx, (_, sk_dir) in enumerate(ENGINE_DIRS):
            if sk_dir not in dirs_meta:
                raise KeyError(f"Animation {clip_name!r} is missing direction {sk_dir!r}")
            frame_names = dirs_meta[sk_dir]["frames"]
            idxs = _sample_indices(len(frame_names), needed)
            for local_col, src_idx in enumerate(idxs):
                finfo = frames_meta[frame_names[src_idx]]["frame"]
                crop = atlas.crop((finfo["x"], finfo["y"], finfo["x"] + finfo["w"], finfo["y"] + finfo["h"]))
                if crop.size != (frame_size, frame_size):
                    crop = crop.resize((frame_size, frame_size), Image.NEAREST)
                all_crops.append(crop)
                positions.append(((col_offset + local_col) * frame_size, row_idx * frame_size))
        col_offset += needed

    if ground_y is not None:
        all_crops = _ground_foot_y(all_crops, ground_y)

    for crop, (x, y) in zip(all_crops, positions):
        sheet.paste(crop, (x, y), crop)

    out_png.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_png)

    # Compute uiHeight from idle down frame (col 0, row 0)
    idle0 = sheet.crop((0, 0, frame_size, frame_size))
    bbox = idle0.getbbox()
    ui_height = (bbox[3] - bbox[1]) if bbox else frame_size
    return sheet, ui_height


def resolve_aseprite_exe() -> str | None:
    """Locate the Aseprite CLI executable via PATH, ASEPRITE_EXE, or common Windows paths."""
    env_exe = os.environ.get("ASEPRITE_EXE")
    if env_exe and Path(env_exe).is_file():
        return env_exe
    found = shutil.which("aseprite")
    if found:
        return found
    for cand in (
        Path.home() / "Projects" / "aseprite" / "build" / "bin" / "aseprite.exe",
        Path("C:/Program Files/Aseprite/aseprite.exe"),
        Path("C:/Program Files (x86)/Steam/steamapps/common/Aseprite/aseprite.exe"),
    ):
        if cand.is_file():
            return str(cand)
    return None


def finish_aseprite(
    sheet_png: Path,
    *,
    ase_out: Path | None = None,
    png_out: Path | None = None,
    palette: Path | None = None,
    max_colors: int | None = None,
) -> bool:
    """Run headless Aseprite CLI to optionally quantize palette and emit a tagged 4-layer `.aseprite` source."""
    ase_exe = resolve_aseprite_exe()
    if not ase_exe:
        return False

    lua_script = Path(__file__).resolve().parent / "aseprite_finish.lua"
    cmd = [ase_exe, "-b", "--script-param", f"input={sheet_png}"]
    if ase_out is not None:
        ase_out.parent.mkdir(parents=True, exist_ok=True)
        cmd += ["--script-param", f"ase_out={ase_out}"]
    if png_out is not None:
        png_out.parent.mkdir(parents=True, exist_ok=True)
        cmd += ["--script-param", f"png_out={png_out}"]
    if palette is not None:
        cmd += ["--script-param", f"palette={palette}"]
    if max_colors is not None:
        cmd += ["--script-param", f"max_colors={max_colors}"]
    cmd += ["--script", str(lua_script)]

    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        raise RuntimeError(f"Aseprite CLI failed ({res.returncode}):\n{res.stdout}\n{res.stderr}")
    return True


def update_ui_heights(game_dir: Path, sprite_id: str, ui_height: int) -> Path:
    """Merge `uiHeights[sprite_id] = ui_height` into `<game_dir>/game.json` under `sprites.uiHeights`."""
    game_json_path = game_dir / "game.json"
    data = json.loads(game_json_path.read_text(encoding="utf-8"))
    sprites_cfg = data.setdefault("sprites", {})
    ui_heights = sprites_cfg.setdefault("uiHeights", {})
    ui_heights[str(sprite_id)] = int(ui_height)
    game_json_path.write_text(json.dumps(data, indent=4) + "\n", encoding="utf-8")
    return game_json_path


def render_contact_sheet(
    sheet_png: Path,
    out_png: Path,
    *,
    title: str = "SPRITEKILN // 23x4 ACTION SHEET",
    scale: int = 2,
) -> Path:
    """Render an easy-to-read labeled contact sheet grouping all 7 actions x 4 directions."""
    sheet = Image.open(sheet_png).convert("RGBA")
    fw = sheet.width // TOTAL_COLS
    fh = sheet.height // 4
    cell = fw * scale
    cell_gap = 6
    row_label_w = 56
    card_pad = 14
    card_head_h = 34
    col_label_h = 22
    card_gap = 18
    outer_pad = 22
    banner_h = 54

    layout_rows = [
        [("IDLE", 0, 2, (180, 195, 215, 255)), ("WALK", 2, 6, (100, 210, 255, 255)), ("HURT", 21, 23, (255, 115, 115, 255))],
        [("ATTACK", 6, 10, (66, 240, 234, 255)), ("CAST", 10, 14, (190, 140, 255, 255))],
        [("HARVEST", 14, 18, (130, 225, 145, 255)), ("JUMP", 18, 21, (255, 200, 100, 255))],
    ]

    def card_size(n_cols: int) -> tuple[int, int]:
        w = card_pad * 2 + row_label_w + n_cols * cell + (n_cols - 1) * cell_gap
        h = card_pad * 2 + card_head_h + col_label_h + 4 * cell + 3 * cell_gap
        return w, h

    row_widths = [
        sum(card_size(c1 - c0)[0] for _, c0, c1, _ in r) + card_gap * (len(r) - 1)
        for r in layout_rows
    ]
    row_heights = [max(card_size(c1 - c0)[1] for _, c0, c1, _ in r) for r in layout_rows]

    w_total = outer_pad * 2 + max(row_widths)
    h_total = banner_h + outer_pad + sum(row_heights) + card_gap * (len(layout_rows) - 1) + outer_pad

    font_title = ImageFont.load_default(size=22)
    font_head = ImageFont.load_default(size=17)
    font_sm = ImageFont.load_default(size=13)

    canvas = Image.new("RGBA", (w_total, h_total), (24, 27, 34, 255))
    draw = ImageDraw.Draw(canvas)
    draw.rectangle([0, 0, w_total, banner_h], fill=(18, 21, 27, 255))
    draw.line([(0, banner_h), (w_total, banner_h)], fill=(48, 54, 68, 255), width=1)
    draw.text((outer_pad, 15), title, fill=(230, 235, 245, 255), font=font_title)

    y_cursor = banner_h + outer_pad
    for r_idx, row_cards in enumerate(layout_rows):
        x_cursor = outer_pad
        for name, c0, c1, accent in row_cards:
            cols_list = list(range(c0, c1))
            cw, ch = card_size(len(cols_list))
            draw.rounded_rectangle(
                [x_cursor, y_cursor, x_cursor + cw - 1, y_cursor + ch - 1],
                radius=10,
                fill=(34, 39, 50, 255),
                outline=(54, 61, 76, 255),
                width=1,
            )
            draw.text((x_cursor + card_pad, y_cursor + card_pad), f"{name}  (cols {c0}..{c1 - 1})", fill=accent, font=font_head)
            grid_x0 = x_cursor + card_pad + row_label_w
            grid_y0 = y_cursor + card_pad + card_head_h + col_label_h
            for ci in range(len(cols_list)):
                cx = grid_x0 + ci * (cell + cell_gap)
                lbl = f"F{ci + 1}"
                bbox = draw.textbbox((0, 0), lbl, font=font_sm)
                draw.text((cx + (cell - (bbox[2] - bbox[0])) // 2, y_cursor + card_pad + card_head_h), lbl, fill=(165, 175, 192, 255), font=font_sm)
            for di, (d_name, _) in enumerate(ENGINE_DIRS):
                ry = grid_y0 + di * (cell + cell_gap)
                dbbox = draw.textbbox((0, 0), d_name.title(), font=font_sm)
                draw.text((x_cursor + card_pad, ry + (cell - (dbbox[3] - dbbox[1])) // 2), d_name.title(), fill=(195, 204, 220, 255), font=font_sm)
                for ci, col in enumerate(cols_list):
                    cx = grid_x0 + ci * (cell + cell_gap)
                    draw.rectangle([cx, ry, cx + cell - 1, ry + cell - 1], fill=(42, 48, 61, 255), outline=(58, 66, 82, 255), width=1)
                    frame = sheet.crop((col * fw, di * fh, (col + 1) * fw, (di + 1) * fh)).resize((cell, cell), Image.NEAREST)
                    canvas.paste(frame, (cx, ry), frame)
            x_cursor += cw + card_gap
        y_cursor += row_heights[r_idx] + card_gap

    out_png.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(out_png)
    return out_png


def build_sprite(
    *,
    spec_path: Path,
    out_png: Path,
    ase_out: Path | None = None,
    staging_dir: Path | None = None,
    stylize: str = "none",
    comfyui_url: str = "http://127.0.0.1:8188",
    style_prompt: str = "",
    denoise: float = 0.48,
    seed: int = 42,
    palette: Path | None = None,
    max_colors: int | None = None,
    frame_size: int = 64,
    ground_y: int | None = None,
    jobs: int = 4,
    force: bool = False,
    game_dir: Path | None = None,
    sprite_id: str | None = None,
    update_heights: bool = False,
    contact_sheet_out: Path | None = None,
) -> dict:
    """Run the 4-stage SpriteKiln -> Stylize -> Aseprite -> 23x4 pack pipeline."""
    tmp_ctx = tempfile.TemporaryDirectory() if staging_dir is None else None
    stage = Path(tmp_ctx.name) if tmp_ctx is not None else staging_dir
    try:
        meta_path = render_kiln(spec_path, stage, size=frame_size, jobs=jobs, force=force)
        meta_path = stylize_frames(
            stage,
            meta_path,
            mode=stylize,
            comfyui_url=comfyui_url,
            style_prompt=style_prompt,
            denoise=denoise,
            seed=seed,
        )
        _, ui_height = pack_engine_sheet(stage, meta_path, out_png, frame_size=frame_size, ground_y=ground_y)
        ase_ran = finish_aseprite(
            out_png,
            ase_out=ase_out,
            png_out=out_png if (palette is not None or max_colors is not None) else None,
            palette=palette,
            max_colors=max_colors,
        )
        if update_heights and game_dir is not None and sprite_id is not None:
            update_ui_heights(game_dir, sprite_id, ui_height)
        if contact_sheet_out is not None:
            render_contact_sheet(
                out_png,
                contact_sheet_out,
                title=f"{spec_path.stem.upper()}  //  SPRITEKILN + ASEPRITE (23x4 @ 2x)",
            )
        return {
            "out_png": str(out_png),
            "ase_out": str(ase_out) if (ase_out and ase_ran) else None,
            "aseprite_ran": ase_ran,
            "ui_height": ui_height,
            "contact_sheet": str(contact_sheet_out) if contact_sheet_out else None,
        }
    finally:
        if tmp_ctx is not None:
            tmp_ctx.cleanup()


def extract_paperdoll(base_png: Path, equipped_png: Path, out_png: Path) -> Image.Image:
    """Diff `equipped_png` against `base_png`, keeping only changed opaque pixels as a paperdoll overlay."""
    with Image.open(base_png) as b_im, Image.open(equipped_png) as e_im:
        base_arr = np.asarray(b_im.convert("RGBA"), dtype=np.uint8)
        eq_arr = np.asarray(e_im.convert("RGBA"), dtype=np.uint8)
    if base_arr.shape != eq_arr.shape:
        raise ValueError(f"Base size {base_arr.shape[:2]} != equipped size {eq_arr.shape[:2]}")
    changed = np.any(eq_arr != base_arr, axis=-1) & (eq_arr[..., 3] > 0)
    out_arr = np.zeros_like(eq_arr)
    out_arr[changed] = eq_arr[changed]
    out_im = Image.fromarray(out_arr, mode="RGBA")
    out_png.parent.mkdir(parents=True, exist_ok=True)
    out_im.save(out_png)
    return out_im


def build_paperdoll(
    *,
    spec_path: Path,
    out_png: Path,
    base_spec: Path | None = None,
    base_png: Path | None = None,
    ase_out: Path | None = None,
    stylize: str = "none",
    comfyui_url: str = "http://127.0.0.1:8188",
    style_prompt: str = "",
    denoise: float = 0.48,
    seed: int = 42,
    palette: Path | None = None,
    max_colors: int | None = None,
    frame_size: int = 64,
    ground_y: int | None = None,
    jobs: int = 4,
    force: bool = False,
) -> dict:
    """Render an equipped SpriteKiln spec and extract its 23x4 paperdoll overlay against a base body."""
    if base_png is None and base_spec is None:
        raise ValueError("Provide either base_png or base_spec")
    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        if base_png is None:
            base_sheet = tmp_dir / "base.png"
            build_sprite(
                spec_path=base_spec,  # type: ignore[arg-type]
                out_png=base_sheet,
                staging_dir=tmp_dir / "stage_base",
                stylize=stylize,
                frame_size=frame_size,
                ground_y=ground_y,
                jobs=jobs,
                force=force,
            )
        else:
            base_sheet = base_png
        eq_sheet = tmp_dir / "equipped.png"
        build_sprite(
            spec_path=spec_path,
            out_png=eq_sheet,
            staging_dir=tmp_dir / "stage_eq",
            stylize=stylize,
            comfyui_url=comfyui_url,
            style_prompt=style_prompt,
            denoise=denoise,
            seed=seed,
            frame_size=frame_size,
            ground_y=ground_y,
            jobs=jobs,
            force=force,
        )
        extract_paperdoll(base_sheet, eq_sheet, out_png)
        ase_ran = finish_aseprite(
            out_png,
            ase_out=ase_out,
            png_out=out_png if (palette is not None or max_colors is not None) else None,
            palette=palette,
            max_colors=max_colors,
        )
    return {
        "out_png": str(out_png),
        "ase_out": str(ase_out) if (ase_out and ase_ran) else None,
        "aseprite_ran": ase_ran,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build 23x4 engine sprite sheets via SpriteKiln + Aseprite CLI")
    sub = parser.add_subparsers(dest="cmd", required=True)

    b = sub.add_parser("build", help="Render a SpriteKiln YAML spec into a 23x4 engine sprite sheet")
    b.add_argument("--spec", required=True, type=Path, help="Path to SpriteKiln YAML spec")
    b.add_argument("--out", type=Path, help="Output sprite sheet PNG (defaults to <game>/assets/sprites/<id>.png)")
    b.add_argument("--game", type=Path, help="Game directory (for --id / --update-ui-heights)")
    b.add_argument("--id", dest="sprite_id", help="Sprite ID inside <game>/assets/sprites/<id>.png")
    b.add_argument("--ase-out", type=Path, help="Optional tagged .aseprite source output path")
    b.add_argument("--staging", type=Path, help="Optional persistent staging directory for intermediate atlases")
    b.add_argument("--stylize", default="none", choices=["none", "comfyui"], help="Optional stylization pass")
    b.add_argument("--comfyui-url", default="http://127.0.0.1:8188", help="ComfyUI server URL for --stylize comfyui")
    b.add_argument("--style-prompt", default="", help="Extra prompt tokens for ComfyUI stylizer")
    b.add_argument("--denoise", type=float, default=0.48, help="Denoise strength for ComfyUI img2img (default: 0.48)")
    b.add_argument("--seed", type=int, default=42, help="Seed for ComfyUI KSampler")
    b.add_argument("--palette", type=Path, help="Optional palette file (.gpl/.png/.ase) for Aseprite")
    b.add_argument("--max-colors", type=int, help="Optional Aseprite color quantization cap")
    b.add_argument("--size", type=int, default=64, help="Frame size in px (default: 64)")
    b.add_argument("--ground-y", type=int, default=None, help="Optional vertical foot alignment target row")
    b.add_argument("--jobs", type=int, default=4, help="Parallel worker count for spritekiln render")
    b.add_argument("--force", action="store_true", help="Ignore spritekiln render cache")
    b.add_argument("--update-ui-heights", action="store_true", help="Update uiHeights[<id>] in <game>/game.json")
    b.add_argument("--contact-sheet", type=Path, help="Optional labeled action contact sheet PNG")

    pd = sub.add_parser("paperdoll", help="Render an equipped spec and diff it against a base body into a 23x4 paperdoll PNG")
    pd.add_argument("--spec", required=True, type=Path, help="Path to equipped SpriteKiln YAML spec")
    pd.add_argument("--base-spec", type=Path, help="Base body SpriteKiln YAML spec (if --base-png is omitted)")
    pd.add_argument("--base-png", type=Path, help="Pre-rendered base body 23x4 PNG")
    pd.add_argument("--out", type=Path, help="Output paperdoll PNG (defaults to <game>/assets/paperdolls/<id>.png)")
    pd.add_argument("--game", type=Path, help="Game directory (for --id)")
    pd.add_argument("--id", dest="gear_id", help="Paperdoll ID inside <game>/assets/paperdolls/<id>.png")
    pd.add_argument("--ase-out", type=Path, help="Optional tagged .aseprite output path")
    pd.add_argument("--stylize", default="none", choices=["none", "comfyui"], help="Optional stylization pass")
    pd.add_argument("--comfyui-url", default="http://127.0.0.1:8188", help="ComfyUI server URL for --stylize comfyui")
    pd.add_argument("--style-prompt", default="", help="Extra prompt tokens for ComfyUI stylizer")
    pd.add_argument("--denoise", type=float, default=0.48, help="Denoise strength for ComfyUI img2img (default: 0.48)")
    pd.add_argument("--seed", type=int, default=42, help="Seed for ComfyUI KSampler")
    pd.add_argument("--palette", type=Path, help="Optional palette file (.gpl/.png/.ase) for Aseprite")
    pd.add_argument("--max-colors", type=int, help="Optional Aseprite color quantization cap")
    pd.add_argument("--size", type=int, default=64, help="Frame size in px (default: 64)")
    pd.add_argument("--ground-y", type=int, default=None, help="Optional vertical foot alignment target row")
    pd.add_argument("--jobs", type=int, default=4, help="Parallel worker count for spritekiln render")
    pd.add_argument("--force", action="store_true", help="Ignore spritekiln render cache")

    args = parser.parse_args(argv)
    if args.cmd == "build":
        out_png = args.out
        if out_png is None:
            if args.game is None or args.sprite_id is None:
                parser.error("Provide --out or both --game and --id")
            out_png = args.game / "assets" / "sprites" / f"{args.sprite_id}.png"
        result = build_sprite(
            spec_path=args.spec,
            out_png=out_png,
            ase_out=args.ase_out,
            staging_dir=args.staging,
            stylize=args.stylize,
            comfyui_url=args.comfyui_url,
            style_prompt=args.style_prompt,
            denoise=args.denoise,
            seed=args.seed,
            palette=args.palette,
            max_colors=args.max_colors,
            frame_size=args.size,
            ground_y=args.ground_y,
            jobs=args.jobs,
            force=args.force,
            game_dir=args.game,
            sprite_id=args.sprite_id,
            update_heights=args.update_ui_heights,
            contact_sheet_out=args.contact_sheet,
        )
        print(json.dumps(result, indent=2))
        return 0
    if args.cmd == "paperdoll":
        out_png = args.out
        if out_png is None:
            if args.game is None or args.gear_id is None:
                parser.error("Provide --out or both --game and --id")
            out_png = args.game / "assets" / "paperdolls" / f"{args.gear_id}.png"
        if args.base_png is None and args.base_spec is None:
            parser.error("Provide --base-png or --base-spec")
        result = build_paperdoll(
            spec_path=args.spec,
            out_png=out_png,
            base_spec=args.base_spec,
            base_png=args.base_png,
            ase_out=args.ase_out,
            stylize=args.stylize,
            comfyui_url=args.comfyui_url,
            style_prompt=args.style_prompt,
            denoise=args.denoise,
            seed=args.seed,
            palette=args.palette,
            max_colors=args.max_colors,
            frame_size=args.size,
            ground_y=args.ground_y,
            jobs=args.jobs,
            force=args.force,
        )
        print(json.dumps(result, indent=2))
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
