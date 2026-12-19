"""Objective checks on a candidate, so an agent can drop broken ones before it looks at any.

Each check is a plain measurement; `flags` names the problems an agent should act on, and `score` (0..100) only ranks
candidates of the same request. Taste (does it look like the brief?) stays with the agent or the person, who see the
contact sheet.
"""

from __future__ import annotations

from typing import Optional

import numpy as np

from . import ops, palettes


def _boundary(op: np.ndarray) -> np.ndarray:
    """Opaque pixels with a transparent (or off-canvas) 4-neighbour."""
    p = np.pad(op, 1)
    inner = p[1:-1, 1:-1]
    return inner & ~(p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:])


def _lum(rgb: np.ndarray) -> np.ndarray:
    return (rgb.astype(np.float64) @ np.array([0.299, 0.587, 0.114])) / 255.0


def measure(img: np.ndarray, *, transparent: bool = True, target: Optional[tuple[int, int]] = None,
            palette: Optional[np.ndarray] = None) -> dict:
    """img RGBA uint8. target: the (w, h) the subject must fit after trimming. palette: the colours it should use."""
    h, w = img.shape[:2]
    op = ops.opaque(img)
    semi = int(((img[..., 3] > 0) & (img[..., 3] < 255)).sum())
    m: dict = {"size": [w, h], "coverage": round(float(op.mean()), 3), "semi_alpha_px": semi}
    cols = palettes.used_colours(img)
    m["colours"] = int(len(cols))
    flags: list[str] = []
    if not op.any():
        return {**m, "flags": ["empty"], "score": 0}

    x0, y0, x1, y1 = ops.bbox(img)
    m["bbox"] = [x0, y0, x1, y1]
    m["subject"] = [x1 - x0, y1 - y0]
    if transparent:
        touches = [side for side, hit in (("top", y0 == 0), ("bottom", y1 == h), ("left", x0 == 0),
                                          ("right", x1 == w)) if hit]
        m["touches_edge"] = touches
        if touches:
            flags.append("cut_off")
        cx, cy = (x0 + x1) / 2 / w, (y0 + y1) / 2 / h
        m["centre_offset"] = round(float(np.hypot(cx - 0.5, cy - 0.5)), 3)
        if m["centre_offset"] > 0.18:
            flags.append("off_centre")
        if m["coverage"] < 0.06:
            flags.append("tiny")
        # more than one separate piece: stray specks or a broken silhouette
        m["pieces"] = _pieces(op)
        if m["pieces"] > 2:
            flags.append("fragmented")
        bnd = _boundary(op)
        if bnd.any():
            edge_l = _lum(img[bnd][:, :3])
            body_l = _lum(img[op & ~bnd][:, :3]) if (op & ~bnd).any() else edge_l
            m["outline_contrast"] = round(float(np.median(body_l) - np.median(edge_l)), 3)
            m["dark_edge_ratio"] = round(float((edge_l < np.median(body_l) - 0.12).mean()), 3)
            if m["dark_edge_ratio"] < 0.5:
                flags.append("weak_outline")
    if semi:
        flags.append("semi_transparent")
    orphans = _orphans(img, op)
    m["orphan_px"] = orphans
    m["orphan_ratio"] = round(orphans / max(1, int(op.sum())), 3)
    # glints and single highlight pixels are normal; a fifth of the subject being lone pixels is colour noise
    if m["orphan_ratio"] > 0.2:
        flags.append("noisy")
    # hand-made art of this size uses about sqrt(area) colours; far more is near-duplicate shades (reduce on pick)
    budget = max(12, int(np.sqrt(m["subject"][0] * m["subject"][1]) * 1.1))
    m["colour_budget"] = budget
    if m["colours"] > budget:
        flags.append("busy_palette")
    if m["colours"] > 64:
        flags.append("too_many_colours")
    if target is not None:
        tw, th = target
        if m["subject"][0] > tw or m["subject"][1] > th:
            flags.append("too_big_for_target")
        elif m["subject"][0] < tw * 0.5 and m["subject"][1] < th * 0.5:
            flags.append("small_for_target")
    if palette is not None and len(palette) and len(cols):
        _, d = palettes.nearest(cols, palette)
        m["palette_max_delta"] = round(float(d.max()), 4)
        if d.max() > 0.02:
            flags.append("off_palette")
    m["flags"] = flags
    m["score"] = _score(m, flags)
    return m


def _pieces(op: np.ndarray) -> int:
    """8-connected components of at least 2 pixels, plus single specks."""
    seen = np.zeros_like(op)
    h, w = op.shape
    count = 0
    for y in range(h):
        for x in range(w):
            if op[y, x] and not seen[y, x]:
                count += 1
                stack = [(y, x)]
                seen[y, x] = True
                while stack:
                    cy, cx = stack.pop()
                    for dy, dx in ops.N8:
                        yy, xx = cy + dy, cx + dx
                        if 0 <= yy < h and 0 <= xx < w and op[yy, xx] and not seen[yy, xx]:
                            seen[yy, xx] = True
                            stack.append((yy, xx))
    return count


def _orphans(img: np.ndarray, op: np.ndarray) -> int:
    """Opaque pixels whose colour none of their 8 neighbours shares."""
    h, w = op.shape
    flat = img[..., :3].astype(np.int64)
    key = (flat[..., 0] << 16) | (flat[..., 1] << 8) | flat[..., 2]
    key = np.where(op, key, -1)
    p = np.pad(key, 1, constant_values=-2)
    same = np.zeros((h, w), bool)
    for dy, dx in ops.N8:
        same |= p[1 + dy:1 + dy + h, 1 + dx:1 + dx + w] == key
    return int((op & ~same).sum())


PENALTY = {"empty": 100, "cut_off": 40, "too_big_for_target": 35, "fragmented": 20, "off_centre": 10, "tiny": 25,
           "semi_transparent": 15, "noisy": 10, "too_many_colours": 10, "weak_outline": 8, "small_for_target": 10,
           "off_palette": 20, "busy_palette": 3}


def _score(m: dict, flags: list[str]) -> int:
    s = 100.0 - sum(PENALTY.get(f, 5) for f in flags)
    s -= min(10.0, m.get("orphan_ratio", 0.0) * 40)
    return int(max(0, round(s)))
