"""Build idle + walk sheets in four directions from cleaned AI keyframes.

Input is a small JSON spec that sits next to the reference pictures:

{
  "name": "hero",
  "frame": [64, 64],          frame size in pixels
  "height": 60,               figure height of heightRef (resampled from the big source)
  "heightRef": "down",
  "colors": 24, "outline": true, "pad": 2,
  "poses": {                  one picture per pose; crop is in source pixels
    "down":      {"src": "hero_turnaround.webp", "crop": [0, 0, 1000, 910]},
    "down_step": {"src": "hero_down_step.webp"},
    "up":        {"src": "hero_turnaround.webp", "crop": [1000, 0, 2000, 910]},
    "up_step":   {"src": "hero_up_step.webp"},
    "left":      {"src": "hero_left.webp"},
    "left_step": {"src": "hero_left_step.webp"}
  },
  "mirror": {"right": "left", "right_step": "left_step"},
  "walk": {"fps": 8, "bob": 1},
  "idle": {"fps": 2}
}

Each pose is resampled to `height` on its own (image models draw every picture at its own size);
a pose's "heightScale" (e.g. 0.97 for a crouched stride) changes its target, and "sizeEach": false
uses one shared factor from heightRef instead.

For each direction d the walk is four frames: contact pose A, A raised by `bob`,
contact pose B, B raised. Facing the camera (down, up) A is d_step (mid-stride)
and B its mirror (the other foot forward); side views use d (standing) and
d_step. "walkPoses": {"left": ["left_step", "left_step2"]} overrides this
("name~" mirrors a pose). A pose whose picture is
missing falls back to d and is listed under "missing" in the output, so the
dashboard can show what still needs drawing. Idle is d and d with the upper
body lowered one pixel (a breath).

Writes to --out (default: build/sprites/<name> under the current folder):
  <name>.png        indexed sheet, rows down/left/right/up, columns idle(2) + walk(4)
  <name>.anim.json  frame size, rows and animations (read by `artgen preview`)
  <name>.gpl        the shared palette (load it in Aseprite before hand edits)
  keyframes/*.png   every cleaned pose on its own
It writes only those files.

  python tools/sprite-tools/sprite_walk.py path/to/hero.walk.json --out build/sprites/hero
"""
import argparse
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sprite_clean as sc  # noqa: E402

DIRECTIONS = ["down", "left", "right", "up"]


def breathe(frame):
    """Lower the upper ~55 % of the figure by one pixel; legs stay planted."""
    ys = np.nonzero((frame > 0).any(axis=1))[0]
    if len(ys) == 0:
        return frame.copy()
    top, bottom = ys.min(), ys.max()
    cut = top + int((bottom - top) * 0.55)
    out = frame.copy()
    out[top + 1:cut + 1] = frame[top:cut]
    out[top] = 0
    return out


def walk_poses(spec, d, sprites):
    """The two contact poses of d's walk. Default: facing the camera (down, up) a stride and its mirror, which
    puts the other foot forward; side views the standing pose and the stride. "~" after a name mirrors it."""
    custom = spec.get("walkPoses", {}).get(d)
    if custom:
        return custom
    step = f"{d}_step"
    if step not in sprites:
        return [d, d]
    return [step, step + "~"] if d in ("down", "up") else [d, step]


def pose_sprite(sprites, pose):
    if pose.endswith("~"):
        return sc.mirror(sprites[pose[:-1]])
    return sprites[pose]


def build(spec_path, out_dir=None, log=print):
    with open(spec_path, encoding="utf-8") as f:
        spec = json.load(f)
    base = os.path.dirname(os.path.abspath(spec_path))
    name = spec.get("name", "sprite")
    out_dir = out_dir or os.path.join("build", "sprites", name)
    fw, fh = spec.get("frame", [64, 64])
    pad = spec.get("pad", 2)
    bob = spec.get("walk", {}).get("bob", 1)

    views, missing = {}, []
    for pose, p in spec["poses"].items():
        path = os.path.join(base, p["src"])
        if not os.path.exists(path):
            missing.append(pose)
            log(f"missing  {pose:12s} {p['src']} (falls back to its standing pose)")
            continue
        views[pose] = sc.View(pose, path, tuple(p["crop"]) if p.get("crop") else None, p.get("scale"))
    sprites, pal = sc.clean_views(views, spec.get("colors", 24), spec.get("outline", True),
                                  spec.get("height"), spec.get("heightRef"),
                                  spec.get("bgThresh", 36), spec.get("minPart", 6), log,
                                  per_view_height={k: p.get("heightScale", 1.0) for k, p in spec["poses"].items()}
                                  if spec.get("sizeEach", True) else None)
    for new, src in spec.get("mirror", {}).items():
        if src in sprites:
            sprites[new] = sc.mirror(sprites[src])
        else:
            missing.append(new)

    os.makedirs(os.path.join(out_dir, "keyframes"), exist_ok=True)
    rows, heads = [], {}
    for d in DIRECTIONS:
        if d not in sprites:
            raise SystemExit(f"no standing pose for '{d}': add poses.{d} or mirror it")
        # centre the standing pose; every walk pose keeps its head in the same place so the body moves under it
        hx = sc.head_target(sprites[d], fw)
        heads[d] = heads[f"{d}_step"] = hx
        stand = sc.place(sprites[d], fw, fh, pad, name=d, head_x=hx)
        idle = [stand, breathe(stand)]
        walk = []
        for pose in walk_poses(spec, d, sprites):
            s_ = pose_sprite(sprites, pose)
            walk += [sc.place(s_, fw, fh, pad, name=pose, head_x=hx), sc.place(s_, fw, fh, pad, -bob, pose, hx)]
        rows.append(np.concatenate(idle + walk, axis=1))
    sheet = np.concatenate(rows, axis=0)

    for pose, s in sprites.items():
        sc.save_indexed(sc.place(s, fw, fh, pad, name=pose, head_x=heads.get(pose)), pal, os.path.join(out_dir, "keyframes", f"{pose}.png"))
    sc.save_indexed(sheet, pal, os.path.join(out_dir, f"{name}.png"))
    sc.save_gpl(pal, os.path.join(out_dir, f"{name}.gpl"), name)
    meta = {
        "version": 1,
        "image": f"{name}.png",
        "frameWidth": fw,
        "frameHeight": fh,
        "rows": DIRECTIONS,
        "animations": [
            {"name": "idle", "start": 0, "frames": 2, "fps": spec.get("idle", {}).get("fps", 2)},
            {"name": "walk", "start": 2, "frames": 4, "fps": spec.get("walk", {}).get("fps", 8)},
        ],
        "colors": len(pal) - 1,
        "missing": sorted(set(missing)),
        "source": os.path.basename(spec_path),
    }
    with open(os.path.join(out_dir, f"{name}.anim.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=2)
    log(f"{name}: {fw}x{fh} frames, idle 2 + walk 4 x {len(DIRECTIONS)} directions, {len(pal) - 1} colours -> {out_dir}")
    if missing:
        log("still to draw: " + ", ".join(sorted(set(missing))))
    return meta


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("spec")
    ap.add_argument("--out")
    a = ap.parse_args()
    build(a.spec, a.out)


if __name__ == "__main__":
    main()
