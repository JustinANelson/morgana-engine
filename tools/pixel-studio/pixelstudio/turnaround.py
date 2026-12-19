"""Character turnarounds and walk frames by context inpainting.

RD Flow 64 has no reference-image input, but it draws a whole 64 x 64 picture at once. So the known view of a
character goes in the left half, the right half is masked, and the caption describes "two views of the same
character side by side": the model draws the new view while looking at the old one, and keeps hair, clothes, colours,
height and baseline. Each view is drawn n times and the candidates are ranked by the usual checks plus how closely
their colours, height and feet match the reference; the left-facing frames are mirrors of the right-facing ones.

The result is a sheet in the engine's layout (rows down, left, right, up; columns per `sprites.stateFrames`), with
idle and walk drawn and any other state filled with idle frames (reported as placeholders).
"""

from __future__ import annotations

import datetime as _dt
import json
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image

from . import ops, palettes, score, sheets, studio

HALF = 32
# what the figure on one side of the picture is doing; phrased to follow "the same <subject>"
POSES = {
    "front": "stands still facing the viewer in a straight front view, arms relaxed at the sides",
    "back": "stands still in a back view facing away from the viewer, showing the back of the head, the back of the "
            "clothes and the heels",
    "right": "stands still in a side view in profile facing right",
    "front_walk": "walks straight toward the viewer in the same front view, mid-stride with one knee raised and "
                  "that foot lifted, the other leg straight",
    "back_walk": "walks straight away from the viewer in the same back view, mid-stride with one knee raised and that "
                 "foot lifted, the other leg straight",
    "right_walk": "walks to the right in a side view in profile, mid-stride with the front leg stepping forward, the "
                  "back leg pushing off behind and the arms swinging",
}
VIEW_NAMES = {"front": "a front view", "back": "a back view", "right": "a side view"}
DEFAULT_STYLE = ("A dark outline surrounds both figures, with soft shading and a light source from the upper left, "
                 "and both figures use exactly the same colours.")
ROWS = ["down", "left", "right", "up"]          # the engine's direction rows
ROW_VIEW = {"down": "front", "left": "right", "right": "right", "up": "back"}
DEFAULT_FRAMES = {"idle": 2, "walk": 4}
STATE_ORDER = ["idle", "walk", "attack", "cast", "harvest", "jump", "hurt", "pickup", "ride"]


def caption(subject: str, look: str, style: str, left: str, right: str) -> str:
    """The side-by-side caption: framing, the character's look, what each half shows, layout, background, style."""
    lv = VIEW_NAMES.get(left.replace("_walk", ""), "a view")
    rv = VIEW_NAMES.get(right.replace("_walk", ""), "a view")
    head = f"{lv[0].upper()}{lv[1:]} and {rv} of the same {subject} stand side by side, each one full body and the same height."
    if lv == rv:
        head = f"Two views of the same {subject} stand side by side, each one full body and the same height."
    return " ".join([
        head, look.strip(),
        f"On the left half of the frame the {subject} {POSES[left]}.",
        f"On the right half of the frame the same {subject} {POSES[right]}.",
        "Both figures are on the same baseline at the same size, with a narrow gap between them.",
        "The whole of both figures is visible with a clear margin on every side and nothing cut off.",
        "The background is transparent.", (style or DEFAULT_STYLE).strip()])


# -- measuring a drawn view against its reference -------------------------------------------------------------------
def identity(fig: np.ndarray, ref: np.ndarray) -> float:
    """Mean OKLab distance from the figure's opaque pixels to the nearest colour the reference uses, in both
    directions (new colours, and reference colours that went missing). 0 = the same colours."""
    a, b = fig[ops.opaque(fig)][:, :3], ref[ops.opaque(ref)][:, :3]
    if not len(a) or not len(b):
        return 1.0
    ca, na = np.unique(a, axis=0, return_counts=True)
    cb, nb = np.unique(b, axis=0, return_counts=True)
    _, d1 = palettes.nearest(ca, cb)
    _, d2 = palettes.nearest(cb, ca)
    return float((d1 * na).sum() / na.sum() + (d2 * nb).sum() / nb.sum()) / 2


