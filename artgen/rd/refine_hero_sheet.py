#!/usr/bin/env python3
"""Pose-guided 23x4 hero sprite sheet refiner using HeroRenderer guides + RD Flow 64 img2img."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image, ImageOps

RD_DIR = Path(__file__).resolve().parent
if str(RD_DIR) not in sys.path:
    sys.path.insert(0, str(RD_DIR))

from rdflow_cli import _ensure_rdflow_on_path, _ensure_venv, _load_palette, finalize_prompt  # noqa: E402
from rdflow_img2img import sample_img2img  # noqa: E402
from sheet_polish import (  # noqa: E402
    CELL,
    COLS,
    ROWS,
    analyze_sheet_coherence,
    remove_orphan_pixels,
    stabilize_grounding,
)

ACTION_COLS = {6, 7, 8, 9, 10, 11, 12, 13, 21, 22}


def _read_prompt_arg(val: str) -> str:
    p = Path(val)
    if p.is_file():
        return p.read_text(encoding="utf-8").strip()
    return val.strip()


def _directional_prompt(base_prompt: str, row: int) -> str:
    if row == 0:
        return base_prompt
    if row == 1:
        return base_prompt.rstrip(".") + ", facing left in a three-quarter side profile."
    if row == 2:
        return base_prompt.rstrip(".") + ", facing right in a three-quarter side profile."
    return base_prompt.rstrip(".") + ", seen from behind facing away toward the top of the frame."


def _slice_sheet(sheet: Image.Image) -> list[list[Image.Image]]:
    rgba = sheet.convert("RGBA")
    if rgba.size != (COLS * CELL, ROWS * CELL):
        raise ValueError(f"Expected {COLS * CELL}x{ROWS * CELL} guide sheet, got {rgba.size}")
    grid: list[list[Image.Image]] = []
    for r in range(ROWS):
        row_imgs = []
        for c in range(COLS):
            row_imgs.append(rgba.crop((c * CELL, r * CELL, (c + 1) * CELL, (r + 1) * CELL)))
        grid.append(row_imgs)
    return grid


def _assemble_grid(grid: list[list[Image.Image]]) -> Image.Image:
    out = Image.new("RGBA", (COLS * CELL, ROWS * CELL), (0, 0, 0, 0))
    for r in range(ROWS):
        for c in range(COLS):
            out.paste(grid[r][c].convert("RGBA"), (c * CELL, r * CELL))
    return out


def _polish_cell(img: Image.Image, col: int, *, clean_orphans: bool) -> Image.Image:
    arr = np.asarray(img.convert("RGBA"), dtype=np.uint8)
    if clean_orphans:
        arr = remove_orphan_pixels(arr, min_component=5)
    # Preserve jump apex vertical lift (col 19); give walk passing frames (3, 5) a subtle +1px bob.
    target_y = 59 if col in (3, 5) else 60
    arr = stabilize_grounding(arr, target_bottom_y=target_y, target_center_x=None, preserve_y=(col == 19))
    return Image.fromarray(arr, mode="RGBA")


def refine_sheet(
    pipe,
    guide_sheet: Image.Image,
    prompts_by_row: dict[int, str],
    *,
    palette: Optional[np.ndarray] = None,
    max_colors: int = 32,
    strength: float = 0.44,
    action_strength: float = 0.50,
    seed: int = 42,
    batch_size: int = 4,
    mirror_lr: bool = True,
    clean_orphans: bool = True,
    steps: int = 16,
    guidance: float = 4.0,
) -> tuple[Image.Image, np.ndarray]:
    """Refine a 23x4 pose guide sheet into cohesive RD Flow 64 pixel art."""
    from rdflow.flow import extract_palette as flow_extract_palette
    from rdflow.palette import ramp_order
    from rdflow_img2img import to_model

    guide_grid = _slice_sheet(guide_sheet)
    out_grid: list[list[Image.Image]] = [[Image.new("RGBA", (CELL, CELL)) for _ in range(COLS)] for _ in range(ROWS)]

    # If no palette was provided, refine down col 0 first and extract a curated ramp palette.
    if palette is None or len(palette) == 0:
        seed_img = sample_img2img(
            pipe,
            [guide_grid[0][0]],
            prompts_by_row[0],
            strength=strength,
            seed=seed,
            shared_noise=True,
            palette=None,
            preserve_interior_alpha=True,
            steps=steps,
            guidance=guidance,
            batch_size=1,
        )[0]
        arr = np.asarray(_polish_cell(seed_img, 0, clean_orphans=clean_orphans), dtype=np.uint8)
        x_m = to_model(arr, "cpu")
        pal_t = flow_extract_palette(x_m, max_colours=max_colors, merge=0.04)
        pal_np = pal_t.numpy().astype(np.uint8)
        palette = pal_np[ramp_order(pal_np)] if len(pal_np) else pal_np
        print(f"Auto-extracted curated {len(palette)}-colour palette from front idle")

    rows_to_run = (0, 1, 3) if mirror_lr else (0, 1, 2, 3)
    for r in rows_to_run:
        caption = prompts_by_row[r]
        base_cols = [c for c in range(COLS) if c not in ACTION_COLS]
        act_cols = [c for c in range(COLS) if c in ACTION_COLS]

        for group_cols, group_strength in ((base_cols, strength), (act_cols, action_strength)):
            if not group_cols:
                continue
            guides = [guide_grid[r][c] for c in group_cols]
            refined = sample_img2img(
                pipe,
                guides,
                caption,
                strength=group_strength,
                seed=seed + r * 100,
                shared_noise=True,
                palette=palette,
                preserve_interior_alpha=True,
                steps=steps,
                guidance=guidance,
                batch_size=batch_size,
            )
            for c, img in zip(group_cols, refined):
                out_grid[r][c] = _polish_cell(img, c, clean_orphans=clean_orphans)
        print(f"Refined row {r} ({COLS} frames)")

    if mirror_lr:
        for c in range(COLS):
            out_grid[2][c] = ImageOps.mirror(out_grid[1][c])

    return _assemble_grid(out_grid), palette


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(
        prog="artgen rd-refine-sheet",
        description="Refine a 23x4 engine pose guide sheet with RD Flow 64 SDEdit img2img.",
    )
    ap.add_argument("--guide", required=True, help="Input 1472x256 (23x4) guide PNG (e.g., from HeroRenderer)")
    ap.add_argument("--out", required=True, help="Output 1472x256 sheet PNG")
    ap.add_argument("--prompt", default="", help="Base caption (or path to .txt) used for directions without overrides")
    ap.add_argument("--prompt-down", default="", help="Front-row caption (or .txt path)")
    ap.add_argument("--prompt-left", default="", help="Left-row caption (or .txt path)")
    ap.add_argument("--prompt-up", default="", help="Back-row caption (or .txt path)")
    ap.add_argument("--palette", default="", help="Optional .hex/.gpl/.pal/.txt or comma-separated hexes")
    ap.add_argument("--max-colors", type=int, default=32, help="Max auto-extracted palette colours (default: 32)")
    ap.add_argument("--strength", type=float, default=0.44, help="Img2img strength for idle/walk/harvest/jump (default: 0.44)")
    ap.add_argument("--action-strength", type=float, default=0.50, help="Img2img strength for attack/cast/hurt (default: 0.50)")
    ap.add_argument("--seed", type=int, default=42, help="Base RNG seed (default: 42)")
    ap.add_argument("--batch-size", type=int, default=4, help="Frames per CUDA batch (default: 4)")
    ap.add_argument("--mirror-lr", action=argparse.BooleanOptionalAction, default=True, help="Mirror row 1 (left) to row 2 (right) (default: on)")
    ap.add_argument("--clean-orphans", action=argparse.BooleanOptionalAction, default=True, help="Remove 1-2px isolated speckles (default: on)")
    ap.add_argument("--reroll-cell", default="", help="Re-roll a single cell 'row,col' in an existing --out sheet")
    ap.add_argument("--aseprite-out", default="", help="Optional output .aseprite project path")
    ap.add_argument("--steps", type=int, default=16, help="Flow sampling steps (default: 16)")
    ap.add_argument("--guidance", type=float, default=4.0, help="Classifier-free guidance scale (default: 4.0)")
    return ap


def main(argv: list[str] | None = None) -> int:
    _ensure_venv()
    ap = build_parser()
    args = ap.parse_args(argv)

    if not args.prompt and not (args.prompt_down and args.prompt_left and args.prompt_up):
        ap.error("Provide --prompt or all of --prompt-down, --prompt-left, --prompt-up")

    _ensure_rdflow_on_path()
    import torch
    from rdflow import Pipeline

    base_p = _read_prompt_arg(args.prompt) if args.prompt else ""
    prompts_by_row = {
        0: finalize_prompt(_read_prompt_arg(args.prompt_down) if args.prompt_down else _directional_prompt(base_p, 0), transparent=True),
        1: finalize_prompt(_read_prompt_arg(args.prompt_left) if args.prompt_left else _directional_prompt(base_p, 1), transparent=True),
        2: finalize_prompt(_directional_prompt(base_p, 2), transparent=True) if base_p else "",
        3: finalize_prompt(_read_prompt_arg(args.prompt_up) if args.prompt_up else _directional_prompt(base_p, 3), transparent=True),
    }

    if torch.cuda.is_available():
        props = torch.cuda.get_device_properties(0)
        print(f"GPU: {props.name} ({props.total_memory // (1024 * 1024)} MiB VRAM)")
    pipe = Pipeline.load(text_device="auto", model_device="auto", precision="auto")
    print(f"Placement: {pipe.placement}")

    palette = _load_palette(args.palette) if args.palette else None
    guide_sheet = Image.open(args.guide)
    out_path = Path(args.out)

    if args.reroll_cell:
        r_str, c_str = args.reroll_cell.split(",")
        rr, cc = int(r_str), int(c_str)
        existing = Image.open(out_path)
        grid = _slice_sheet(existing)
        guides = _slice_sheet(guide_sheet)
        st = args.action_strength if cc in ACTION_COLS else args.strength
        img = sample_img2img(
            pipe,
            [guides[rr][cc]],
            prompts_by_row[rr],
            strength=st,
            seed=args.seed,
            shared_noise=False,
            palette=palette,
            preserve_interior_alpha=True,
            steps=args.steps,
            guidance=args.guidance,
            batch_size=1,
        )[0]
        grid[rr][cc] = _polish_cell(img, cc, clean_orphans=args.clean_orphans)
        if args.mirror_lr and rr == 1:
            grid[2][cc] = ImageOps.mirror(grid[1][cc])
        result_sheet = _assemble_grid(grid)
    else:
        result_sheet, palette = refine_sheet(
            pipe,
            guide_sheet,
            prompts_by_row,
            palette=palette,
            max_colors=args.max_colors,
            strength=args.strength,
            action_strength=args.action_strength,
            seed=args.seed,
            batch_size=args.batch_size,
            mirror_lr=args.mirror_lr,
            clean_orphans=args.clean_orphans,
            steps=args.steps,
            guidance=args.guidance,
        )

    out_path.parent.mkdir(parents=True, exist_ok=True)
    result_sheet.save(out_path)
    print(f"Wrote refined sheet: {out_path} ({result_sheet.size[0]}x{result_sheet.size[1]})")

    pal_hex_path = out_path.with_suffix(".hex")
    if not args.palette and palette is not None and len(palette):
        lines = [f"#{int(r):02x}{int(g):02x}{int(b):02x}" for r, g, b in palette.tolist()]
        pal_hex_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
        print(f"Wrote curated palette: {pal_hex_path} ({len(lines)} colours)")

    report = analyze_sheet_coherence(result_sheet, palette=palette)
    print(
        f"Coherence: ok={report['ok']}, height_ranges={report['height_ranges']}, "
        f"mean_action_diffs={report['mean_action_diffs']}"
    )
    for w in report["warnings"]:
        print(f"  [WARN] {w}")
    for e in report["errors"]:
        print(f"  [FAIL] {e}", file=sys.stderr)

    if args.aseprite_out:
        from aseprite_bridge import export_to_aseprite

        hex_for_ase = Path(args.palette) if (args.palette and Path(args.palette).is_file()) else (pal_hex_path if pal_hex_path.is_file() else None)
        ase_path = export_to_aseprite(out_path, Path(args.aseprite_out), palette_hex=hex_for_ase)
        print(f"Wrote Aseprite project: {ase_path}")

    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
