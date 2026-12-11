#!/usr/bin/env python3
"""Assemble a 23x4 (1472x256, 64x64 cell) engine hero sprite sheet from directional keyframes."""

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image, ImageOps

CELL = 64
COLS = 23
ROWS = 4  # 0=down, 1=left, 2=right, 3=up

OUTLINE = (24, 20, 32, 255)
SHADOW_DARK = (18, 16, 26, 255)
CYAN_BRIGHT = (180, 252, 255, 255)
CYAN_CORE = (66, 240, 234, 255)
CYAN_DEEP = (24, 150, 175, 255)
SILVER_BRIGHT = (244, 248, 255, 255)
GOLD_BRIGHT = (253, 224, 71, 255)
GOLD_CORE = (232, 192, 96, 255)
HIT_FLASH = (255, 236, 236, 255)
HIT_CRIMSON = (238, 92, 110, 255)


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


def _bounds(arr: np.ndarray) -> tuple[int, int, int, int]:
    ys, xs = np.where(arr[:, :, 3] == 255)
    if len(xs) == 0:
        return 0, 0, CELL - 1, CELL - 1
    return int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())


def _anatomy_lines(arr: np.ndarray) -> tuple[int, int, int, int, int, int, int]:
    xmin, ymin, xmax, ymax = _bounds(arr)
    h = max(1, ymax - ymin + 1)
    head_end = ymin + int(round(h * 0.44))
    waist_y = ymin + int(round(h * 0.68))
    leg_y = ymin + int(round(h * 0.74))
    return xmin, ymin, xmax, ymax, head_end, waist_y, leg_y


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


def _composite_overlap(lower: np.ndarray, upper: np.ndarray) -> np.ndarray:
    """Alpha-composite upper over lower with binary alpha."""
    out = lower.copy()
    mask = upper[:, :, 3] == 255
    out[mask] = upper[mask]
    return out


def _squash_stretch(arr: np.ndarray, delta_rows: int, anchor_y: Optional[int] = None) -> np.ndarray:
    """Compress (delta_rows < 0) or stretch (delta_rows > 0) interior torso/leg rows below head_end, anchored at ymax."""
    if delta_rows == 0:
        return arr.copy()
    _, ymin, _, ymax, head_end, _, leg_y = _anatomy_lines(arr)
    ay = ymax if anchor_y is None else anchor_y
    band_start = max(ymin, head_end)
    band_end = min(ay, max(band_start + 2, leg_y))
    band_len = band_end - band_start + 1
    if band_len <= 2:
        return arr.copy()

    out = np.zeros_like(arr)
    if delta_rows < 0:
        drop_count = min(abs(delta_rows), band_len - 2)
        drop_indices = {
            band_start + int(round((i + 1) * band_len / (drop_count + 1)))
            for i in range(drop_count)
        }
        if band_end + 1 <= ymax:
            out[band_end + 1 : ymax + 1] = arr[band_end + 1 : ymax + 1]
        dst_y = band_end
        for src_y in range(band_end, band_start - 1, -1):
            if src_y in drop_indices:
                continue
            if 0 <= dst_y < CELL:
                out[dst_y] = arr[src_y]
            dst_y -= 1
        for src_y in range(ymin, band_start):
            ny = src_y + drop_count
            if 0 <= ny < CELL:
                out[ny] = arr[src_y]
    else:
        add_count = delta_rows
        dup_indices = {
            band_start + int(round((i + 1) * band_len / (add_count + 1)))
            for i in range(add_count)
        }
        if band_end + 1 <= ymax:
            out[band_end + 1 : ymax + 1] = arr[band_end + 1 : ymax + 1]
        dst_y = band_end
        for src_y in range(band_end, band_start - 1, -1):
            if 0 <= dst_y < CELL:
                out[dst_y] = arr[src_y]
            dst_y -= 1
            if src_y in dup_indices and 0 <= dst_y < CELL:
                out[dst_y] = arr[src_y]
                dst_y -= 1
        for src_y in range(ymin, band_start):
            ny = src_y - add_count
            if 0 <= ny < CELL:
                out[ny] = arr[src_y]

    return out


