"""Motion transfer: animate a drawn keyframe with the motion of a posed skeleton.

`artgen hero-poses` writes, for every frame of every clip and direction, where the procedural poser puts its joints
(hips, knees, ankles, shoulders, elbows, hands, blade tips; screen pixels plus depth). This module puts a matching
skeleton on a drawn keyframe (proposed from its part masks, or read from `joints/<key>.json` after a hand fix), then
for each frame bends the keyframe's own pixels to follow the poser: legs split at the knee and arms at the elbow, each
segment turned by the poser's change of angle and foreshortened by its change of projected length, the body and
head moved by its bob and lean, held weapons aimed along its grip. Nothing is redrawn, so every frame keeps the
keyframe's pixels; segments turn with RotSprite-style sampling (EPX x8, nearest), so edges stay hard.

Rest pose = the poser's idle frame 0 in the same direction: the keyframe is taken to show that pose, and only the
poser's *changes* from it are applied, so the drawn stance (however wide) is kept and the motion is added on top.
"""

from __future__ import annotations

import json
import math
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

import numpy as np

from .imageops import _scale2x, binarize
from .rig import CLIPS, PART_IDS, Anatomy, anatomy

SIDES = ("l", "r")
CHAIN = {  # limb: (root joint, middle joint, end joint), proc names take a side index
    "leg": ("hipJoint", "knee", "ankle"),
    "arm": ("shoulder", "elbow", "hand"),
}
ROT_MIN = 2.5          # degrees below which a segment is moved, not turned (keeps pixels untouched)
SCALE_MIN = 0.05       # foreshortening below which a segment keeps its length
OVERLAP = 2.0          # pixels each segment reaches past its joint, so bends do not tear
# the poser's front and back steps are small (the stride is toward the viewer); exaggerate their foreshortening
VIEW_GAIN = {"down": 1.8, "up": 1.8, "left": 1.0, "right": 1.0}
# drawn arms are short and mostly inside the sleeves: they follow the poser only partly, and the blade's own turn
# (plus the smear) carries the swing, so a weapon never leaves the fist it is drawn in
ARM_GAIN = 0.45

# Facing the viewer (or away), the poser's twin attack only turns the blades down beside the legs, which reads as
# nothing at sprite size. These keys replace its arms in the attack: screen-space hand offsets from the keyframe
# (pixels), blade directions (degrees from straight down, clockwise on screen, the smear convention), whether the
# blade is in front of the body, upper-body offset, and the smears each cut leaves: a crescent from one point to
# another (pixels from the hips) bulging toward a direction. "l"/"r" are screen sides.
# Wind-up with both blades raised, a right cut across the front, a left cut back the other way (an X), recover.
TWIN_FRONT = [
    {"body": (0, 1), "l": (-2, -5, 150, True), "r": (2, -5, -150, True), "smears": []},
    {"body": (-1, 1), "l": (-2, -5, 150, True), "r": (-5, 1, 50, True), "smears": [("r", (9, -19), (-11, 5), (1, 1))]},
    {"body": (1, 1), "l": (5, 1, -50, True), "r": (-4, 1, 40, True), "smears": [("l", (-9, -19), (11, 5), (-1, 1))]},
    {"body": (0, 0), "l": (-1, -1, 60, True), "r": (1, -1, -60, True), "smears": []},
]
CHOREO = {
    ("twin", "down"): {"attack": TWIN_FRONT},
    # seen from behind the cuts go away from the viewer: the same keys with the blades behind the body
    # (wider cuts, so their ends sweep out past the silhouette that hides the middle)
    ("twin", "up"): {"attack": [dict(k, l=(*k["l"][:3], k is TWIN_FRONT[0] or k is TWIN_FRONT[3]),
                                     r=(*k["r"][:3], k is TWIN_FRONT[0] or k is TWIN_FRONT[3]),
                                     smears=[(sd, (p1[0] * 1.6, p1[1] * 1.1), (p2[0] * 1.6, p2[1] + 2), b)
                                             for sd, p1, p2, b in k["smears"]]) for k in TWIN_FRONT]},
}


# ------------------------------------------------------------------------------------------------------- poses


def load_poses(path: Path | str) -> dict:
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    if "rows" not in data or "frames" not in data:
        raise ValueError(f"{path}: not an artgen hero-poses file")
    return data


def _p(j: dict, name: str) -> np.ndarray:
    return np.asarray(j[name][:2], float)


def _d(j: dict, name: str) -> float:
    return float(j[name][2])


def _angle(v: np.ndarray) -> float:
    return math.atan2(v[1], v[0])


def _wrap(a: float) -> float:
    return (a + math.pi) % (2 * math.pi) - math.pi


