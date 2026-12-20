"""pixelstudio command line. Run with the RD Flow venv's Python (`tools/pixel-studio/studio.ps1` finds it):

    serve                       keep RD Flow 64 loaded (http://127.0.0.1:7071); draw/refine use it when it is up
    status | stop
    caption-guide "<idea>"      the caption rules and two examples, for the agent writing the caption
    caption-check <file|text>   word count and the model's own clean-up of a caption
    draw    --name N --caption-file F [--n 8] [--seed S] [--palette P] [--game G] [--target WxH] [--opaque]
    refine  --name N --from <name/NNN#i | image.png | sketch.aseprite> --caption-file F [--strength 0.6] [--mask M]
    upscale --name N --from <ref|png> --caption-file F [--factor 2] [--strength 0.4] [--n 2]
            larger than 64: enlarge, then redraw in overlapping 64 x 64 windows on the source's palette
    turnaround --name N --anchor <ref|png> --subject "young knight" --look-file F [--anchor-right] [--no-walk]
            [--game G] [--cell 32x48] [--n 8]: back, side and walk views drawn beside the anchor's front view
            (its left half), packed into an engine sheet (rows down, left, right, up)
    tile    --name N --caption-file F [--n 4] [--band 6] [--palette P]: seamless 64 x 64 textures (seam pass by
            inpainting the rolled joins); pick one with --cells 32 for a strip of 2 x 2 grid tiles
    extend  --name N --caption-file F --width 256 [--from <ref|png>] [--wrap] [--n 4]: a scene wider than 64,
            32 columns at a time beside the last 32 (backgrounds, parallax layers; --wrap joins the ends)
    tall    --name N --from <ref of the top half> --caption-file F --height 96|128 [--n 4]: a figure taller than
            64 (bosses), grown downward 32 rows at a time from a drawn upper half
    paperdoll --name N --body <turnaround name/NNN | body sheet.png> --slot head|torso|legs|feet|back|<own>
            --item "..." [--band TOP,BOTTOM] [--method shape|material] [--pad PX] [--item-id ID --game G] [--n 6]:
            a worn-gear layer sheet in the body's layout (pick it into assets/paperdolls/<id>.png); --slot also takes
            the engine's names (HELMET, ARMOR, BOOTS, CLOAK, TORSO, ...), and --item-id reads slot and item from the
            game's item
    pick    <name/NNN#i> --to <png> [--size WxH] [--anchor bottom] [--palette P] [--outline auto|#hex]
            [--downscale 2] [--game G]
    score   <png...> [--target WxH] [--palette P]
    sheet   <png...> --out <png>
    palette list | show <name|file> | export <name|file> --to <file.gpl>
    aseprite review <name/NNN> [--out file]      candidates of a run as one .aseprite (frame + tag each)
    aseprite sketch --out <file> [--w 64 --h 64] [--palette P]

Output is JSON on stdout (`--human` for short text), so agents can chain commands.
"""

from __future__ import annotations

import argparse
import importlib.util
import json
import sys
import urllib.error
import urllib.request
from pathlib import Path

from . import ops, palettes, paths, score, sheets, studio
from .server import DEFAULT_PORT


