"""Paperdoll layers: worn gear drawn onto a character's body sheet, as a sheet of its own.

A paperdoll layer in the engine is a sheet in the same layout as the body it is drawn over (rows down, left, right,
up; columns from `sprites.stateFrames`), transparent except for the gear. This draws the gear on the body's idle frame
in each direction by inpainting only the slot (the head for a helmet), keeps the pixels that changed as the layer, and
carries the layer to every other frame of the row by finding where that part of the body moved to. Frames where it
cannot be found (a crouch redraws the whole figure) get the gear drawn on them directly. The front is drawn first; the
other directions are drawn beside it as context ("two views of the same adventurer, wearing the same helmet"), so the
gear stays the same piece all the way round. The body may be a turnaround run or any sheet in the engine's layout.
"""
from __future__ import annotations

import datetime as _dt
import json
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image

from . import ops, palettes, score, sheets, studio, turnaround as ta

# the part of the figure's height each slot may change: (top, bottom) as shares of the figure's height from its top,
# and how far past the body's outline (px) the gear may reach. Headgear is moved with the head (it keeps its shape);
# clothing (MATERIAL_SLOTS) follows the body's colours, since arms and legs move in every pose. Torso and legs were
# checked on the model (a red tabard, a grey mail shirt and steel greaves on the roguelike hero); feet and back use
# the same method but have not been, so they are still flagged experimental.
SLOTS = {
    "head": (-0.1, 0.34, 3),    # a helmet may rise above the hair
    "torso": (0.3, 0.64, 2),    # from the neck: at 0.2 a big-headed figure's chin was redrawn with the shirt
    "legs": (0.55, 0.9, 2),
    "feet": (0.8, 1.0, 2),
    "back": (0.12, 0.85, 4),    # a cape or a pack
}
CHANGED = 40        # summed RGB difference above which a pixel counts as changed (the gear)
MIN_GEAR = 12       # changed pixels below which a candidate drew no gear
MATCH_LIMIT = 0.15  # share of the slot's body pixels that may differ when the idle slot is found in another frame
FALLBACK_LIMIT = 0.5  # a frame whose drawn gear is unlike the idle's gets the idle's moved here, if found this well
SAME_COLOUR = 0.04  # OKLab distance under which two colours count as the same
OWN_COLOUR = 0.1    # for clothing, a gear colour must be at least this far from the clothing it lies on: the model
                    # redraws the tunic it covers in new shades of tan, which at SAME_COLOUR counted as gear (the rest
                    # of the body only needs SAME_COLOUR: a red tabard is close to chestnut hair)
CORE_SHARE = (0.6, 1.6)  # drawn gear needs this share of the idle gear's own-colour pixels (the colours the body
                    # does not have: a helmet's steel); redrawn hair, or a headband for a helmet, has far fewer, and
                    # sleeves the idle frame does not show, far more
EXPERIMENTAL_SLOTS = {"feet", "back"}
# Clothing slots follow the body's colours rather than its shape: arms and legs move in every pose, but a turnaround
# keeps one set of colours in every frame (strides are mapped onto the idle colours). The idle frame shows which body
# colours the gear covered (the tunic's) and what it turned them into; every other frame gets the same change wherever
# those colours are, so a mail shirt follows the sleeves through an attack. (Moving the drawn layer, or drawing the
# gear frame by frame, left it missing on cast and harvest frames and gave some side frames sleeves.) A pose whose
# position the idle slot cannot be found in also has its clothing pixels redrawn in a tight mask beside the geared
# idle, kept only when the drawing adds about as many gear-coloured pixels as the idle gear has (for its size); gear
# too close in colour to the clothing it covers (grey mail on a grey tunic) cannot be checked that way and keeps the
# colour transfer.
MATERIAL_SLOTS = {"torso", "legs", "feet", "back"}
COVERED = 0.5       # a body colour counts as covered when the gear changed at least this share of its slot pixels
IN_SLOT = 0.5       # ... and at least this share of all its pixels on the figure lie in the slot (a cape's green,
                    # whose edges the gear touched, runs far below a shirt)
ABOVE = 0.1         # ... and at most this share of its pixels lies above the slot (hair and skin, which the gear's
                    # drawing touched at the neck, would otherwise be painted on every action frame's face)
NEAR_COLOUR = 0.06  # OKLab distance within which another frame's colour is read as an idle colour (action frames are
                    # drawn freely, with shades of their own)
