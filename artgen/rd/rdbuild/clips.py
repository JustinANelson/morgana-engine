"""The engine's 23-column clip layout, posed from one keyframe per direction.

Limbs only translate (whole-pixel moves never tear a drawing); weapons rotate about their grip with RotSprite and
leave a smear, which is where rotation reads well at 64 px. idle 2, walk 4, attack 4, cast 4, harvest 4, jump 3,
hurt 2.
"""

from __future__ import annotations

import numpy as np

from .rig import COLUMNS, FACING, Frame, Rig, Xf


def _raise(side: str, deg: float) -> float:
    """Rotation that swings something hanging on screen side l/r outward by deg (clockwise is positive)."""
    return deg if side == "l" else -deg


def frames_for(rig: Rig) -> list[Frame]:
    d = rig.direction
    fx, fy = FACING[d]
    side_view = d in ("left", "right")
    an = rig.an
    gr = {s: rig.grip(s) for s in "lr"}
    has = rig.layers.__contains__
    # the striking hand: the one on the facing side in profile, the screen-right one otherwise
    main = "l" if d == "left" else "r"
    off = "r" if main == "l" else "l"
    if not has(f"weapon_{main}") and has(f"weapon_{off}"):
        main, off = off, main
    upper = ("head", "torso", "arm_l", "arm_r", "weapon_l", "weapon_r", "accessory")
    F: list[Frame] = []

    def frame(dx=0, dy=0, upper_dy=0, acc=None, **parts) -> Frame:
        fr = Frame(body=Xf(dx, dy))
        if upper_dy:
            for p in upper:
                fr.parts[p] = Xf(dy=upper_dy)
        for k, v in parts.items():
            base = fr.parts.get(k, Xf())
            fr.parts[k] = Xf(v.dx + base.dx, v.dy + base.dy, v.rot, v.pivot)
        # a weapon follows its hand unless it was given its own transform
        for s in "lr":
            arm = fr.parts.get(f"arm_{s}")
            if arm is not None and f"weapon_{s}" not in parts:
                fr.parts[f"weapon_{s}"] = Xf(arm.dx, arm.dy)
        if acc is not None:
            fr.parts["accessory"] = acc
        return fr

    def blade(side: str, rot: float, dx=0, dy=0) -> Xf:
        return Xf(dx, dy, rot, gr[side])

    def smear(fr: Frame, side: str, start: float, end: float, dx=0, dy=0, thick=1) -> None:
        tip = rig.tip(side, Xf(rot=start, pivot=gr[side]))
        if tip is None:
            return
        g = gr[side]
        r = float(np.hypot(tip[0] - g[0], tip[1] - g[1]))
        # Rig._fx_smear measures angles from straight down, clockwise positive
        a0 = float(np.degrees(np.arctan2(-(tip[0] - g[0]), tip[1] - g[1])))
        fr.effects.append(("smear", dict(side=side, start=a0, end=a0 + (end - start), pivot=(g[0] + dx, g[1] + dy),
                                         radius=r, thick=thick)))

    # ---------------------------------------------------------------- idle (2): breathe; the scarf settles a frame late
    F.append(frame())
    F.append(frame(upper_dy=1, acc=Xf(0, 0)))

    # ---------------------------------------------------------------- walk (4): contact, passing, contact, passing
    for ph in (1, 0, -1, 0):
        parts = {}
        if ph:
            lifted, planted = ("l", "r") if ph > 0 else ("r", "l")
            step = fx if side_view else 0
            swing = 0 if side_view else (1 if fy >= 0 else -1)
            parts[f"leg_{lifted}"] = Xf(step, -2)
            parts[f"leg_{planted}"] = Xf(-step, 0)
            parts[f"arm_{lifted}"] = Xf(-step, swing)
            parts[f"arm_{planted}"] = Xf(step, -swing)
        F.append(frame(dy=-1 if ph == 0 else 0, acc=Xf(-fx if ph == 0 else 0, 1 if ph == 0 else 0), **parts))

    # ---------------------------------------------------------------- attack (4): windup, strike, second cut, recover
    style = rig.attack
    if side_view:
        fwd = 1 if d == "right" else -1
        wind, strike, follow = -80 * fwd, 70 * fwd, 100 * fwd
    else:
        wind, strike, follow = _raise(main, 120), _raise(main, -30), _raise(main, -60)
    if style == "thrust":
        wind, strike, follow = wind * 0.3, strike * 0.3, strike * 0.3
    F.append(frame(dx=-fx, dy=-fy, **{f"arm_{main}": Xf(-fx, -1), f"weapon_{main}": blade(main, wind, -fx, -1)}))
    fr = frame(dx=2 * fx, dy=2 * fy, **{f"arm_{main}": Xf(fx, fy), f"weapon_{main}": blade(main, strike, fx, fy)})
    if style != "thrust":
        smear(fr, main, wind, strike, fx, fy, thick=2)
    F.append(fr)
    if style == "twin" and has(f"weapon_{off}"):
        o_wind = -wind if not side_view else wind
        o_strike = -strike if not side_view else follow
        fr = frame(dx=2 * fx, dy=2 * fy, **{f"arm_{main}": Xf(fx, fy), f"weapon_{main}": blade(main, follow, fx, fy),
                                            f"arm_{off}": Xf(fx, fy), f"weapon_{off}": blade(off, o_strike, fx, fy)})
        smear(fr, off, o_wind, o_strike, fx, fy)
        F.append(fr)
    else:
        fr = frame(dx=fx, dy=fy, **{f"arm_{main}": Xf(fx, fy), f"weapon_{main}": blade(main, follow, fx, fy)})
        if style != "thrust":
            smear(fr, main, strike, follow, fx, fy)
        F.append(fr)
    F.append(frame(dx=fx, dy=fy))

    # ---------------------------------------------------------------- cast (4): gather, channel, release, settle
    for k, (lift, tilt, dy) in enumerate(((0, 15, 0), (1, 40, -1), (2, 60, -2), (0, 10, 0))):
        parts = {}
        for s in "lr":
            parts[f"arm_{s}"] = Xf(0, -lift)
            if has(f"weapon_{s}"):
                parts[f"weapon_{s}"] = blade(s, _raise(s, tilt) if not side_view else -tilt * fx, 0, -lift)
        fr = frame(dy=dy, upper_dy=1 if k == 0 else 0, **parts)
        fr.effects.append(("ring", dict(phase=k)))
        F.append(fr)

    # ---------------------------------------------------------------- harvest (4): kneel, reach, pull, stand
    F.append(frame(upper_dy=2))
    fr = frame(upper_dy=3, **{f"arm_{main}": Xf(fx, 1 + max(fy, 0))})
    fr.effects.append(("glint", dict(phase=0)))
    F.append(fr)
    fr = frame(upper_dy=1, **{f"arm_{main}": Xf(0, -1)})
    fr.effects.append(("glint", dict(phase=1)))
    F.append(fr)
    F.append(frame())

    # ---------------------------------------------------------------- jump (3): crouch, air with legs tucked, land
    F.append(frame(upper_dy=2))
    fr = frame(dy=-7, leg_l=Xf(0, -2), leg_r=Xf(0, -1))
    fr.effects.append(("shadow", dict(rx=an.core_half + 2)))
    F.append(fr)
    fr = frame(upper_dy=1)
    fr.effects.append(("dust", {}))
    F.append(fr)

    # ---------------------------------------------------------------- hurt (2): knocked back with a rim flash
    fr = frame(dx=-2 * fx, dy=-2 * fy if fy else -1,
               **{f"weapon_{main}": blade(main, _raise(main, 25) if not side_view else 20 * fx)})
    fr.effects.append(("flash", dict(colour=(255, 214, 214))))
    F.append(fr)
    F.append(frame(dx=-fx, dy=-fy if fy else 0))

    assert len(F) == COLUMNS, len(F)
    return F
