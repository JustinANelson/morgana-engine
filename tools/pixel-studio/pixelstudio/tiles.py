"""Seamless textures for map tiles.

RD Flow 64 draws a texture edge to edge, but its edges do not wrap. The seam pass rolls the picture by half its size
(so the four edges meet in a cross through the middle), redraws a band along that cross by inpainting with the same
caption, and rolls it back: the result repeats without a visible join. A 64 x 64 texture covers 2 x 2 tiles of a
32 px grid; `cells` writes those four 32 x 32 tiles as a strip a tileset can take.
"""

from __future__ import annotations

import datetime as _dt
import json
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image

from . import ops, palettes, score, sheets, studio


SEAM_LIMIT = 2.5


def seam_error(img: np.ndarray) -> float:
    """How unusual the wrap-around joins are, as a z-score: the colour step across the left/right (and top/bottom)
    join against the steps across every inner column (row) boundary. A texture with strong grout lines has large
    inner steps too, so only a join that stands out from the texture's own lines counts. Below SEAM_LIMIT = no
    visible seam."""
    a = img[..., :3].astype(float)
    zs = []
    for ax in (1, 0):
        steps = np.abs(np.diff(a, axis=ax)).sum(-1).mean(axis=1 - ax)
        edge = np.abs(np.take(a, 0, axis=ax) - np.take(a, -1, axis=ax)).sum(-1).mean()
        zs.append((edge - steps.mean()) / max(steps.std(), 1e-6))
    return float(max(zs))


def band_mask(size: int = 64, band: int = 6) -> np.ndarray:
    """White where the rolled picture's joins run: a cross `band` px either side of the middle lines."""
    m = np.zeros((size, size), np.uint8)
    c = size // 2
    m[:, c - band:c + band] = 255
    m[c - band:c + band, :] = 255
    return m


def make_seamless(engine, img: np.ndarray, caption: str, *, seed: int, band: int = 6, palette=None,
                  steps: int = 16, guidance: float = 4.0) -> np.ndarray:
    half = img.shape[0] // 2
    rolled = np.roll(np.roll(img, half, 0), half, 1)
    out, _ = engine.draw(caption, n=1, seed=seed, transparent=False, palette=palette, steps=steps,
                         guidance=guidance, source=Image.fromarray(rolled, "RGBA"), strength=1.0,
                         mask=Image.fromarray(band_mask(img.shape[0], band), "L"))
    fixed = np.asarray(out[0], np.uint8)
    return np.roll(np.roll(fixed, -half, 0), -half, 1)


def tiled(img: np.ndarray, times: int = 3) -> np.ndarray:
    return np.tile(img, (times, times, 1))