SHADE = 0.09        # a pose's redrawn gear counts pixels this close to the idle gear's colours: each drawing picks
                    # its own shade of red, and at SAME_COLOUR every good tabard on a casting frame was rejected
CLOTH_SHARE = 0.3   # a pose's redrawn clothing needs this share of the gear pixels expected for its size (the tight
                    # mask takes in sleeves a tabard leaves bare: good tabards scored 0.3-0.6, plain redraws ~0)
REDRAW_TRIES = 2    # seeds tried for a pose's gear before the colour transfer is kept
MASK_COLOUR = 0.1   # the same, for the tight mask a pose's gear is redrawn in (side action frames light the tunic)
SEARCH = (6, 12)    # how far (x, y) the slot is searched for in another frame: jumps lift it, crouches lower it
ROW_LABEL = {"down": "front", "left": "left", "right": "right", "up": "back"}


def slot_mask(cell: np.ndarray, slot: str) -> np.ndarray:
    """Where the gear for `slot` may be drawn on a body cell: the slot's rows, as wide as the body there plus a
    margin. Bool array of the cell's shape."""
    top, bottom, pad = SLOTS[slot]
    h, w = cell.shape[:2]
    m = np.zeros((h, w), bool)
    b = ops.bbox(cell)
    if b is None:
        return m
    x0, y0, x1, y1 = b
    fh = y1 - y0
    r0, r1 = max(0, y0 + int(round(fh * top))), min(h, y0 + int(round(fh * bottom)))
    if r1 <= r0:
        return m
    rows = ops.opaque(cell)[max(r0, y0):max(r0, y0) + max(1, r1 - max(r0, y0))]
    cols = np.nonzero(rows.any(axis=0))[0]
    if not len(cols):
        return m
    m[max(0, r0 - pad):min(h, r1 + (pad if bottom < 1 else 0)), max(0, cols[0] - pad):min(w, cols[-1] + pad + 1)] = True
    return m


def gear_layer(drawn: np.ndarray, body: np.ndarray, mask: np.ndarray) -> np.ndarray:
    """The pixels inside `mask` where `drawn` differs from `body`: the gear, as a transparent layer."""
    d = np.abs(drawn[..., :3].astype(int) - body[..., :3].astype(int)).sum(axis=2)
    new = ops.opaque(drawn) & (~ops.opaque(body) | (d > CHANGED)) & mask
    out = np.zeros_like(drawn)
    out[new] = drawn[new]
    out[new, 3] = 255
    return out


def find_shift(ref: np.ndarray, region: np.ndarray, cell: np.ndarray) -> tuple[int, int, float]:
    """Where the body pixels of `ref` inside `region` are in `cell`: the (dx, dy) shift with the fewest mismatched
    pixels, and that share."""
    ys, xs = np.nonzero(region & ops.opaque(ref))
    if not len(ys):
        return 0, 0, 1.0
    h, w = cell.shape[:2]
    want = ref[ys, xs, :3].astype(int)
    best = (0, 0, 1.0)
    for dy in range(-SEARCH[1], SEARCH[1] + 1):
        for dx in range(-SEARCH[0], SEARCH[0] + 1):
            ty, tx = ys + dy, xs + dx
            inside = (ty >= 0) & (ty < h) & (tx >= 0) & (tx < w)
            bad = np.ones(len(ys), bool)
            ty2, tx2 = ty[inside], tx[inside]
            got = cell[ty2, tx2]
            ok = (got[:, 3] >= 128) & (np.abs(got[:, :3].astype(int) - want[inside]).sum(axis=1) <= CHANGED)
            bad[np.nonzero(inside)[0][ok]] = False
            share = float(bad.mean())
            if share < best[2] - 1e-9 or (abs(share - best[2]) < 1e-9 and abs(dx) + abs(dy) < abs(best[0]) + abs(best[1])):
                best = (dx, dy, share)
    return best


