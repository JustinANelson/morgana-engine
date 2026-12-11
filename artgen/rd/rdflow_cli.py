#!/usr/bin/env python3
"""CLI wrapper for Retro Diffusion's RD Flow 64 (64x64 native RGBA pixel-art sprites)."""

from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path
from typing import Any

RD_DIR = Path(__file__).resolve().parent
RDFLOW_DIR = RD_DIR / "rd-flow-64"
VENV_PYTHON = (
    RDFLOW_DIR / ".venv" / "Scripts" / "python.exe"
    if os.name == "nt"
    else RDFLOW_DIR / ".venv" / "bin" / "python"
)


def _ensure_venv() -> None:
    """Re-exec inside rd-flow-64/.venv if invoked from another Python interpreter."""
    if not VENV_PYTHON.is_file():
        return
    try:
        if Path(sys.executable).resolve() == VENV_PYTHON.resolve():
            return
    except OSError:
        pass
    os.execv(str(VENV_PYTHON), [str(VENV_PYTHON), str(Path(__file__).resolve()), *sys.argv[1:]])


def _ensure_rdflow_on_path() -> None:
    if RDFLOW_DIR.is_dir() and str(RDFLOW_DIR) not in sys.path:
        sys.path.insert(0, str(RDFLOW_DIR))


def _binarize_alpha(arr: "np.ndarray") -> "np.ndarray":
    """Snap alpha to binary {0, 255} and zero RGB on fully transparent pixels."""
    out = arr.copy()
    opaque = out[:, :, 3] >= 128
    out[:, :, 3] = 0
    out[opaque, 3] = 255
    out[~opaque, :3] = 0
    return out


def align_sprite(image: "Image.Image", target_bottom_y: int = 60, target_center_x: int = 32) -> "Image.Image":
    """Shift opaque pixels so the bottom-most opaque pixel sits at target_bottom_y and center aligns to target_center_x."""
    import numpy as np
    from PIL import Image

    rgba = image.convert("RGBA")
    if rgba.size != (64, 64):
        raise ValueError(f"Expected 64x64 image, got {rgba.size}")

    arr = _binarize_alpha(np.asarray(rgba, dtype=np.uint8))
    ys, xs = np.where(arr[:, :, 3] == 255)
    if len(xs) == 0:
        return Image.fromarray(arr, mode="RGBA")

    xmin, xmax = int(xs.min()), int(xs.max())
    ymin, ymax = int(ys.min()), int(ys.max())
    center_x = (xmin + xmax) / 2.0

    dx = int(round(target_center_x - center_x))
    dy = int(target_bottom_y - ymax)

    # Clamp shift so opaque pixels are never clipped off the 64x64 canvas.
    dx = max(-xmin, min(63 - xmax, dx))
    dy = max(-ymin, min(63 - ymax, dy))

    if dx == 0 and dy == 0:
        return Image.fromarray(arr, mode="RGBA")

    shifted = np.zeros_like(arr)
    shifted[ymin + dy : ymax + dy + 1, xmin + dx : xmax + dx + 1] = arr[
        ymin : ymax + 1, xmin : xmax + 1
    ]
    return Image.fromarray(shifted, mode="RGBA")


def extract_palette(input_png: Path, output_hex: Path) -> int:
    """Dump unique opaque RGB hex values from input_png into output_hex in OKLab ramp order."""
    import numpy as np
    from PIL import Image

    if not input_png.is_file():
        raise FileNotFoundError(f"Input PNG not found: {input_png}")

    arr = np.asarray(Image.open(input_png).convert("RGBA"), dtype=np.uint8)
    opaque = arr[:, :, 3] >= 128
    rgb = arr[opaque][:, :3]
    if len(rgb) == 0:
        output_hex.parent.mkdir(parents=True, exist_ok=True)
        output_hex.write_text("", encoding="utf-8")
        return 0

    unique_rgb = np.unique(rgb, axis=0)
    _ensure_rdflow_on_path()
    try:
        from rdflow.palette import ramp_order

        unique_rgb = unique_rgb[ramp_order(unique_rgb)]
    except ImportError:
        pass

    hex_lines = [f"#{r:02x}{g:02x}{b:02x}" for r, g, b in unique_rgb]
    output_hex.parent.mkdir(parents=True, exist_ok=True)
    output_hex.write_text("\n".join(hex_lines) + "\n", encoding="utf-8")
    return len(hex_lines)