def compare(fig: np.ndarray, ref: np.ndarray, front: np.ndarray) -> dict:
    """Checks for one drawn half (HALF x 64) against the half it was drawn beside and the original front view."""
    m = score.measure(fig)
    flags = [f for f in m["flags"] if f not in ("off_centre",)]
    rb, fb = ops.bbox(ref), ops.bbox(fig)
    out = {"score": m["score"], "flags": flags, "colours": m["colours"]}
    if fb is None or rb is None:
        return {**out, "total": -1000.0}
    out["height_diff"] = (fb[3] - fb[1]) - (rb[3] - rb[1])
    out["baseline_diff"] = fb[3] - rb[3]
    out["identity"] = round(identity(fig, front), 4)
    total = m["score"] - 300 * out["identity"] - 4 * abs(out["height_diff"]) - 6 * abs(out["baseline_diff"])
    out["total"] = round(float(total), 2)
    return out


def legs_diff(a: np.ndarray, b: np.ndarray) -> float:
    """How different the lower third of two figures is (the legs): the share of pixels that differ."""
    y = 64 * 2 // 3
    pa, pb = a[y:], b[y:]
    diff = (ops.opaque(pa) != ops.opaque(pb)) | (ops.opaque(pa) & (np.abs(pa[..., :3].astype(int) -
                                                                          pb[..., :3].astype(int)).sum(-1) > 60))
    return float(diff.mean())


