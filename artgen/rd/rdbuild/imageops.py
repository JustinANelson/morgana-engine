"""Pixel-exact image operations on RGBA uint8 arrays [H, W, 4]: no resampling filters, no in-between colours.

Everything here is deterministic and depends only on numpy (Pillow for file I/O).
"""

from __future__ import annotations

from pathlib import Path
from typing import Iterable, Optional, Sequence

import numpy as np

# ---------------------------------------------------------------------------------------------------------------- I/O


def load_rgba(path: Path | str) -> np.ndarray:
    from PIL import Image

    return binarize(np.asarray(Image.open(path).convert("RGBA"), dtype=np.uint8).copy())


def save_rgba(arr: np.ndarray, path: Path | str) -> Path:
    from PIL import Image

    p = Path(path)
    p.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.ascontiguousarray(arr), "RGBA").save(p)
    return p


def blank(w: int = 64, h: int = 64) -> np.ndarray:
    return np.zeros((h, w, 4), np.uint8)


# ------------------------------------------------------------------------------------------------------------ colour


def srgb_to_oklab(rgb: np.ndarray) -> np.ndarray:
    """uint8 [..., 3] -> OKLab float32 [..., 3]."""
    c = rgb.astype(np.float64) / 255.0
    c = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    l = np.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b)
    m = np.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b)
    s = np.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b)
    return np.stack([
        0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
        0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s,
    ], axis=-1).astype(np.float32)


def parse_hex_list(tokens: Iterable[str]) -> np.ndarray:
    out = []
    for raw in tokens:
        h = raw.strip().lstrip("#")
        if not h or h.startswith(";"):
            continue
        if len(h) == 3:
            h = "".join(ch * 2 for ch in h)
        if len(h) == 8:
            h = h[:6]
        if len(h) != 6:
            raise ValueError(f"not a colour: {raw!r}")
        out.append((int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)))
    if not out:
        return np.zeros((0, 3), np.uint8)
    return np.unique(np.asarray(out, np.uint8), axis=0)


def read_hex_file(path: Path | str) -> np.ndarray:
    lines = Path(path).read_text(encoding="utf-8").splitlines()
    return parse_hex_list(s for s in (ln.strip() for ln in lines) if s and not s.startswith(";"))


def to_hex(rgb: Sequence[int]) -> str:
    return "#%02x%02x%02x" % (int(rgb[0]), int(rgb[1]), int(rgb[2]))


def colours(arr: np.ndarray) -> np.ndarray:
    """Unique opaque RGB colours [k, 3]."""
    op = arr[..., 3] == 255
    if not op.any():
        return np.zeros((0, 3), np.uint8)
    return np.unique(arr[op][:, :3], axis=0)


def luminance(rgb: np.ndarray) -> np.ndarray:
    return srgb_to_oklab(rgb)[..., 0]


# --------------------------------------------------------------------------------------------------------- geometry


def binarize(arr: np.ndarray) -> np.ndarray:
    """Alpha becomes 0 or 255; fully transparent pixels get RGB 0."""
    out = arr.copy()
    op = out[..., 3] >= 128
    out[..., 3] = np.where(op, 255, 0)
    out[~op, :3] = 0
    return out


def mask(arr: np.ndarray) -> np.ndarray:
    return arr[..., 3] == 255


def bbox(arr: np.ndarray) -> Optional[tuple[int, int, int, int]]:
    """(xmin, ymin, xmax, ymax) inclusive, or None when empty."""
    ys, xs = np.nonzero(arr[..., 3] == 255)
    if len(xs) == 0:
        return None
    return int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())


def shift(arr: np.ndarray, dx: int, dy: int) -> np.ndarray:
    h, w = arr.shape[:2]
    out = np.zeros_like(arr)
    xs0, xs1 = max(0, -dx), min(w, w - dx)
    ys0, ys1 = max(0, -dy), min(h, h - dy)
    if xs0 < xs1 and ys0 < ys1:
        out[ys0 + dy:ys1 + dy, xs0 + dx:xs1 + dx] = arr[ys0:ys1, xs0:xs1]
    return out


def over(dst: np.ndarray, src: np.ndarray) -> np.ndarray:
    """Binary-alpha source-over: src's opaque pixels replace dst's."""
    out = dst.copy()
    m = src[..., 3] == 255
    out[m] = src[m]
    return out


def mirror(arr: np.ndarray) -> np.ndarray:
    return arr[:, ::-1].copy()


