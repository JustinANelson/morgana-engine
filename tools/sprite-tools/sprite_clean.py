"""Turn AI-generated "fake pixel art" references into clean, matched sprite frames.

Image models draw "pixel art" with blurred cells, drifting grids and tens of
thousands of colours. For each view this tool:
  1. finds the real pixel grid (cell size + offset, allowing slight drift),
  2. samples one pixel per cell (median of the cell's centre), optionally at a
     coarser cell so the figure comes out a chosen height (resampled from the
     big source, not by shrinking pixel art),
  3. separates the character from the flat background,
  4. snaps every view to ONE shared palette (k-means),
  5. removes stray pixels and specks, optionally adds a 1px outline,
  6. places every view in the same frame size, feet on one baseline, head
     centred, and makes mirrored views (e.g. right = flipped left).

Example:
  python tools/sprite-tools/sprite_clean.py --out build/sprites/hero --height 60 ^
      --view down=refs/hero_turnaround.webp@0,0,1000,910 ^
      --view up=refs/hero_turnaround.webp@1000,0,2000,910 ^
      --view left=refs/hero_left.webp --mirror right=left

A view is  name=path[@x0,y0,x1,y1][#scale]  (crop in source pixels; scale
forces the source-pixels-per-art-pixel instead of detecting it).
sprite_walk.py builds walk cycles on top of these functions.
"""
import argparse
import json
import os
import sys

import numpy as np
from PIL import Image

# ---------------------------------------------------------------- grid ----

def _edge_profile(rgb, axis):
    d = np.abs(np.diff(rgb, axis=axis)).sum(axis=2)
    return d.sum(axis=0) if axis == 1 else d.sum(axis=1)