# -- drawing --------------------------------------------------------------------------------------------------------
def _halves(img: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    return img[:, :HALF].copy(), img[:, HALF:].copy()


WAIST = 0.62  # walk frames redraw the figure from this share of its height down (the legs)
WAIST_BY_VIEW = {"back_walk": 0.8}  # from behind a cape or coat hides the legs: only the feet move


def _beside(ref: np.ndarray, legs_only: bool = False, waist: float = WAIST) -> tuple[Image.Image, Image.Image]:
    """A 64 x 64 canvas with `ref` in the left half, and the mask of the right half. With `legs_only` the right half
    starts as a copy of `ref` and only the part below the waist is redrawn: the kept upper body fixes which way the
    figure faces (asked for a walking pair, the model turns any walker side-on)."""
    c = np.zeros((64, 64, 4), np.uint8)
    c[:, :HALF] = ref
    m = np.zeros((64, 64), np.uint8)
    if legs_only:
        c[:, HALF:] = ref
        b = ops.bbox(ref)
        y = b[1] + int((b[3] - b[1]) * waist) if b else 32
        m[y:, HALF:] = 255
    else:
        m[:, HALF:] = 255
    return Image.fromarray(c, "RGBA"), Image.fromarray(m, "L")


def draw_view(engine, run: Path, step: str, ref: np.ndarray, left: str, right: str, front: np.ndarray,
              req: dict, seed: int, log: dict) -> list[tuple[np.ndarray, dict]]:
    """Draw `right` beside `ref` (which shows `left`), n times. Returns [(half, checks)] best first, and writes the
    step's candidates and contact sheet into the run."""
    cap = caption(req["subject"], req["look"], req.get("style") or "", left, right)
    src, mask = _beside(ref, legs_only=right.endswith("_walk"), waist=WAIST_BY_VIEW.get(right, WAIST))
    pal = req.get("_palette")
    images, info = engine.draw(cap, n=int(req.get("n", 8)), seed=seed, transparent=True, palette=pal,
                               steps=int(req.get("steps", 16)), guidance=float(req.get("guidance", 4.0)),
                               source=src, strength=1.0, mask=mask)
    results, arrays, labels = [], [], []
    for i, im in enumerate(images):
        a = np.asarray(im, np.uint8)
        _, fig = _halves(a)
        if right.endswith("_walk") and ops.bbox(fig) is not None:
            # a stride is the idle frame with new legs: put it on the idle frame's exact colours
            fig = ops.remove_orphans(ops.remap(fig, palettes.used_colours(ref)))
            a = a.copy()
            a[:, HALF:] = fig
        chk = compare(fig, ref, front)
        if right.endswith("_walk") and "identity" in chk:
            # a stride must move the legs: reward change below the waist, up to a point
            chk["stride"] = round(legs_diff(fig, ref), 3)
            chk["total"] = round(chk["total"] + 80 * min(chk["stride"], 0.25), 2)
        ops.save(a, run / f"{step}_c{i:02d}.png")
        results.append((fig, {**chk, "index": i, "seed": info["seeds"][i]}))
        arrays.append(a)
        labels.append(f"{chk['total']:.0f} id{chk.get('identity', 1):.2f}")
    sheets.contact_sheet(arrays, labels, scale=4, title=f"{run.parent.name}/{run.name} {step}").save(
        run / f"{step}_sheet.png")
    results.sort(key=lambda r: -r[1]["total"])
    log[step] = {"caption": cap, "seed": seed, "draw_s": info["draw_s"], "prompt_s": info["prompt_s"],
                 "candidates": [r[1] for r in results], "chosen": results[0][1]["index"]}
    return results


def _two_strides(results: list[tuple[np.ndarray, dict]], idle: np.ndarray) -> tuple[np.ndarray, np.ndarray, list]:
    """The best stride, and among the good ones the one whose legs differ most from it (the other foot forward)."""
    first = results[0]
    good = [r for r in results[1:] if r[1]["total"] >= first[1]["total"] - 20] or results[1:2] or [first]
    second = max(good, key=lambda r: legs_diff(r[0], first[0]) + 0.5 * legs_diff(r[0], idle))
    return first[0], second[0], [first[1]["index"], second[1]["index"]]


# -- the sheet ------------------------------------------------------------------------------------------------------
def place_frame(fig: np.ndarray, w: int, h: int) -> np.ndarray:
    """A HALF x 64 figure into a w x h cell: feet on the bottom row, the half centred, no scaling."""
    b = ops.bbox(fig)
    cell = np.zeros((h, w, 4), np.uint8)
    if b is None:
        return cell
    x0, y0, x1, y1 = b
    if y1 - y0 > h:
        raise ValueError(f"a figure is {y1 - y0} px tall but the cell is {h}: ask for a smaller anchor (describe the "
                         f"figures as 'about two thirds of the height of the frame') or a taller cell")
    if x1 - x0 > w:
        raise ValueError(f"a figure is {x1 - x0} px wide but the cell is {w}")
    ox = (w - HALF) // 2
    # keep the half's own horizontal placement when it fits, so frames do not jitter; else centre the figure
    if ox + x0 < 0 or ox + x1 > w:
        ox = (w - (x1 - x0)) // 2 - x0
    dy = h - y1
    ys, xs = np.nonzero(fig[..., 3] > 0)
    cell[ys + dy, xs + ox] = fig[ys, xs]
    return cell


def layout(frames: dict[str, int]) -> list[tuple[str, int]]:
    return [(s, int(frames[s])) for s in STATE_ORDER if int(frames.get(s, 0)) > 0]


def build_sheet(dirs: dict[str, dict[str, list[np.ndarray]]], cell: tuple[int, int],
                frames: dict[str, int]) -> tuple[np.ndarray, list[str]]:
    """dirs[row][state] = frames. States with no drawn frames reuse idle (returned as placeholders)."""
    w, h = cell
    cols = layout(frames)
    total = sum(c for _, c in cols)
    sheet = np.zeros((h * len(ROWS), w * total, 4), np.uint8)
    placeholders = []
    for r, row in enumerate(ROWS):
        x = 0
        for state, count in cols:
            src = dirs[row].get(state) or dirs[row]["idle"]
            if state not in dirs[row] and state not in placeholders:
                placeholders.append(state)
            for k in range(count):
                sheet[r * h:(r + 1) * h, x * w:(x + 1) * w] = place_frame(src[k % len(src)], w, h)
                x += 1
    return sheet, placeholders


def walk_gif(dirs: dict, path: Path, scale: int = 4, ms: int = 160) -> Path:
    """The four walk cycles side by side as an animated GIF, for a quick look at the motion."""
    rows = [dirs[r]["walk"] for r in ROWS]
    frames = []
    for k in range(len(rows[0])):
        strip = np.concatenate([np.pad(r[k], ((0, 0), (4, 4), (0, 0))) for r in rows], 1)
        bg = np.zeros_like(strip)
        bg[...] = (48, 52, 62, 255)
        a = strip[..., 3:4] / 255.0
        bg[..., :3] = (strip[..., :3] * a + bg[..., :3] * (1 - a)).astype(np.uint8)
        frames.append(Image.fromarray(ops.scale_nearest(bg, scale), "RGBA").convert("RGB"))
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=ms, loop=0)
    return path


def game_profile(game: Optional[str]) -> tuple[Optional[tuple[int, int]], Optional[dict]]:
    if not game:
        return None, None
    gj = json.loads((Path(game) / "game.json").read_text(encoding="utf-8"))
    sp = gj.get("sprites") or {}
    cell = (int(sp["cellWidth"]), int(sp["cellHeight"])) if sp.get("cellWidth") and sp.get("cellHeight") else None
    return cell, sp.get("stateFrames")


