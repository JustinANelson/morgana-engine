#!/usr/bin/env python3
"""Assemble a 23x4 (1472x256, 64x64 cell) engine hero sprite sheet from directional keyframes."""

from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np
from PIL import Image, ImageOps

CELL = 64
COLS = 23
ROWS = 4  # 0=down, 1=left, 2=right, 3=up

OUTLINE = (24, 20, 32, 255)
CYAN_BRIGHT = (180, 252, 255, 255)
CYAN_CORE = (66, 240, 234, 255)
CYAN_DEEP = (24, 150, 175, 255)
SILVER_BRIGHT = (240, 246, 255, 255)
GOLD_BRIGHT = (253, 224, 71, 255)
GOLD_CORE = (232, 192, 96, 255)


def _load_rgba(path: Path) -> np.ndarray:
    im = Image.open(path).convert("RGBA")
    if im.size != (CELL, CELL):
        raise ValueError(f"Expected 64x64 keyframe {path}, got {im.size}")
    arr = np.asarray(im, dtype=np.uint8).copy()
    opaque = arr[:, :, 3] >= 128
    arr[:, :, 3] = 0
    arr[opaque, 3] = 255
    arr[~opaque, :3] = 0
    return arr


def _shift(arr: np.ndarray, dx: int = 0, dy: int = 0) -> np.ndarray:
    out = np.zeros_like(arr)
    for y in range(CELL):
        ny = y + dy
        if not (0 <= ny < CELL):
            continue
        for x in range(CELL):
            nx = x + dx
            if 0 <= nx < CELL and arr[y, x, 3] > 0:
                out[ny, nx] = arr[y, x]
    return out


def _shift_band(arr: np.ndarray, y_start: int, y_end: int, dx: int = 0, dy: int = 0) -> np.ndarray:
    out = arr.copy()
    out[y_start:y_end, :, :] = 0
    for y in range(max(0, y_start), min(CELL, y_end)):
        ny = y + dy
        if not (0 <= ny < CELL):
            continue
        for x in range(CELL):
            nx = x + dx
            if 0 <= nx < CELL and arr[y, x, 3] > 0:
                out[ny, nx] = arr[y, x]
    return out


def _split_legs(arr: np.ndarray, split_y: int, left_dx: int, left_dy: int, right_dx: int, right_dy: int) -> np.ndarray:
    out = arr.copy()
    out[split_y:, :, :] = 0
    mid = CELL // 2
    for y in range(split_y, CELL):
        for x in range(CELL):
            if arr[y, x, 3] == 0:
                continue
            dx, dy = (left_dx, left_dy) if x < mid else (right_dx, right_dy)
            nx, ny = x + dx, y + dy
            if 0 <= nx < CELL and 0 <= ny < CELL:
                out[ny, nx] = arr[y, x]
    return out


def _facing_vector(row: int) -> tuple[int, int]:
    return {0: (0, 1), 1: (-1, 0), 2: (1, 0), 3: (0, -1)}[row]


