"""Candidate scoring: how well a generated keyframe fits its targets, its view, and the asset's picked look.

Scores are heuristics for ranking, not gates: a person makes the final pick. Lower `penalty` is better.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass, field
from typing import Any, Optional

import numpy as np

from .imageops import bbox, colours, mask, mirror, remove_orphans, srgb_to_oklab

FRONT_BACK_VIEWS = {"front", "back"}
SIDE_VIEWS = {"left", "right"}


@dataclass
class Score:
    penalty: float
    height: int = 0
    foot_y: int = 0
    colours: int = 0
    symmetry: float = 0.0
    identity: Optional[float] = None
    layout: Optional[float] = None
    facing: Optional[str] = None
    orphans: int = 0
    notes: list[str] = field(default_factory=list)

    def to_json(self) -> dict[str, Any]:
        d = asdict(self)
        d["penalty"] = round(self.penalty, 3)
        d["symmetry"] = round(self.symmetry, 3)
        for k in ("identity", "layout"):
            if d[k] is not None:
                d[k] = round(d[k], 3)
        return d


def symmetry(arr: np.ndarray) -> float:
    """Silhouette left/right overlap (IoU with its own mirror, centred on its bbox): ~0.9 front/back, lower in profile."""
    b = bbox(arr)
    if b is None:
        return 0.0
    xmin, ymin, xmax, ymax = b
    m = mask(arr)[ymin:ymax + 1, xmin:xmax + 1]
    mm = m[:, ::-1]
    inter = (m & mm).sum()
    union = (m | mm).sum()
    return float(inter / union) if union else 0.0


def facing(arr: np.ndarray) -> Optional[str]:
    """Which way a profile faces, from where the head's mass sits against the feet: a figure facing left leans its
    face (and usually its weapon arm) to the left of its hips. None when it is too balanced to tell."""
    b = bbox(arr)
    if b is None:
        return None
    xmin, ymin, xmax, ymax = b
    h = ymax - ymin + 1
    m = mask(arr)
    head = m[ymin:ymin + max(1, int(h * 0.35))]
    feet = m[ymax - max(1, int(h * 0.2)):ymax + 1]
    hy, hx = np.nonzero(head)
    fy, fx = np.nonzero(feet)
    if len(hx) == 0 or len(fx) == 0:
        return None
    # a turned head (RD draws side views as a strong three-quarter turn) carries its face, fringe and swept hair on
    # the side it faces, so its mass leans toward that side of its own bounding box
    head_c = (hx.min() + hx.max()) / 2
    lean = hx.mean() - head_c
    if abs(lean) < 0.6:
        return None
    return "left" if lean < 0 else "right"


def colour_histogram(arr: np.ndarray, bins: tuple[int, int, int] = (6, 5, 5)) -> np.ndarray:
    """Pixel-count-weighted OKLab histogram of the opaque pixels, normalised to sum 1."""
    op = arr[..., 3] == 255
    if not op.any():
        return np.zeros(int(np.prod(bins)))
    lab = srgb_to_oklab(arr[op][:, :3])
    L = np.clip((lab[:, 0] * bins[0]).astype(int), 0, bins[0] - 1)
    a = np.clip(((lab[:, 1] + 0.25) / 0.5 * bins[1]).astype(int), 0, bins[1] - 1)
    bb = np.clip(((lab[:, 2] + 0.25) / 0.5 * bins[2]).astype(int), 0, bins[2] - 1)
    idx = (L * bins[1] + a) * bins[2] + bb
    hist = np.bincount(idx, minlength=int(np.prod(bins))).astype(np.float64)
    return hist / hist.sum()


def identity_distance(arr: np.ndarray, ref: np.ndarray) -> float:
    """0 = the same colours in the same amounts, 1 = nothing shared. Works across views (front vs profile)."""
    return float(0.5 * np.abs(colour_histogram(arr) - colour_histogram(ref)).sum())


def layout_distance(arr: np.ndarray, ref: np.ndarray, grid: int = 8) -> float:
    """Mean OKLab distance between bbox-normalised 8x8 colour layouts; only meaningful for the same view."""
    def layout(a: np.ndarray) -> np.ndarray:
        b = bbox(a)
        out = np.full((grid, grid, 4), np.nan)
        if b is None:
            return out
        xmin, ymin, xmax, ymax = b
        crop = a[ymin:ymax + 1, xmin:xmax + 1]
        h, w = crop.shape[:2]
        for gy in range(grid):
            for gx in range(grid):
                cell = crop[gy * h // grid:max(gy * h // grid + 1, (gy + 1) * h // grid),
                            gx * w // grid:max(gx * w // grid + 1, (gx + 1) * w // grid)]
                op = cell[..., 3] == 255
                if op.sum():
                    lab = srgb_to_oklab(cell[op][:, :3]).mean(0)
                    out[gy, gx, :3] = lab
                    out[gy, gx, 3] = op.mean()
                else:
                    out[gy, gx] = (0, 0, 0, 0)
        return out

    la, lb = layout(arr), layout(ref)
    d = np.sqrt(((la[..., :3] - lb[..., :3]) ** 2).sum(-1)) + 0.3 * np.abs(la[..., 3] - lb[..., 3])
    return float(np.nanmean(d))


def score(arr: np.ndarray, *, view: str, targets: dict[str, Any], ref: Optional[np.ndarray] = None,
          same_view_ref: Optional[np.ndarray] = None) -> Score:
    s = Score(penalty=0.0)
    b = bbox(arr)
    if b is None:
        s.penalty = 1e9
        s.notes.append("empty")
        return s
    xmin, ymin, xmax, ymax = b
    s.height = ymax - ymin + 1
    s.foot_y = ymax
    s.colours = int(len(colours(arr)))
    s.symmetry = symmetry(arr)
    _, s.orphans = remove_orphans(arr)
    h, w = arr.shape[:2]

    if "height" in targets:
        dh = abs(s.height - targets["height"])
        tol = targets.get("heightTolerance", 2)
        if dh > tol:
            s.penalty += (dh - tol) * 0.6
            s.notes.append(f"height {s.height} vs {targets['height']}")
    if "fill" in targets:
        fill = max(xmax - xmin + 1, s.height) / max(h, w)
        df = abs(fill - targets["fill"])
        s.penalty += df * 10
        if df > 0.12:
            s.notes.append(f"fill {fill:.2f} vs {targets['fill']}")
    if xmin == 0 or ymin == 0 or xmax == w - 1 or (ymax == h - 1 and "footY" not in targets):
        s.penalty += 4
        s.notes.append("touches edge")
    if s.colours > targets.get("maxColors", 999):
        s.penalty += (s.colours - targets["maxColors"]) * 0.15
        s.notes.append(f"{s.colours} colours")
    s.penalty += s.orphans * 0.2

    if view in FRONT_BACK_VIEWS:
        if s.symmetry < 0.72:
            s.penalty += (0.72 - s.symmetry) * 20
            s.notes.append(f"not {view}-on (symmetry {s.symmetry:.2f})")
    elif view in SIDE_VIEWS:
        if s.symmetry > 0.86:
            s.penalty += (s.symmetry - 0.86) * 30
            s.notes.append(f"not a profile (symmetry {s.symmetry:.2f})")
        s.facing = facing(arr)
        if s.facing is not None and s.facing != view:
            s.penalty += 3
            s.notes.append(f"faces {s.facing}")

    if ref is not None:
        s.identity = identity_distance(arr, ref)
        s.penalty += s.identity * 12
        if s.identity > 0.35:
            s.notes.append(f"colours drift ({s.identity:.2f})")
    if same_view_ref is not None:
        s.layout = layout_distance(arr, same_view_ref)
        s.penalty += s.layout * 20
    return s