# -- the job --------------------------------------------------------------------------------------------------------
def turnaround_run(engine, req: dict, root: Optional[Path] = None) -> dict:
    """req: name, anchor (a candidate ref or a 64 x 64 PNG with the front view in its left half), subject (a short
    noun phrase, e.g. "young adventurer"), look (sentences describing hair, clothes and colours), optional style,
    anchor_right ("right" when the anchor's right half is already the right-facing side view), walk (default true),
    n, seed, palette, game, cell [w, h], frames {state: count}, steps, guidance."""
    for k in ("anchor", "subject", "look"):
        if not req.get(k):
            raise ValueError(f"turnaround needs '{k}'")
    if len(req["look"].split()) < 15:
        raise ValueError("'look' should describe the character in a few sentences (hair, face, clothes, colours, "
                         "what they carry): it is repeated in every caption so every view matches")
    name = req.get("name") or "turnaround"
    anchor, anchor_desc = studio.load_source(req["anchor"], root)
    req = dict(req)
    req["_palette"] = palettes.resolve(req["palette"], req.get("game")) if req.get("palette") else None
    g_cell, g_frames = game_profile(req.get("game"))
    cell = tuple(req["cell"]) if req.get("cell") else (g_cell or (HALF, 64))
    frames = req.get("frames") or g_frames or DEFAULT_FRAMES
    walk = bool(req.get("walk", True))
    seed = int(req["seed"]) if req.get("seed") is not None else int(np.random.randint(0, 2**31 - 1 - 1000))
    run = studio.new_run_dir(name, root)
    ops.save(anchor, run / "anchor.png")
    front, anchor_right = _halves(anchor)
    if ops.bbox(front) is None:
        raise ValueError("the anchor's left half is empty: put the front view on the left")
    log: dict = {}
    views = {"front": front}
    if req.get("anchor_right") == "right" and ops.bbox(anchor_right) is not None:
        views["right"] = anchor_right
    else:
        views["right"] = draw_view(engine, run, "right", front, "front", "right", front, req, seed + 100, log)[0][0]
    views["back"] = draw_view(engine, run, "back", front, "front", "back", front, req, seed + 200, log)[0][0]
    strides = {}
    if walk:
        for i, v in enumerate(("front", "back", "right")):
            res = draw_view(engine, run, f"{v}_walk", views[v], v, f"{v}_walk", front, req, seed + 300 + 100 * i,
                            log)
            a, b, chosen = _two_strides(res, views[v])
            log[f"{v}_walk"]["chosen"] = chosen
            strides[v] = [a, views[v], b, views[v]]
    for v, fig in views.items():
        ops.save(fig, run / f"view_{v}.png")
        ops.save(fig, run / f"view_{v}_x8.png", scale=8)
    dirs = {}
    for row in ROWS:
        v = ROW_VIEW[row]
        flip = (lambda f: f[:, ::-1].copy()) if row == "left" else (lambda f: f)
        d = {"idle": [flip(views[v])]}
        if walk:
            d["walk"] = [flip(f) for f in strides[v]]
        dirs[row] = d
    sheet, placeholders = build_sheet(dirs, cell, frames)
    ops.save(sheet, run / "sheet_engine.png")
    if walk:
        walk_gif(dirs, run / "walk.gif")
    preview = ops.scale_nearest(sheet, 4)
    ops.save(preview, run / "sheet_engine_x4.png")
    strip = [np.concatenate([views["front"], views["back"], views["right"], views["right"][:, ::-1]], 1)]
    sheets.contact_sheet(strip + ([np.concatenate(strides["front"] + strides["right"], 1)] if walk else []),
                         ["front back right left"] + (["walk front, walk right"] if walk else []), scale=4,
                         columns=1, title=f"{name}/{run.name}").save(run / "sheet.png")
    meta = {
        "name": name, "attempt": run.name, "ref": f"{name}/{run.name}", "kind": "turnaround",
        "created": _dt.datetime.now(_dt.timezone.utc).isoformat(timespec="seconds"),
        "anchor": anchor_desc, "subject": req["subject"], "look": req["look"], "style": req.get("style"),
        "settings": {k: v for k, v in {"n": int(req.get("n", 8)), "seed": seed, "walk": walk, "cell": list(cell),
                                       "frames": frames, "game": req.get("game"),
                                       "palette": palettes.to_hex(req["_palette"]) if req["_palette"] is not None
                                       else None}.items() if v is not None},
        "model": "Retro-Diffusion/rd-flow-64",
        "steps": log, "placeholder_states": placeholders,
        "engine_sheet": str(run / "sheet_engine.png"), "sheet": str(run / "sheet.png"), "dir": str(run),
        "candidates": [{"index": 0, "file": "sheet_engine.png"}], "best": [0],
    }
    (run / "meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return meta