def _shear_lean(arr: np.ndarray, top_dx: int, anchor_y: Optional[int] = None) -> np.ndarray:
    """Apply smooth per-row horizontal shear from 0 at anchor_y up to top_dx at ymin."""
    if top_dx == 0:
        return arr.copy()
    _, ymin, _, ymax = _bounds(arr)
    ay = ymax if anchor_y is None else anchor_y
    span = max(1, ay - ymin)
    out = np.zeros_like(arr)
    for y in range(CELL):
        if y > ay:
            dx = 0
        else:
            t = max(0.0, min(1.0, (ay - y) / span))
            dx = int(round(top_dx * t))
        for x in range(CELL):
            if arr[y, x, 3] == 0:
                continue
            nx = x + dx
            if 0 <= nx < CELL:
                out[y, nx] = arr[y, x]
    return out


def _walk_stride(arr: np.ndarray, row: int, phase: int) -> np.ndarray:
    """Zero-tear alternating stride with knee lift, arm counter-swing, and waist-to-leg overlap."""
    xmin, ymin, xmax, ymax, head_end, waist_y, leg_y = _anatomy_lines(arr)
    w = max(1, xmax - xmin + 1)
    mid_x = (xmin + xmax) // 2
    left_arm_x = xmin + int(round(w * 0.28))
    right_arm_x = xmax - int(round(w * 0.28))
    fx, _ = _facing_vector(row)

    lower = np.zeros_like(arr)
    overlap_top = max(ymin, waist_y)

    if row in (1, 2):  # side views: wide scissor leg separation + heel lift
        front_dx = (3 if phase > 0 else -2) * fx
        back_dx = (-3 if phase > 0 else 2) * fx
        for y in range(overlap_top, ymax + 1):
            for x in range(CELL):
                if arr[y, x, 3] == 0:
                    continue
                if y < leg_y:
                    dx, dy = 0, 0
                else:
                    use_front = (x <= mid_x) if row == 1 else (x >= mid_x)
                    dx = front_dx if use_front else back_dx
                    dy = -1 if not use_front and y >= ymax - 2 else 0
                nx, ny = x + dx, y + dy
                if 0 <= nx < CELL and 0 <= ny < CELL:
                    lower[ny, nx] = arr[y, x]
    else:  # front/back views: -3px knee/boot lift on stepping leg
        left_dy = -3 if phase > 0 else 0
        right_dy = 0 if phase > 0 else -3
        for y in range(overlap_top, ymax + 1):
            for x in range(CELL):
                if arr[y, x, 3] == 0:
                    continue
                dy = 0 if y < leg_y else (left_dy if x <= mid_x else right_dy)
                ny = y + dy
                if 0 <= ny < CELL:
                    lower[ny, x] = arr[y, x]

    # Upper body with counter-swinging outer arm bands between head_end and leg_y.
    upper = np.zeros_like(arr)
    for y in range(ymin, min(CELL, leg_y + 2)):
        for x in range(CELL):
            if arr[y, x, 3] == 0:
                continue
            dy = 0
            if head_end <= y <= leg_y:
                if x <= left_arm_x:
                    dy = 2 if phase > 0 else -2
                elif x >= right_arm_x:
                    dy = -2 if phase > 0 else 2
            ny = y + dy
            if 0 <= ny < CELL:
                upper[ny, x] = arr[y, x]

    if row in (1, 2):
        upper = _shear_lean(upper, top_dx=fx * 1, anchor_y=leg_y)
    else:
        upper = _shift(upper, dx=1 if phase > 0 else -1, dy=0)
    return _composite_overlap(lower, upper)


def _facing_vector(row: int) -> tuple[int, int]:
    return {0: (0, 1), 1: (-1, 0), 2: (1, 0), 3: (0, -1)}[row]