def _draw_arc(canvas: np.ndarray, cx: int, cy: int, row: int, radius: int, cross: bool = False) -> None:
    fx, fy = _facing_vector(row)
    ax = cx + fx * 10
    ay = cy + fy * 8
    pts: list[tuple[int, int, tuple[int, int, int, int]]] = []
    for t in range(-radius, radius + 1):
        u = t / max(1, radius)
        curve = int(round((1.0 - u * u) * 5))
        if fx == 0:
            px = ax + t
            py = ay + fy * curve
        else:
            px = ax + fx * curve
            py = ay + t
        col = SILVER_BRIGHT if abs(t) < radius // 2 else (CYAN_BRIGHT if abs(t) < radius - 1 else CYAN_CORE)
        pts.append((px, py, col))
        if cross:
            if fx == 0:
                pts.append((ax + t, ay - fy * (curve // 2) - fy * 2, CYAN_BRIGHT))
            else:
                pts.append((ax - fx * (curve // 2) - fx * 2, ay + t, CYAN_BRIGHT))
    for px, py, col in pts:
        for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            qx, qy = px + ox, py + oy
            if 0 <= qx < CELL and 0 <= qy < CELL and canvas[qy, qx, 3] == 0:
                canvas[qy, qx] = OUTLINE
        if 0 <= px < CELL and 0 <= py < CELL:
            canvas[py, px] = col


def _draw_cast_ring(canvas: np.ndarray, cx: int, cy: int, phase: int) -> None:
    if phase == 0:
        for sx, sy in ((cx - 12, cy - 6), (cx + 12, cy - 4), (cx - 8, cy + 4), (cx + 9, cy + 5)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = CYAN_BRIGHT
    elif phase == 1:
        for dx, dy in ((-14, -8), (14, -8), (-16, 2), (16, 2), (0, -16)):
            px, py = cx + dx, cy + dy
            if 1 <= px < CELL - 1 and 1 <= py < CELL - 1:
                canvas[py, px] = CYAN_CORE
                canvas[py - 1, px] = CYAN_BRIGHT
    elif phase == 2:
        rx, ry = 18, 12
        for deg in range(0, 360, 15):
            rad = np.deg2rad(deg)
            px = cx + int(round(np.cos(rad) * rx))
            py = cy + 8 + int(round(np.sin(rad) * ry))
            if 0 <= px < CELL and 0 <= py < CELL:
                canvas[py, px] = CYAN_BRIGHT if deg % 30 == 0 else CYAN_CORE
        for sx, sy in ((cx - 14, cy - 14), (cx + 14, cy - 14), (cx, cy - 18)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = CYAN_BRIGHT
    else:
        for sx, sy in ((cx - 10, cy - 10), (cx + 10, cy - 10)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = CYAN_DEEP


def _draw_harvest_glint(canvas: np.ndarray, cx: int, cy: int, row: int, phase: int) -> None:
    fx, fy = _facing_vector(row)
    gx = cx + fx * 11
    gy = cy + 6 + fy * 7
    pts = [(gx, gy), (gx - 2, gy), (gx + 2, gy), (gx, gy - 2), (gx, gy + 2)] if phase == 1 else [(gx, gy), (gx + 1, gy - 1)]
    for i, (px, py) in enumerate(pts):
        if 0 <= px < CELL and 0 <= py < CELL:
            canvas[py, px] = GOLD_BRIGHT if i == 0 else GOLD_CORE


def _hurt_tint(arr: np.ndarray) -> np.ndarray:
    out = arr.copy()
    opaque = out[:, :, 3] == 255
    lum = out[:, :, 0].astype(np.int32) + out[:, :, 1].astype(np.int32) + out[:, :, 2].astype(np.int32)
    interior = opaque & (lum > 90)
    out[interior, 0] = np.clip(out[interior, 0].astype(np.int32) + 120, 0, 255).astype(np.uint8)
    out[interior, 1] = np.clip(out[interior, 1].astype(np.int32) // 2 + 60, 0, 255).astype(np.uint8)
    out[interior, 2] = np.clip(out[interior, 2].astype(np.int32) // 2 + 60, 0, 255).astype(np.uint8)
    return out


def build_frames_for_row(base: np.ndarray, row: int) -> list[np.ndarray]:
    fx, fy = _facing_vector(row)
    cx, cy = 32, 38
    frames: list[np.ndarray] = []

    # 0..1: idle (2)
    frames.append(base.copy())
    frames.append(_shift_band(base, 0, 44, dx=0, dy=1))

    # 2..5: walk (4)
    frames.append(_split_legs(_shift_band(base, 0, 48, dx=0, dy=0), 48, 0, -1, 0, 1))
    frames.append(_shift(base, dx=0, dy=-1))
    frames.append(_split_legs(_shift_band(base, 0, 48, dx=0, dy=0), 48, 0, 1, 0, -1))
    frames.append(_shift(base, dx=0, dy=-1))

    # 6..9: attack (4)
    frames.append(_shift(base, dx=-fx * 2, dy=-fy * 1))
    a1 = _shift(base, dx=fx * 3, dy=fy * 2)
    _draw_arc(a1, cx + fx * 3, cy + fy * 2, row, radius=11, cross=False)
    frames.append(a1)
    a2 = _shift(base, dx=fx * 4, dy=fy * 2)
    _draw_arc(a2, cx + fx * 4, cy + fy * 2, row, radius=13, cross=True)
    frames.append(a2)
    frames.append(_shift(base, dx=fx * 1, dy=fy * 1))

    # 10..13: cast (4)
    c0 = _shift_band(base, 0, 44, dx=0, dy=-1)
    _draw_cast_ring(c0, cx, cy, 0)
    frames.append(c0)
    c1 = _shift(base, dx=0, dy=-1)
    _draw_cast_ring(c1, cx, cy - 1, 1)
    frames.append(c1)
    c2 = _shift(base, dx=0, dy=-2)
    _draw_cast_ring(c2, cx, cy - 2, 2)
    frames.append(c2)
    c3 = base.copy()
    _draw_cast_ring(c3, cx, cy, 3)
    frames.append(c3)

    # 14..17: harvest (4)
    frames.append(_shift(base, dx=0, dy=1))
    h1 = _shift(base, dx=fx * 2, dy=2)
    _draw_harvest_glint(h1, cx + fx * 2, cy + 2, row, 1)
    frames.append(h1)
    h2 = _shift(base, dx=fx * 1, dy=1)
    _draw_harvest_glint(h2, cx + fx, cy + 1, row, 2)
    frames.append(h2)
    frames.append(base.copy())

    # 18..20: jump (3)
    frames.append(_shift(base, dx=0, dy=2))
    j1 = _shift(base, dx=0, dy=-7)
    for sx in range(28, 36):
        j1[59, sx] = OUTLINE
    frames.append(j1)
    frames.append(_shift(base, dx=0, dy=1))

    # 21..22: hurt (2)
    frames.append(_hurt_tint(_shift(base, dx=-fx * 3, dy=-fy * 2)))
    frames.append(_shift(base, dx=-fx * 1, dy=-fy * 1))

    assert len(frames) == COLS
    return frames


def assemble_sheet(down: np.ndarray, left: np.ndarray, up: np.ndarray) -> Image.Image:
    right = np.asarray(ImageOps.mirror(Image.fromarray(left, mode="RGBA")), dtype=np.uint8)
    sheet = np.zeros((ROWS * CELL, COLS * CELL, 4), dtype=np.uint8)
    for row_idx, base in enumerate((down, left, right, up)):
        for col_idx, frame in enumerate(build_frames_for_row(base, row_idx)):
            sheet[
                row_idx * CELL : (row_idx + 1) * CELL,
                col_idx * CELL : (col_idx + 1) * CELL,
            ] = frame
    return Image.fromarray(sheet, mode="RGBA")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        prog="artgen rd-sheet",
        description="Assemble a 23x4 (1472x256) engine hero sprite sheet from 64x64 directional keyframes.",
    )
    ap.add_argument("--down", required=True, help="64x64 front keyframe PNG")
    ap.add_argument("--left", required=True, help="64x64 left-facing keyframe PNG")
    ap.add_argument("--up", required=True, help="64x64 back keyframe PNG")
    ap.add_argument("--out", required=True, help="Output 1472x256 sheet PNG")
    args = ap.parse_args(argv)

    down = _load_rgba(Path(args.down))
    left = _load_rgba(Path(args.left))
    up = _load_rgba(Path(args.up))

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    assemble_sheet(down, left, up).save(out_path)
    print(f"Wrote {out_path} ({COLS * CELL}x{ROWS * CELL}, {ROWS}x{COLS} cells)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