def _out(obj, human=False):
    if human and isinstance(obj, dict) and obj.get("kind") == "turnaround":
        print(f"{obj['ref']}: turnaround, engine sheet {obj['engine_sheet']}")
        print(f"  preview {obj['sheet']}")
        f = obj.get("facing") or {}
        print(f"  side view faced {f.get('faced')} ({f.get('how')}, lean {f.get('lean')})"
              + (": mirrored to face right" if f.get("mirrored") else ""))
        for step, s in obj["steps"].items():
            best = s["candidates"][0]
            print(f"  {step:11s} chosen {s['chosen']} total {best['total']} identity {best.get('identity')} "
                  f"height {best.get('height_diff')} feet {best.get('baseline_diff')} flags {best['flags']}")
        if obj.get("placeholder_states"):
            print(f"  idle frames stand in for: {', '.join(obj['placeholder_states'])}")
        return
    if human and isinstance(obj, dict) and obj.get("kind") == "paperdoll":
        sp = obj.get("slot_spec") or {}
        print(f"{obj['ref']}: {obj['slot']} layer {obj['layer']}"
              + (f" (band {sp['band'][0]}-{sp['band'][1]}, {sp['method']})" if sp else "")
              + ("  (experimental slot: check every frame)" if obj.get("experimental") else ""))
        print(f"  preview {obj['preview']}")
        if obj.get("target"):
            print(f"  pick it to {obj['target']}: studio.ps1 pick {obj['ref']}#0 --to {obj['target']}")
        for step, s in obj["steps"].items():
            if "chosen" not in s:
                print(f"  {step:9s} {', '.join(f'{k} {v}' for k, v in s.items())}")
                continue
            print(f"  {step:9s} chosen {s['chosen']} gear {s['gear_px']} px score {s['score']}"
                  + ("  rejected: no gear like the idle frame's" if s.get("rejected") else ""))
        for row, frames in obj["frames_report"].items():
            odd = [f"{i}: {f}" for i, f in enumerate(frames) if f not in ("idle", "same", "mirrored")
                   and not f.startswith("material") and not (f.startswith("moved") and "nearest" not in f)]
            print(f"  {row:5s} " + (", ".join(odd) if odd else "every frame placed"))
        return
    if human and isinstance(obj, dict) and "candidates" in obj:
        print(f"{obj['ref']}: {len(obj['candidates'])} candidates, best first {obj['best']}")
        print(f"  sheet  {obj['sheet']}")
        for c in obj["candidates"]:
            m = c["metrics"]
            print(f"  #{c['index']} seed {c['seed']} score {m['score']} colours {m['colours']} flags {m['flags']}")
        return
    print(json.dumps(obj, indent=1))


def _size(s):
    if not s:
        return None
    w, h = s.lower().split("x")
    return int(w), int(h)


def _prompting():
    """rdflow/prompting.py without importing rdflow (which pulls in torch)."""
    p = paths.rdflow_dir() / "rdflow" / "prompting.py"
    spec = importlib.util.spec_from_file_location("rdflow_prompting", p)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _url(port, path):
    return f"http://127.0.0.1:{port}{path}"


def _health(port):
    try:
        with urllib.request.urlopen(_url(port, "/health"), timeout=2) as r:
            return json.loads(r.read())
    except (urllib.error.URLError, OSError, ValueError):
        return None