def _draw_diagonal_slash(canvas: np.ndarray, cx: int, cy: int, row: int, stroke: int = 1) -> None:
    """Draw a wide, tapered diagonal sweeping crescent slash (stroke=1 forward, stroke=2 reverse cross)."""
    fx, fy = _facing_vector(row)
    ax = cx + fx * 12
    ay = cy + fy * 8
    pts: list[tuple[int, int, tuple[int, int, int, int]]] = []
    radius = 15 if stroke == 1 else 16
    flip = 1 if stroke == 1 else -1

    for t in range(-radius, radius + 1):
        u = t / max(1, radius)
        # Taper thickness: 3px in the middle of the sweep, 1px at the tips.
        thick = 3 if abs(u) < 0.45 else (2 if abs(u) < 0.78 else 1)
        curve = int(round((1.0 - u * u) * 7))
        diag = int(round(u * 9 * flip))
        for w in range(thick):
            if fx == 0:  # down / up: sweep diagonally across front
                px = ax + t
                py = ay + fy * (curve - w) + diag
            else:  # left / right: wide vertical-diagonal sweep in front
                px = ax + fx * (curve - w) + (diag // 2) * fx
                py = ay + t + (diag // 3)
            if w == 0 and abs(u) < 0.6:
                col = SILVER_BRIGHT
            elif w <= 1 and abs(u) < 0.85:
                col = CYAN_BRIGHT
            else:
                col = CYAN_CORE
            pts.append((px, py, col))

    for px, py, col in pts:
        for ox, oy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            qx, qy = px + ox, py + oy
            if 0 <= qx < CELL and 0 <= qy < CELL and canvas[qy, qx, 3] == 0:
                canvas[qy, qx] = OUTLINE
        if 0 <= px < CELL and 0 <= py < CELL:
            canvas[py, px] = col

    if stroke == 2:
        for sx, sy in ((ax - 6, ay - 6), (ax + 6, ay + 6), (ax + fx * 4, ay - 8)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = SILVER_BRIGHT


def _draw_cast_ring(canvas: np.ndarray, cx: int, cy: int, ymax: int, phase: int) -> None:
    if phase == 0:
        for sx, sy in ((cx - 12, cy - 4), (cx + 12, cy - 3), (cx - 9, cy + 5), (cx + 9, cy + 5)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = CYAN_BRIGHT
    elif phase == 1:
        for deg in range(0, 360, 18):
            rad = np.deg2rad(deg)
            px = cx + int(round(np.cos(rad) * 14))
            py = min(CELL - 1, ymax + int(round(np.sin(rad) * 3)))
            if 0 <= px < CELL and 0 <= py < CELL:
                canvas[py, px] = CYAN_CORE if deg % 36 == 0 else CYAN_DEEP
        for dx, dy in ((-14, -8), (14, -8), (0, -18)):
            px, py = cx + dx, cy + dy
            if 1 <= px < CELL - 1 and 1 <= py < CELL - 1:
                canvas[py, px] = CYAN_CORE
                canvas[py - 1, px] = CYAN_BRIGHT
    elif phase == 2:
        for rx, ry, col in ((18, 5, CYAN_BRIGHT), (13, 3, CYAN_CORE)):
            for deg in range(0, 360, 15):
                rad = np.deg2rad(deg)
                px = cx + int(round(np.cos(rad) * rx))
                py = min(CELL - 1, ymax + int(round(np.sin(rad) * ry)))
                if 0 <= px < CELL and 0 <= py < CELL:
                    canvas[py, px] = col
        for sx, sy in ((cx - 15, cy - 14), (cx + 15, cy - 14), (cx, cy - 20)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = CYAN_BRIGHT
    else:
        for sx, sy in ((cx - 11, cy - 10), (cx + 11, cy - 10)):
            if 0 <= sx < CELL and 0 <= sy < CELL:
                canvas[sy, sx] = CYAN_DEEP


def _draw_harvest_glint(canvas: np.ndarray, cx: int, cy: int, row: int, phase: int) -> None:
    fx, fy = _facing_vector(row)
    gx = cx + fx * 11
    gy = cy + 6 + fy * 7
    pts = (
        [(gx, gy), (gx - 2, gy), (gx + 2, gy), (gx, gy - 2), (gx, gy + 2), (gx - 1, gy - 1), (gx + 1, gy + 1)]
        if phase == 1
        else [(gx, gy - 3), (gx + 2, gy - 5), (gx - 2, gy - 4)]
    )
    for i, (px, py) in enumerate(pts):
        if 0 <= px < CELL and 0 <= py < CELL:
            canvas[py, px] = GOLD_BRIGHT if i % 2 == 0 else GOLD_CORE


def _draw_ground_shadow(canvas: np.ndarray, cx: int, y_center: int, rx: int = 8, ry: int = 2) -> None:
    for dy in range(-ry, ry + 1):
        for dx in range(-rx, rx + 1):
            if (dx * dx) / (rx * rx + 0.1) + (dy * dy) / (ry * ry + 0.1) <= 1.0:
                px, py = cx + dx, y_center + dy
                if 0 <= px < CELL and 0 <= py < CELL and canvas[py, px, 3] == 0:
                    canvas[py, px] = SHADOW_DARK


def _hurt_flash(arr: np.ndarray, fx: int, fy: int, cx: int, cy: int) -> np.ndarray:
    """High-contrast white/crimson hit flash preserving dark outlines."""
    out = arr.copy()
    opaque = out[:, :, 3] == 255
    lum = out[:, :, 0].astype(np.int32) + out[:, :, 1].astype(np.int32) + out[:, :, 2].astype(np.int32)
    interior = opaque & (lum > 90)
    bright_interior = opaque & (lum > 320)
    out[interior] = HIT_CRIMSON
    out[bright_interior] = HIT_FLASH
    sx, sy = cx + fx * 10, cy + fy * 6
    for dx, dy in ((0, 0), (-2, -2), (2, -2), (-2, 2), (2, 2)):
        px, py = sx + dx, sy + dy
        if 0 <= px < CELL and 0 <= py < CELL:
            out[py, px] = HIT_FLASH
    return out


def _flutter_edge(arr: np.ndarray, row: int) -> np.ndarray:
    """Subtle 1px secondary motion on trailing scarf/hair edge pixel near shoulder height."""
    out = arr.copy()
    xmin, ymin, xmax, ymax, head_end, waist_y, _ = _anatomy_lines(arr)
    target_x = xmax if row == 1 else (xmin if row == 2 else xmax)
    for y in range(head_end, waist_y):
        if out[y, target_x, 3] == 255 and target_x + 1 < CELL and out[y, target_x + 1, 3] == 0:
            out[y, target_x + 1] = out[y, target_x]
            break
    return out


def build_frames_for_row(
    base: np.ndarray,
    row: int,
    *,
    walk_pose: Optional[np.ndarray] = None,
    attack_pose: Optional[np.ndarray] = None,
    attack2_pose: Optional[np.ndarray] = None,
    cast_pose: Optional[np.ndarray] = None,
    jump_pose: Optional[np.ndarray] = None,
) -> list[np.ndarray]:
    fx, fy = _facing_vector(row)
    xmin, ymin, xmax, ymax, _, _, _ = _anatomy_lines(base)
    cx = (xmin + xmax) // 2
    cy = (ymin + ymax) // 2
    frames: list[np.ndarray] = []

    # 0..1: idle (2) — planted feet + subtle breath squash & edge flutter
    frames.append(base.copy())
    frames.append(_flutter_edge(_squash_stretch(base, -1, anchor_y=ymax), row))

    # 2..5: walk (4) — Contact A, Passing (-2px bounce), Contact B, Passing (-2px bounce)
    passing = _shift(_shear_lean(base, top_dx=fx * 1, anchor_y=ymax), dx=0, dy=-2)
    if walk_pose is not None:
        frames.append(walk_pose.copy())
        frames.append(passing.copy())
        if row in (0, 3):  # down/up: mirror walk_pose for true opposite-leg stride
            contact_b = np.asarray(ImageOps.mirror(Image.fromarray(walk_pose, mode="RGBA")), dtype=np.uint8)
        else:
            contact_b = _walk_stride(base, row, phase=-1)
        frames.append(contact_b)
        frames.append(passing.copy())
    else:
        frames.append(_walk_stride(base, row, phase=1))
        frames.append(passing.copy())
        frames.append(_walk_stride(base, row, phase=-1))
        frames.append(passing.copy())

    # 6..9: attack (4) — coiled windup, diagonal slash 1, reverse cross-slash 2, follow-through
    atk1_src = attack_pose if attack_pose is not None else base
    if attack2_pose is not None:
        atk2_src = attack2_pose
    elif attack_pose is not None and row in (0, 3):
        atk2_src = np.asarray(ImageOps.mirror(Image.fromarray(attack_pose, mode="RGBA")), dtype=np.uint8)
    else:
        atk2_src = atk1_src

    frames.append(_shear_lean(_squash_stretch(base, -1, anchor_y=ymax), top_dx=-fx * 2, anchor_y=ymax))

    a1 = _shift(_shear_lean(atk1_src, top_dx=fx * 2), dx=fx * 2, dy=fy * 1)
    _draw_diagonal_slash(a1, cx + fx * 2, cy + fy * 1, row, stroke=1)
    frames.append(a1)

    a2 = _shift(_shear_lean(atk2_src, top_dx=fx * 3), dx=fx * 3, dy=fy * 2)
    _draw_diagonal_slash(a2, cx + fx * 3, cy + fy * 2, row, stroke=2)
    frames.append(a2)

    a3 = _shift(base, dx=fx * 1, dy=fy * 1)
    for ox, oy in ((-5, 5), (5, -5)):
        px, py = cx + fx * 10 + ox, cy + fy * 8 + oy
        if 0 <= px < CELL and 0 <= py < CELL and a3[py, px, 3] == 0:
            a3[py, px] = CYAN_DEEP
    frames.append(a3)

    # 10..13: cast (4) — gather crouch, channel ellipse, release hover + dual ring, recover
    cast_src = cast_pose if cast_pose is not None else base
    c0 = _squash_stretch(base, -1, anchor_y=ymax)
    _draw_cast_ring(c0, cx, cy, ymax, 0)
    frames.append(c0)

    c1 = _shift(cast_src, dx=0, dy=-1)
    _draw_cast_ring(c1, cx, cy - 1, ymax, 1)
    frames.append(c1)

    c2 = _shift(cast_src, dx=0, dy=-2)
    _draw_cast_ring(c2, cx, cy - 2, ymax, 2)
    frames.append(c2)

    c3 = base.copy()
    _draw_cast_ring(c3, cx, cy, ymax, 3)
    frames.append(c3)

    # 14..17: harvest (4) — kneel squash, reach + golden glint, upright pull + motes, idle
    frames.append(_squash_stretch(base, -2, anchor_y=ymax))
    h1 = _shift(_shear_lean(_squash_stretch(base, -1, anchor_y=ymax), top_dx=fx * 2), dx=fx * 1, dy=0)
    _draw_harvest_glint(h1, cx + fx * 1, cy, row, 1)
    frames.append(h1)
    h2 = _shift(_shear_lean(base, top_dx=-fx * 1), dx=0, dy=0)
    _draw_harvest_glint(h2, cx, cy - 1, row, 2)
    frames.append(h2)
    frames.append(base.copy())

    # 18..20: jump (3) — takeoff crouch, airborne apex + ground shadow, landing squash + dust
    frames.append(_squash_stretch(base, -2, anchor_y=ymax))
    jmp_src = jump_pose if jump_pose is not None else _squash_stretch(base, 1, anchor_y=ymax)
    j1 = _shift(jmp_src, dx=0, dy=-8)
    _draw_ground_shadow(j1, cx, min(CELL - 2, ymax - 1), rx=8, ry=2)
    frames.append(j1)
    j2 = _squash_stretch(base, -2, anchor_y=ymax)
    for dx in (-10, -8, 8, 10):
        px, py = cx + dx, min(CELL - 1, ymax)
        if 0 <= px < CELL and j2[py, px, 3] == 0:
            j2[py, px] = OUTLINE
    frames.append(j2)

    # 21..22: hurt (2) — knockback recoil + high-contrast flash, stagger recovery
    h_recoil = _shift(_shear_lean(base, top_dx=-fx * 2, anchor_y=ymax), dx=-fx * 3, dy=-fy * 1)
    frames.append(_hurt_flash(h_recoil, fx, fy, cx, cy))
    frames.append(_shift(_shear_lean(base, top_dx=-fx * 1, anchor_y=ymax), dx=-fx * 1, dy=0))

    assert len(frames) == COLS
    return frames


def _optional_trio(
    down_path: Optional[str], left_path: Optional[str], up_path: Optional[str]
) -> tuple[Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray]]:
    d = _load_rgba(Path(down_path)) if down_path else None
    l = _load_rgba(Path(left_path)) if left_path else None
    r = np.asarray(ImageOps.mirror(Image.fromarray(l, mode="RGBA")), dtype=np.uint8) if l is not None else None
    u = _load_rgba(Path(up_path)) if up_path else None
    return d, l, r, u


def assemble_sheet(
    down: np.ndarray,
    left: np.ndarray,
    up: np.ndarray,
    *,
    walk: tuple[Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray]] = (None, None, None, None),
    attack: tuple[Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray]] = (None, None, None, None),
    attack2: tuple[Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray]] = (None, None, None, None),
    cast: tuple[Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray]] = (None, None, None, None),
    jump: tuple[Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray], Optional[np.ndarray]] = (None, None, None, None),
) -> Image.Image:
    right = np.asarray(ImageOps.mirror(Image.fromarray(left, mode="RGBA")), dtype=np.uint8)
    sheet = np.zeros((ROWS * CELL, COLS * CELL, 4), dtype=np.uint8)
    for row_idx, base in enumerate((down, left, right, up)):
        row_frames = build_frames_for_row(
            base,
            row_idx,
            walk_pose=walk[row_idx],
            attack_pose=attack[row_idx],
            attack2_pose=attack2[row_idx],
            cast_pose=cast[row_idx],
            jump_pose=jump[row_idx],
        )
        for col_idx, frame in enumerate(row_frames):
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
    ap.add_argument("--walk-down", default="", help="Optional 64x64 front mid-stride walk keyframe PNG")
    ap.add_argument("--walk-left", default="", help="Optional 64x64 left mid-stride walk keyframe PNG (mirrored for right)")
    ap.add_argument("--walk-up", default="", help="Optional 64x64 back mid-stride walk keyframe PNG")
    ap.add_argument("--attack-down", default="", help="Optional 64x64 front slash-1 attack keyframe PNG")
    ap.add_argument("--attack-left", default="", help="Optional 64x64 left slash-1 attack keyframe PNG (mirrored for right)")
    ap.add_argument("--attack-up", default="", help="Optional 64x64 back slash-1 attack keyframe PNG")
    ap.add_argument("--attack2-down", default="", help="Optional 64x64 front slash-2 attack keyframe PNG")
    ap.add_argument("--attack2-left", default="", help="Optional 64x64 left slash-2 attack keyframe PNG (mirrored for right)")
    ap.add_argument("--attack2-up", default="", help="Optional 64x64 back slash-2 attack keyframe PNG")
    ap.add_argument("--cast-down", default="", help="Optional 64x64 front cast keyframe PNG")
    ap.add_argument("--cast-left", default="", help="Optional 64x64 left cast keyframe PNG (mirrored for right)")
    ap.add_argument("--cast-up", default="", help="Optional 64x64 back cast keyframe PNG")
    ap.add_argument("--jump-down", default="", help="Optional 64x64 front jump keyframe PNG")
    ap.add_argument("--jump-left", default="", help="Optional 64x64 left jump keyframe PNG (mirrored for right)")
    ap.add_argument("--jump-up", default="", help="Optional 64x64 back jump keyframe PNG")
    args = ap.parse_args(argv)

    down = _load_rgba(Path(args.down))
    left = _load_rgba(Path(args.left))
    up = _load_rgba(Path(args.up))

    walk = _optional_trio(args.walk_down or None, args.walk_left or None, args.walk_up or None)
    attack = _optional_trio(args.attack_down or None, args.attack_left or None, args.attack_up or None)
    attack2 = _optional_trio(args.attack2_down or None, args.attack2_left or None, args.attack2_up or None)
    cast = _optional_trio(args.cast_down or None, args.cast_left or None, args.cast_up or None)
    jump = _optional_trio(args.jump_down or None, args.jump_left or None, args.jump_up or None)

    out_path = Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    assemble_sheet(down, left, up, walk=walk, attack=attack, attack2=attack2, cast=cast, jump=jump).save(out_path)
    print(f"Wrote {out_path} ({COLS * CELL}x{ROWS * CELL}, {ROWS}x{COLS} cells)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