def gear_colours(layer: np.ndarray, body: np.ndarray, under: Optional[set] = None,
                 rows: Optional[tuple[int, int]] = None) -> np.ndarray:
    """The layer's colours that the body does not have (the gear's own: a helmet's steel), [K, 3]; with `under` (the
    clothing colours the gear lies on), also at least OWN_COLOUR from those. With `rows` (the slot's band) the body's
    colours there do not count, only `under` does: steel greaves over brown trousers are their own colour even if a
    knife held at the hip is steel too."""
    cols = np.unique(layer[layer[..., 3] > 0][:, :3], axis=0)
    if rows is not None:
        body = body.copy()
        body[max(0, rows[0]):rows[1]] = 0
    have = np.unique(body[ops.opaque(body)][:, :3], axis=0)
    if not len(cols) or not len(have):
        return cols
    _, d = palettes.nearest(cols, have)
    cols = cols[d > SAME_COLOUR]
    if under and len(cols):
        _, d = palettes.nearest(cols, np.array(sorted(under), np.uint8))
        cols = cols[d > OWN_COLOUR]
    return cols


def core_pixels(layer: np.ndarray, colours: np.ndarray, tol=SAME_COLOUR) -> int:
    """How many of the layer's pixels have one of `colours` (or one within `tol` of it: a distance, or one per
    colour)."""
    px = layer[layer[..., 3] > 0][:, :3]
    if not len(px) or not len(colours):
        return 0
    idx, d = palettes.nearest(px, colours)
    limit = np.asarray(tol)[idx] if np.ndim(tol) else tol
    return int((d <= limit).sum())


def _key(rgb) -> tuple:
    return int(rgb[0]), int(rgb[1]), int(rgb[2])


def material(layer: np.ndarray, body: np.ndarray, region: np.ndarray) -> tuple[set, dict, set]:
    """What the gear on an idle frame did to the body's colours: the covered colours, for each (colour, pixel
    parity) and each colour alone the gear colour it most often became (parity keeps a mail or checked texture), and
    the touched colours: the clothing the gear lies on at all (a tabard covers the chest of a tunic whose sleeves
    stay, so the tunic is touched but not covered). Head colours and colours mostly outside the slot are in neither."""
    total: dict = {}
    for px in body[ops.opaque(body)]:
        k = _key(px)
        total[k] = total.get(k, 0) + 1
    above: dict = {}
    rr = np.nonzero(region.any(axis=1))[0]
    if len(rr):
        for px in body[:rr[0]][ops.opaque(body[:rr[0]])]:
            k = _key(px)
            above[k] = above.get(k, 0) + 1
    on = region & ops.opaque(body)
    gear = layer[..., 3] > 0
    count: dict = {}
    hits: dict = {}
    votes: dict = {}
    ys, xs = np.nonzero(on)
    for y, x in zip(ys, xs):
        k = _key(body[y, x])
        count[k] = count.get(k, 0) + 1
        if gear[y, x]:
            hits[k] = hits.get(k, 0) + 1
            g = _key(layer[y, x])
            for kk in (k + ((x + y) % 2,), k):
                votes.setdefault(kk, {})
                votes[kk][g] = votes[kk].get(g, 0) + 1
    clothing = {k for k, n in count.items() if n >= IN_SLOT * total[k] and above.get(k, 0) <= ABOVE * total[k]}
    touched = {k for k in clothing if hits.get(k, 0) >= 3}
    covered = {k for k in touched if hits[k] >= COVERED * count[k]}
    table = {kk: max(v.items(), key=lambda it: it[1])[0] for kk, v in votes.items() if kk[:3] in covered}
    return covered, table, touched


def clean(layer: np.ndarray, body: np.ndarray, covered: set, own: np.ndarray) -> np.ndarray:
    """An idle clothing layer without the re-shading the model did around the gear (the face, hair and cape edges in
    the slot): only pixels over a covered body colour, or in one of the gear's own colours (mail sleeves over a
    tunic whose chest stayed leather)."""
    out = np.zeros_like(layer)
    ys, xs = np.nonzero(layer[..., 3] > 0)
    for y, x in zip(ys, xs):
        keep = body[y, x, 3] >= 128 and _key(body[y, x]) in covered
        if not keep and len(own):
            keep = palettes.nearest(layer[y, x, :3][None], own)[1][0] <= SAME_COLOUR
        if keep:
            out[y, x] = layer[y, x]
    return out


def as_idle(target: np.ndarray, idle: np.ndarray, tol: float = NEAR_COLOUR) -> dict:
    """Each of the target's colours -> the idle frame's colour it stands for (the nearest, within `tol`)."""
    tc = np.unique(target[ops.opaque(target)][:, :3], axis=0)
    ic = np.unique(idle[ops.opaque(idle)][:, :3], axis=0)
    if not len(tc) or not len(ic):
        return {}
    idx, d = palettes.nearest(tc, ic)
    return {_key(t): _key(ic[i]) for t, i, dd in zip(tc, idx, d) if dd <= tol}


