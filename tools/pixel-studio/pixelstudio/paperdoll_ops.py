"""Pure mask, colour-matching, and material-transfer helpers for paperdoll layers."""
from __future__ import annotations

from typing import Optional

import numpy as np

from . import ops, score

CHANGED = 40
SAME_COLOUR = 0.04
OWN_COLOUR = 0.1
COVERED = 0.5
IN_SLOT = 0.5
ABOVE = 0.1
NEAR_COLOUR = 0.06
MASK_COLOUR = 0.1
SEARCH = (6, 12)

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