def finalize_prompt(raw: str, transparent: bool = True) -> str:
    """Normalize caption using rdflow.prompting.finalize, falling back to raw text if too short."""
    _ensure_rdflow_on_path()
    cleaned = raw.strip()
    try:
        from rdflow.prompting import finalize

        result = finalize(cleaned, transparent=transparent)
        return result if result else cleaned
    except ImportError:
        return cleaned


def make_contact_sheet(images: list["Image.Image"], scale: int = 4, pad: int = 4) -> "Image.Image":
    """Composite nearest-neighbor upscaled sprites side-by-side over a subtle dark checkerboard."""
    from PIL import Image

    if not images:
        raise ValueError("Cannot build contact sheet from empty image list")
    scale = max(1, int(scale))
    pad = max(0, int(pad))
    cell = 64 * scale
    width = len(images) * cell + (len(images) + 1) * pad
    height = cell + 2 * pad

    sheet = Image.new("RGBA", (width, height), (30, 30, 38, 255))
    check = max(4, scale * 2)
    light = Image.new("RGBA", (check, check), (40, 40, 52, 255))
    for y in range(0, height, check):
        for x in range(0, width, check):
            if ((x // check) + (y // check)) % 2 == 1:
                sheet.paste(light, (x, y))

    for idx, img in enumerate(images):
        rgba = img.convert("RGBA")
        up = rgba.resize((cell, cell), Image.NEAREST) if scale != 1 else rgba
        ox = pad + idx * (cell + pad)
        sheet.alpha_composite(up, (ox, pad))

    return sheet


def verify_sprite(
    image: "Image.Image",
    *,
    transparent: bool = True,
    aligned: bool = True,
    bottom_y: int = 60,
    center_x: int = 32,
    palette: "np.ndarray | None" = None,
) -> tuple[list[str], list[str], dict[str, Any]]:
    """Validate sprite dimensions, transparency, alignment, and palette lock."""
    import numpy as np

    errors: list[str] = []
    warnings: list[str] = []

    if image.size != (64, 64):
        errors.append(f"expected size (64, 64), got {image.size}")
    if image.mode != "RGBA":
        errors.append(f"expected mode RGBA, got {image.mode}")

    rgba = image.convert("RGBA")
    arr = np.asarray(rgba, dtype=np.uint8)
    alpha = arr[:, :, 3]
    alphas = sorted(set(np.unique(alpha).tolist()))

    if transparent and not set(alphas) <= {0, 255}:
        errors.append(f"non-binary alpha values: {alphas}")

    ys, xs = np.where(alpha >= 128)
    if len(xs) == 0:
        errors.append("no opaque pixels")
        return errors, warnings, {"opaque_px": 0, "colors": 0}

    xmin, xmax = int(xs.min()), int(xs.max())
    ymin, ymax = int(ys.min()), int(ys.max())
    cx = (xmin + xmax) / 2.0

    opaque_rgb = np.unique(arr[alpha >= 128][:, :3], axis=0)
    color_count = int(len(opaque_rgb))

    if aligned and transparent:
        if ymax != bottom_y and not (ymin == 0 and ymax > bottom_y):
            errors.append(f"expected bottom_y={bottom_y}, got ymax={ymax}")
        if abs(cx - center_x) > 1.0 and xmin > 0 and xmax < 63:
            errors.append(f"expected center_x~={center_x}, got {cx:.1f}")

    if transparent and (xmin == 0 or xmax == 63 or ymin == 0):
        warnings.append(f"touches canvas edge bbox=({xmin},{ymin})-({xmax},{ymax})")

    if palette is not None and len(palette) > 0:
        allowed = {tuple(int(v) for v in row) for row in palette.tolist()}
        bad = [tuple(int(v) for v in row) for row in opaque_rgb.tolist() if tuple(int(v) for v in row) not in allowed]
        if bad:
            sample = ", ".join(f"#{r:02x}{g:02x}{b:02x}" for r, g, b in bad[:5])
            errors.append(f"{len(bad)} colour(s) outside locked palette (e.g. {sample})")

    stats = {
        "bbox": (xmin, ymin, xmax, ymax),
        "center_x": cx,
        "opaque_px": int(len(xs)),
        "colors": color_count,
    }
    return errors, warnings, stats


def _load_palette(palette_arg: str):
    _ensure_rdflow_on_path()
    from rdflow import parse_hex, read_palette_file

    p = Path(palette_arg)
    if p.is_file():
        return read_palette_file(str(p))
    tokens = [tok.strip() for tok in palette_arg.split(",") if tok.strip()]
    return parse_hex(tokens)


def _resolve_input_path(raw_path: str, base_dir: Path | None = None) -> Path:
    p = Path(raw_path)
    if p.exists() or base_dir is None:
        return p
    candidate = base_dir / raw_path
    return candidate if candidate.exists() else p


def _run_job(pipe: Any, job: dict[str, Any], base_dir: Path | None = None) -> tuple[list[Path], int]:
    """Execute one generation job on an already-loaded Pipeline; returns (saved_paths, verify_errors)."""
    import torch

    raw_prompt = job.get("prompt")
    prompt_file = job.get("prompt_file")
    if prompt_file:
        pf = _resolve_input_path(str(prompt_file), base_dir)
        raw_prompt = pf.read_text(encoding="utf-8").strip()
    if not raw_prompt or not str(raw_prompt).strip():
        raise ValueError("Job is missing 'prompt' or 'prompt_file'")

    transparent = not bool(job.get("opaque", False))
    do_finalize = bool(job.get("finalize", True))
    caption = finalize_prompt(str(raw_prompt), transparent=transparent) if do_finalize else str(raw_prompt).strip()

    word_count = len(caption.split())
    if word_count < 40:
        print(f"Warning: prompt has {word_count} words; RD Flow 64 works best with 120-200 word captions.")

    palette_arg = str(job.get("palette", "") or "")
    palette = None
    if palette_arg:
        resolved = _resolve_input_path(palette_arg, base_dir)
        palette = _load_palette(str(resolved) if resolved.is_file() else palette_arg)
        print(f"Palette constraint: {len(palette)} colour(s)")

    if torch.cuda.is_available():
        torch.cuda.empty_cache()

    num = int(job.get("num", 4))
    seed = int(job.get("seed", 42))
    steps = int(job.get("steps", 16))
    guidance = float(job.get("guidance", 4.0))
    prefix = str(job.get("prefix", "sprite"))
    out_dir = Path(str(job.get("out", "./generated_sprites")))
    init_image_arg = str(job.get("init_image", "") or "")
    mask_arg = str(job.get("mask", "") or "")
    strength = float(job.get("strength", 0.48))
    shared_noise = bool(job.get("shared_noise", False))

    align_opt = job.get("align")
    do_align = transparent if align_opt is None else bool(align_opt)
    bottom_y = int(job.get("bottom_y", 60))
    center_x = int(job.get("center_x", 32))
    do_verify = bool(job.get("verify", True))
    do_sheet = bool(job.get("sheet", False))
    scale = int(job.get("scale", 4))

    if init_image_arg:
        import numpy as np
        from PIL import Image
        from rdflow_img2img import sample_img2img

        init_path = _resolve_input_path(init_image_arg, base_dir)
        guide_img = Image.open(init_path).convert("RGBA")
        mask_arr = None
        if mask_arg:
            m_path = _resolve_input_path(mask_arg, base_dir)
            m_img = Image.open(m_path).convert("RGBA")
            mask_arr = np.asarray(m_img, dtype=np.uint8)[:, :, 3] >= 128
        images = sample_img2img(
            pipe,
            [guide_img] * num,
            caption,
            strength=strength,
            seed=seed,
            shared_noise=shared_noise,
            transparent=transparent,
            palette=palette,
            mask=mask_arr,
            steps=steps,
            guidance=guidance,
            batch_size=min(4, max(1, num)),
        )
    else:
        images = pipe(
            caption,
            n=num,
            seed=seed,
            transparent=transparent,
            palette=palette,
            steps=steps,
            guidance=guidance,
        )

    out_dir.mkdir(parents=True, exist_ok=True)
    saved: list[Path] = []
    processed_imgs = []
    verify_errors = 0

    for idx, img in enumerate(images):
        processed = align_sprite(img, target_bottom_y=bottom_y, target_center_x=center_x) if do_align else img.convert("RGBA")
        out_path = out_dir / f"{prefix}_{idx:02d}.png"
        processed.save(out_path)
        saved.append(out_path)
        processed_imgs.append(processed)

        if do_verify:
            errs, warns, stats = verify_sprite(
                processed,
                transparent=transparent,
                aligned=do_align,
                bottom_y=bottom_y,
                center_x=center_x,
                palette=palette,
            )
            bbox = stats.get("bbox", "-")
            cx = stats.get("center_x", 0.0)
            info = f"bbox={bbox}, center_x={cx:.1f}, px={stats['opaque_px']}, colors={stats['colors']}"
            if errs:
                verify_errors += len(errs)
                print(f"  [FAIL] {out_path} ({info}): {'; '.join(errs)}", file=sys.stderr)
            else:
                warn_str = f" [WARN: {'; '.join(warns)}]" if warns else ""
                print(f"  [OK]   {out_path} ({info}){warn_str}")
        else:
            print(f"  {out_path}")

    if do_sheet and processed_imgs:
        sheet = make_contact_sheet(processed_imgs, scale=scale)
        sheet_path = out_dir / f"{prefix}_sheet.png"
        sheet.save(sheet_path)
        saved.append(sheet_path)
        print(f"  [SHEET] {sheet_path} ({sheet.size[0]}x{sheet.size[1]}, scale={scale}x)")

    timings = getattr(pipe, "timings", {})
    if timings:
        print(
            f"Generated {len(processed_imgs)} sprite(s) for '{prefix}' in "
            f"{timings.get('prompt_s', 0) + timings.get('draw_s', 0):.1f}s "
            f"(prompt={timings.get('prompt_s', 0)}s, draw={timings.get('draw_s', 0)}s)"
        )

    return saved, verify_errors


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="artgen rd",
        description="Generate 64x64 RGBA pixel-art sprites locally with RD Flow 64.",
    )
    parser.add_argument(
        "prompt",
        nargs="?",
        help="Descriptive sprite caption (120-200 words recommended).",
    )
    parser.add_argument(
        "--prompt-file",
        default="",
        help="Read prompt caption from a UTF-8 text file.",
    )
    parser.add_argument(
        "--batch",
        default="",
        help="Run a JSON batch manifest ({defaults, jobs}) with a single model load.",
    )
    parser.add_argument(
        "-o", "--out",
        default="./generated_sprites",
        help="Output directory (default: ./generated_sprites).",
    )
    parser.add_argument(
        "-n", "--num",
        type=int,
        default=4,
        help="Number of candidate sprites to generate (default: 4).",
    )
    parser.add_argument(
        "-s", "--seed",
        type=int,
        default=42,
        help="Starting RNG seed (default: 42).",
    )
    parser.add_argument(
        "--prefix",
        default="sprite",
        help="Output filename prefix (default: sprite -> sprite_00.png).",
    )
    parser.add_argument(
        "--palette",
        default="",
        help="Palette constraint: path to .hex/.txt/.gpl/.pal file or comma-separated RGB hexes.",
    )
    parser.add_argument(
        "--opaque",
        action="store_true",
        help="Generate full-frame opaque pixel art instead of a transparent sprite (defaults --no-align).",
    )
    parser.add_argument(
        "--align",
        action=argparse.BooleanOptionalAction,
        default=None,
        help="Align bottom-most opaque pixel to --bottom-y and center to --center-x (default: on for transparent, off for --opaque).",
    )
    parser.add_argument(
        "--bottom-y",
        type=int,
        default=60,
        help="Target bottom-most opaque pixel row when aligning (default: 60).",
    )
    parser.add_argument(
        "--center-x",
        type=int,
        default=32,
        help="Target horizontal center column when aligning (default: 32).",
    )
    parser.add_argument(
        "--sheet",
        action="store_true",
        help="Also save an upscaled side-by-side contact sheet (<prefix>_sheet.png).",
    )
    parser.add_argument(
        "--scale",
        type=int,
        default=4,
        help="Upscale factor for --sheet contact sheets (default: 4).",
    )
    parser.add_argument(
        "--finalize",
        action=argparse.BooleanOptionalAction,
        default=True,
        help="Clean up banned terms and enforce background sentence via rdflow.prompting.finalize (default: enabled).",
    )
    parser.add_argument(
        "--verify",
        action=argparse.BooleanOptionalAction,
        default=True,
        help="Verify output size, mode, transparency, alignment, and palette compliance (default: enabled).",
    )
    parser.add_argument(
        "--extract-palette",
        nargs=2,
        metavar=("INPUT_PNG", "OUTPUT_HEX"),
        help="Extract unique opaque RGB hex colors from INPUT_PNG into OUTPUT_HEX and exit.",
    )
    parser.add_argument(
        "--steps",
        type=int,
        default=16,
        help="Flow sampling steps (default: 16).",
    )
    parser.add_argument(
        "--guidance",
        type=float,
        default=4.0,
        help="Classifier-free guidance scale (default: 4.0).",
    )
    parser.add_argument(
        "--init-image",
        default="",
        help="Optional 64x64 guide PNG for SDEdit img2img refinement.",
    )
    parser.add_argument(
        "--strength",
        type=float,
        default=0.48,
        help="Img2img noise strength 0.0..1.0 when --init-image is used (default: 0.48).",
    )
    parser.add_argument(
        "--mask",
        default="",
        help="Optional 64x64 RGBA mask PNG (opaque pixels stay locked to --init-image).",
    )
    parser.add_argument(
        "--shared-noise",
        action="store_true",
        help="Share base noise across candidates in --init-image mode.",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    _ensure_venv()

    parser = build_parser()
    args = parser.parse_args(argv)

    if args.extract_palette:
        in_png = Path(args.extract_palette[0])
        out_hex = Path(args.extract_palette[1])
        count = extract_palette(in_png, out_hex)
        print(f"Extracted {count} unique opaque colour(s) from {in_png} -> {out_hex}")
        return 0

    if not args.batch and not args.prompt and not args.prompt_file:
        parser.error("prompt, --prompt-file, --batch, or --extract-palette is required")

    if not RDFLOW_DIR.is_dir():
        print(f"ERROR: rd-flow-64 not found at {RDFLOW_DIR}", file=sys.stderr)
        return 1

    _ensure_rdflow_on_path()

    import torch
    from rdflow import Pipeline

    if torch.cuda.is_available():
        props = torch.cuda.get_device_properties(0)
        vram_mib = props.total_memory // (1024 * 1024)
        print(f"GPU: {props.name} ({vram_mib} MiB VRAM, bf16={torch.cuda.is_bf16_supported()})")
    else:
        print("GPU: none detected (running on CPU)")

    pipe = Pipeline.load(text_device="auto", model_device="auto", precision="auto")
    print(f"Placement: {pipe.placement}")

    total_errors = 0
    if args.batch:
        manifest_path = Path(args.batch)
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        defaults = dict(manifest.get("defaults", {}))
        jobs = list(manifest.get("jobs", []))
        if not jobs:
            print(f"No jobs found in {manifest_path}", file=sys.stderr)
            return 1
        for raw_job in jobs:
            merged = {**defaults, **raw_job}
            _, errs = _run_job(pipe, merged, base_dir=manifest_path.parent)
            total_errors += errs
    else:
        job = {
            "prompt": args.prompt,
            "prompt_file": args.prompt_file,
            "out": args.out,
            "num": args.num,
            "seed": args.seed,
            "prefix": args.prefix,
            "palette": args.palette,
            "opaque": args.opaque,
            "align": args.align,
            "bottom_y": args.bottom_y,
            "center_x": args.center_x,
            "sheet": args.sheet,
            "scale": args.scale,
            "finalize": args.finalize,
            "verify": args.verify,
            "steps": args.steps,
            "guidance": args.guidance,
            "init_image": args.init_image,
            "strength": args.strength,
            "mask": args.mask,
            "shared_noise": args.shared_noise,
        }
        _, errs = _run_job(pipe, job)
        total_errors += errs

    return 1 if total_errors > 0 else 0


if __name__ == "__main__":
    raise SystemExit(main())
