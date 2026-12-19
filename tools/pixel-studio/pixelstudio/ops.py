"""Finishing operations on RGBA pixel art (numpy arrays [H, W, 4] uint8). Every operation is deterministic and never
blends colours: pixel art stays on its palette."""

from __future__ import annotations

from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image

from . import palettes

N4 = ((0, 1), (0, -1), (1, 0), (-1, 0))
N8 = N4 + ((1, 1), (1, -1), (-1, 1), (-1, -1))


def load(path: str | Path) -> np.ndarray:
    return np.asarray(Image.open(path).convert("RGBA"), np.uint8).copy()


def save(img: np.ndarray, path: str | Path, scale: int = 1) -> Path:
    p = Path(path)
    p.parent.mkdir(parents=True, exist_ok=True)
    im = Image.fromarray(img, "RGBA")
    if scale > 1:
        im = im.resize((im.width * scale, im.height * scale), Image.NEAREST)
    im.save(p)
    return p


def opaque(img: np.ndarray) -> np.ndarray:
    return img[..., 3] >= 128


def harden_alpha(img: np.ndarray) -> np.ndarray:
    """Alpha to 0 or 255 (threshold 128); transparent pixels become (0, 0, 0, 0)."""
    out = img.copy()
    op = opaque(out)
    out[op, 3] = 255
    out[~op] = 0
    return out


def bbox(img: np.ndarray) -> Optional[tuple[int, int, int, int]]:
    """(x0, y0, x1, y1) of the opaque pixels, x1/y1 exclusive; None when empty."""
    op = opaque(img)
    if not op.any():
        return None
    ys, xs = np.where(op.any(1))[0], np.where(op.any(0))[0]
    return int(xs[0]), int(ys[0]), int(xs[-1]) + 1, int(ys[-1]) + 1


def trim(img: np.ndarray, pad: int = 0) -> np.ndarray:
    b = bbox(img)
    if b is None:
        return img[:1, :1].copy() * 0
    x0, y0, x1, y1 = b
    out = img[y0:y1, x0:x1]
    if pad:
        out = np.pad(out, ((pad, pad), (pad, pad), (0, 0)))
    return out.copy()


