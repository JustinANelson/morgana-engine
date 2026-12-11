"""Coherence cleanup, grounding stabilization, and verification for 23x4 hero sprite sheets."""

from __future__ import annotations

from collections import deque
from typing import Any, Optional

import numpy as np
from PIL import Image

CELL = 64
COLS = 23
ROWS = 4

ACTION_RANGES = {
    "idle": (0, 2),
    "walk": (2, 6),
    "attack": (6, 10),
    "cast": (10, 14),
    "harvest": (14, 18),
    "jump": (18, 21),
    "hurt": (21, 23),
}


def remove_orphan_pixels(arr: np.ndarray, min_component: int = 5) -> np.ndarray:
    """Drop isolated opaque 4-connected components smaller than min_component."""
    out = arr.copy()
    opaque = out[:, :, 3] >= 128
    h, w = opaque.shape
    visited = np.zeros((h, w), dtype=bool)
    components: list[list[tuple[int, int]]] = []

    for y in range(h):
        for x in range(w):
            if not opaque[y, x] or visited[y, x]:
                continue
            comp: list[tuple[int, int]] = []
            q: deque[tuple[int, int]] = deque([(y, x)])
            visited[y, x] = True
            while q:
                cy, cx = q.popleft()
                comp.append((cy, cx))
                for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    ny, nx = cy + dy, cx + dx
                    if 0 <= ny < h and 0 <= nx < w and opaque[ny, nx] and not visited[ny, nx]:
                        visited[ny, nx] = True
                        q.append((ny, nx))
            components.append(comp)

    if len(components) <= 1:
        return out

    largest_len = max(len(c) for c in components)
    for comp in components:
        if len(comp) < min_component and len(comp) < largest_len:
            for cy, cx in comp:
                out[cy, cx] = (0, 0, 0, 0)
    return out


def stabilize_grounding(
    arr: np.ndarray,
    *,
    target_bottom_y: int = 60,
    target_center_x: Optional[int] = 32,
    preserve_y: bool = False,
) -> np.ndarray:
    """Snap binary alpha and align grounded sprites to target_bottom_y (preserving jump apex height when preserve_y=True)."""
    out = arr.copy()
    opaque = out[:, :, 3] >= 128
    out[:, :, 3] = 0
    out[opaque, 3] = 255
    out[~opaque, :3] = 0

    ys, xs = np.where(out[:, :, 3] == 255)
    if len(xs) == 0:
        return out

    xmin, xmax = int(xs.min()), int(xs.max())
    ymin, ymax = int(ys.min()), int(ys.max())
    dx = 0
    if target_center_x is not None:
        cx = (xmin + xmax) / 2.0
        dx = int(round(target_center_x - cx))
        dx = max(-xmin, min(CELL - 1 - xmax, dx))

    dy = 0 if preserve_y else int(target_bottom_y - ymax)
    dy = max(-ymin, min(CELL - 1 - ymax, dy))
    if dx == 0 and dy == 0:
        return out

    shifted = np.zeros_like(out)
    shifted[ymin + dy : ymax + dy + 1, xmin + dx : xmax + dx + 1] = out[
        ymin : ymax + 1, xmin : xmax + 1
    ]
    return shifted


def _extra_components(cell: np.ndarray, min_size: int = 10) -> list[int]:
    """Return sizes of secondary 4-connected opaque components >= min_size."""
    op = cell[:, :, 3] == 255
    h, w = op.shape
    vis = np.zeros((h, w), dtype=bool)
    sizes: list[int] = []
    for y in range(h):
        for x in range(w):
            if not op[y, x] or vis[y, x]:
                continue
            count = 0
            q: deque[tuple[int, int]] = deque([(y, x)])
            vis[y, x] = True
            while q:
                cy, cx = q.popleft()
                count += 1
                for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    ny, nx = cy + dy, cx + dx
                    if 0 <= ny < h and 0 <= nx < w and op[ny, nx] and not vis[ny, nx]:
                        vis[ny, nx] = True
                        q.append((ny, nx))
            sizes.append(count)
    if len(sizes) <= 1:
        return []
    sizes.sort(reverse=True)
    return [s for s in sizes[1:] if s >= min_size]


def analyze_sheet_coherence(
    sheet: Image.Image,
    palette: Optional[np.ndarray] = None,
) -> dict[str, Any]:
    """Validate a 1472x256 (23x4) engine hero sheet and compute per-row/per-action coherence metrics."""
    errors: list[str] = []
    warnings: list[str] = []

    if sheet.size != (COLS * CELL, ROWS * CELL):
        errors.append(f"expected size ({COLS * CELL}, {ROWS * CELL}), got {sheet.size}")
    if sheet.mode != "RGBA":
        errors.append(f"expected mode RGBA, got {sheet.mode}")

    arr = np.asarray(sheet.convert("RGBA"), dtype=np.uint8)
    alphas = set(np.unique(arr[:, :, 3]).tolist())
    if not alphas <= {0, 255}:
        errors.append(f"non-binary alpha values: {sorted(alphas)}")

    allowed = (
        {tuple(int(v) for v in row) for row in palette.tolist()}
        if palette is not None and len(palette) > 0
        else None
    )

    row_heights: list[list[int]] = [[] for _ in range(ROWS)]
    action_diffs: dict[str, list[float]] = {k: [] for k in ACTION_RANGES}
    bad_palette_cells: list[tuple[int, int]] = []
    disconnected_cells: list[tuple[int, int, list[int]]] = []

    for r in range(ROWS):
        cells_r: list[np.ndarray] = []
        for c in range(COLS):
            cell = arr[r * CELL : (r + 1) * CELL, c * CELL : (c + 1) * CELL]
            cells_r.append(cell)
            ys, xs = np.where(cell[:, :, 3] == 255)
            if len(xs) == 0:
                errors.append(f"empty cell ({r},{c})")
                continue
            h = int(ys.max() - ys.min() + 1)
            if c != 19:
                row_heights[r].append(h)
                extra = _extra_components(cell, min_size=10)
                if extra:
                    disconnected_cells.append((r, c, extra))

            if allowed is not None:
                uniq = np.unique(cell[cell[:, :, 3] == 255][:, :3], axis=0)
                for rgb in uniq.tolist():
                    if tuple(int(v) for v in rgb) not in allowed:
                        bad_palette_cells.append((r, c))
                        break

        for name, (c0, c1) in ACTION_RANGES.items():
            for c in range(c0, c1 - 1):
                diff = float(np.mean(np.abs(cells_r[c].astype(np.float32) - cells_r[c + 1].astype(np.float32))))
                action_diffs[name].append(diff)

    if bad_palette_cells:
        errors.append(f"{len(bad_palette_cells)} cell(s) contain colours outside locked palette: {bad_palette_cells[:6]}")
    if disconnected_cells:
        errors.append(f"{len(disconnected_cells)} cell(s) have disconnected limb(s): {disconnected_cells[:6]}")

    height_ranges = [int(max(hs) - min(hs)) if hs else 0 for hs in row_heights]
    for r, hr in enumerate(height_ranges):
        if hr > 10:
            warnings.append(f"row {r} height spread is {hr}px across grounded frames")

    mean_diffs = {k: round(float(np.mean(v)), 2) if v else 0.0 for k, v in action_diffs.items()}
    return {
        "ok": len(errors) == 0,
        "errors": errors,
        "warnings": warnings,
        "height_ranges": height_ranges,
        "mean_action_diffs": mean_diffs,
    }
