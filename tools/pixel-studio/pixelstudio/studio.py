"""Runs: a request in, a folder of scored candidates out, and picks that finish a candidate into a game asset.

A run folder is runs/<name>/<NNN>/ (one per attempt, never overwritten) holding the 64 x 64 candidates, 8x previews,
`sheet.png` (numbered contact sheet), `index.html` and `meta.json` (the request, seeds, model, timings, checks and the
candidate it started from). A candidate is referred to as `<name>/<NNN>#<index>`, or `<name>#<index>` for the latest
attempt, so an agent can say "refine slime/002#3" and the chain of edits stays traceable.
"""

from __future__ import annotations

import datetime as _dt
import json
import re
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image

from . import ops, palettes, paths, score, sheets

NAME = re.compile(r"^[a-z0-9][a-z0-9_\-]{0,63}$")
REF = re.compile(r"^(?P<name>[a-z0-9][a-z0-9_\-]*)(?:/(?P<attempt>\d{3}))?#(?P<index>\d+)$")


def runs_root(root: Optional[Path] = None) -> Path:
    return Path(root) if root else paths.runs_dir()


def resolve_ref(ref: str, root: Optional[Path] = None) -> tuple[Path, dict]:
    """`name/NNN#i` or `name#i` (latest attempt) -> (candidate PNG path, run meta)."""
    m = REF.match(ref.strip())
    if not m:
        raise ValueError(f"not a candidate reference: {ref!r} (expected name/NNN#i or name#i)")
    base = runs_root(root) / m["name"]
    if m["attempt"]:
        run = base / m["attempt"]
    else:
        attempts = sorted(p for p in base.glob("[0-9][0-9][0-9]") if p.is_dir())
        if not attempts:
            raise FileNotFoundError(f"no runs named {m['name']!r} in {runs_root(root)}")
        run = attempts[-1]
    meta = json.loads((run / "meta.json").read_text(encoding="utf-8"))
    idx = int(m["index"])
    cands = meta["candidates"]
    if idx >= len(cands):
        raise IndexError(f"{ref}: the run has {len(cands)} candidates")
    return run / cands[idx]["file"], meta


def load_source(spec: str, root: Optional[Path] = None) -> tuple[np.ndarray, str]:
    """A candidate reference or an image file -> (64 x 64 RGBA, a description for provenance)."""
    if REF.match(spec.strip()):
        p, _ = resolve_ref(spec, root)
        return ops.load(p), spec
    img = ops.load(spec)
    if img.shape[:2] != (64, 64):
        img = ops.fit_to_64(img)
    return img, str(Path(spec).resolve())


def new_run_dir(name: str, root: Optional[Path] = None) -> Path:
    if not NAME.match(name):
        raise ValueError(f"run name {name!r}: lowercase letters, digits, '_' and '-', up to 64 characters")
    base = runs_root(root) / name
    base.mkdir(parents=True, exist_ok=True)
    nums = [int(p.name) for p in base.glob("[0-9][0-9][0-9]") if p.is_dir()]
    run = base / f"{(max(nums) + 1 if nums else 1):03d}"
    run.mkdir()
    return run


def draw_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """Execute one request with a loaded engine and write its run folder. Returns the run meta."""
    name = req.get("name") or "untitled"
    caption = (req.get("caption") or "").strip()
    if len(caption.split()) < 8:
        raise ValueError("caption too short: RD Flow 64 needs a full description (120-200 words is best); see "
                         "`pixelstudio caption-guide`")
    pal = palettes.resolve(req.get("palette"), req.get("game")) if req.get("palette") else None
    source = mask = None
    source_desc = None
    if req.get("source"):
        src, source_desc = load_source(req["source"], root)
        source = Image.fromarray(src, "RGBA")
    if req.get("mask"):
        if source is None:
            raise ValueError("a mask needs a source")
        mk = Image.open(req["mask"]).convert("L")
        if mk.size != (64, 64):
            raise ValueError("the mask must be 64 x 64 (draw it on the 64 x 64 source)")
        mask = mk
    n = int(req.get("n", 4))
    if not 1 <= n <= 16:
        raise ValueError("n must be 1..16")
    target = tuple(req["target"]) if req.get("target") else None
    transparent = bool(req.get("transparent", True))
    images, info = engine.draw(caption, n=n, seed=req.get("seed"), transparent=transparent, palette=pal,
                               steps=int(req.get("steps", 16)), guidance=float(req.get("guidance", 4.0)),
                               source=source, strength=float(req.get("strength", 0.6 if source is not None else 1.0)),
                               mask=mask)
    run = new_run_dir(name, root)
    cands = []
    arrays = []
    for i, im in enumerate(images):
        a = np.asarray(im, np.uint8)
        arrays.append(a)
        f = f"c{i:02d}.png"
        ops.save(a, run / f)
        ops.save(a, run / f"c{i:02d}_x8.png", scale=8)
        m = score.measure(a, transparent=transparent, target=target, palette=pal)
        cands.append({"index": i, "file": f, "preview": f"c{i:02d}_x8.png", "seed": info["seeds"][i], "metrics": m})
    if source is not None:
        ops.save(np.asarray(source), run / "source.png")
    if mask is not None:
        mask.save(run / "mask.png")
    ranked = sorted(cands, key=lambda c: -c["metrics"]["score"])
    labels = [f"{c['metrics']['score']} {' '.join(c['metrics']['flags'])[:18]}" for c in cands]
    sheets.contact_sheet(arrays, labels, scale=4, title=f"{run.parent.name}/{run.name}").save(run / "sheet.png")
    meta = {
        "name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "caption": caption,
        "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
        "settings": {k: v for k, v in {
            "n": n, "seed": info["seeds"][0], "transparent": transparent, "steps": info["steps"],
            "guidance": info["guidance"], "strength": info["strength"], "inpaint": info["inpaint"],
            "palette": palettes.to_hex(pal) if pal is not None else None, "target": target,
            "source": source_desc, "game": req.get("game")}.items() if v is not None},
        "model": info["model"], "timings": {"prompt_s": info["prompt_s"], "draw_s": info["draw_s"],
                                            "caption_cache": info["caption_cache"]},
        "candidates": cands, "best": [c["index"] for c in ranked],
        "sheet": str(run / "sheet.png"), "dir": str(run),
    }
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    sheets.review_page(run, meta)
    return meta