def tile_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """req: name, caption (a texture filling the frame edge to edge, seen from above), n, seed, palette, game,
    band (half-width of the redrawn cross, default 6), steps, guidance."""
    caption = (req.get("caption") or "").strip()
    if len(caption.split()) < 8:
        raise ValueError("caption too short: describe the texture (material, pattern, colours, lighting) and say it "
                         "fills the whole frame edge to edge with no border, seen from directly above")
    name = req.get("name") or "tile"
    n = int(req.get("n", 4))
    if not 1 <= n <= 16:
        raise ValueError("n must be 1..16")
    pal = palettes.resolve(req["palette"], req.get("game")) if req.get("palette") else None
    seed = int(req["seed"]) if req.get("seed") is not None else int(np.random.randint(0, 2**31 - 1 - 1000))
    band = int(req.get("band", 6))
    steps, guidance = int(req.get("steps", 16)), float(req.get("guidance", 4.0))
    raw, info = engine.draw(caption, n=n, seed=seed, transparent=False, palette=pal, steps=steps, guidance=guidance)
    run = studio.new_run_dir(name, root)
    cands, previews, labels = [], [], []
    for i, im in enumerate(raw):
        a = ops.harden_alpha(np.asarray(im, np.uint8))
        a[..., 3] = 255
        before = seam_error(a)
        s = make_seamless(engine, a, caption, seed=seed + 500 + i, band=band, palette=pal, steps=steps,
                          guidance=guidance)
        s[..., 3] = 255
        after = seam_error(s)
        f = f"c{i:02d}.png"
        ops.save(s, run / f)
        ops.save(a, run / f"c{i:02d}_raw.png")
        ops.save(tiled(s), run / f"c{i:02d}_tiled.png")
        m = score.measure(s, transparent=False, palette=pal)
        m["seam_before"], m["seam_after"] = round(before, 2), round(after, 2)
        flags = [x for x in m["flags"] if x not in ("weak_outline",)]
        if after > SEAM_LIMIT:
            flags.append("visible_seam")
        m["flags"] = flags
        m["score"] = int(max(0, m["score"] - (20 if after > SEAM_LIMIT else 0)))
        cands.append({"index": i, "file": f, "seed": info["seeds"][i], "metrics": m})
        previews.append(tiled(s, 2))
        labels.append(f"{m['score']} seam {after:.2f}")
    sheets.contact_sheet(previews, labels, scale=2, title=f"{name}/{run.name} (each shown 2 x 2)").save(
        run / "sheet.png")
    ranked = sorted(cands, key=lambda c: (-c["metrics"]["score"], c["metrics"]["seam_after"]))
    meta = {"name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "kind": "tile", "caption": caption,
            "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
            "settings": {k: v for k, v in {"n": n, "seed": seed, "band": band, "steps": steps, "guidance": guidance,
                                           "transparent": False, "game": req.get("game"),
                                           "palette": palettes.to_hex(pal) if pal is not None else None}.items()
                         if v is not None},
            "model": info["model"], "candidates": cands, "best": [c["index"] for c in ranked],
            "sheet": str(run / "sheet.png"), "dir": str(run)}
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return meta


BAND = 6  # half-width of the band redrawn across each join


# -- wider than 64: extend a scene sideways ---------------------------------------------------------------------------
def join_error(img: np.ndarray, x: int) -> float:
    """The colour step across column boundary x against the texture's other column steps (z-score, as seam_error)."""
    a = img[..., :3].astype(float)
    steps = np.abs(np.diff(a, axis=1)).sum(-1).mean(0)
    return float((steps[x - 1] - steps.mean()) / max(steps.std(), 1e-6))


