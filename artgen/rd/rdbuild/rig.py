"""Cut-out animation from one keyframe per direction.

A keyframe is split into parts by a label image (`parts/<dir>.png`, flat colours from PART_COLOURS, proposed by
`auto_parts` and fixed by hand or by an agent in Aseprite). Each frame of the engine's 23-column layout (idle 2,
walk 4, attack 4, cast 4, harvest 4, jump 3, hurt 2) moves and rotates parts about their joints and composites them
in a per-view order, so legs really pass, arms swing, the weapon arcs with a smear, the scarf lags a frame behind,
and the hurt flash touches only the outline. Rotation is RotSprite, so no in-between colours appear.

All frames are pure functions of (keyframe, labels, view, style): no randomness.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Optional

import numpy as np

from .imageops import bbox, binarize, body_center_x, colours, luminance, mask, outline_pixels, rotsprite, shift, srgb_to_oklab

CLIPS = (("idle", 2), ("walk", 4), ("attack", 4), ("cast", 4), ("harvest", 4), ("jump", 3), ("hurt", 2))
COLUMNS = sum(n for _, n in CLIPS)            # 23
CLIP_START = {}
_c = 0
for _name, _n in CLIPS:
    CLIP_START[_name] = _c
    _c += _n
ROWS = ("down", "left", "right", "up")

PART_COLOURS: dict[str, tuple[int, int, int]] = {
    "head": (255, 64, 64),
    "torso": (64, 128, 255),
    "arm_l": (64, 220, 64),
    "arm_r": (0, 120, 0),
    "leg_l": (255, 200, 0),
    "leg_r": (170, 110, 0),
    "weapon_l": (255, 0, 255),
    "weapon_r": (130, 0, 130),
    "accessory": (0, 230, 230),
}
PART_IDS = {name: i + 1 for i, name in enumerate(PART_COLOURS)}
ID_PARTS = {v: k for k, v in PART_IDS.items()}
FACING = {"down": (0, 1), "up": (0, -1), "left": (-1, 0), "right": (1, 0)}


# ------------------------------------------------------------------------------------------------------ labels I/O


def labels_to_rgba(labels: np.ndarray) -> np.ndarray:
    out = np.zeros(labels.shape + (4,), np.uint8)
    for name, pid in PART_IDS.items():
        m = labels == pid
        out[m, :3] = PART_COLOURS[name]
        out[m, 3] = 255
    return out


def rgba_to_labels(img: np.ndarray, figure: np.ndarray) -> np.ndarray:
    """Nearest part colour per opaque pixel; figure pixels the mask left blank become torso."""
    labels = np.zeros(img.shape[:2], np.int16)
    op = img[..., 3] >= 128
    if op.any():
        cols = np.asarray(list(PART_COLOURS.values()), np.int32)
        px = img[op][:, :3].astype(np.int32)
        d = ((px[:, None, :] - cols[None]) ** 2).sum(-1)
        labels[op] = d.argmin(1) + 1
    fig = mask(figure)
    labels[~fig] = 0
    labels[fig & (labels == 0)] = PART_IDS["torso"]
    return labels


# ------------------------------------------------------------------------------------------------------ auto parts


@dataclass
class Anatomy:
    xmin: int
    ymin: int
    xmax: int
    ymax: int
    cx: int
    head_end: int
    leg_y: int
    core_half: int

    @property
    def height(self) -> int:
        return self.ymax - self.ymin + 1


def anatomy(arr: np.ndarray, head_ratio: float = 0.42, leg_ratio: float = 0.72) -> Anatomy:
    b = bbox(arr)
    if b is None:
        raise ValueError("empty keyframe")
    xmin, ymin, xmax, ymax = b
    h = ymax - ymin + 1
    cx = int(round(body_center_x(arr)))
    head_end = ymin + int(round(h * head_ratio))
    leg_y = ymin + int(round(h * leg_ratio))
    m = mask(arr)
    widths = []
    # the hips are as wide as the tops of the legs; measured just below the hip line, where hanging hands and blades
    # are least likely to join the run (the narrowest row wins for the same reason)
    for y in range(min(ymax, leg_y + 1), min(ymax, leg_y + 4)):
        row = m[y]
        l = r = cx
        while l - 1 >= 0 and row[l - 1]:
            l -= 1
        while r + 1 < row.shape[0] and row[r + 1]:
            r += 1
        if row[cx]:
            widths.append((r - l + 1))
    core_half = int(min(widths) // 2 + 1) if widths else max(3, (xmax - xmin) // 5)
    core_half = int(np.clip(core_half, 3, max(4, (xmax - xmin) // 3)))
    return Anatomy(xmin, ymin, xmax, ymax, cx, head_end, leg_y, core_half)


def _is_steel(rgb: np.ndarray) -> np.ndarray:
    lab = srgb_to_oklab(rgb)
    chroma = np.hypot(lab[..., 1], lab[..., 2])
    return (chroma < 0.06) & (lab[..., 0] > 0.62)


def _near_any(rgb: np.ndarray, hexes: list[str], tol: float = 0.06) -> np.ndarray:
    from .imageops import parse_hex_list

    if not hexes:
        return np.zeros(rgb.shape[:-1], bool)
    ref = srgb_to_oklab(parse_hex_list(hexes))
    lab = srgb_to_oklab(rgb)
    d = np.sqrt(((lab[..., None, :] - ref) ** 2).sum(-1)).min(-1)
    return d < tol


def _erode(m: np.ndarray, r: int) -> np.ndarray:
    out = m.copy()
    for _ in range(r):
        p = np.pad(out, 1)
        out = p[1:-1, 1:-1] & p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:] \
            & p[:-2, :-2] & p[:-2, 2:] & p[2:, :-2] & p[2:, 2:]
    return out


def _dilate(m: np.ndarray, r: int) -> np.ndarray:
    out = m.copy()
    for _ in range(r):
        p = np.pad(out, 1)
        out = p[1:-1, 1:-1] | p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:] \
            | p[:-2, :-2] | p[:-2, 2:] | p[2:, :-2] | p[2:, 2:]
    return out


def _components(m: np.ndarray) -> list[np.ndarray]:
    """8-connected components of a boolean mask, as boolean masks."""
    seen = np.zeros_like(m)
    comps = []
    h, w = m.shape
    for y0, x0 in zip(*np.nonzero(m)):
        if seen[y0, x0]:
            continue
        comp = np.zeros_like(m)
        stack = [(y0, x0)]
        seen[y0, x0] = True
        while stack:
            y, x = stack.pop()
            comp[y, x] = True
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    ny, nx = y + dy, x + dx
                    if 0 <= ny < h and 0 <= nx < w and m[ny, nx] and not seen[ny, nx]:
                        seen[ny, nx] = True
                        stack.append((ny, nx))
        comps.append(comp)
    return comps


def thin_parts(m: np.ndarray, radius: int = 2, min_size: int = 10) -> np.ndarray:
    """Pixels in structures narrower than 2 * radius + 1 (blades, staves, spear shafts) that form pieces of at least
    min_size pixels: what a morphological opening removes from the silhouette."""
    body = _dilate(_erode(m, radius), radius) & m
    thin = m & ~body
    out = np.zeros_like(m)
    for c in _components(thin):
        if c.sum() >= min_size:
            out |= c
    return out


def leg_split(m: np.ndarray, an: "Anatomy") -> tuple[int, np.ndarray]:
    """Where the legs part: follows the gap between the legs up from the feet. Returns the crotch row (the top of
    the gap; `an.leg_y` when there is none) and, per row, the column that divides left leg from right."""
    h, w = m.shape
    split = np.full(h, an.cx, int)
    reach = an.core_half + 3
    lo, hi = max(0, an.cx - reach), min(w, an.cx + reach + 1)
    prev = None
    top = None
    for y in range(an.ymax, an.head_end, -1):
        row = m[y, lo:hi]
        xs = np.nonzero(row)[0]
        if len(xs) < 2:
            if prev is None:
                continue
            break
        # holes between the first and last filled pixel, nearest the previous row's gap
        holes = [x for x in range(xs[0] + 1, xs[-1]) if not row[x]]
        if not holes:
            if prev is None and y > an.ymax - 3:
                continue                     # feet may touch at the very bottom
            break
        want = prev if prev is not None else an.cx - lo
        x = min(holes, key=lambda v: abs(v - want))
        if prev is not None and abs(x - prev) > 2:
            break
        prev = x
        top = y
        split[y] = lo + x
    if top is None:
        return an.leg_y, split
    split[:top] = split[top]
    return top, split


def auto_parts(arr: np.ndarray, view: str, part_colours: Optional[dict[str, list[str]]] = None) -> np.ndarray:
    """A first split into parts from anatomy lines and colour: head above the shoulder line, a torso core as wide as
    the hips, arms outside the core, legs below the hip line split at the centre, light low-chroma pixels outside the
    core as weapons, and any `partColours` overrides (for example a scarf tail as `accessory`)."""
    part_colours = part_colours or {}
    an = anatomy(arr)
    m = mask(arr)
    h, w = m.shape
    labels = np.zeros((h, w), np.int16)
    yy, xx = np.mgrid[0:h, 0:w]
    rgb = arr[..., :3]
    in_core = np.abs(xx - an.cx) <= an.core_half
    if part_colours.get("weapon"):
        steel = _near_any(rgb, part_colours["weapon"])
    else:
        # a held weapon is a long thin piece sticking out of the body silhouette, with some steel in it
        steel = np.zeros_like(m)
        for c in _components(thin_parts(m)):
            if (c & _is_steel(rgb)).sum() >= 2 and (c & (yy >= an.head_end)).sum() > c.sum() // 2:
                steel |= c

    labels[m & (yy < an.head_end)] = PART_IDS["head"]
    body = m & (yy >= an.head_end)
    labels[body & in_core & (yy < an.leg_y)] = PART_IDS["torso"]
    side_l = xx < an.cx
    arms = body & ~in_core & (yy < an.leg_y + max(2, an.height // 10))
    labels[arms & side_l] = PART_IDS["arm_l"]
    labels[arms & ~side_l] = PART_IDS["arm_r"]
    # the legs start a few pixels above the crotch (the thighs), and divide along the gap between them
    crotch, split = leg_split(m, an)
    leg_top = min(an.leg_y, crotch - max(2, an.height // 16))
    thighs = body & (yy >= leg_top) & (yy < an.leg_y) & (np.abs(xx - an.cx) <= an.core_half + 1)
    labels[thighs & (labels == PART_IDS["torso"])] = 0
    legs = body & (yy >= leg_top) & (labels == 0)
    leg_l = legs & (xx < split[:, None])
    labels[leg_l] = PART_IDS["leg_l"]
    labels[legs & ~leg_l] = PART_IDS["leg_r"]
    weapon = body & steel
    labels[weapon & side_l] = PART_IDS["weapon_l"]
    labels[weapon & ~side_l] = PART_IDS["weapon_r"]
    for name, hexes in part_colours.items():
        if name == "weapon" or name not in PART_IDS:
            continue
        sel = m & _near_any(rgb, list(hexes))
        if name == "accessory":
            sel &= ~(in_core & (yy >= an.head_end - 2)) | (yy < an.head_end - 2)
            sel &= ~(yy < an.ymin + an.height * 0.25)
        labels[sel] = PART_IDS[name]
    labels[m & (labels == 0)] = PART_IDS["torso"]
    return labels


# --------------------------------------------------------------------------------------------------------- posing


@dataclass
class Xf:
    dx: int = 0
    dy: int = 0
    rot: float = 0.0
    pivot: Optional[tuple[float, float]] = None


@dataclass
class Frame:
    parts: dict[str, Xf] = field(default_factory=dict)
    body: Xf = field(default_factory=Xf)           # applied to every part on top of its own transform
    effects: list[tuple[str, dict]] = field(default_factory=list)


Z_ORDER = {
    "down": ("leg_l", "leg_r", "torso", "accessory", "head", "arm_l", "arm_r", "weapon_l", "weapon_r"),
    "up": ("weapon_l", "weapon_r", "leg_l", "leg_r", "arm_l", "arm_r", "torso", "head", "accessory"),
    "left": ("accessory", "leg_r", "arm_r", "weapon_r", "leg_l", "torso", "head", "arm_l", "weapon_l"),
    "right": ("accessory", "leg_l", "arm_l", "weapon_l", "leg_r", "torso", "head", "arm_r", "weapon_r"),
}


@dataclass
class Rig:
    image: np.ndarray
    labels: np.ndarray
    direction: str
    attack: str = "slash"                 # slash | twin | chop | thrust | cast
    accent: tuple[int, int, int] = (66, 240, 234)
    an: Anatomy = field(init=False)
    layers: dict[str, np.ndarray] = field(init=False)

    def __post_init__(self) -> None:
        self.image = binarize(self.image)
        self.an = anatomy(self.image)
        self.layers = {}
        for name, pid in PART_IDS.items():
            sel = self.labels == pid
            if sel.any():
                layer = np.zeros_like(self.image)
                layer[sel] = self.image[sel]
                self.layers[name] = layer
        cols = colours(self.image)
        lum = luminance(cols) if len(cols) else np.zeros(0)
        self.light = tuple(int(v) for v in cols[int(lum.argmax())]) if len(cols) else (255, 255, 255)
        self.dark = tuple(int(v) for v in cols[int(lum.argmin())]) if len(cols) else (20, 16, 26)

    # ------------------------------------------------------------------------------------------------- joints
    def part_bbox(self, name: str) -> Optional[tuple[int, int, int, int]]:
        layer = self.layers.get(name)
        return bbox(layer) if layer is not None else None

    def shoulder(self, side: str) -> tuple[float, float]:
        b = self.part_bbox(f"arm_{side}")
        y = self.an.head_end + 1.5
        if b is None:
            x = self.an.cx + (-1 if side == "l" else 1) * self.an.core_half
            return (x + 0.5, y)
        x = b[2] + 0.5 if side == "l" else b[0] + 0.5
        if self.direction in ("left", "right"):
            x = (b[0] + b[2] + 1) / 2
            y = b[1] + 1.5
        return (x, y)

    def hip(self, side: str) -> tuple[float, float]:
        b = self.part_bbox(f"leg_{side}")
        if b is None:
            return (self.an.cx + 0.5, self.an.leg_y + 0.5)
        return ((b[0] + b[2] + 1) / 2, b[1] + 0.5)

    def grip(self, side: str) -> tuple[float, float]:
        """Where a weapon is held: its pixel nearest the arm, or its top end when there is no arm."""
        wl = self.layers.get(f"weapon_{side}")
        if wl is None:
            return self.shoulder(side)
        ys, xs = np.nonzero(mask(wl))
        al = self.layers.get(f"arm_{side}")
        if al is not None:
            ay, ax = np.nonzero(mask(al))
            pts = np.stack([xs, ys], 1)
            apts = np.stack([ax, ay], 1)
            d = ((pts[:, None] - apts[None]) ** 2).sum(-1).min(1)
            i = int(d.argmin())
            return (xs[i] + 0.5, ys[i] + 0.5)
        i = int(ys.argmin())
        return (xs[i] + 0.5, ys[i] + 0.5)

    def tip(self, side: str, xf: Xf) -> Optional[tuple[float, float]]:
        """The weapon point farthest from the grip, after a transform (for smears)."""
        wl = self.layers.get(f"weapon_{side}")
        if wl is None:
            return None
        g = self.grip(side)
        ys, xs = np.nonzero(mask(wl))
        d = (xs + 0.5 - g[0]) ** 2 + (ys + 0.5 - g[1]) ** 2
        i = int(d.argmax())
        px, py = xs[i] + 0.5, ys[i] + 0.5
        piv = xf.pivot or g
        th = np.radians(xf.rot)
        rx = np.cos(th) * (px - piv[0]) - np.sin(th) * (py - piv[1]) + piv[0] + xf.dx
        ry = np.sin(th) * (px - piv[0]) + np.cos(th) * (py - piv[1]) + piv[1] + xf.dy
        return (rx, ry)

    # ------------------------------------------------------------------------------------------------- compose
    def compose(self, fr: Frame, *, only: Optional[set[str]] = None, exclude: Optional[set[str]] = None) -> np.ndarray:
        out = np.zeros_like(self.image)
        for name in Z_ORDER[self.direction]:
            layer = self.layers.get(name)
            if layer is None or (only is not None and name not in only) or (exclude and name in exclude):
                continue
            xf = self._resolve(name, fr)
            img = layer
            if xf.rot:
                img = rotsprite(img, xf.rot, xf.pivot or (self.an.cx + 0.5, self.an.ymax + 0.5))
            img = shift(img, xf.dx + fr.body.dx, xf.dy + fr.body.dy)
            m = img[..., 3] == 255
            out[m] = img[m]
        for kind, args in fr.effects:
            if only is not None and kind not in only and not (kind == "smear" and only & {"weapon_l", "weapon_r"}):
                continue
            if exclude and kind == "smear" and exclude & {"weapon_l", "weapon_r"}:
                continue
            getattr(self, f"_fx_{kind}")(out, fr, **args)
        return out

    def _resolve(self, name: str, fr: Frame) -> Xf:
        xf = fr.parts.get(name)
        if name.startswith("weapon_") and xf is None:
            arm = fr.parts.get("arm_" + name[-1])
            if arm is not None:
                return arm
        return xf or Xf()

    # ------------------------------------------------------------------------------------------------- effects
    def _fx_smear(self, out: np.ndarray, fr: Frame, side: str, start: float, end: float, pivot, radius: float,
                  thick: int = 1, over: bool = False) -> None:
        steps = max(6, int(np.radians(abs(end - start)) * radius * 2))   # ~2 samples per pixel of arc
        col = (*self.light, 255)
        acc = (*self.accent, 255)
        for i in range(steps + 1):
            a = np.radians(start + (end - start) * i / steps)
            for k in range(thick):
                r = radius - k
                x = int(round(pivot[0] + fr.body.dx - np.sin(a) * r))
                y = int(round(pivot[1] + fr.body.dy + np.cos(a) * r))
                if 0 <= x < out.shape[1] and 0 <= y < out.shape[0] and (over or out[y, x, 3] == 0):
                    out[y, x] = col if k == 0 else acc

    def _fx_ring(self, out: np.ndarray, fr: Frame, phase: int) -> None:
        cx, cy = self.an.cx + 0.5, self.an.ymax + 0.5
        rx = self.an.core_half + 4 + phase * 2
        ry = max(2, rx // 3)
        col = (*self.accent, 255)
        n = 4 * rx
        for i in range(n):
            if (i + phase) % 3 == 0:
                continue
            a = 2 * np.pi * i / n
            x = int(round(cx + np.cos(a) * rx))
            y = int(round(cy + np.sin(a) * ry))
            if 0 <= x < out.shape[1] and 0 <= y < out.shape[0] and out[y, x, 3] == 0:
                out[y, x] = col

    def _fx_shadow(self, out: np.ndarray, fr: Frame, rx: int) -> None:
        cx, cy = self.an.cx, self.an.ymax
        for x in range(cx - rx, cx + rx + 1):
            for y in (cy, cy - 1) if abs(x - cx) < rx - 1 else (cy,):
                if 0 <= x < out.shape[1] and 0 <= y < out.shape[0] and out[y, x, 3] == 0:
                    out[y, x] = (*self.dark, 255)

    def _fx_dust(self, out: np.ndarray, fr: Frame) -> None:
        y = self.an.ymax
        for dx in (-self.an.core_half - 4, -self.an.core_half - 2, self.an.core_half + 2, self.an.core_half + 4):
            x = self.an.cx + dx
            if 0 <= x < out.shape[1] and out[y, x, 3] == 0:
                out[y, x] = (*self.light, 255)

    def _fx_flash(self, out: np.ndarray, fr: Frame, colour: tuple[int, int, int]) -> None:
        edge = outline_pixels(out)
        out[edge, :3] = colour

    def _fx_glint(self, out: np.ndarray, fr: Frame, phase: int) -> None:
        fx, fy = FACING[self.direction]
        x = self.an.cx + fx * (self.an.core_half + 3)
        y = self.an.ymax - 2 + (0 if fy >= 0 else -4) - phase
        for dx, dy in ((0, 0), (-1, 0), (1, 0), (0, -1), (0, 1)) if phase == 1 else ((0, 0),):
            px, py = x + dx, y + dy
            if 0 <= px < out.shape[1] and 0 <= py < out.shape[0]:
                out[py, px] = (*((255, 236, 160) if dx == dy == 0 else self.accent), 255)


def render_row(rig: Rig, exclude: Optional[set[str]] = None, only: Optional[set[str]] = None) -> list[np.ndarray]:
    from .clips import frames_for

    return [rig.compose(fr, exclude=exclude, only=only) for fr in frames_for(rig)]