# -- larger than 64: tiled detail upscale ---------------------------------------------------------------------------
def windows(size: int, win: int = 64, stride: int = 32) -> list[int]:
    """Window origins covering 0..size with the given stride; the last one is flush with the far edge."""
    if size <= win:
        return [0]
    out = list(range(0, size - win + 1, stride))
    if out[-1] != size - win:
        out.append(size - win)
    return out


def upscale_image(engine, src: np.ndarray, caption: str, *, factor: int = 2, strength: float = 0.4, seed: int = 0,
                  transparent: bool = True, palette: Optional[np.ndarray] = None, stride: int = 32,
                  guidance: float = 4.0) -> np.ndarray:
    """A picture `factor` times larger with real detail at the new size: nearest-neighbour enlarge, then redraw it in
    overlapping 64 x 64 windows with img2img at `strength`. Each window keeps the pixels earlier windows already
    redrew (inpainting the rest), so seams agree; every window is locked to the same palette (default: the source's
    own colours), so the whole picture stays on one palette."""
    big = ops.scale_nearest(ops.harden_alpha(src), factor)
    h, w = big.shape[:2]
    pal = palette if palette is not None else palettes.used_colours(src)
    out = big.copy()
    done = np.zeros((h, w), bool)
    k = 0
    for y in windows(h, 64, stride):
        for x in windows(w, 64, stride):
            crop = out[y:y + 64, x:x + 64]
            if transparent and not ops.opaque(crop).any():
                done[y:y + 64, x:x + 64] = True
                continue
            kept = done[y:y + 64, x:x + 64]
            mask = None
            if kept.any():
                if kept.all():
                    continue
                mask = Image.fromarray(np.where(kept, 0, 255).astype(np.uint8), "L")
            imgs, _ = engine.draw(caption, n=1, seed=seed + 1000 * k, transparent=transparent, palette=pal,
                                  source=Image.fromarray(crop, "RGBA"), strength=strength, mask=mask,
                                  guidance=guidance)
            out[y:y + 64, x:x + 64] = np.asarray(imgs[0], np.uint8)
            done[y:y + 64, x:x + 64] = True
            k += 1
    return out