# ------------------------------------------------------------------------------------------------------- skeleton on art


def _row_mean_x(m: np.ndarray, y0: int, y1: int) -> Optional[float]:
    ys, xs = np.nonzero(m[max(0, y0):max(0, y1) + 1])
    return float(xs.mean()) + 0.5 if len(xs) else None


def propose_joints(img: np.ndarray, labels: np.ndarray, view: str, rest: dict) -> dict:
    """A skeleton for a drawn keyframe, from its part masks. `rest` is the poser's rest frame in the same view, used
    for proportions (thigh = shin) and to tell which drawn limb is the poser's side 0 (by screen order)."""
    an = anatomy(img)
    out: dict = {"view": view, "sides": {}}
    fig_h = an.height
    # legs: ankle a few pixels above the sole, knee halfway to a hip hidden under the coat
    legs = {}
    for s in SIDES:
        m = labels == PART_IDS[f"leg_{s}"]
        if not m.any():
            continue
        ys, xs = np.nonzero(m)
        y1 = int(ys.max())
        ankle_y = y1 - 3.5
        leg_len = 0.36 * fig_h
        knee_y = ankle_y - leg_len / 2
        hip_y = ankle_y - leg_len
        ax = _row_mean_x(m, y1 - 6, y1 - 3) or float(xs.mean())
        kx = _row_mean_x(m, int(knee_y) - 1, int(knee_y) + 1) or ax
        hx = _row_mean_x(m, int(ys.min()), int(ys.min()) + 2) or kx
        legs[s] = {"hipJoint": [hx, hip_y], "knee": [kx, knee_y], "ankle": [ax, ankle_y]}
    # arms: the hand where the weapon is held (or the arm mask's far end), shoulder at the torso's top corner
    arms = {}
    shoulder_y = an.head_end + 2.5
    tm = (labels == PART_IDS["torso"])
    ty = int(round(shoulder_y))
    txs = np.nonzero(tm[ty])[0] if 0 <= ty < tm.shape[0] else np.zeros(0)
    for s in SIDES:
        m = labels == PART_IDS[f"arm_{s}"]
        if not m.any():
            continue
        ys, xs = np.nonzero(m)
        w = labels == PART_IDS[f"weapon_{s}"]
        if w.any():
            wy, wx = np.nonzero(w)
            pts = np.stack([xs, ys], 1)
            d = ((pts[:, None] - np.stack([wx, wy], 1)[None]) ** 2).sum(-1).min(1)
            near = d <= d.min() + 2
            hand = [float(xs[near].mean()) + 0.5, float(ys[near].mean()) + 0.5]
        else:
            i = int(ys.argmax())
            hand = [float(xs[i]) + 0.5, float(ys[i]) + 0.5]
        if view in ("down", "up") and len(txs):
            sx = (txs.min() + 1.5) if hand[0] < an.cx + 0.5 else (txs.max() - 0.5)
        else:
            sx = float(xs[ys <= ys.min() + 2].mean()) + 0.5
        sh = [float(sx), float(min(shoulder_y, ys.min() + 0.5))]
        elbow = [(sh[0] + hand[0]) / 2, (sh[1] + hand[1]) / 2]
        arms[s] = {"shoulder": sh, "elbow": elbow, "hand": hand}
    # which drawn side is the poser's side 0: same screen order
    for limb, found, end in (("leg", legs, "ankle"), ("arm", arms, "hand")):
        if len(found) == 2:
            proc0 = _p(rest, f"{end}0")[0] < _p(rest, f"{end}1")[0]
            drawn_l_first = found["l"][end][0] <= found["r"][end][0]
            out["sides"][limb] = {"l": 0 if proc0 == drawn_l_first else 1, "r": 1 if proc0 == drawn_l_first else 0}
        elif len(found) == 1:
            s = next(iter(found))
            out["sides"][limb] = {s: 0}
    out["legs"] = legs
    out["arms"] = arms
    hm = labels == PART_IDS["head"]
    hy, hx = np.nonzero(hm) if hm.any() else (np.array([an.ymin]), np.array([an.cx]))
    out["head"] = [float(hx.mean()) + 0.5, float(hy.mean()) + 0.5]
    hips = [v["hipJoint"] for v in legs.values()] or [[an.cx + 0.5, an.leg_y + 0.5]]
    out["hip"] = [float(np.mean([h[0] for h in hips])), float(np.mean([h[1] for h in hips]))]
    out["chest"] = [out["hip"][0], shoulder_y]
    return out


# ------------------------------------------------------------------------------------------------------- warping