def place(img: np.ndarray, w: int, h: int, anchor: str = "bottom", margin: int = 0) -> np.ndarray:
    """Trim, then put the subject on a w x h canvas without scaling. anchor: center | bottom (feet on the floor, as
    characters and props stand) | top. Raises if the subject does not fit."""
    sub = trim(img)
    sh, sw = sub.shape[:2]
    if sw > w - 2 * margin or sh > h - 2 * margin:
        raise ValueError(f"subject {sw}x{sh} does not fit {w}x{h} with margin {margin}; use scale_to or a smaller "
                         "framing in the caption")
    canvas = np.zeros((h, w, 4), np.uint8)
    x = (w - sw) // 2
    y = {"center": (h - sh) // 2, "bottom": h - margin - sh, "top": margin}[anchor]
    canvas[y:y + sh, x:x + sw] = sub
    return canvas


def scale_nearest(img: np.ndarray, factor: int) -> np.ndarray:
    return np.repeat(np.repeat(img, factor, 0), factor, 1)


def downscale_mode(img: np.ndarray, factor: int = 2) -> np.ndarray:
    """Shrink by an integer factor, each output pixel taking the most common colour of its block (transparent when
    most of the block is). Keeps the palette exact, unlike resampling."""
    h, w = img.shape[:2]
    h2, w2 = h // factor, w // factor
    out = np.zeros((h2, w2, 4), np.uint8)
    for y in range(h2):
        for x in range(w2):
            block = img[y * factor:(y + 1) * factor, x * factor:(x + 1) * factor].reshape(-1, 4)
            op = block[:, 3] >= 128
            if op.sum() * 2 < len(block):
                continue
            cols, counts = np.unique(block[op], axis=0, return_counts=True)
            # ties go to the darker colour: outlines survive the shrink
            lum = cols[:, :3].astype(int) @ np.array([299, 587, 114])
            order = np.lexsort((lum, -counts))
            out[y, x] = cols[order[0]]
            out[y, x, 3] = 255
    return out


def remap(img: np.ndarray, pal: np.ndarray) -> np.ndarray:
    """Every opaque pixel to its nearest palette colour in OKLab."""
    out = harden_alpha(img)
    op = opaque(out)
    cols, inv = np.unique(out[op][:, :3], axis=0, return_inverse=True)
    idx, _ = palettes.nearest(cols, pal)
    out[op, :3] = np.asarray(pal, np.uint8)[idx][inv.reshape(-1)]
    return out


def remove_orphans(img: np.ndarray, min_same: int = 1) -> np.ndarray:
    """A lone pixel whose colour no 8-neighbour shares (and that touches fewer than `min_same` pixels of its colour)
    takes the most common colour among its 4-neighbours. Transparent specks with no opaque neighbour are removed."""
    out = img.copy()
    h, w = img.shape[:2]
    op = opaque(img)
    for y in range(h):
        for x in range(w):
            if not op[y, x]:
                continue
            c = tuple(img[y, x])
            same = 0
            neigh = []
            for dy, dx in N8:
                yy, xx = y + dy, x + dx
                if 0 <= yy < h and 0 <= xx < w and op[yy, xx]:
                    if tuple(img[yy, xx]) == c:
                        same += 1
                    if (dy, dx) in N4:
                        neigh.append(tuple(img[yy, xx]))
            if not neigh:
                out[y, x] = 0
            elif same < min_same:
                vals, counts = np.unique(np.array(neigh), axis=0, return_counts=True)
                out[y, x] = vals[counts.argmax()]
    return out


def outline(img: np.ndarray, colour: Optional[tuple[int, int, int]] = None, corners: bool = False) -> np.ndarray:
    """Add a one-pixel outline outside the silhouette. colour None = each outline pixel takes the darkest colour of
    the opaque pixels it touches, darkened (a selective, coloured outline)."""
    op = opaque(img)
    h, w = op.shape
    padded = np.pad(img, ((1, 1), (1, 1), (0, 0)))
    pop = np.pad(op, 1)
    out = padded.copy()
    for y in range(h + 2):
        for x in range(w + 2):
            if pop[y, x]:
                continue
            touching = []
            for dy, dx in (N8 if corners else N4):
                yy, xx = y + dy, x + dx
                if 0 <= yy < h + 2 and 0 <= xx < w + 2 and pop[yy, xx]:
                    touching.append(padded[yy, xx, :3])
            if not touching:
                continue
            if colour is not None:
                out[y, x, :3] = colour
            else:
                t = np.array(touching)
                dark = t[(t.astype(int) @ np.array([299, 587, 114])).argmin()]
                out[y, x, :3] = (dark.astype(float) * 0.45).astype(np.uint8)
            out[y, x, 3] = 255
    return out[1:-1, 1:-1] if _fits(op) else out


def _fits(op: np.ndarray) -> bool:
    """True when the silhouette keeps a one-pixel border, so the outline fits without growing the canvas."""
    return not (op[0].any() or op[-1].any() or op[:, 0].any() or op[:, -1].any())


def fit_to_64(img: np.ndarray, anchor: str = "center") -> np.ndarray:
    """Any sketch or reference to a 64 x 64 model input: trimmed, shrunk by an integer mode-downscale while larger
    than 60 px, then centred."""
    sub = trim(img)
    f = 1
    while max(sub.shape[:2]) / f > 60:
        f += 1
    if f > 1:
        pad_h = (-sub.shape[0]) % f
        pad_w = (-sub.shape[1]) % f
        sub = downscale_mode(np.pad(sub, ((0, pad_h), (0, pad_w), (0, 0))), f)
    return place(sub, 64, 64, anchor=anchor, margin=0)


def composite_over(img: np.ndarray, bg: tuple[int, int, int]) -> np.ndarray:
    out = np.empty_like(img)
    out[..., :3] = bg
    out[..., 3] = 255
    op = opaque(img)
    out[op, :3] = img[op, :3]
    return out
