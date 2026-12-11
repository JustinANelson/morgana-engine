"""The deterministic finishing chain every picked keyframe goes through before rigging.

alpha -> palette remap -> height normalisation -> anchor -> orphan clean-up. Each step reports what it did so the
build report can show it; a keyframe that would need more than a small rescale is flagged for regeneration instead.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Any, Optional

import numpy as np

from .imageops import (anchor, bbox, binarize, remap_palette, remove_orphans, scale_nearest)

MAX_RESCALE = 0.12   # more than 12% off the target height means the pick is wrong, not the scale


@dataclass
class FinishReport:
    notes: list[str] = field(default_factory=list)
    needs_regen: bool = False
    palette_shift: float = 0.0
    rescaled: Optional[float] = None
    orphans: int = 0

    def line(self) -> str:
        return "; ".join(self.notes) if self.notes else "clean"


def finish(arr: np.ndarray, targets: dict[str, Any], palette: Optional[np.ndarray] = None,
           anchor_figure: bool = True) -> tuple[np.ndarray, FinishReport]:
    rep = FinishReport()
    out = binarize(arr)
    if palette is not None and len(palette):
        out, rep.palette_shift = remap_palette(out, palette)
        if rep.palette_shift > 0.08:
            rep.notes.append(f"palette moved a colour by {rep.palette_shift:.3f} OKLab")
    b = bbox(out)
    if b is None:
        rep.needs_regen = True
        rep.notes.append("empty")
        return out, rep
    foot_y = int(targets.get("footY", 60))
    center_x = int(targets.get("centerX", out.shape[1] // 2))
    if anchor_figure:
        out = anchor(out, foot_y, center_x)
    if "height" in targets:
        b = bbox(out)
        h = b[3] - b[1] + 1
        tgt = int(targets["height"])
        tol = int(targets.get("heightTolerance", 2))
        if abs(h - tgt) > tol:
            factor = tgt / h
            if abs(factor - 1) > MAX_RESCALE:
                rep.needs_regen = True
                rep.notes.append(f"height {h} is far from {tgt}: regenerate this keyframe")
            else:
                out = scale_nearest(out, factor, foot_y, center_x)
                rep.rescaled = factor
                rep.notes.append(f"rescaled {h}px -> {tgt}px")
                out = anchor(out, foot_y, center_x)
    out, rep.orphans = remove_orphans(out)
    if rep.orphans:
        rep.notes.append(f"cleaned {rep.orphans} stray pixel(s)")
    return out, rep


def fit_icon(arr: np.ndarray, size: int, fill: float, palette: Optional[np.ndarray] = None) -> tuple[np.ndarray, FinishReport]:
    """Centre an icon in a size x size cell. RD draws at 64, so 64 stays native and 32 uses the 2:1 reduction."""
    from .imageops import reduce_2x, shift

    rep = FinishReport()
    out = binarize(arr)
    if palette is not None and len(palette):
        out, rep.palette_shift = remap_palette(out, palette)
    b = bbox(out)
    if b is None:
        rep.needs_regen = True
        rep.notes.append("empty")
        return out, rep
    xmin, ymin, xmax, ymax = b
    h, w = out.shape[:2]
    cx, cy = (xmin + xmax + 1) / 2, (ymin + ymax + 1) / 2
    out = shift(out, int(round(w / 2 - cx)), int(round(h / 2 - cy)))
    extent = max(xmax - xmin + 1, ymax - ymin + 1) / max(h, w)
    if abs(extent - fill) > 0.15:
        rep.notes.append(f"fills {extent:.2f} of the cell (target {fill})")
    if size == 32 and out.shape[0] == 64:
        out = reduce_2x(out)
        rep.notes.append("reduced 2:1 to 32x32")
    elif size != out.shape[0]:
        raise ValueError(f"icon size {size} not supported from a {out.shape[0]}px source")
    out, rep.orphans = remove_orphans(out)
    return out, rep