def body_center_x(arr: np.ndarray) -> float:
    """Horizontal centre of the figure's feet-and-hips band (the lower 40%), so a long weapon held out to one side
    does not pull the anchor off the body."""
    b = bbox(arr)
    if b is None:
        return arr.shape[1] / 2
    xmin, ymin, xmax, ymax = b
    band_top = ymax - int(round((ymax - ymin + 1) * 0.4))
    ys, xs = np.nonzero(arr[band_top:ymax + 1, :, 3] == 255)
    if len(xs) == 0:
        return (xmin + xmax) / 2
    return float(np.median(xs))


def anchor(arr: np.ndarray, foot_y: int, center_x: int) -> np.ndarray:
    """Move the figure so its lowest pixel is on foot_y and its body centre on center_x (clamped to stay inside)."""
    b = bbox(arr)
    if b is None:
        return arr.copy()
    xmin, ymin, xmax, ymax = b
    h, w = arr.shape[:2]
    dx = int(round(center_x - body_center_x(arr)))
    dy = foot_y - ymax
    dx = max(-xmin, min(w - 1 - xmax, dx))
    dy = max(-ymin, min(h - 1 - ymax, dy))
    return shift(arr, dx, dy)


def scale_nearest(arr: np.ndarray, factor: float, foot_y: int, center_x: int) -> np.ndarray:
    """Nearest-neighbour rescale about the feet; only for small corrections (callers clean up afterwards)."""
    h, w = arr.shape[:2]
    ys = np.clip(np.round((np.arange(h) - foot_y) / factor + foot_y).astype(int), 0, h - 1)
    xs = np.clip(np.round((np.arange(w) - center_x) / factor + center_x).astype(int), 0, w - 1)
    return arr[ys][:, xs].copy()


# ---------------------------------------------------------------------------------------------------------- cleanup


def _neighbours4(m: np.ndarray) -> np.ndarray:
    p = np.pad(m.astype(np.int16), 1)
    return p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:]


def remove_orphans(arr: np.ndarray) -> tuple[np.ndarray, int]:
    """Drop opaque pixels with no opaque 4-neighbour and fill one-pixel transparent pinholes with the most common
    neighbour colour. Returns (image, pixels changed)."""
    out = arr.copy()
    m = mask(out)
    n = _neighbours4(m)
    lone = m & (n == 0)
    out[lone] = 0
    holes = (~m) & (n == 4)
    hy, hx = np.nonzero(holes)
    for y, x in zip(hy.tolist(), hx.tolist()):
        cands = [tuple(out[y + dy, x + dx]) for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1))]
        best = max(set(cands), key=cands.count)
        out[y, x] = best
    return out, int(lone.sum() + holes.sum())


def remap_palette(arr: np.ndarray, palette: np.ndarray) -> tuple[np.ndarray, float]:
    """Every opaque colour -> its nearest palette colour in OKLab. Returns (image, the largest OKLab move)."""
    if palette is None or len(palette) == 0:
        return arr.copy(), 0.0
    out = arr.copy()
    src = colours(arr)
    if len(src) == 0:
        return out, 0.0
    lab_src = srgb_to_oklab(src)
    lab_pal = srgb_to_oklab(palette)
    d = ((lab_src[:, None, :] - lab_pal[None, :, :]) ** 2).sum(-1)
    idx = d.argmin(1)
    worst = float(np.sqrt(d[np.arange(len(src)), idx].max()))
    op = mask(out)
    flat = out[op][:, :3]
    # map through a dict keyed by packed rgb
    key = lambda c: (int(c[0]) << 16) | (int(c[1]) << 8) | int(c[2])
    table = {key(c): palette[i] for c, i in zip(src, idx)}
    packed = (flat[:, 0].astype(np.int64) << 16) | (flat[:, 1].astype(np.int64) << 8) | flat[:, 2]
    mapped = np.asarray([table[int(p)] for p in packed], np.uint8) if len(packed) else flat
    vals = out[op]
    vals[:, :3] = mapped
    out[op] = vals
    return out, worst