class Sprite:
    """One part's pixels with an 8x EPX copy for clean turning."""

    S = 8

    def __init__(self, arr: np.ndarray):
        self.arr = arr
        self._big: Optional[np.ndarray] = None

    @property
    def big(self) -> np.ndarray:
        if self._big is None:
            self._big = _scale2x(_scale2x(_scale2x(self.arr)))
        return self._big

    def place(self, a0: np.ndarray, a1: np.ndarray, th0: float = 0.0, dth: float = 0.0, s: float = 1.0,
              exact: bool = False) -> np.ndarray:
        """Move point a0 to a1, turning by dth (radians, clockwise on screen) and stretching by s along direction th0."""
        h, w = self.arr.shape[:2]
        if not exact and abs(math.degrees(dth)) < ROT_MIN and abs(s - 1) < SCALE_MIN:
            dx, dy = (int(round(v)) for v in (a1 - a0))
            out = np.zeros_like(self.arr)
            ys, xs = np.nonzero(self.arr[..., 3])
            nx, ny = xs + dx, ys + dy
            ok = (nx >= 0) & (nx < w) & (ny >= 0) & (ny < h)
            out[ny[ok], nx[ok]] = self.arr[ys[ok], xs[ok]]
            return out
        th1 = th0 + dth
        c0, s0, c1, s1 = math.cos(th0), math.sin(th0), math.cos(th1), math.sin(th1)
        yy, xx = np.mgrid[0:h, 0:w]
        qx = xx + 0.5 - a1[0]
        qy = yy + 0.5 - a1[1]
        # into the bone frame of the target, undo the stretch, out of the rest bone frame
        u = c1 * qx + s1 * qy
        v = -s1 * qx + c1 * qy
        u = u / max(0.2, s)
        sx = c0 * u - s0 * v + a0[0]
        sy = s0 * u + c0 * v + a0[1]
        S = self.S
        bx = np.floor(sx * S).astype(int)
        by = np.floor(sy * S).astype(int)
        inside = (bx >= 0) & (bx < w * S) & (by >= 0) & (by < h * S)
        out = np.zeros_like(self.arr)
        out[inside] = self.big[by[inside], bx[inside]]
        return binarize(out)


def _carry(p: np.ndarray, a0: np.ndarray, a1: np.ndarray, th0: float, dth: float, s: float) -> np.ndarray:
    """Where Sprite.place(a0, a1, th0, dth, s) puts point p."""
    th1 = th0 + dth
    d = p - a0
    u = math.cos(th0) * d[0] + math.sin(th0) * d[1]
    v = -math.sin(th0) * d[0] + math.cos(th0) * d[1]
    u *= s
    return a1 + np.array([math.cos(th1) * u - math.sin(th1) * v, math.sin(th1) * u + math.cos(th1) * v])


def _crescent(p1: np.ndarray, p2: np.ndarray, bulge: np.ndarray, curve: float = 0.75) -> tuple[float, float, tuple, float]:
    """A smear arc from p1 to p2 bowing toward `bulge`: (start deg, end deg, centre, radius) in the smear
    convention (degrees from straight down, clockwise)."""
    d = p2 - p1
    L = float(np.linalg.norm(d))
    R = max(L / 2 + 0.5, L * curve)
    h = math.sqrt(max(0.0, R * R - (L / 2) ** 2))
    n = np.array([-d[1], d[0]]) / max(1e-6, L)
    mid = (p1 + p2) / 2
    centre = mid - n * h if float(n @ bulge) > 0 else mid + n * h

    def ang(q: np.ndarray) -> float:
        v = q - centre
        return math.degrees(math.atan2(-v[0], v[1]))

    a1 = ang(p1)
    a2 = a1 + ((ang(p2) - a1 + 180) % 360 - 180)
    return a1, a2, (float(centre[0]), float(centre[1])), R