def covered_mask(target: np.ndarray, idle: np.ndarray, covered: set, rows: tuple[int, int]) -> np.ndarray:
    """The target's pixels within `rows` that stand for a covered idle colour (the shirt in this pose), grown by 1 px."""
    names = as_idle(target, idle, MASK_COLOUR)
    h, w = target.shape[:2]
    m = np.zeros((h, w), bool)
    for y in range(max(0, rows[0]), min(h, rows[1])):
        for x in range(w):
            if target[y, x, 3] >= 128 and names.get(_key(target[y, x])) in covered:
                m[y, x] = True
    g = m.copy()
    g[1:] |= m[:-1]
    g[:-1] |= m[1:]
    g[:, 1:] |= m[:, :-1]
    g[:, :-1] |= m[:, 1:]
    return g & ops.opaque(target)


NEAR = 2            # px around the same place on the idle frame searched for a pixel of the same body colour


def dress(target: np.ndarray, covered: set, table: dict, rows: tuple[int, int],
          moved: Optional[np.ndarray] = None, idle: Optional[np.ndarray] = None,
          idle_layer: Optional[np.ndarray] = None, base: int = 0, dx: int = 0,
          touched: Optional[set] = None, own: Optional[np.ndarray] = None) -> np.ndarray:
    """The gear on another frame: each pixel within `rows` whose colour stands for a covered idle colour becomes what
    the idle frame made of it: the moved idle layer's pixel where the slot lined up, else the idle layer's pixel at the
    same place (`base` rows lower for a jump, `dx` across for a figure that moved sideways) if the idle body had that
    colour there or within NEAR px (the drawn pattern and its shading), else the colour table. A `touched` colour
    the gear only partly covered (trousers under greaves that stop at the knee) takes only a nearby idle pixel in one
    of the gear's `own` colours (the steel, not the model's re-shading of a cape or an outline). With `moved`, its
    pixels over empty space (a pauldron) are kept too."""
    h, w = target.shape[:2]
    out = np.zeros_like(target)
    r0, r1 = max(0, rows[0]), min(h, rows[1])
    names = as_idle(target, idle) if idle is not None else {}
    owned: set = set()
    if touched and own is not None and len(own) and idle_layer is not None:
        cols = np.unique(idle_layer[idle_layer[..., 3] > 0][:, :3], axis=0)
        if len(cols):
            owned = {_key(c) for c, d in zip(cols, palettes.nearest(cols, own)[1]) if d <= SHADE}
    for y in range(r0, r1):
        for x in range(w):
            px = target[y, x]
            if px[3] < 128:
                if moved is not None and moved[y, x, 3] > 0:
                    out[y, x] = moved[y, x]
                continue
            k = names.get(_key(px), _key(px))
            partly = k not in covered
            if partly and (not owned or k not in touched):
                continue
            if moved is not None and moved[y, x, 3] > 0:
                out[y, x] = moved[y, x]
                continue
            iy, ix = y - base, x - dx
            if idle is not None:
                hit = None
                for d in range(NEAR + 1):
                    for yy in range(iy - d, iy + d + 1):
                        for xx in range(ix - d, ix + d + 1):
                            if max(abs(yy - iy), abs(xx - ix)) != d or not (0 <= yy < h and 0 <= xx < w):
                                continue
                            if idle_layer[yy, xx, 3] > 0 and _key(idle[yy, xx]) == k and \
                                    (not partly or _key(idle_layer[yy, xx]) in owned):
                                hit = idle_layer[yy, xx]
                                break
                        if hit is not None:
                            break
                    if hit is not None:
                        break
                if hit is not None:
                    out[y, x] = hit
                    continue
            if partly:
                continue
            g = table.get(k + ((x + y) % 2,)) or table.get(k)
            if g is not None:
                out[y, x] = (*g, 255)
    return out


def region_rows_centre(cell: np.ndarray, r0: int, r1: int) -> int:
    """The middle column of the body's pixels in rows r0..r1 (the torso's centre, ignoring a raised weapon)."""
    rows = ops.opaque(cell)[max(0, r0):max(0, r1)]
    xs = np.nonzero(rows.any(axis=0))[0]
    return int(round((xs[0] + xs[-1]) / 2)) if len(xs) else cell.shape[1] // 2