def upscale_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """A run of `n` upscales of one source (each with its own seed), written like a draw run."""
    import time
    name = req.get("name") or "upscale"
    caption = (req.get("caption") or "").strip()
    if not req.get("source"):
        raise ValueError("upscale needs a source (a candidate ref or a PNG)")
    src, desc = load_source(req["source"], root) if REF.match(req["source"]) else (ops.load(req["source"]),
                                                                                   str(Path(req["source"]).resolve()))
    factor = int(req.get("factor", 2))
    if factor not in (2, 3, 4) or max(src.shape[:2]) * factor > 256:
        raise ValueError("factor must be 2, 3 or 4 and the result at most 256 px")
    n = int(req.get("n", 2))
    if not 1 <= n <= 8:
        raise ValueError("n must be 1..8")
    seed = int(req["seed"]) if req.get("seed") is not None else int(np.random.randint(0, 2**31 - 1))
    transparent = bool(req.get("transparent", True))
    pal = palettes.resolve(req.get("palette"), req.get("game")) if req.get("palette") else None
    strength = float(req.get("strength", 0.4))
    t = time.perf_counter()
    arrays = [upscale_image(engine, src, caption, factor=factor, strength=strength, seed=seed + i,
                            transparent=transparent, palette=pal, guidance=float(req.get("guidance", 4.0)))
              for i in range(n)]
    run = new_run_dir(name, root)
    target = tuple(req["target"]) if req.get("target") else None
    cands = []
    for i, a in enumerate(arrays):
        f = f"c{i:02d}.png"
        ops.save(a, run / f)
        ops.save(a, run / f"c{i:02d}_x4.png", scale=4)
        cands.append({"index": i, "file": f, "preview": f"c{i:02d}_x4.png", "seed": seed + i,
                      "metrics": score.measure(a, transparent=transparent, target=target, palette=pal)})
    ops.save(ops.scale_nearest(src, factor), run / "source_enlarged.png")
    sheets.contact_sheet(arrays, [f"{c['metrics']['score']} {' '.join(c['metrics']['flags'])[:14]}" for c in cands],
                         scale=2, title=f"{run.parent.name}/{run.name} upscale x{factor}").save(run / "sheet.png")
    sheets.contact_sheet([ops.scale_nearest(src, factor)] + arrays, ["source"] + [f"#{i}" for i in range(n)],
                         scale=2, title="before / after").save(run / "compare.png")
    meta = {"name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "caption": caption, "kind": "upscale",
            "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
            "settings": {"factor": factor, "strength": strength, "seed": seed, "n": n, "transparent": transparent,
                         "source": desc, "palette": palettes.to_hex(pal) if pal is not None else "source"},
            "model": "Retro-Diffusion/rd-flow-64", "timings": {"total_s": round(time.perf_counter() - t, 1)},
            "candidates": cands, "best": [c["index"] for c in sorted(cands, key=lambda c: -c["metrics"]["score"])],
            "sheet": str(run / "sheet.png"), "compare": str(run / "compare.png"), "dir": str(run)}
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    sheets.review_page(run, meta)
    return meta


# -- picking: a candidate into a game asset ------------------------------------------------------------------------
def finish(img: np.ndarray, *, size: Optional[tuple[int, int]] = None, anchor: str = "bottom", margin: int = 0,
           palette: Optional[np.ndarray] = None, colours: Optional[int] = None, outline: Optional[str] = None,
           clean: bool = True, downscale: int = 1) -> np.ndarray:
    """The finishing pass, in a fixed order: hard alpha, optional integer downscale, palette remap, reduction to at
    most `colours` colours, orphan clean-up, optional outline ('auto' or a hex colour), then trim and place on the
    target canvas."""
    out = ops.harden_alpha(img)
    if downscale > 1:
        out = ops.downscale_mode(out, downscale)
    if palette is not None:
        out = ops.remap(out, palette)
    if colours:
        out = ops.remap(out, palettes.reduce(out, colours))
    if clean:
        out = ops.remove_orphans(out)
    if outline:
        col = None if outline == "auto" else tuple(int(x) for x in palettes.parse([outline])[0])
        out = ops.outline(out, colour=col)
    if size is not None:
        out = ops.place(out, size[0], size[1], anchor=anchor, margin=margin)
    return out


def pick(ref: str, dest: str, *, root: Optional[Path] = None, game: Optional[str] = None, cells: Optional[int] = None,
         **finish_kw) -> dict:
    """Finish candidate `ref` and write it to `dest`. Inside a game folder the pick is recorded in that game's
    art-provenance.json (a file only this tool writes), keyed by the asset's path in the game."""
    src, meta = resolve_ref(ref, root)
    out = finish(ops.load(src), **finish_kw)
    if cells:
        from .tiles import cells as _cells
        out = _cells(out, cells)
    d = ops.save(out, dest)
    rec = {"asset": str(d), "from": ref, "model": meta.get("model"), "caption": meta.get("caption"),
           "settings": meta.get("settings"), "picked": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
           "finish": {k: (list(v) if isinstance(v, tuple) else (palettes.to_hex(v) if isinstance(v, np.ndarray) else v))
                      for k, v in finish_kw.items()},
           "size": [int(out.shape[1]), int(out.shape[0])], "cells": cells, "licence": "RD Flow 64 output: owned by the user; "
           "the model itself is non-commercial and outputs must not be used to train models"}
    if game:
        g = Path(game).resolve()
        try:
            key = d.resolve().relative_to(g).as_posix()
        except ValueError:
            key = None
        if key:
            pf = g / "art-provenance.json"
            data = json.loads(pf.read_text(encoding="utf-8")) if pf.exists() else {"tool": "pixel-studio", "assets": {}}
            rec["asset"] = key
            data["assets"][key] = rec
            pf.write_text(json.dumps(data, indent=1, sort_keys=True), encoding="utf-8")
    return rec