def _split(m: np.ndarray, a: np.ndarray, b: np.ndarray, c: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Pixels of a limb mask nearer the upper segment (a-b) and the lower one (b-c), overlapping at the joint."""
    ys, xs = np.nonzero(m)
    p = np.stack([xs + 0.5, ys + 0.5], 1)
    axis = c - a
    L2 = max(1e-6, float(axis @ axis))
    t = ((p - a) @ axis) / L2
    tk = float((b - a) @ axis) / L2
    ov = OVERLAP / math.sqrt(L2)
    up = np.zeros_like(m)
    lo = np.zeros_like(m)
    up[ys[t <= tk + ov], xs[t <= tk + ov]] = True
    lo[ys[t >= tk - ov], xs[t >= tk - ov]] = True
    return up, lo


def fill_gaps(out: np.ndarray, max_hole: int = 12) -> np.ndarray:
    """Closes the small tears that open between parts moved apart: enclosed transparent pockets up to `max_hole`
    pixels, and single-pixel notches with at least three opaque 4-neighbours. Each is filled with the darkest
    colour around it (seams read as the contour between parts)."""
    from .imageops import luminance

    h, w = out.shape[:2]
    op = out[..., 3] == 255
    # pockets not reachable from the border
    seen = np.zeros_like(op)
    stack = [(y, x) for y in range(h) for x in (0, w - 1) if not op[y, x]] + \
            [(y, x) for x in range(w) for y in (0, h - 1) if not op[y, x]]
    for y, x in stack:
        seen[y, x] = True
    while stack:
        y, x = stack.pop()
        for ny, nx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
            if 0 <= ny < h and 0 <= nx < w and not op[ny, nx] and not seen[ny, nx]:
                seen[ny, nx] = True
                stack.append((ny, nx))
    holes = ~op & ~seen
    fill = np.zeros_like(op)
    if holes.any():
        from .rig import _components

        for comp in _components(holes):
            if comp.sum() <= max_hole:
                fill |= comp
    # notches
    cnt = np.zeros((h, w), int)
    cnt[1:] += op[:-1]; cnt[:-1] += op[1:]; cnt[:, 1:] += op[:, :-1]; cnt[:, :-1] += op[:, 1:]
    fill |= ~op & (cnt >= 3)
    if not fill.any():
        return out
    res = out.copy()
    ys, xs = np.nonzero(fill)
    for y, x in zip(ys, xs):
        best = None
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                ny, nx = y + dy, x + dx
                if (dy or dx) and 0 <= ny < h and 0 <= nx < w and op[ny, nx]:
                    c = out[ny, nx]
                    if best is None or luminance(c[None, :3])[0] < luminance(best[None, :3])[0]:
                        best = c
        if best is not None:
            res[y, x] = best
    return res


def _layer(img: np.ndarray, m: np.ndarray) -> np.ndarray:
    out = np.zeros_like(img)
    out[m] = img[m]
    return out


def _ik(a: np.ndarray, t: np.ndarray, l1: float, l2: float, guess: np.ndarray, pole: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Two-bone IK in the screen plane: joint and end for a chain from a toward t. The joint bends to the side of
    `pole` (the poser's knee offset from its hip-ankle line); when that is too small to tell, to the side of `guess`."""
    d = t - a
    n = float(np.linalg.norm(d))
    if n < 1e-6:
        return guess, a + (guess - a) / max(1e-6, np.linalg.norm(guess - a)) * (l1 + l2)
    n_c = min(n, l1 + l2 - 1e-3)
    end = a + d / n * n_c
    u = d / n
    along = (l1 * l1 - l2 * l2 + n_c * n_c) / (2 * n_c)
    h = math.sqrt(max(0.0, l1 * l1 - along * along))
    perp = np.array([-u[1], u[0]])
    side = float(pole @ perp)
    if abs(side) < 0.3:
        side = float((guess - a) @ perp)
    joint = a + u * along + perp * h * (1 if side >= 0 else -1)
    return joint, end


# ------------------------------------------------------------------------------------------------------- the rig


@dataclass
class MotionFrame:
    image: np.ndarray
    weapons: np.ndarray
    tips: dict = field(default_factory=dict)       # side -> (grip xy, tip xy) after posing
    lift: float = 0.0                              # how far the feet are off the ground (jump)
    smears: list = field(default_factory=list)     # (side, start deg, end deg, pivot xy, radius) from choreography


class MotionRig:
    def __init__(self, img: np.ndarray, labels: np.ndarray, view: str, poses: dict,
                 joints: Optional[dict] = None, gain: Optional[float] = None, attack: str = ""):
        self.image = binarize(img)
        self.choreo = CHOREO.get((attack, view), {})
        self.gain = VIEW_GAIN.get(view, 1.0) if gain is None else gain
        self.labels = labels
        self.view = view
        self.poses = poses["rows"][view]
        self.rest = self.poses["idle"][0]
        self.an: Anatomy = anatomy(self.image)
        self.j = joints or propose_joints(self.image, labels, view, self.rest)
        # poser pixels -> art pixels (legs set the scale: they carry most of the motion)
        k = []
        for s, side in self.j["sides"].get("leg", {}).items():
            leg = self.j["legs"][s]
            art = math.dist(leg["hipJoint"], leg["ankle"])
            proc = float(np.linalg.norm(_p(self.rest, f"hipJoint{side}") - _p(self.rest, f"ankle{side}")))
            if proc > 1:
                k.append(art / proc)
        self.k = float(np.clip(np.mean(k), 0.6, 1.6)) if k else 1.0
        self._build_layers()
        from .imageops import colours, luminance
        cols = colours(self.image)
        self.outline = tuple(int(v) for v in cols[int(luminance(cols).argmin())]) if len(cols) else (20, 16, 26)

    # ------------------------------------------------------------------ layers
    def _build_layers(self) -> None:
        img, lab = self.image, self.labels.copy()
        # crumbs of a limb or weapon cut off from the rest (a pixel or two) stay with the body, or they would
        # float away with the limb
        from .rig import _components

        for name in ("arm_l", "arm_r", "leg_l", "leg_r", "weapon_l", "weapon_r"):
            m = lab == PART_IDS[name]
            if m.any():
                for comp in _components(m):
                    if comp.sum() < 5:
                        # join whichever other part the crumb touches most
                        ring = np.zeros_like(comp)
                        for dy in (-1, 0, 1):
                            for dx in (-1, 0, 1):
                                ring |= np.roll(np.roll(comp, dy, 0), dx, 1)
                        ring &= ~comp & (img[..., 3] == 255) & (lab != PART_IDS[name])
                        ids, counts = np.unique(lab[ring], return_counts=True)
                        lab[comp] = int(ids[counts.argmax()]) if len(ids) else PART_IDS["torso"]
        self.labels = lab
        self.sprites: dict[str, Sprite] = {}
        for name in ("head", "torso", "accessory"):
            m = lab == PART_IDS[name]
            if m.any():
                self.sprites[name] = Sprite(_layer(img, m))
        for limb, joints in (("leg", self.j.get("legs", {})), ("arm", self.j.get("arms", {}))):
            for s, jj in joints.items():
                m = lab == PART_IDS[f"{limb}_{s}"]
                if not m.any():
                    continue
                a, b, c = (np.asarray(jj[n], float) for n in CHAIN[limb])
                up, lo = _split(m, a, b, c)
                self.sprites[f"{limb}_{s}_up"] = Sprite(_layer(img, up))
                self.sprites[f"{limb}_{s}_lo"] = Sprite(_layer(img, lo))
        for s in SIDES:
            m = lab == PART_IDS[f"weapon_{s}"]
            if m.any():
                self.sprites[f"weapon_{s}"] = Sprite(_layer(img, m))

    # ------------------------------------------------------------------ helpers
    def _delta(self, fr: dict, name: str) -> np.ndarray:
        return (_p(fr, name) - _p(self.rest, name)) * self.k

    def _seg(self, fr: dict, a: str, b: str) -> tuple[float, float]:
        """Change of angle and projected length of the poser's segment a-b from rest to this frame."""
        v0 = _p(self.rest, b) - _p(self.rest, a)
        v1 = _p(fr, b) - _p(fr, a)
        n0, n1 = np.linalg.norm(v0), np.linalg.norm(v1)
        if n0 < 0.5:
            return 0.0, 1.0
        dth = _wrap(_angle(v1) - _angle(v0)) if n1 > 0.3 else 0.0
        ratio = 1.0 - (1.0 - n1 / n0) * self.gain
        return dth, float(np.clip(ratio, 0.45, 1.25))

    def _proc_side(self, limb: str, s: str) -> Optional[int]:
        return self.j["sides"].get(limb, {}).get(s)

    # ------------------------------------------------------------------ one frame
    def frame(self, state: str, f: int, prev: Optional[dict] = None) -> MotionFrame:
        fr = self.poses[state][f]
        layers: list[tuple[float, str, np.ndarray]] = []
        hip0 = np.asarray(self.j["hip"], float)
        root = self._delta(fr, "hip")
        root_i = np.round(root)
        key = self.choreo[state][f] if state in self.choreo and f < len(self.choreo[state]) else None
        legs_root_i = root_i.copy()
        if key is not None:
            root_i = root_i + np.asarray(key["body"], float)

        # body: moved by the root, leaned by the change of the hip-chest angle
        lean, _ = self._seg(fr, "hip", "chest")
        lean = lean if abs(math.degrees(lean)) >= 4 else 0.0
        chest_d = _d(fr, "chest")
        if "torso" in self.sprites:
            layers.append((chest_d, "torso", self.sprites["torso"].place(hip0, hip0 + root_i, 0.0, lean)))
        head_off = np.round(self._delta(fr, "head"))
        if key is not None:
            head_off = head_off + np.asarray(key["body"], float)
        if "head" in self.sprites:
            layers.append((_d(fr, "head") + 0.5, "head", self.sprites["head"].place(hip0, hip0 + head_off, 0.0, lean)))
        if "accessory" in self.sprites:
            # a tail trails the body by a frame
            lag = np.round(self._delta(prev, "hip")) if prev is not None else root_i
            acc_d = chest_d - 3 if self.view != "up" else _d(fr, "head") + 1
            layers.append((acc_d, "accessory", self.sprites["accessory"].place(hip0, hip0 + lag)))

        tips: dict = {}
        feet_dy: list[float] = []
        smears: list = []
        for limb in ("leg", "arm"):
            joints = self.j.get("legs" if limb == "leg" else "arms", {})
            for s, jj in joints.items():
                side = self._proc_side(limb, s)
                if side is None or f"{limb}_{s}_up" not in self.sprites:
                    continue
                n_root, n_mid, n_end = (f"{n}{side}" for n in CHAIN[limb])
                a0, b0, c0 = (np.asarray(jj[n], float) for n in CHAIN[limb])
                # upper segment hangs from its root, which rides the body
                # legs hang from the hips (moved by the root as the poser moves them); arms ride the body's whole pixels
                rel = self._delta(fr, n_root) - self._delta(fr, "hip")
                a1 = a0 + (root + rel if limb == "leg" else root_i + rel)
                if limb == "arm" and key is not None and s in key:
                    rel = np.zeros(2)
                d1, s1 = self._seg(fr, n_root, n_mid)
                if limb == "arm":
                    rel = rel * ARM_GAIN
                    a1 = a0 + root_i + rel
                    d1, s1 = d1 * ARM_GAIN, 1.0 + (s1 - 1.0) * ARM_GAIN
                th_u = _angle(b0 - a0)
                v = (b0 - a0) * s1
                b1 = a1 + np.array([math.cos(d1) * v[0] - math.sin(d1) * v[1], math.sin(d1) * v[0] + math.cos(d1) * v[1]])
                d2, s2 = self._seg(fr, n_mid, n_end)
                if limb == "arm":
                    d2, s2 = d2 * ARM_GAIN, 1.0 + (s2 - 1.0) * ARM_GAIN
                th_l = _angle(c0 - b0)
                keyed = key is not None and limb == "arm" and s in key
                if keyed:
                    # keyed hands slide rather than bend: drawn arms are a sleeve edge and a fist, which break apart
                    # when turned far; the fist moves the whole offset, the sleeve half of it, the blade turns
                    off = np.array([key[s][0], key[s][1]], float)
                    a1 = a0 + root_i
                    b1 = b0 + root_i + np.round(off / 2)
                    c1k = c0 + root_i + off
                    d1, s1, d2, s2 = 0.0, 1.0, 0.0, 1.0
                v = (c0 - b0) * s2
                c1 = b1 + np.array([math.cos(d2) * v[0] - math.sin(d2) * v[1], math.sin(d2) * v[0] + math.cos(d2) * v[1]])
                if keyed:
                    c1 = c1k
                if limb == "leg" and key is not None:
                    # a keyed move is done from a planted stance: the hips ride the body, the feet stay put
                    a1 = a0 + np.asarray(key["body"], float)
                    l1 = float(np.linalg.norm(b0 - a0))
                    l2 = float(np.linalg.norm(c0 - b0))
                    b1, c1 = _ik(a1, c0.copy(), l1, l2, b0 + np.asarray(key["body"], float), b0 - (a0 + c0) / 2)
                    d1 = _wrap(_angle(b1 - a1) - th_u)
                    s1 = float(np.linalg.norm(b1 - a1) / max(1e-6, l1))
                    d2 = _wrap(_angle(c1 - b1) - th_l)
                    s2 = float(np.linalg.norm(c1 - b1) / max(1e-6, l2))
                elif limb == "leg":
                    # feet go where the poser puts its feet (planted feet stay planted): two-bone IK on the drawn
                    # (foreshortened) lengths, the knee bending to the poser's side
                    dz = self._delta(fr, n_end)
                    if self.view in ("down", "up") and dz[1] < 0:
                        dz = np.array([dz[0], dz[1] * self.gain])
                    target = c0 + dz
                    l1 = float(np.linalg.norm(b0 - a0)) * s1
                    l2 = float(np.linalg.norm(c0 - b0)) * s2
                    knee_pole = _p(fr, n_mid) - (_p(fr, n_root) + _p(fr, n_end)) / 2
                    b1, c1 = _ik(a1, target, l1, l2, b1, knee_pole)
                    feet_dy.append(float(c1[1] - c0[1]))
                    d1 = _wrap(_angle(b1 - a1) - th_u)
                    s1 = float(np.linalg.norm(b1 - a1) / max(1e-6, np.linalg.norm(b0 - a0)))
                    d2 = _wrap(_angle(c1 - b1) - th_l)
                    s2 = float(np.linalg.norm(c1 - b1) / max(1e-6, np.linalg.norm(c0 - b0)))
                du = _d(fr, n_mid) * 0.5 + _d(fr, n_root) * 0.5
                dl = _d(fr, n_mid) * 0.5 + _d(fr, n_end) * 0.5
                if keyed:
                    du = dl = (1e3 - 1) if key[s][3] else chest_d + 0.2
                layers.append((du, f"{limb}_{s}_up", self.sprites[f"{limb}_{s}_up"].place(a0, a1, th_u, d1, s1)))
                layers.append((dl + 0.01, f"{limb}_{s}_lo", self.sprites[f"{limb}_{s}_lo"].place(b0, b1, th_l, d2, s2)))
                if limb == "arm" and f"weapon_{s}" in self.sprites:
                    tip_name = f"tip{side}"
                    dw, sw = self._seg(fr, n_end, tip_name)
                    wl = self.sprites[f"weapon_{s}"]
                    wy, wx = np.nonzero(wl.arr[..., 3])
                    # the grip is the blade's own pixel nearest the hand; it goes wherever the forearm carries it,
                    # so the hilt stays in the fist however far the blade turns
                    near = int(((wx + 0.5 - c0[0]) ** 2 + (wy + 0.5 - c0[1]) ** 2).argmin())
                    g0 = np.array([wx[near] + 0.5, wy[near] + 0.5])
                    g1 = _carry(g0, b0, b1, th_l, d2, s2)
                    far = int(((wx + 0.5 - g0[0]) ** 2 + (wy + 0.5 - g0[1]) ** 2).argmax())
                    t0 = np.array([wx[far] + 0.5, wy[far] + 0.5])
                    th_w = _angle(t0 - g0)
                    sw = float(np.clip(sw, 0.5, 1.15))
                    w_depth = _d(fr, tip_name) * 0.5 + _d(fr, n_end) * 0.5 + 0.02
                    if keyed:
                        a = math.radians(key[s][2])
                        dw = _wrap(_angle(np.array([-math.sin(a), math.cos(a)])) - th_w)
                        sw = 1.0
                        w_depth = 1e3 if key[s][3] else -1e3
                    w_img = wl.place(g0, g1, th_w, dw, sw, exact=True)
                    t1 = _carry(t0, g0, g1, th_w, dw, sw)
                    tips[s] = (tuple(g1), tuple(t1))
                    layers.append((w_depth, f"weapon_{s}", w_img))
                    if keyed:
                        for side_s, p1, p2, bulge in key["smears"]:
                            if side_s == s:
                                smears.append((s, *_crescent(hip0 + root_i + np.asarray(p1, float),
                                                             hip0 + root_i + np.asarray(p2, float), np.asarray(bulge, float))))

        out = np.zeros_like(self.image)
        is_weapon = np.zeros(out.shape[:2], bool)
        owner = np.full(out.shape[:2], "", dtype=object)
        for _, name, img in sorted(layers, key=lambda t: t[0]):
            m = img[..., 3] == 255
            limb = name.rsplit("_", 1)[0] if name.startswith(("leg_", "arm_")) else ""
            if limb:
                # a contour where this limb crosses a farther limb, so crossing legs and arms stay readable
                ring = np.zeros_like(m)
                ring[1:] |= m[:-1]; ring[:-1] |= m[1:]; ring[:, 1:] |= m[:, :-1]; ring[:, :-1] |= m[:, 1:]
                ring &= ~m
                other = np.array([o.startswith(("leg_", "arm_")) and not o.startswith(limb) for o in owner.ravel()]).reshape(m.shape)
                hit = ring & other & (out[..., 3] == 255)
                out[hit, :3] = self.outline
            out[m] = img[m]
            owner[m] = name
            is_weapon[m] = name.startswith("weapon_")
        out = fill_gaps(out)
        if state != "jump":
            # a lunge toward or away from the viewer moves the poser's feet up or down the screen with the body; in a
            # sprite that reads as hopping, so the lower foot is put back on the ground line
            # only when every foot is off the ground (a hop); a foot lower on the screen is a step toward the viewer
            fix = -int(round(max(feet_dy))) if feet_dy and max(feet_dy) < -0.5 else 0
            if fix:
                out = np.roll(out, fix, axis=0)
                if fix > 0:
                    out[:fix] = 0
                else:
                    out[fix:] = 0
                is_weapon = np.roll(is_weapon, fix, axis=0)
                tips = {k: ((g[0], g[1] + fix), (t[0], t[1] + fix)) for k, (g, t) in tips.items()}
        weapons = np.zeros_like(out)
        weapons[is_weapon] = out[is_weapon]
        lift = max(0.0, -float(root[1])) if state == "jump" else 0.0
        smears = [(sd, a, b, (pv[0], pv[1] + fix), r) for sd, a, b, pv, r in smears] if state != "jump" else smears
        return MotionFrame(image=out, weapons=weapons, tips=tips, lift=lift, smears=smears)

    def clip(self, state: str) -> list[MotionFrame]:
        frames = self.poses[state]
        out = []
        for f in range(len(frames)):
            prev = frames[f - 1] if len(frames) > 1 else None
            out.append(self.frame(state, f, prev))
        return out

    def all_frames(self) -> dict[str, list[MotionFrame]]:
        return {state: self.clip(state) for state, n in CLIPS if n}


def _down_angle(v: np.ndarray) -> float:
    """Degrees from straight down, clockwise on screen (the smear convention)."""
    return math.degrees(math.atan2(-v[0], v[1]))


def effects(rig: "MotionRig", fx, frames: dict[str, list[MotionFrame]]) -> None:
    """Draws the clip effects onto posed frames in place: blade smears on the attack (on the weapon layer too, so a
    split weapon carries its own smear), the cast ring, the harvest glint, the jump shadow and landing dust, the hurt
    flash. `fx` is a cutout `rig.Rig` of the same keyframe, whose effect painters are reused."""
    from .rig import Frame

    empty = Frame()
    att = frames.get("attack", [])
    for i, mf in enumerate(att):
        if mf.smears:
            for s, start, end, pivot, radius in mf.smears:
                before = mf.image.copy()
                front = rig.view == "down"          # seen from behind, the cut passes behind the body
                fx._fx_smear(mf.image, empty, s, start, end, pivot, radius, thick=2, over=front)
                new = np.any(mf.image != before, axis=-1)
                mf.weapons[new] = mf.image[new]
            continue
        prev = att[i - 1] if i else None
        if prev is None or any(m.smears for m in att):
            continue
        for s, (g1, t1) in mf.tips.items():
            if s not in prev.tips:
                continue
            g0, t0 = prev.tips[s]
            a0 = _down_angle(np.subtract(t0, g0))
            a1 = _down_angle(np.subtract(t1, g1))
            sweep = (a1 - a0 + 180) % 360 - 180
            if abs(sweep) < 35:
                continue
            radius = float(np.linalg.norm(np.subtract(t1, g1)))
            before = mf.image.copy()
            fx._fx_smear(mf.image, empty, s, a1 - sweep, a1 - 6 * np.sign(sweep), g1, radius, thick=2)
            new = np.any(mf.image != before, axis=-1)
            mf.weapons[new] = mf.image[new]
    for i, mf in enumerate(frames.get("cast", [])):
        if i:
            fx._fx_ring(mf.image, empty, i)
    for i, mf in enumerate(frames.get("harvest", [])):
        if i >= 2:
            fx._fx_glint(mf.image, empty, i - 2)
    jump = frames.get("jump", [])
    for i, mf in enumerate(jump):
        if mf.lift > 2:
            fx._fx_shadow(mf.image, empty, max(3, fx.an.core_half + 1))
        elif i == len(jump) - 1 and i:
            fx._fx_dust(mf.image, empty)
    hurt = frames.get("hurt", [])
    if hurt:
        # a hit flash: the whole figure (and its weapons) tinted toward a pale red; the palette snap keeps the colours
        from .imageops import outline_pixels

        mf = hurt[0]
        edge = outline_pixels(mf.image)
        for layer in (mf.image, mf.weapons):
            m = (layer[..., 3] == 255) & ~edge
            layer[m, :3] = (layer[m, :3] * 0.5 + np.array([255, 214, 214]) * 0.5).astype(np.uint8)


def joints_overlay(img: np.ndarray, j: dict, scale: int = 6) -> np.ndarray:
    """The keyframe with its skeleton drawn on (for checking a proposal)."""
    from PIL import Image, ImageDraw

    im = Image.fromarray(img).resize((img.shape[1] * scale, img.shape[0] * scale), Image.NEAREST)
    d = ImageDraw.Draw(im)
    for limb, key in (("leg", "legs"), ("arm", "arms")):
        for s, jj in j.get(key, {}).items():
            pts = [tuple(np.asarray(jj[n]) * scale) for n in CHAIN[limb]]
            colour = (255, 80, 80) if s == "l" else (80, 160, 255)
            d.line(pts, fill=colour, width=2)
            for p in pts:
                d.ellipse((p[0] - 4, p[1] - 4, p[0] + 4, p[1] + 4), outline=colour, width=2)
    for n in ("hip", "chest", "head"):
        p = np.asarray(j[n]) * scale
        d.ellipse((p[0] - 4, p[1] - 4, p[0] + 4, p[1] + 4), fill=(255, 255, 255))
    return np.asarray(im.convert("RGBA"))