def detect_scale(rgb):
    """Most likely source-pixels-per-art-pixel (integer estimate)."""
    best = []
    for axis in (1, 0):
        p = _edge_profile(rgb, axis)
        p = p - p.mean()
        ac = np.correlate(p, p, "full")[len(p) - 1:]
        lags = range(4, min(80, len(p) // 4))
        k = max(lags, key=lambda i: ac[i])
        # prefer a divisor if it is nearly as strong (20 vs 40, 10 vs 20 ...)
        changed = True
        while changed:
            changed = False
            for div in (2, 3):
                j = int(round(k / div))  # 41 -> 20: grids are rarely whole numbers
                if j >= 4 and max(ac[j - 1:j + 2]) >= 0.5 * ac[k]:
                    k = j - 1 + int(np.argmax(ac[j - 1:j + 2]))
                    changed = True
                    break
        best.append(k)
    return float(np.mean(best))


def fit_grid(profile, scale_guess):
    """Fractional cell size and offset whose cell borders sit on the edges."""
    n = len(profile)
    best = (-1, scale_guess, 0.0)
    for s in np.arange(scale_guess - 0.6, scale_guess + 0.6001, 0.02):
        ticks = np.arange(0, n / s)
        for off in np.arange(0, s, 0.5):
            idx = np.round(off + ticks * s).astype(int) - 1  # diff[i] = edge i|i+1
            idx = idx[(idx >= 0) & (idx < n)]
            score = profile[idx].mean()
            if score > best[0]:
                best = (score, s, off)
    return best[1], best[2]


def sample_cells(rgb, sx, ox, sy, oy):
    """One colour per (sx x sy) cell starting at (ox, oy): median of its centre."""
    h, w = rgb.shape[:2]
    xs = np.arange(ox - sx, w, sx)
    ys = np.arange(oy - sy, h, sy)
    out = np.zeros((len(ys), len(xs), 3), np.float64)
    valid = np.zeros((len(ys), len(xs)), bool)
    for j, y0 in enumerate(ys):
        for i, x0 in enumerate(xs):
            # sample only the centre half of each cell: edges are smeared
            a, b = int(round(y0 + sy * 0.25)), int(round(y0 + sy * 0.75))
            c, d = int(round(x0 + sx * 0.25)), int(round(x0 + sx * 0.75))
            a, c = max(a, 0), max(c, 0)
            b, d = min(b, h), min(d, w)
            if b - a < 1 or d - c < 1:
                continue
            out[j, i] = np.median(rgb[a:b, c:d].reshape(-1, 3), axis=0)
            valid[j, i] = True
    return out, valid


# ----------------------------------------------------------- masking ----

def components(mask):
    """8-connected labels (small images, simple flood fill)."""
    lab = np.zeros(mask.shape, int)
    n = 0
    sizes = [0]
    H, W = mask.shape
    for y in range(H):
        for x in range(W):
            if mask[y, x] and not lab[y, x]:
                n += 1
                stack = [(y, x)]
                lab[y, x] = n
                cnt = 0
                while stack:
                    cy, cx = stack.pop()
                    cnt += 1
                    for dy in (-1, 0, 1):
                        for dx in (-1, 0, 1):
                            yy, xx = cy + dy, cx + dx
                            if 0 <= yy < H and 0 <= xx < W and mask[yy, xx] and not lab[yy, xx]:
                                lab[yy, xx] = n
                                stack.append((yy, xx))
                sizes.append(cnt)
    return lab, sizes


def character_mask(cells, valid, bg, thresh, min_part):
    dist = np.abs(cells - bg).sum(axis=2)
    mask = valid & (dist > thresh)
    lab, sizes = components(mask)
    keep = np.zeros_like(mask)
    biggest = int(np.argmax(sizes))
    for k in range(1, len(sizes)):
        part = lab == k
        ys, xs = np.nonzero(part)
        # detached one-pixel-thick strips are guide/grid lines in the reference sheet, not the character
        line = ys.max() == ys.min() or xs.max() == xs.min()
        if k == biggest or (sizes[k] >= min_part and not line):
            keep |= part
    return keep


# ----------------------------------------------------------- palette ----

W_RGB = np.array([2.0, 4.0, 3.0]) ** 0.5  # rough perceptual weighting


def kmeans(colors, k, iters=40, seed=1):
    rng = np.random.default_rng(seed)
    X = colors * W_RGB
    k = min(k, len(np.unique(colors, axis=0)))
    cent = [X[rng.integers(len(X))]]  # k-means++ init
    for _ in range(1, k):
        d = np.min(((X[:, None] - np.array(cent)[None]) ** 2).sum(-1), axis=1)
        cent.append(X[rng.choice(len(X), p=d / d.sum())])
    C = np.array(cent)
    for _ in range(iters):
        lab = np.argmin(((X[:, None] - C[None]) ** 2).sum(-1), axis=1)
        newC = np.array([X[lab == i].mean(0) if np.any(lab == i) else C[i] for i in range(k)])
        if np.allclose(newC, C):
            break
        C = newC
    pal = np.clip(np.round(C / W_RGB), 0, 255).astype(int)
    order = np.argsort(pal @ np.array([0.299, 0.587, 0.114]))  # dark to light
    return pal[order]


def nearest(colors, pal):
    X = colors * W_RGB
    P = pal * W_RGB
    return np.argmin(((X[..., None, :] - P) ** 2).sum(-1), axis=-1)


# ----------------------------------------------------------- cleanup ----

N8 = [(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)]


def despeckle(idx, opaque, pal, passes=2, keep_contrast=90):
    """idx: palette index map; opaque: bool. Fix lone pixels and holes."""
    H, W = idx.shape
    for _ in range(passes):
        new_idx, new_op = idx.copy(), opaque.copy()
        for y in range(H):
            for x in range(W):
                nb = [(y + dy, x + dx) for dy, dx in N8 if 0 <= y + dy < H and 0 <= x + dx < W]
                on = [(yy, xx) for yy, xx in nb if opaque[yy, xx]]
                if opaque[y, x]:
                    if len(on) <= 1:  # floating speck
                        new_op[y, x] = False
                        continue
                    vals = [idx[p] for p in on]
                    if idx[y, x] in vals:
                        continue
                    mode = max(set(vals), key=vals.count)
                    # lone pixel: replace only near colours (noise); keep strong
                    # accents such as eye highlights
                    if np.abs(pal[idx[y, x]] - pal[mode]).sum() < keep_contrast:
                        new_idx[y, x] = mode
                elif len(on) >= 7:  # pinhole
                    vals = [idx[p] for p in on]
                    new_idx[y, x] = max(set(vals), key=vals.count)
                    new_op[y, x] = True
        idx, opaque = new_idx, new_op
    return idx, opaque


def add_outline(opaque):
    H, W = opaque.shape
    pad = np.pad(opaque, 1)
    ring = np.zeros((H + 2, W + 2), bool)
    for dy, dx in [(-1, 0), (1, 0), (0, -1), (0, 1)]:
        ring |= np.roll(np.roll(pad, dy, 0), dx, 1)
    return ring & ~pad  # in padded coordinates


# --------------------------------------------------------------- API ----

class View:
    """One reference picture of the character (a pose seen from one side)."""

    def __init__(self, name, path, crop=None, scale=None):
        img = Image.open(path).convert("RGB")
        if crop:
            img = img.crop(crop)
        self.name, self.path = name, path
        self.rgb = np.asarray(img).astype(np.float64)
        corners = np.concatenate([self.rgb[:8, :8], self.rgb[:8, -8:], self.rgb[-8:, :8], self.rgb[-8:, -8:]])
        self.bg = np.median(corners.reshape(-1, 3), axis=0)
        guess = scale or detect_scale(self.rgb)
        self.sx, self.ox = fit_grid(_edge_profile(self.rgb, 1), guess)
        self.sy, self.oy = fit_grid(_edge_profile(self.rgb, 0), guess)

    def sample(self, factor=1.0, bg_thresh=36, min_part=6):
        """Cells and character mask, cropped to the character. factor < 1 makes it smaller."""
        cells, valid = sample_cells(self.rgb, self.sx / factor, self.ox, self.sy / factor, self.oy)
        min_part = max(2, int(round(min_part * factor * factor)))
        mask = character_mask(cells, valid, self.bg, bg_thresh, min_part)
        ys, xs = np.nonzero(mask)
        if len(ys) == 0:
            raise ValueError(f"{self.name}: no character found (try --bg-thresh)")
        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        return cells[y0:y1, x0:x1], mask[y0:y1, x0:x1]


def parse_view(spec):
    name, rest = spec.split("=", 1)
    scale = None
    if "#" in rest:
        rest, s = rest.rsplit("#", 1)
        scale = float(s)
    crop = None
    if "@" in rest:
        rest, c = rest.rsplit("@", 1)
        crop = tuple(int(v) for v in c.split(","))
    return name, rest, crop, scale


def clean_views(views, colors=24, outline=True, height=None, height_ref=None, bg_thresh=36, min_part=6, log=print,
                per_view_height=None):
    """Sample, palette and tidy every View. Returns (sprites, palette).

    sprites: name -> (index array, 0 = transparent, head centre x). palette: list of RGB tuples, [0] unused.
    With height, every view is resampled by the same factor so height_ref (default the first view) stands
    `height` pixels tall before the outline. With per_view_height (view name -> height scale, may be empty),
    each view is instead resampled on its own to height x its scale (pictures drawn at different sizes).
    """
    factor = 1.0
    if height and per_view_height:
        pass
    elif height:
        ref = views[height_ref] if height_ref else next(iter(views.values()))
        _, m = ref.sample(1.0, bg_thresh, min_part)
        factor = height / m.shape[0]
    sampled = {}
    for name, v in views.items():
        f = factor
        if height and per_view_height:
            # every picture may draw the character at its own size: bring each view to its own target height
            want = height * per_view_height.get(name, 1.0)
            _, m = v.sample(1.0, bg_thresh, min_part)
            f = want / m.shape[0]
            for _ in range(3):  # resampling rounds differently: nudge until the height matches
                _, m2 = v.sample(f, bg_thresh, min_part)
                if m2.shape[0] == round(want):
                    break
                f *= round(want) / m2.shape[0]
        cells, mask = v.sample(f, bg_thresh, min_part)
        sampled[name] = (cells, mask)
        log(f"{name:12s} {os.path.basename(v.path)} grid {v.sx:.2f}x{v.sy:.2f}px -> {mask.shape[1]}x{mask.shape[0]} px")
    allc = np.concatenate([c[m] for c, m in sampled.values()])
    pal = kmeans(allc, colors)
    full_pal = [(0, 0, 0)] + [tuple(int(v) for v in c) for c in pal]
    out_i = None
    if outline:
        full_pal.append(tuple(int(v) for v in np.clip(np.round(pal[0] * 0.55), 0, 255)))
        out_i = len(full_pal) - 1
    sprites = {}
    for name, (cells, mask) in sampled.items():
        idx, op = despeckle(nearest(cells, pal), mask, pal)
        ys, xs = np.nonzero(op)
        idx, op = idx[ys.min():ys.max() + 1, xs.min():xs.max() + 1], op[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
        spr = np.where(op, idx + 1, 0)
        if out_i is not None:
            ring = add_outline(op)
            spr = np.pad(spr, 1)
            spr[ring] = out_i
        sprites[name] = (spr, head_center(spr))
    return sprites, full_pal


def head_center(spr):
    """Centre of mass of the top 35 % of the figure: the anchor that lines views and frames up."""
    opaque = spr > 0
    top = opaque[: max(1, int(opaque.shape[0] * 0.35))]
    return float(np.nonzero(top)[1].mean())


def mirror(sprite):
    spr, _ = sprite
    f = spr[:, ::-1].copy()
    return f, head_center(f)


def head_target(sprite, fw):
    """Where to put the head so the whole figure is centred in a frame fw wide."""
    spr, cx = sprite
    return fw / 2 + (cx - spr.shape[1] / 2)


def place(sprite, fw, fh, pad=2, dy=0, name="?", head_x=None):
    """Put a sprite in a fw x fh frame: head at head_x (default centred), feet `pad` above the bottom,
    then moved down by dy."""
    spr, cx = sprite
    frame = np.zeros((fh, fw), np.uint8)
    ox = int(round((fw / 2 if head_x is None else head_x) - cx))
    oy = fh - pad - spr.shape[0] + dy
    sy0, sx0 = max(0, -oy), max(0, -ox)
    y0, x0 = max(0, oy), max(0, ox)
    hh = min(spr.shape[0] - sy0, fh - y0)
    ww = min(spr.shape[1] - sx0, fw - x0)
    if hh < spr.shape[0] or ww < spr.shape[1]:
        print(f"warning: {name} clipped to fit {fw}x{fh}", file=sys.stderr)
    frame[y0:y0 + hh, x0:x0 + ww] = spr[sy0:sy0 + hh, sx0:sx0 + ww]
    return frame


def fit_frame(sprites, pad=2):
    left = max(cx for _, cx in sprites.values())
    right = max(s.shape[1] - cx for s, cx in sprites.values())
    half = int(np.ceil(max(left, right))) + pad
    return 2 * half, max(s.shape[0] for s, _ in sprites.values()) + 2 * pad


def save_indexed(arr, pal, path):
    im = Image.fromarray(arr.astype(np.uint8), "P")
    im.putpalette([c for rgb in pal for c in rgb])
    im.save(path, transparency=0)


def save_preview(arr, pal, path, scale=8, bg=(24, 26, 34)):
    rgb = np.array(pal, np.uint8)[arr]
    rgb[arr == 0] = bg
    Image.fromarray(rgb, "RGB").resize((arr.shape[1] * scale, arr.shape[0] * scale), Image.NEAREST).save(path)


def save_gpl(pal, path, name):
    with open(path, "w") as f:
        f.write(f"GIMP Palette\nName: {name}\nColumns: 8\n#\n")
        for r, g, b in pal[1:]:
            f.write(f"{r:3d} {g:3d} {b:3d}\tUntitled\n")


# ------------------------------------------------------------- main ----

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--view", action="append", required=True, help="name=path[@x0,y0,x1,y1][#scale]")
    ap.add_argument("--mirror", action="append", default=[], help="newname=sourcename (horizontal flip)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--colors", type=int, default=24, help="shared palette size (not counting outline)")
    ap.add_argument("--no-outline", action="store_true")
    ap.add_argument("--height", type=int, help="resample so the first view (or --height-ref) is this tall")
    ap.add_argument("--height-ref", help="view whose height --height sets")
    ap.add_argument("--bg-thresh", type=float, default=36, help="how different from background counts as character")
    ap.add_argument("--min-part", type=int, default=6, help="drop detached bits smaller than this many pixels")
    ap.add_argument("--pad", type=int, default=2)
    ap.add_argument("--frame", help="force frame size WxH")
    ap.add_argument("--order", default="down,left,right,up", help="sheet column order")
    ap.add_argument("--preview-scale", type=int, default=8)
    a = ap.parse_args()

    os.makedirs(os.path.join(a.out, "frames"), exist_ok=True)
    views = {}
    for spec in a.view:
        name, path, crop, scale = parse_view(spec)
        views[name] = View(name, path, crop, scale)
    sprites, pal = clean_views(views, a.colors, not a.no_outline, a.height, a.height_ref, a.bg_thresh, a.min_part)
    for spec in a.mirror:
        new, src = spec.split("=")
        sprites[new] = mirror(sprites[src])

    FW, FH = (int(v) for v in a.frame.lower().split("x")) if a.frame else fit_frame(sprites, a.pad)
    wanted = a.order.split(",")
    order = [n for n in wanted if n in sprites] + [n for n in sprites if n not in wanted]
    frames = [place(sprites[n], FW, FH, a.pad, name=n) for n in order]
    for n, fr in zip(order, frames):
        save_indexed(fr, pal, os.path.join(a.out, "frames", f"{n}.png"))
    sheet = np.concatenate(frames, axis=1)
    save_indexed(sheet, pal, os.path.join(a.out, "sheet.png"))
    save_preview(sheet, pal, os.path.join(a.out, "preview.png"), a.preview_scale)
    save_gpl(pal, os.path.join(a.out, "palette.gpl"), "sprite_clean")
    with open(os.path.join(a.out, "sheet.json"), "w") as f:
        json.dump({"frame_w": FW, "frame_h": FH, "order": order, "colors": len(pal) - 1}, f, indent=2)
    print(f"frames {FW}x{FH}, {len(order)} views ({', '.join(order)}), {len(pal) - 1} colours -> {a.out}")


if __name__ == "__main__":
    main()