def extend_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """req: name, caption (a wide scene, e.g. a parallax background layer), width (a multiple of 32, > 64), optional
    `from` (a candidate ref or 64 x 64 PNG to start from), wrap (make the ends join for a repeating layer), n
    (candidates per step; the one with the smoothest join is kept), seed, palette, game, transparent.
    Each step keeps the last 32 columns as context and draws the next 32 beside them."""
    caption = (req.get("caption") or "").strip()
    if len(caption.split()) < 8:
        raise ValueError("caption too short: describe the scene, and say it is a wide landscape that continues past "
                         "both sides of the frame")
    width = int(req.get("width", 256))
    if width % 32 or not 96 <= width <= 2048:
        raise ValueError("width must be a multiple of 32 from 96 to 2048")
    name = req.get("name") or "extend"
    n = int(req.get("n", 4))
    transparent = bool(req.get("transparent", False))
    pal = palettes.resolve(req["palette"], req.get("game")) if req.get("palette") else None
    seed = int(req["seed"]) if req.get("seed") is not None else int(np.random.randint(0, 2**31 - 1 - 100000))
    kw = dict(transparent=transparent, palette=pal, steps=int(req.get("steps", 16)),
              guidance=float(req.get("guidance", 4.0)))
    if req.get("from"):
        start, start_desc = studio.load_source(req["from"], root)
    else:
        imgs, _ = engine.draw(caption, n=1, seed=seed, **kw)
        start, start_desc = np.asarray(imgs[0], np.uint8), None
    pano = start.copy()
    mask = np.zeros((64, 64), np.uint8)
    mask[:, 32:] = 255
    step = 0
    while pano.shape[1] < width:
        step += 1
        ctx = np.zeros((64, 64, 4), np.uint8)
        ctx[:, :32] = pano[:, -32:]
        outs, _ = engine.draw(caption, n=n, seed=seed + 1000 * step, source=Image.fromarray(ctx, "RGBA"),
                              strength=1.0, mask=Image.fromarray(mask, "L"), **kw)
        best = min((np.asarray(o, np.uint8) for o in outs), key=lambda a: abs(join_error(a, 32)))
        pano = np.concatenate([pano, best[:, 32:]], 1)
    pano = pano[:, :width]

    def repair(window: np.ndarray, salt: int) -> np.ndarray:
        """Redraw a band across the middle of a 64-wide window, with real context on both sides."""
        band = np.zeros((64, 64), np.uint8)
        band[:, 32 - BAND:32 + BAND] = 255
        outs, _ = engine.draw(caption, n=n, seed=seed + salt, source=Image.fromarray(window, "RGBA"), strength=1.0,
                              mask=Image.fromarray(band, "L"), **kw)
        return min((np.asarray(o, np.uint8) for o in outs),
                   key=lambda a: abs(join_error(a, 32 - BAND)) + abs(join_error(a, 32 + BAND)))

    # every join where a new strip met the old one gets a band redrawn across it
    for k, x in enumerate(range(64, width, 32)):
        pano[:, x - 32:x + 32] = repair(pano[:, x - 32:x + 32].copy(), 2000 + k)
    joins = [round(join_error(pano, x), 2) for x in range(64, width, 32)]
    wrap_error = None
    if req.get("wrap"):
        fixed = repair(np.concatenate([pano[:, -32:], pano[:, :32]], 1), 999_999)
        pano[:, -32:] = fixed[:, :32]
        pano[:, :32] = fixed[:, 32:]
        wrap_error = round(join_error(np.concatenate([pano[:, -32:], pano[:, :32]], 1), 32), 2)
    run = studio.new_run_dir(name, root)
    ops.save(pano, run / "c00.png")
    ops.save(pano, run / "c00_x4.png", scale=4)
    sheets.contact_sheet([np.concatenate([pano, pano], 1) if req.get("wrap") else pano],
                         [f"{width} x 64, joins {joins}"[:60]], scale=3, columns=1,
                         title=f"{name}/{run.name}" + (" (shown twice, wrapped)" if req.get("wrap") else "")).save(
        run / "sheet.png")
    m = score.measure(pano, transparent=transparent, palette=pal)
    meta = {"name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "kind": "extend", "caption": caption,
            "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
            "settings": {k: v for k, v in {"width": width, "n": n, "seed": seed, "wrap": bool(req.get("wrap")),
                                           "from": start_desc, "transparent": transparent, "game": req.get("game"),
                                           "palette": palettes.to_hex(pal) if pal is not None else None}.items()
                         if v is not None},
            "model": "Retro-Diffusion/rd-flow-64", "joins": joins, "wrap_error": wrap_error,
            "candidates": [{"index": 0, "file": "c00.png", "seed": seed, "metrics": m}], "best": [0],
            "sheet": str(run / "sheet.png"), "dir": str(run)}
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return meta


# -- taller than 64: grow a figure downward ---------------------------------------------------------------------------
TALL_STEP = 32     # new rows per step
TALL_OVERLAP = 8   # context rows redrawn with each step: without them the model fills the join with flat black blocks