def _post(port, path, body, timeout=900):
    req = urllib.request.Request(_url(port, path), data=json.dumps(body).encode(), method="POST",
                                 headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return json.loads(r.read())
    except urllib.error.HTTPError as e:
        raise SystemExit(json.loads(e.read() or b"{}").get("error", str(e)))


def _caption(a):
    if getattr(a, "caption", None):
        return a.caption
    if getattr(a, "caption_file", None):
        return Path(a.caption_file).read_text(encoding="utf-8").strip()
    raise SystemExit("give --caption or --caption-file")


def _request(a, source=None, mask=None):
    req = {"name": a.name, "caption": _caption(a), "n": a.n, "seed": a.seed, "transparent": not a.opaque,
           "palette": a.palette, "game": a.game, "steps": a.steps, "guidance": a.guidance,
           "target": list(_size(a.target)) if a.target else None}
    if source:
        req.update(source=source, strength=a.strength)
    if mask:
        req["mask"] = mask
    return {k: v for k, v in req.items() if v is not None}


def _execute(req, a, kind="draw"):
    h = _health(a.port)
    if h and (h.get("ready") or not h.get("error")):
        if not h.get("ready"):
            print("waiting for the studio daemon to finish loading...", file=sys.stderr)
        return _post(a.port, f"/{kind}", req)
    print("no studio daemon: loading RD Flow 64 in this process (start `serve` to keep it loaded)", file=sys.stderr)
    from .engine import Engine
    from .paperdoll import paperdoll_run
    from .tiles import extend_run, tall_run, tile_run
    from .turnaround import turnaround_run
    job = {"draw": studio.draw_run, "upscale": studio.upscale_run, "turnaround": turnaround_run,
           "tile": tile_run, "extend": extend_run, "tall": tall_run, "paperdoll": paperdoll_run}[kind]
    return job(Engine(paths.cache_dir()), req)


def cmd_refine(a):
    src = a.source
    mask_path = a.mask
    if src.lower().endswith((".aseprite", ".ase")):
        from . import aseprite
        img, mask = aseprite.extract(src, frame=a.frame)
        tmp = paths.runs_dir() / "_inputs"
        tmp.mkdir(parents=True, exist_ok=True)
        stem = Path(src).stem
        sk = ops.save(img, tmp / f"{stem}_f{a.frame}_sketch.png")
        src = str(sk)
        if mask is not None and not mask_path:
            mp = tmp / f"{stem}_f{a.frame}_mask.png"
            ops.save(ops.harden_alpha(_mask_rgba(mask)), mp)
            mask_path = str(mp)
    meta = _execute(_request(a, source=src, mask=mask_path), a)
    if a.source.lower().endswith((".aseprite", ".ase")) and not a.no_write_back:
        from . import aseprite
        run = Path(meta["dir"])
        order = meta["best"]
        res = aseprite.write_back(a.source, [run / meta["candidates"][i]["file"] for i in order],
                                  [f"{meta['ref']}#{i}" for i in order], frame=a.frame, in_place=a.in_place)
        meta["aseprite"] = res
    return meta


def _mask_rgba(mask):
    import numpy as np
    m = np.zeros(mask.shape + (4,), np.uint8)
    m[mask] = (255, 255, 255, 255)
    m[~mask] = (0, 0, 0, 255)
    return m


def main(argv=None):
    ap = argparse.ArgumentParser(prog="pixelstudio", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=DEFAULT_PORT)
    ap.add_argument("--human", action="store_true", help="short text instead of JSON")
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("serve")
    s.add_argument("--text-device", default="auto")
    sub.add_parser("status")
    sub.add_parser("stop")

    g = sub.add_parser("caption-guide")
    g.add_argument("idea")
    g.add_argument("--opaque", action="store_true")
    g.add_argument("--palette")
    g.add_argument("--game")
    c = sub.add_parser("caption-check")
    c.add_argument("caption", help="a caption file or the caption text")
    c.add_argument("--opaque", action="store_true")

    def gen_args(p):
        p.add_argument("--name", required=True)
        p.add_argument("--caption")
        p.add_argument("--caption-file")
        p.add_argument("--n", type=int, default=8)
        p.add_argument("--seed", type=int)
        p.add_argument("--palette", help="preset, file, hex list or 'game' (the game's art-bible.json)")
        p.add_argument("--game")
        p.add_argument("--target", help="WxH the trimmed subject must fit, for scoring")
        p.add_argument("--opaque", action="store_true", help="a full-frame scene instead of a transparent sprite")
        p.add_argument("--steps", type=int, default=16)
        p.add_argument("--guidance", type=float, default=4.0)

    d = sub.add_parser("draw")
    gen_args(d)
    r = sub.add_parser("refine")
    gen_args(r)
    r.add_argument("--from", dest="source", required=True)
    r.add_argument("--strength", type=float, default=0.6)
    r.add_argument("--mask", help="64 x 64 PNG, white = redraw (an .aseprite source uses its 'mask' layer)")
    r.add_argument("--frame", type=int, default=1)
    r.add_argument("--in-place", action="store_true", help="add the results to the .aseprite itself")
    r.add_argument("--no-write-back", action="store_true")

    up = sub.add_parser("upscale")
    up.add_argument("--name", required=True)
    up.add_argument("--from", dest="source", required=True)
    up.add_argument("--caption")
    up.add_argument("--caption-file")
    up.add_argument("--factor", type=int, default=2)
    up.add_argument("--strength", type=float, default=0.4)
    up.add_argument("--n", type=int, default=2)
    up.add_argument("--seed", type=int)
    up.add_argument("--palette", help="default: the source's own colours")
    up.add_argument("--game")
    up.add_argument("--target")
    up.add_argument("--opaque", action="store_true")

    ti = sub.add_parser("tile")
    ti.add_argument("--name", required=True)
    ti.add_argument("--caption")
    ti.add_argument("--caption-file")
    ti.add_argument("--n", type=int, default=4)
    ti.add_argument("--seed", type=int)
    ti.add_argument("--band", type=int, default=6)
    ti.add_argument("--palette")
    ti.add_argument("--game")

    pd = sub.add_parser("paperdoll")
    pd.add_argument("--name", required=True)
    pd.add_argument("--body", required=True)
    pd.add_argument("--slot")
    pd.add_argument("--item")
    pd.add_argument("--item-id", type=int)
    pd.add_argument("--band", help="TOP,BOTTOM: the slot's rows as shares of the figure's height")
    pd.add_argument("--method", choices=["shape", "material"])
    pd.add_argument("--pad", type=int)
    pd.add_argument("--subject")
    pd.add_argument("--look")
    pd.add_argument("--look-file")
    pd.add_argument("--style")
    pd.add_argument("--game")
    pd.add_argument("--n", type=int, default=6)
    pd.add_argument("--seed", type=int)
    pd.add_argument("--palette")

    tl = sub.add_parser("tall")
    tl.add_argument("--name", required=True)
    tl.add_argument("--from", dest="source", required=True)
    tl.add_argument("--caption")
    tl.add_argument("--caption-file", action="append", help="one per 32-row step (repeat it); the last is reused")
    tl.add_argument("--height", type=int, default=96)
    tl.add_argument("--n", type=int, default=4)
    tl.add_argument("--seed", type=int)
    tl.add_argument("--palette")
    tl.add_argument("--game")

    ex = sub.add_parser("extend")
    ex.add_argument("--name", required=True)
    ex.add_argument("--caption")
    ex.add_argument("--caption-file")
    ex.add_argument("--width", type=int, default=256)
    ex.add_argument("--from", dest="source")
    ex.add_argument("--wrap", action="store_true")
    ex.add_argument("--n", type=int, default=4)
    ex.add_argument("--seed", type=int)
    ex.add_argument("--palette")
    ex.add_argument("--game")
    ex.add_argument("--transparent", action="store_true", help="a layer with see-through sky")

    tu = sub.add_parser("turnaround")
    tu.add_argument("--name", required=True)
    tu.add_argument("--anchor", required=True, help="ref or 64 x 64 PNG with the front view in its left half")
    tu.add_argument("--subject", required=True, help='short noun phrase, e.g. "young adventurer"')
    tu.add_argument("--look", help="sentences describing hair, face, clothes, colours and gear")
    tu.add_argument("--look-file")
    tu.add_argument("--style", help="the closing style sentence (outline, shading, palette)")
    tu.add_argument("--anchor-right", action="store_true", help="the anchor's right half is the right-facing view")
    tu.add_argument("--no-walk", action="store_true")
    tu.add_argument("--right-faces", choices=["left", "right"], help="which way the side view faces, if detection is wrong")
    tu.add_argument("--actions", help="comma list of attack,cast,harvest,hurt,pickup,ride,jump; \"none\"; default: every one the game's stateFrames uses")
    tu.add_argument("--n", type=int, default=8)
    tu.add_argument("--seed", type=int)
    tu.add_argument("--palette")
    tu.add_argument("--game", help="read the cell size and stateFrames from this game's sprites profile")
    tu.add_argument("--cell", help="WxH (default: the game's, else 32x64)")

    pk = sub.add_parser("pick")
    pk.add_argument("ref")
    pk.add_argument("--to", required=True)
    pk.add_argument("--size")
    pk.add_argument("--anchor", default="bottom", choices=["bottom", "center", "top"])
    pk.add_argument("--margin", type=int, default=0)
    pk.add_argument("--palette")
    pk.add_argument("--game")
    pk.add_argument("--outline")
    pk.add_argument("--colours", type=int, help="reduce to at most this many colours (k-means in OKLab)")
    pk.add_argument("--downscale", type=int, default=1)
    pk.add_argument("--no-clean", action="store_true")
    pk.add_argument("--cells", type=int, help="cut a seamless texture into N x N grid tiles, as one strip")

    sc = sub.add_parser("score")
    sc.add_argument("files", nargs="+")
    sc.add_argument("--target")
    sc.add_argument("--palette")
    sc.add_argument("--game")
    sc.add_argument("--opaque", action="store_true")

    sh = sub.add_parser("sheet")
    sh.add_argument("files", nargs="+")
    sh.add_argument("--out", required=True)
    sh.add_argument("--scale", type=int, default=4)

    pl = sub.add_parser("palette")
    pl.add_argument("action", choices=["list", "show", "export"])
    pl.add_argument("spec", nargs="?")
    pl.add_argument("--game")
    pl.add_argument("--to")

    asp = sub.add_parser("aseprite")
    asp.add_argument("action", choices=["review", "sketch"])
    asp.add_argument("run", nargs="?", help="name/NNN for review")
    asp.add_argument("--out")
    asp.add_argument("--w", type=int, default=64)
    asp.add_argument("--h", type=int, default=64)
    asp.add_argument("--palette")
    asp.add_argument("--game")

    a = ap.parse_args(argv)

    if a.cmd == "serve":
        from .server import serve
        return serve(a.port, text_device=a.text_device)
    if a.cmd == "status":
        return _out(_health(a.port) or {"ready": False, "running": False})
    if a.cmd == "stop":
        return _out(_post(a.port, "/shutdown", {}, timeout=10) if _health(a.port) else {"running": False})
    if a.cmd == "caption-guide":
        pr = _prompting()
        pal = palettes.resolve(a.palette, a.game) if a.palette else None
        hexes = palettes.to_hex(pal) if pal is not None else None
        msgs = pr.messages(a.idea, transparent=not a.opaque, palette=hexes)
        return _out({"system": msgs[0]["content"], "user": msgs[1]["content"],
                     "how": "Write the caption yourself following `system` for the request in `user`, save it to a "
                            "file and pass it with --caption-file. Then run `caption-check` on it."})
    if a.cmd == "caption-check":
        text = Path(a.caption).read_text(encoding="utf-8") if Path(a.caption).exists() else a.caption
        pr = _prompting()
        fixed = pr.finalize(text, transparent=not a.opaque)
        words = len(text.split())
        problems = []
        if words < 120:
            problems.append(f"{words} words: 120-200 draws best")
        if words > 240:
            problems.append(f"{words} words: the model reads at most about 240")
        low = text.lower()
        for bad in ("pixel art", "pixelated", "64x64", "sprite", " image", "picture", "possibly", "appears",
                    "seems"):
            if bad in low:
                problems.append(f"remove '{bad.strip()}'")
        return _out({"words": words, "problems": problems, "finalized": fixed,
                     "changed": fixed is not None and fixed.strip() != " ".join(text.split())})
    if a.cmd == "draw":
        return _out(_execute(_request(a), a), a.human)
    if a.cmd == "refine":
        return _out(cmd_refine(a), a.human)
    if a.cmd == "upscale":
        req = {"name": a.name, "caption": _caption(a), "source": a.source, "factor": a.factor, "strength": a.strength,
               "n": a.n, "seed": a.seed, "palette": a.palette, "game": a.game, "transparent": not a.opaque,
               "target": list(_size(a.target)) if a.target else None}
        return _out(_execute({k: v for k, v in req.items() if v is not None}, a, "upscale"), a.human)
    if a.cmd == "paperdoll":
        look = Path(a.look_file).read_text(encoding="utf-8") if a.look_file else a.look
        band = [float(v) for v in a.band.split(",")] if a.band else None
        if band is not None and len(band) != 2:
            raise SystemExit("--band takes TOP,BOTTOM, e.g. 0.5,0.66")
        req = {"name": a.name, "body": a.body, "slot": a.slot, "item": a.item, "item_id": a.item_id, "band": band,
               "method": a.method, "pad": a.pad, "subject": a.subject, "look": look,
               "style": a.style, "game": a.game, "n": a.n, "seed": a.seed, "palette": a.palette}
        return _out(_execute({k: v for k, v in req.items() if v is not None}, a, "paperdoll"), a.human)
    if a.cmd == "tall":
        caps = [Path(f).read_text(encoding="utf-8") for f in (a.caption_file or [])] or [a.caption]
        req = {"name": a.name, "from": a.source, "captions": caps, "height": a.height, "n": a.n,
               "seed": a.seed, "palette": a.palette, "game": a.game}
        return _out(_execute({k: v for k, v in req.items() if v is not None}, a, "tall"), a.human)
    if a.cmd == "extend":
        req = {"name": a.name, "caption": _caption(a), "width": a.width, "from": a.source, "wrap": a.wrap, "n": a.n,
               "seed": a.seed, "palette": a.palette, "game": a.game, "transparent": a.transparent}
        return _out(_execute({k: v for k, v in req.items() if v is not None}, a, "extend"), a.human)
    if a.cmd == "tile":
        req = {"name": a.name, "caption": _caption(a), "n": a.n, "seed": a.seed, "band": a.band,
               "palette": a.palette, "game": a.game}
        return _out(_execute({k: v for k, v in req.items() if v is not None}, a, "tile"), a.human)
    if a.cmd == "turnaround":
        look = a.look or (Path(a.look_file).read_text(encoding="utf-8") if a.look_file else None)
        req = {"name": a.name, "anchor": a.anchor, "subject": a.subject, "look": look, "style": a.style,
               "anchor_right": "right" if a.anchor_right else None, "right_faces": a.right_faces, "walk": not a.no_walk,
               "actions": None if not a.actions else ([] if a.actions == "none" else a.actions.split(",")), "n": a.n, "seed": a.seed,
               "palette": a.palette, "game": a.game, "cell": list(_size(a.cell)) if a.cell else None}
        return _out(_execute({k: v for k, v in req.items() if v is not None}, a, "turnaround"), a.human)
    if a.cmd == "pick":
        pal = palettes.resolve(a.palette, a.game) if a.palette else None
        return _out(studio.pick(a.ref, a.to, game=a.game, cells=a.cells, size=_size(a.size), anchor=a.anchor, margin=a.margin,
                                palette=pal, colours=a.colours, outline=a.outline, clean=not a.no_clean,
                                downscale=a.downscale))
    if a.cmd == "score":
        pal = palettes.resolve(a.palette, a.game) if a.palette else None
        return _out({f: score.measure(ops.load(f), transparent=not a.opaque, target=_size(a.target), palette=pal)
                     for f in a.files})
    if a.cmd == "sheet":
        imgs = [ops.load(f) for f in a.files]
        sheets.contact_sheet(imgs, [Path(f).stem for f in a.files], scale=a.scale).save(a.out)
        return _out({"out": a.out, "count": len(imgs)})
    if a.cmd == "palette":
        if a.action == "list":
            return _out({k: len(v) for k, v in palettes.PRESETS.items()})
        pal = palettes.resolve(a.spec, a.game)
        if a.action == "show":
            return _out({"colours": palettes.to_hex(pal)})
        if not a.to:
            raise SystemExit("palette export needs --to file.gpl")
        palettes.write_gpl(pal, a.to, name=str(a.spec))
        return _out({"out": a.to, "colours": len(pal)})
    if a.cmd == "aseprite":
        from . import aseprite
        pal = palettes.resolve(a.palette, a.game) if a.palette else None
        if a.action == "sketch":
            if not a.out:
                raise SystemExit("aseprite sketch needs --out file.aseprite")
            return _out(aseprite.new_sketch(a.out, a.w, a.h, pal))
        if not a.run:
            raise SystemExit("aseprite review needs a run: name/NNN")
        name, _, attempt = a.run.partition("/")
        p, meta = studio.resolve_ref(f"{name}/{attempt}#0" if attempt else f"{name}#0")
        run = p.parent
        files = [run / c["file"] for c in meta["candidates"]]
        out = a.out or str(run / "candidates.aseprite")
        if pal is None and meta["settings"].get("palette"):
            pal = palettes.parse(meta["settings"]["palette"])
        return _out(aseprite.review(files, out, [f"c{c['index']}" for c in meta["candidates"]], pal))


if __name__ == "__main__":
    main()