def shift(layer: np.ndarray, dx: int, dy: int) -> np.ndarray:
    out = np.zeros_like(layer)
    h, w = layer.shape[:2]
    ys, xs = np.nonzero(layer[..., 3] > 0)
    ty, tx = ys + dy, xs + dx
    keep = (ty >= 0) & (ty < h) & (tx >= 0) & (tx < w)
    out[ty[keep], tx[keep]] = layer[ys[keep], xs[keep]]
    return out


def _canvas(cell: np.ndarray, left: Optional[np.ndarray] = None) -> tuple[np.ndarray, tuple[int, int]]:
    """A 64 x 64 canvas: the cell centred (alone) or in the right half beside `left`, feet 4 px above the bottom.
    Returns the canvas and the cell's (x, y) on it."""
    h, w = cell.shape[:2]
    c = np.zeros((64, 64, 4), np.uint8)
    y = max(0, 60 - h)
    if left is None:
        x = (64 - w) // 2
    else:
        x = ta.HALF + (ta.HALF - w) // 2
        c[y:y + h, (ta.HALF - w) // 2:(ta.HALF - w) // 2 + w] = left
    c[y:y + h, x:x + w] = cell
    return c, (x, y)


def _single_caption(subject: str, look: str, style: str, item: str) -> str:
    return " ".join([f"A {subject} seen from the front, standing straight and facing the viewer, about two thirds of "
                     f"the height of the frame, wearing {item}.", look.strip(), f"The {subject} wears {item}.",
                     "The figure stands in the middle of the frame. The view is a straight front view.",
                     "The whole figure is visible with a clear margin on every side and nothing cut off.",
                     "The background is transparent.", (style or ta.DEFAULT_STYLE).strip()])


def _draw(engine, caption, canvas, mask, xy, cell_shape, seed, kw, n):
    """n inpaintings of the canvas; returns [(drawn cell, metrics)] in the order drawn."""
    x, y = xy
    h, w = cell_shape
    outs, _ = engine.draw(caption, n=n, seed=seed, source=Image.fromarray(canvas, "RGBA"), strength=1.0,
                          mask=Image.fromarray(mask.astype(np.uint8) * 255, "L"), **kw)
    res = []
    for o in outs:
        a = np.asarray(o, np.uint8)
        res.append((a[y:y + h, x:x + w].copy(), score.measure(a, transparent=True)))
    return res


def paperdoll_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """req: name, body (a turnaround ref name/NNN or a PNG body sheet in the engine layout), slot (head, torso, legs,
    feet, back), item (the gear as a phrase: "a round steel helmet with a riveted brim and a short nose guard"),
    subject / look / style (default: the turnaround's), cell / frames / game (default: the turnaround's), n, seed,
    palette."""
    slot = req.get("slot")
    if slot not in SLOTS:
        raise ValueError(f"slot must be one of {', '.join(SLOTS)} (weapons, shields and gloves are not drawn yet)")
    item = (req.get("item") or "").strip()
    if len(item.split()) < 3:
        raise ValueError("item too short: describe the gear, e.g. 'a round steel helmet with a riveted brim'")
    body_ref = req.get("body")
    if not body_ref:
        raise ValueError("paperdoll needs 'body': a turnaround run (name/NNN) or a body sheet PNG")
    meta_src: dict = {}
    p = Path(str(body_ref))
    if p.suffix.lower() == ".png" and p.exists():
        sheet = ops.load(p)
    else:
        ref = str(body_ref) if "#" in str(body_ref) else f"{body_ref}#0"
        _, meta_src = studio.resolve_ref(ref, root)
        if meta_src.get("kind") != "turnaround":
            raise ValueError(f"{body_ref} is not a turnaround run: pass its engine sheet PNG instead")
        sheet = ops.load(Path(meta_src["engine_sheet"]))
    st = meta_src.get("settings", {})
    cell = req.get("cell") or st.get("cell")
    frames = req.get("frames") or st.get("frames")
    if not cell or not frames:
        gc, gf = ta.game_profile(req.get("game") or st.get("game"))
        cell, frames = cell or gc, frames or gf
    if not cell:
        raise ValueError("the cell size is unknown: pass game, or cell [w, h] and frames")
    cw, ch = int(cell[0]), int(cell[1])
    if sheet.shape[0] != 4 * ch or sheet.shape[1] % cw:
        raise ValueError(f"the body sheet is {sheet.shape[1]} x {sheet.shape[0]}, not 4 rows of {cw} x {ch} cells")
    if cw > ta.HALF or ch > 60:
        raise ValueError(f"cells up to {ta.HALF} x 60 px only (this one is {cw} x {ch})")
    cols = sheet.shape[1] // cw
    states = [st_ for st_, c in ta.layout(frames) for _ in range(c)] if frames else ["idle"] * cols
    states = (states + ["idle"] * cols)[:cols]
    subject = req.get("subject") or meta_src.get("subject") or "character"
    look = req.get("look") or meta_src.get("look") or ""
    style = req.get("style") or meta_src.get("style") or ""
    name = req.get("name") or "gear"
    n = int(req.get("n", 6))
    if not 1 <= n <= 16:
        raise ValueError("n must be 1..16")
    pal = palettes.resolve(req["palette"], req.get("game")) if req.get("palette") else None
    seed = int(req["seed"]) if req.get("seed") is not None else int(np.random.randint(0, 2**31 - 1 - 100000))
    kw = dict(transparent=True, palette=pal, steps=int(req.get("steps", 16)), guidance=float(req.get("guidance", 4.0)))
    run = studio.new_run_dir(name, root)
    look_gear = f"{look.strip()} The {subject} wears {item}.".strip()

    def cell_at(r, c):
        return sheet[r * ch:(r + 1) * ch, c * cw:(c + 1) * cw]

    def pick_best(step, res, body, mask, like=None, prefer=None, fullest=False):
        """The candidate with gear and the best score (with `like`, (colours, pixels): the idle gear's own colours
        and how many pixels have them, the candidate whose gear has most of them, None if none has enough); writes
        the step's contact sheet."""
        scored = []
        for i, (drawn, m) in enumerate(res):
            layer = gear_layer(drawn, body, mask)
            px = int((layer[..., 3] > 0).sum())
            total = m["score"] - (1000 if px < MIN_GEAR else 0)
            if fullest:   # clothing: the candidate whose gear covers most of the slot in colours of its own
                body_px = max(1, int((mask & ops.opaque(body)).sum()))
                total += 100 * core_pixels(layer, gear_colours(layer, body)) / body_px
            if prefer is not None:
                total += 100 * min(core_pixels(layer, prefer[0]) / max(1, prefer[1]), 1.0)
            if like is not None:
                # the gear-coloured pixels the drawing added in the slot: a plain grey tunic already has some pixels
                # the colour of grey mail, so counting the drawing alone let plain redraws through
                tol = like[2] if len(like) > 2 else SAME_COLOUR
                inside = mask[..., None]
                added = core_pixels(np.where(inside, drawn, 0), like[0], tol) - \
                    core_pixels(np.where(inside, body, 0), like[0], tol)
                share = added / max(1, like[1])
                low = CLOTH_SHARE if len(like) > 2 else CORE_SHARE[0]
                total += 100 * min(share, 1.0) - (1000 if not low <= share <= CORE_SHARE[1] else 0)
            scored.append((total, i, drawn, layer, px))
        sheets.contact_sheet([s[2] for s in scored], [f"{s[0]:.0f} {s[4]}px" for s in scored], scale=4,
                             title=f"{name}/{run.name} {step}").save(run / f"{step}_sheet.png")
        best = max(scored, key=lambda s: s[0])
        log[step] = {"chosen": best[1], "gear_px": best[4], "score": round(best[0], 1)}
        if best[0] < -500:
            log[step]["rejected"] = True
            return best[2], None
        return best[2], best[3]

    log: dict = {}
    layers = {r: [np.zeros((ch, cw, 4), np.uint8) for _ in range(cols)] for r in ta.ROWS}
    gear_idle: dict[str, np.ndarray] = {}
    # 1. the front idle frame alone
    body = cell_at(0, 0)
    mask = slot_mask(body, slot)
    canvas, xy = _canvas(body)
    cm = np.zeros((64, 64), bool)
    cm[xy[1]:xy[1] + ch, xy[0]:xy[0] + cw] = mask
    drawn, layers["down"][0] = pick_best("down", _draw(engine, _single_caption(subject, look, style, item), canvas, cm,
                                                        xy, (ch, cw), seed, kw, n), body, mask,
                                         fullest=slot in MATERIAL_SLOTS)
    gear_idle["down"] = drawn
    if not (layers["down"][0][..., 3] > 0).sum() >= MIN_GEAR:
        raise ValueError(f"no candidate drew the {slot} gear on the front view: describe it more plainly or try "
                         "another seed")

    # 2. the other directions beside the geared front (left mirrors right when the body's rows are mirrors)
    def beside(row_view, pose, body, left, step, sd, like=None, prefer=None, mask=None, left_view="front"):
        mask = slot_mask(body, slot) if mask is None else mask
        canvas, xy = _canvas(body, left)
        cm = np.zeros((64, 64), bool)
        cm[xy[1]:xy[1] + ch, xy[0]:xy[0] + cw] = mask
        cap = ta.caption(subject, look_gear, style, left_view, row_view, right_pose=pose)
        return pick_best(step, _draw(engine, cap, canvas, cm, xy, (ch, cw), sd, kw, n), body, mask, like, prefer)

    front_own = gear_colours(layers["down"][0], cell_at(0, 0))
    prefer = (front_own, core_pixels(layers["down"][0], front_own))   # the side shows less of it: a bonus, not a rule
    for k, (row, view) in enumerate([("right", "right"), ("up", "back")]):
        r = ta.ROWS.index(row)
        gear_idle[row], layers[row][0] = beside(view, None, cell_at(r, 0), gear_idle["down"], row, seed + 100 * (k + 1),
                                                prefer=prefer)
    mirrored = all(np.array_equal(cell_at(1, c), cell_at(2, c)[:, ::-1]) for c in range(cols))
    if not mirrored:
        gear_idle["left"], layers["left"][0] = beside("right", "stands in the same side view facing left",
                                                      cell_at(1, 0), gear_idle["down"], "left", seed + 300,
                                                      prefer=prefer)

    # 3. every other frame of each row: the idle slot found and the layer moved there, else drawn on that frame
    report: dict[str, list] = {}
    front_strict = np.zeros((0, 3), np.uint8)
    for r, row in enumerate(ta.ROWS):
        if row == "left" and mirrored:
            continue
        idle = cell_at(r, 0)
        region = slot_mask(idle, slot)
        own = gear_colours(layers[row][0], idle)
        like = (own, core_pixels(layers[row][0], own))
        report[row] = ["idle"]
        if slot in MATERIAL_SLOTS:
            covered, table, touched = material(layers[row][0], idle, region)
            rr = np.nonzero(region.any(axis=1))[0]
            ib = ops.bbox(idle)
            idle_cov = int(covered_mask(idle, idle, touched, (rr[0], rr[-1] + 1)).sum())
            strict = gear_colours(layers[row][0], idle, touched, (rr[0], rr[-1] + 1))
            like = (strict, core_pixels(layers[row][0], strict))
            if row == "down":
                front_strict = strict
            elif row != "up" and like[1] < MIN_GEAR and len(front_strict):
                # the same piece seen from the side shows little steel apart from the knife: check it by the front's
                # own colours (the side greaves had 6 px of their own, too few to tell a drawing from a plain one).
                # Not from the back, where a cape hides most of it and redraws in its mask took the cape away
                seen = core_pixels(layers[row][0], front_strict, SHADE)
                if seen >= MIN_GEAR:
                    strict, like = front_strict, (front_strict, seen)
            # a pose's gear can be checked only when the idle gear has pixels in colours clearly apart from the
            # clothing it covers (a red tabard: 75; grey mail on a grey tunic: 1, which a redrawn tunic or a knife
            # matches as well), else the colour transfer stays (a colour-gap threshold sat right on the tabard's)
            verifiable = like[1] >= MIN_GEAR
            for c in range(1, cols):
                target = cell_at(r, c)
                tb = ops.bbox(target)
                if tb is None:
                    report[row].append("empty")
                    continue
                if np.array_equal(target, idle):
                    layers[row][c] = layers[row][0].copy()
                    report[row].append("same")
                    continue
                dx, dy, miss = find_shift(idle, region, target)
                moved = shift(layers[row][0], dx, dy) if miss <= MATCH_LIMIT else None
                base = tb[3] - ib[3]          # the feet: a jump lifts the whole band, a crouch keeps its bottom
                tr, ir = region_rows_centre(target, rr[0] + base, rr[-1] + 1 + base), \
                    region_rows_centre(idle, rr[0], rr[-1] + 1)
                band = (rr[0] + base, rr[-1] + 1 + base)
                layers[row][c] = dress(target, covered, table, band, moved, idle, layers[row][0], base, tr - ir,
                                       touched, strict)
                if moved is not None:
                    report[row].append(f"material, moved {dx},{dy}")
                    continue
                # a pose: redraw just its shirt pixels beside the geared idle, kept if it has as much of the gear's
                # own colours for its size as the idle frame; else the colour transfer stays
                tight = covered_mask(target, idle, touched, band)
                if tight.sum() < MIN_GEAR or not like[1] or not idle_cov or not verifiable:
                    report[row].append("material")
                    continue
                view = ta.ROW_VIEW[row]
                vp = ta.VIEW_PHRASE.get(view, "")
                pose = ta.ACTION_POSES[states[c]].format(vp=vp) if states[c] in ta.ACTION_POSES else None
                want = (like[0], core_pixels(layers[row][0], like[0], SHADE) * tight.sum() / idle_cov, SHADE)
                drawn = None
                for attempt in range(REDRAW_TRIES):   # a second seed rescues most poses the first missed
                    _, drawn = beside(view, pose, target, gear_idle[row], f"{row}_{c:02d}" + "_b" * attempt,
                                      seed + 1000 + 50 * r + c + 7919 * attempt, like=want, mask=tight,
                                      left_view=view)
                    if drawn is not None:
                        break
                if drawn is not None:
                    layers[row][c] = drawn
                    report[row].append("material, drawn")
                else:
                    report[row].append("material")
            log[f"{row}_material"] = {"covered_colours": len(covered), "touched_colours": len(touched),
                                      "poses_redrawn": verifiable}
            continue
        for c in range(1, cols):
            target = cell_at(r, c)
            if ops.bbox(target) is None:
                report[row].append("empty")
                continue
            if np.array_equal(target, idle):
                layers[row][c] = layers[row][0].copy()
                report[row].append("same")
                continue
            dx, dy, miss = find_shift(idle, region, target)
            if miss <= MATCH_LIMIT:
                layers[row][c] = shift(layers[row][0], dx, dy)
                report[row].append(f"moved {dx},{dy}")
                continue
            view = ta.ROW_VIEW[row]
            vp = ta.VIEW_PHRASE.get(view, "")
            pose = ta.ACTION_POSES[states[c]].format(vp=vp) if states[c] in ta.ACTION_POSES else None
            _, drawn = beside(view, pose, target, gear_idle[row], f"{row}_{c:02d}", seed + 1000 + 50 * r + c,
                              like=like)
            if drawn is not None:
                layers[row][c] = drawn
                report[row].append("drawn")
            elif miss <= FALLBACK_LIMIT:
                layers[row][c] = shift(layers[row][0], dx, dy)
                report[row].append(f"moved {dx},{dy} (nearest; drawing failed)")
            else:
                report[row].append("missing")
    if mirrored:
        layers["left"] = [l[:, ::-1].copy() for l in layers["right"]]
        report["left"] = ["mirrored"] * cols

    out = np.zeros_like(sheet)
    for r, row in enumerate(ta.ROWS):
        for c in range(cols):
            out[r * ch:(r + 1) * ch, c * cw:(c + 1) * cw] = layers[row][c]
    ops.save(out, run / "layer.png")
    worn = sheet.copy()
    on = out[..., 3] > 0
    worn[on] = out[on]
    ops.save(worn, run / "worn.png")
    ops.save(worn, run / "worn_x4.png", scale=4)
    ops.save(sheet, run / "body.png")
    missing = [f"{row} {i}" for row, fr in report.items() for i, f in enumerate(fr) if f == "missing"]
    meta = {"name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "kind": "paperdoll", "slot": slot,
            "experimental": slot in EXPERIMENTAL_SLOTS, "missing_frames": missing,
            "item": item, "subject": subject,
            "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
            "settings": {k: v for k, v in {"body": str(body_ref), "cell": [cw, ch], "frames": frames, "n": n,
                                           "seed": seed, "game": req.get("game") or st.get("game"),
                                           "palette": palettes.to_hex(pal) if pal is not None else None}.items()
                         if v is not None},
            "model": "Retro-Diffusion/rd-flow-64", "steps": log, "frames_report": report,
            "candidates": [{"index": 0, "file": "layer.png"}], "best": [0],
            "layer": str(run / "layer.png"), "preview": str(run / "worn_x4.png"), "sheet": str(run / "worn_x4.png"),
            "dir": str(run)}
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return meta