def tall_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """req: name, `from` (a candidate ref or 64 x 64 PNG showing the top of the figure, cut off by the bottom edge),
    caption (the lower part: what continues below, "its body continuing above the top of the frame ... its feet near
    the bottom"), or captions (one per 32-row step, the last reused: each describes the part its 64-row window shows,
    e.g. the waist and thighs, then the legs and feet), height (96 or 128, up to 256), n (different continuations),
    seed, palette, game. Each step keeps the figure's last 32 rows as context (redrawing the last 8 of them) and draws
    32 new rows. One caption reused over several steps draws the same part again (a second waist), so a figure taller
    than 96 needs a caption per step."""
    caps = [c.strip() for c in (req.get("captions") or [req.get("caption") or ""])]
    for c in caps:
        if len(c.split()) < 8:
            raise ValueError("caption too short: describe the lower part of the figure as continuing above the top of "
                             "the frame, with its feet near the bottom")
    caption = caps[-1]
    if not req.get("from"):
        raise ValueError("tall needs 'from': draw the top of the figure first (a caption for its upper half, cut off "
                         "by the bottom of the frame) and pass the chosen candidate")
    height = int(req.get("height", 96))
    if height % TALL_STEP or not 96 <= height <= 256:
        raise ValueError("height must be 96, 128, 160, 192, 224 or 256")
    name = req.get("name") or "tall"
    n = int(req.get("n", 4))
    if not 1 <= n <= 16:
        raise ValueError("n must be 1..16")
    pal = palettes.resolve(req["palette"], req.get("game")) if req.get("palette") else None
    seed = int(req["seed"]) if req.get("seed") is not None else int(np.random.randint(0, 2**31 - 1 - 100000))
    kw = dict(transparent=True, palette=pal, steps=int(req.get("steps", 16)), guidance=float(req.get("guidance", 4.0)))
    top, top_desc = studio.load_source(req["from"], root)
    mask = np.zeros((64, 64), np.uint8)
    mask[64 - TALL_STEP - TALL_OVERLAP:] = 255
    figs = [top.copy() for _ in range(n)]
    for k in range((height - 64) // TALL_STEP):
        # the first step draws n different continuations of the one top; later steps continue each of them
        cap = caps[min(k, len(caps) - 1)]
        if k == 0:
            ctx = np.zeros((64, 64, 4), np.uint8)
            ctx[:64 - TALL_STEP] = top[TALL_STEP:]
            outs, _ = engine.draw(cap, n=n, seed=seed, source=Image.fromarray(ctx, "RGBA"), strength=1.0,
                                  mask=Image.fromarray(mask, "L"), **kw)
            news = [np.asarray(o, np.uint8) for o in outs]
        else:
            news = []
            for i, f in enumerate(figs):
                ctx = np.zeros((64, 64, 4), np.uint8)
                ctx[:64 - TALL_STEP] = f[-(64 - TALL_STEP):]
                outs, _ = engine.draw(cap, n=1, seed=seed + 1000 * k + i, source=Image.fromarray(ctx, "RGBA"),
                                      strength=1.0, mask=Image.fromarray(mask, "L"), **kw)
                news.append(np.asarray(outs[0], np.uint8))
        for i, w in enumerate(news):
            grown = np.zeros((figs[i].shape[0] + TALL_STEP, 64, 4), np.uint8)
            keep = figs[i].shape[0] - TALL_OVERLAP
            grown[:keep] = figs[i][:keep]
            grown[keep:] = w[64 - TALL_STEP - TALL_OVERLAP:]
            figs[i] = grown
    run = studio.new_run_dir(name, root)
    cands, labels = [], []
    for i, f in enumerate(figs):
        fn = f"c{i:02d}.png"
        ops.save(f, run / fn)
        ops.save(f, run / f"c{i:02d}_x4.png", scale=4)
        m = score.measure(f, transparent=True, palette=pal)
        cands.append({"index": i, "file": fn, "seed": seed + i, "metrics": m})
        labels.append(f"{m['score']} {' '.join(m['flags'])[:14]}")
    sheets.contact_sheet(figs, labels, scale=3, title=f"{name}/{run.name} ({height} px tall)").save(run / "sheet.png")
    ranked = sorted(cands, key=lambda c: -c["metrics"]["score"])
    meta = {"name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "kind": "tall", "caption": caption,
            "captions": caps,
            "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
            "settings": {k: v for k, v in {"height": height, "n": n, "seed": seed, "from": top_desc,
                                           "game": req.get("game"),
                                           "palette": palettes.to_hex(pal) if pal is not None else None}.items()
                         if v is not None},
            "model": "Retro-Diffusion/rd-flow-64", "candidates": cands, "best": [c["index"] for c in ranked],
            "sheet": str(run / "sheet.png"), "dir": str(run)}
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return meta


def cells(img: np.ndarray, cell: int = 32) -> np.ndarray:
    """A seamless texture cut into cell x cell tiles, left to right then top to bottom, as one strip."""
    h, w = img.shape[:2]
    tiles = [img[y:y + cell, x:x + cell] for y in range(0, h, cell) for x in range(0, w, cell)]
    return np.concatenate(tiles, 1)