def reduce_2x(arr: np.ndarray) -> np.ndarray:
    """Pixel-aware 2:1 reduction: each 2x2 block keeps its most common opaque colour, with outline (darkest) colours
    winning ties so edges survive; a block is opaque when at least 2 of its 4 pixels are."""
    h, w = arr.shape[:2]
    out = np.zeros((h // 2, w // 2, 4), np.uint8)
    for y in range(h // 2):
        for x in range(w // 2):
            block = arr[2 * y:2 * y + 2, 2 * x:2 * x + 2].reshape(4, 4)
            op = block[block[:, 3] == 255]
            if len(op) < 2:
                continue
            cols = [tuple(c) for c in op.tolist()]
            counts = {c: cols.count(c) for c in set(cols)}
            top = max(counts.values())
            tied = [c for c, k in counts.items() if k == top]
            tied.sort(key=lambda c: float(luminance(np.asarray([c[:3]], np.uint8))[0]))
            out[y, x] = tied[0]
    return out


def outline_pixels(arr: np.ndarray) -> np.ndarray:
    """Opaque pixels with at least one transparent 4-neighbour (the silhouette edge)."""
    m = mask(arr)
    return m & (_neighbours4(m) < 4)


# ------------------------------------------------------------------------------------------------ RotSprite rotation


def _scale2x(arr: np.ndarray) -> np.ndarray:
    """EPX / Scale2x on an RGBA image (colours compared exactly)."""
    h, w = arr.shape[:2]
    p = np.pad(arr, ((1, 1), (1, 1), (0, 0)), mode="edge")
    packed = (p[..., 0].astype(np.int64) << 24) | (p[..., 1].astype(np.int64) << 16) | (p[..., 2].astype(np.int64) << 8) | p[..., 3]
    A = packed[:-2, 1:-1]
    B = packed[1:-1, 2:]
    C = packed[1:-1, :-2]
    D = packed[2:, 1:-1]
    E = arr
    out = np.zeros((h * 2, w * 2, 4), np.uint8)
    pA, pB, pC, pD = p[:-2, 1:-1], p[1:-1, 2:], p[1:-1, :-2], p[2:, 1:-1]
    # EPX: neighbours A (above), B (right), C (left), D (below) of each pixel E
    e0 = np.where(((C == A) & (C != D) & (A != B))[..., None], pA, E)
    e1 = np.where(((A == B) & (A != C) & (B != D))[..., None], pB, E)
    e2 = np.where(((D == C) & (D != B) & (C != A))[..., None], pC, E)
    e3 = np.where(((B == D) & (B != A) & (D != C))[..., None], pD, E)
    out[0::2, 0::2] = e0
    out[0::2, 1::2] = e1
    out[1::2, 0::2] = e2
    out[1::2, 1::2] = e3
    return out


def rotsprite(arr: np.ndarray, degrees: float, pivot: tuple[float, float]) -> np.ndarray:
    """Rotate pixel art without blur (RotSprite): Scale2x three times (8x), rotate nearest about the pivot, then
    sample back at 1x. Positive degrees turn clockwise on screen. Output has the input's size."""
    if abs(degrees) < 0.5:
        return arr.copy()
    h, w = arr.shape[:2]
    big = _scale2x(_scale2x(_scale2x(arr)))
    S = 8
    th = np.radians(degrees)
    cos, sin = np.cos(th), np.sin(th)
    px, py = pivot
    yy, xx = np.mgrid[0:h, 0:w]
    # centre of each destination pixel, rotated back into source space
    dx = xx + 0.5 - px
    dy = yy + 0.5 - py
    sx = cos * dx + sin * dy + px
    sy = -sin * dx + cos * dy + py
    bx = np.floor(sx * S).astype(int)
    by = np.floor(sy * S).astype(int)
    inside = (bx >= 0) & (bx < w * S) & (by >= 0) & (by < h * S)
    out = np.zeros_like(arr)
    out[inside] = big[by[inside], bx[inside]]
    return binarize(out)


# --------------------------------------------------------------------------------------------------------- previews


def contact_sheet(images: Sequence[np.ndarray], scale: int = 4, pad: int = 4, cols: int = 0,
                  labels: Optional[Sequence[str]] = None) -> np.ndarray:
    """Nearest upscaled images in a grid over a dark checkerboard (labels are drawn by the caller's HTML)."""
    if not images:
        raise ValueError("no images")
    h, w = images[0].shape[:2]
    n = len(images)
    cols = cols or n
    rows = (n + cols - 1) // cols
    cw, ch = w * scale, h * scale
    W = cols * cw + (cols + 1) * pad
    H = rows * ch + (rows + 1) * pad
    sheet = np.zeros((H, W, 4), np.uint8)
    sheet[...] = (30, 30, 38, 255)
    c = max(4, scale * 2)
    yy, xx = np.mgrid[0:H, 0:W]
    sheet[((yy // c + xx // c) % 2) == 1] = (40, 40, 52, 255)
    for i, img in enumerate(images):
        up = np.repeat(np.repeat(img, scale, 0), scale, 1)
        r, k = divmod(i, cols)
        ox, oy = pad + k * (cw + pad), pad + r * (ch + pad)
        region = sheet[oy:oy + up.shape[0], ox:ox + up.shape[1]]
        m = up[..., 3] == 255
        region[m] = up[m]
    return sheet
