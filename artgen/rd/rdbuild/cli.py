"""`artgen rd-build <command>`: the sprite pipeline's command line.

GPU commands (need the rd-flow-64 venv): explore, edit.
Everything else runs on any Python with numpy and Pillow (Aseprite for export/import-aseprite).
"""

from __future__ import annotations

import argparse
import json
import shutil
import sys
from pathlib import Path
from typing import Optional

import numpy as np

from . import TOOL_VERSION
from .imageops import contact_sheet, load_rgba, mirror, save_rgba
from .score import score
from .spec import Asset, Project, SpecError, file_sha, load_asset, resolve_asset, sha


# ----------------------------------------------------------------------------------------------------- helpers


def _assets(args, project: Optional[Project] = None) -> list[Asset]:
    names = list(getattr(args, "assets", None) or [])
    if getattr(args, "all", False) or not names:
        project = project or Project.find(Path(args.project) if args.project else Path.cwd())
        return [load_asset(p, project) for p in project.all_assets()]
    base = Path(args.project) if args.project else Path.cwd()
    return [resolve_asset(n, base) for n in names]


def _game(args, asset: Optional[Asset] = None) -> Optional[Path]:
    if getattr(args, "game", None):
        return Path(args.game)
    if asset is not None and (asset.project.root / "game" / "game.json").is_file():
        return asset.project.root / "game"
    return None


def default_seed(asset: Asset, key: str, round_: int = 0) -> int:
    return (int(sha(f"{asset.name}/{key}"), 16) % 900_000) * 100 + round_ * 10_000


def references(asset: Asset, key: str) -> tuple[Optional[np.ndarray], Optional[np.ndarray]]:
    """(identity reference, same-view reference) for scoring a candidate of `key`."""
    ident = None
    anchor_key = asset.raw.get("identityFrom", "down")
    if key != anchor_key and asset.raw_path(anchor_key).is_file():
        ident = load_rgba(asset.raw_path(anchor_key))
    same = None
    if key in ("left", "right"):
        other = "right" if key == "left" else "left"
        if asset.raw_path(other).is_file():
            same = mirror(load_rgba(asset.raw_path(other)))
    elif "_" in key:
        base = key.split("_", 1)[1]
        if asset.raw_path(base).is_file():
            same = load_rgba(asset.raw_path(base))
    return ident, same


def _finish_penalty(sc, rep) -> None:
    """Rank down candidates the finishing pass had to rescale (nearest rescaling costs detail) or gave up on."""
    if rep.needs_regen:
        sc.penalty += 10
        sc.notes.append(rep.line())
    elif rep.rescaled is not None:
        sc.penalty += abs(1 - rep.rescaled) * 25
        sc.notes.append(f"rescaled x{rep.rescaled:.2f}")
    sc.penalty = round(sc.penalty, 3)


def _cand_dir(asset: Asset, key: str) -> Path:
    return asset.project.scratch(asset.name) / "candidates" / key


def _load_scores(d: Path) -> dict:
    p = d / "scores.json"
    return json.loads(p.read_text(encoding="utf-8")) if p.is_file() else {}


def _save_scores(d: Path, scores: dict) -> None:
    d.mkdir(parents=True, exist_ok=True)
    (d / "scores.json").write_text(json.dumps(scores, indent=2, sort_keys=True), encoding="utf-8")
    ranked = sorted(scores.items(), key=lambda kv: kv[1]["score"]["penalty"])
    imgs = [load_rgba(d / f) for f, _ in ranked[:32] if (d / f).is_file()]
    if imgs:
        save_rgba(contact_sheet(imgs, scale=3, cols=8), d / "ranked.png")


def _rescore(asset: Asset, key: str) -> dict:
    d = _cand_dir(asset, key)
    scores = _load_scores(d)
    ident, same = references(asset, key)
    view = asset.keyframes[key].view
    for f, meta in scores.items():
        if (d / f).is_file():
            from .finish import finish
            fin, rep = finish(load_rgba(d / f), asset.targets, asset.palette(), anchor_figure=asset.transparent)
            sc = score(fin, view=view, targets=asset.targets, ref=ident, same_view_ref=same)
            _finish_penalty(sc, rep)
            meta["score"] = sc.to_json()
    _save_scores(d, scores)
    return scores


# ------------------------------------------------------------------------------------------------- commands


def cmd_caption(args) -> int:
    for a in _assets(args):
        for k in a.keyframes:
            if args.key and k != args.key:
                continue
            cap = a.caption(k)
            print(f"== {a.name}/{k} ({len(cap.split())} words, {a.caption_sha(k)})\n{cap}\n")
    return 0


def _generate(asset: Asset, key: str, *, n: int, seed: int, init=None, strength=1.0, keep=None,
              meta_extra: Optional[dict] = None, pipe=None) -> list[str]:
    from .finish import finish
    from . import sampler

    pipe = pipe or sampler.load_pipeline()
    cap = asset.caption(key)
    pal = asset.palette()
    imgs = sampler.generate(pipe, cap, n=n, seed=seed, transparent=asset.transparent, palette=pal,
                            guidance=asset.guidance, init=init, strength=strength, keep=keep)
    d = _cand_dir(asset, key)
    scores = _load_scores(d)
    ident, same = references(asset, key)
    names = []
    for i, img in enumerate(imgs):
        s = seed + i
        tag = f"s{s}" if init is None else f"e{s}_{int(round(strength * 100)):02d}"
        fname = f"{tag}.png"
        save_rgba(img, d / fname)
        fin, rep = finish(img, asset.targets, pal, anchor_figure=asset.transparent)
        sc = score(fin, view=asset.keyframes[key].view, targets=asset.targets, ref=ident, same_view_ref=same)
        _finish_penalty(sc, rep)
        meta = {"seed": s, "caption_sha": asset.caption_sha(key), "strength": None if init is None else strength,
                "guidance": asset.guidance, "score": sc.to_json()}
        if meta_extra:
            meta.update(meta_extra)
        scores[fname] = meta
        names.append(fname)
    _save_scores(d, scores)
    return names


def cmd_explore(args) -> int:
    from . import sampler

    pipe = sampler.load_pipeline()
    for a in _assets(args):
        keys = [args.key] if args.key else [k for k in a.keyframes if not a.raw_path(k).is_file() or args.redo]
        for k in keys:
            if k not in a.keyframes:
                print(f"{a.name}: no keyframe '{k}'", file=sys.stderr)
                return 1
            n = args.n or a.keyframes[k].candidates or a.candidates
            seed = args.seed if args.seed is not None else default_seed(a, k, args.round)
            names = _generate(a, k, n=n, seed=seed, pipe=pipe)
            _report_ranked(a, k, names)
    return 0


def cmd_edit(args) -> int:
    """img2img / inpaint from a picked keyframe or a PNG: new candidates for --key."""
    a = resolve_asset(args.assets[0], Path(args.project) if args.project else None)
    src = Path(args.source)
    if not src.is_file():
        src = a.raw_path(args.source)
    if not src.is_file():
        print(f"no source image '{args.source}' (a PNG path or a picked keyframe name)", file=sys.stderr)
        return 1
    init = load_rgba(src)
    if args.mirror:
        init = mirror(init)
    keep = None
    if args.keep:
        km = load_rgba(args.keep)
        keep = km[..., 3] == 255
    seed = args.seed if args.seed is not None else default_seed(a, args.key, args.round) + 5_000
    extra = {"init": str(args.source), "init_sha": file_sha(src), "mirror": bool(args.mirror),
             "keep": bool(args.keep)}
    names = _generate(a, args.key, n=args.n or 8, seed=seed, init=init, strength=args.strength, keep=keep,
                      meta_extra=extra)
    _report_ranked(a, args.key, names)
    return 0


def _report_ranked(a: Asset, key: str, names: list[str]) -> None:
    d = _cand_dir(a, key)
    scores = _load_scores(d)
    ranked = sorted(names, key=lambda f: scores[f]["score"]["penalty"])
    print(f"{a.name}/{key}: {len(names)} candidate(s) in {d}  (ranked sheet: {d / 'ranked.png'})")
    for f in ranked[:6]:
        s = scores[f]["score"]
        print(f"  {f:16s} penalty {s['penalty']:6.2f}  h={s['height']} sym={s['symmetry']} id={s['identity']}  {'; '.join(s['notes'])}")


def pick(a: Asset, key: str, candidate: str) -> Path:
    d = _cand_dir(a, key)
    f = candidate if candidate.endswith(".png") else (f"s{candidate}.png" if candidate.isdigit() else f"{candidate}.png")
    src = d / f
    if not src.is_file():
        raise SpecError(f"no candidate {src}")
    meta = _load_scores(d).get(f, {})
    dest = a.raw_path(key)
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)
    lock = a.lock()
    entry = {
        "caption_sha": a.caption_sha(key), "seed": meta.get("seed"), "strength": meta.get("strength"),
        "guidance": meta.get("guidance", a.guidance), "init": meta.get("init"), "init_sha": meta.get("init_sha"),
        "mirror": meta.get("mirror"), "candidate": f, "pixels_sha": file_sha(dest),
    }
    lock.setdefault("keyframes", {})[key] = {k: v for k, v in entry.items() if v is not None}
    try:
        from .sampler import weights_sha
        w = weights_sha()
        if w:
            lock["weights"] = w
    except Exception:  # noqa: BLE001 - torch-less Python
        pass
    a.save_lock(lock)
    return dest


def cmd_pick(args) -> int:
    a = resolve_asset(args.assets[0], Path(args.project) if args.project else None)
    dest = pick(a, args.key, args.candidate)
    print(f"picked {args.candidate} for {a.name}/{args.key} -> {dest}")
    for k in a.keyframes:
        if k != args.key and (_cand_dir(a, k) / "scores.json").is_file():
            _rescore(a, k)
    return 0


def cmd_parts(args) -> int:
    from .build import BuildResult, keyframe, labels_for
    from .rig import ROWS, labels_to_rgba

    for a in _assets(args):
        if a.output.get("type", "sheet") != "sheet":
            continue
        res = BuildResult(a.name)
        kfs, labels = {}, {}
        for row in ROWS:
            img = keyframe(a, row, res)
            if img is None:
                continue
            kfs[row] = img
            p = a.parts_path(row)
            if args.force and p.is_file() and not (row == "right" and a.mirror_right and not a.raw_path("right").is_file()):
                p.unlink()
            labels[row] = labels_for(a, row, img, res)
            if not p.is_file() and not (row == "right" and a.mirror_right and not a.raw_path("right").is_file()):
                save_rgba(labels_to_rgba(labels[row]), p)
                print(f"wrote {p}")
        if args.aseprite:
            from .aseprite import export_parts
            out = a.project.src(a.name) / f"{a.name}_parts.aseprite"
            export_parts(out, kfs, labels)
            print(f"wrote {out}")
        for e in res.errors:
            print("ERROR " + e, file=sys.stderr)
    return 0


def cmd_joints(args) -> int:
    """Writes each keyframe's proposed skeleton to joints/<key>.json (kept unless --force) and a picture of it, so a
    misplaced knee or hand can be fixed by editing the numbers; build reads the files when they exist."""
    import json

    from .build import BuildResult, joints_for, keyframe, labels_for
    from .motion import joints_overlay, load_poses
    from .rig import ROWS

    rc = 0
    for a in _assets(args):
        if a.motion_path is None:
            continue
        if not a.motion_path.is_file():
            print(f"ERROR {a.name}: motion file {a.motion_path} not found", file=sys.stderr)
            rc = 1
            continue
        poses = load_poses(a.motion_path)
        res = BuildResult(a.name)
        pics = []
        for row in ROWS:
            img = keyframe(a, row, res)
            if img is None:
                continue
            p = a.joints_path(row)
            if args.force and p.is_file():
                p.unlink()
            labels = labels_for(a, row, img, res)
            j = joints_for(a, row, img, labels, poses)
            if not p.is_file():
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_text(json.dumps(j, indent=1) + "\n", encoding="utf-8")
                print(f"wrote {p}")
            pics.append(joints_overlay(img, j))
        if pics:
            import numpy as np

            out = save_rgba(np.concatenate(pics, 1), a.project.scratch(a.name) / "joints.png")
            print(f"preview {out}")
    return rc


def cmd_build(args) -> int:
    from .build import build
    from .report import write_report

    rc = 0
    for a in _assets(args):
        game = _game(args, a)
        res = build(a, game, update_ui_heights=args.update_ui_heights, dry_run=args.dry_run)
        for p in res.written:
            print(f"wrote {p}")
        for n in res.notes:
            print(f"note  {n}")
        for e in res.errors:
            print(f"ERROR {e}", file=sys.stderr)
            rc = 1
        if res.ui_height is not None:
            print(f"{a.name}: uiHeight {res.ui_height}")
        if not args.dry_run and (res.sheet is not None or res.keyframes):
            print(f"report {write_report(a, res)}")
    return rc


def cmd_export_aseprite(args) -> int:
    from .aseprite import export_sheet
    from .build import BuildResult, rig_rows, frame_rows

    for a in _assets(args):
        if a.output.get("type", "sheet") != "sheet":
            continue
        res = BuildResult(a.name)
        split = bool(a.output.get("paperdolls", {}).get("weapon"))
        ref_body, ref_weap = rig_rows(a, res, split_weapons=split)
        body, weap = frame_rows(a, res)
        if split:
            ref = {r: [_over(b, w) for b, w in zip(ref_body[r], ref_weap[r])] for r in ref_body}
            layers = {"reference": ref, "body": body, "weapon": weap}
        else:
            layers = {"reference": ref_body, "body": body}
        out = a.aseprite_path
        export_sheet(out, layers)
        print(f"wrote {out}")
    return 0


def _over(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    from .imageops import over
    return over(a, b)


def cmd_import_aseprite(args) -> int:
    from .aseprite import read_layers
    from .build import BuildResult, labels_for, override_path, pixels_sha, rig_rows
    from .rig import COLUMNS, ROWS, rgba_to_labels

    for a in _assets(args):
        res = BuildResult(a.name)
        changed = 0
        p = a.aseprite_path
        if p.is_file():
            split = bool(a.output.get("paperdolls", {}).get("weapon"))
            base_body, base_weap = rig_rows(a, res, split_weapons=split)
            layers = read_layers(p)
            manifest_p = a.overrides_dir / "manifest.json"
            manifest = json.loads(manifest_p.read_text(encoding="utf-8")) if manifest_p.is_file() else {}
            for lname, base in (("body", base_body), ("weapon", base_weap)):
                frames = layers.get(lname, {})
                for idx, img in frames.items():
                    r, c = divmod(idx, COLUMNS)
                    if r >= len(ROWS) or ROWS[r] not in base:
                        continue
                    row = ROWS[r]
                    op = override_path(a, row, c, lname)
                    if np.array_equal(img, base[row][c]):
                        if op.is_file():
                            op.unlink()
                            manifest.pop(op.name, None)
                        continue
                    save_rgba(img, op)
                    manifest[op.name] = pixels_sha(base[row][c])
                    changed += 1
            a.overrides_dir.mkdir(parents=True, exist_ok=True)
            manifest_p.write_text(json.dumps(manifest, indent=2, sort_keys=True) + "\n", encoding="utf-8")
            print(f"{a.name}: {changed} frame override(s) in {a.overrides_dir}")
        pp = a.project.src(a.name) / f"{a.name}_parts.aseprite"
        if pp.is_file():
            from .build import keyframe
            layers = read_layers(pp)
            present = [r for r in ROWS if a.raw_path(r).is_file() or (r == "right" and a.mirror_right)]
            for i, row in enumerate([r for r in ROWS if r in present]):
                img = layers.get("parts", {}).get(i)
                kf = keyframe(a, row, res)
                if img is None or kf is None or (row == "right" and not a.raw_path("right").is_file()):
                    continue
                labels = rgba_to_labels(img, kf)
                from .rig import labels_to_rgba
                save_rgba(labels_to_rgba(labels), a.parts_path(row))
                print(f"{a.name}: parts for {row} -> {a.parts_path(row)}")
    return 0


def cmd_palette(args) -> int:
    """Write the asset's own palette file (its last `palette` entry) from a picked keyframe plus shared files."""
    from .imageops import colours, read_hex_file, srgb_to_oklab, to_hex

    a = resolve_asset(args.assets[0], Path(args.project) if args.project else None)
    if not a.palette_files:
        print(f"{a.name}: the spec lists no palette files", file=sys.stderr)
        return 1
    src = a.raw_path(args.source)
    if not src.is_file():
        print(f"{a.name}: no picked '{args.source}'", file=sys.stderr)
        return 1
    own = a.palette_files[-1]
    cols = [colours(load_rgba(src))]
    for f in a.palette_files[:-1]:
        p = a.project.palettes / f
        if p.is_file():
            cols.append(read_hex_file(p))
    allc = np.unique(np.concatenate([c for c in cols if len(c)]), axis=0)
    lab = srgb_to_oklab(allc)
    order = np.lexsort((lab[:, 0], np.round(np.degrees(np.arctan2(lab[:, 2], lab[:, 1])) / 30)))
    out = a.project.palettes / own
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(f"; {a.name}: from {args.source} + {', '.join(a.palette_files[:-1]) or 'nothing else'}\n"
                   + "\n".join(to_hex(c) for c in allc[order]) + "\n", encoding="utf-8")
    print(f"wrote {out} ({len(allc)} colours)")
    return 0


def cmd_lint(args) -> int:
    from .lint import lint

    rc = 0
    for a in _assets(args):
        r = lint(a, _game(args, a))
        status = "FAIL" if r.errors else "ok"
        print(f"[{status}] {a.name}")
        for e in r.errors:
            print(f"   error   {e}")
        for w in r.warnings:
            print(f"   warning {w}")
        if r.errors:
            rc = 1
    return rc


def cmd_serve(args) -> int:
    from .serve import serve

    project = Project.find(Path(args.project) if args.project else Path.cwd())
    return serve(project, port=args.port)


def cmd_status(args) -> int:
    for a in _assets(args):
        lock = a.lock().get("keyframes", {})
        miss = a.missing_keys()
        stale = a.stale_keys()
        todo = [n for n, done in _steps(a) if not done]
        print(f"{a.name:16s} {a.kind:8s} picked {len(lock)}/{len(a.keyframes)}"
              + (f"  missing {miss}" if miss else "") + (f"  stale {stale}" if stale else "")
              + (f"  to do: {', '.join(todo)}" if todo else "  ready to build"))
    return 0


# -------------------------------------------------------------------------------------------- pipeline steps

ENGINE_ROOT = Path(__file__).resolve().parents[3]

ATTACK_STYLES = ("twin", "chop", "thrust", "slash", "cast")


def cmd_poses(args) -> int:
    """Writes each asset's motion file from its hero spec body (`artgen hero-poses`, run through the engine's
    Gradle build), unless it is there already (--force rewrites it)."""
    import os
    import subprocess

    rc = 0
    for a in _assets(args):
        src = a.motion_source
        if src is None or a.motion_path is None:
            continue
        heroes, body = src
        out = a.motion_path
        if out.is_file() and not args.force:
            print(f"{a.name}: {out.name} is there (--force to rewrite)")
            continue
        if not heroes.is_file():
            print(f"ERROR {a.name}: hero spec {heroes} not found", file=sys.stderr)
            rc = 1
            continue
        out.parent.mkdir(parents=True, exist_ok=True)
        gradlew = ENGINE_ROOT / ("gradlew.bat" if os.name == "nt" else "gradlew")
        run_args = f"hero-poses --spec '{heroes.resolve()}' --body {body} --out '{out.resolve()}'"
        r = subprocess.run([str(gradlew), "-q", ":artgen:run", f"--args={run_args}"], cwd=ENGINE_ROOT)
        if r.returncode != 0 or not out.is_file():
            print(f"ERROR {a.name}: hero-poses failed (exit {r.returncode})", file=sys.stderr)
            rc = 1
            continue
        print(f"wrote {out}")
    return rc


def _steps(a: Asset) -> list[tuple[str, bool]]:
    from .rig import ROWS

    rows = [r for r in ROWS if a.raw_path(r).is_file() or (r == "right" and a.mirror_right)]
    out = [("picks", not a.missing_keys())]
    if a.motion_path is not None:
        out.append(("poses", a.motion_path.is_file()))
        out.append(("parts", bool(rows) and all(a.parts_path(r).is_file() for r in rows)))
        out.append(("joints", bool(rows) and all(a.joints_path(r).is_file() for r in rows)))
    return out


def cmd_prepare(args) -> int:
    """Every step between picked keyframes and `build` that needs no GPU, in order: the motion file, the part
    masks, the skeletons. Steps already done are kept unless --force. Prints what to review and what is next."""
    rc = 0
    for a in _assets(args):
        if a.output.get("type", "sheet") != "sheet":
            continue
        miss = a.missing_keys()
        if miss:
            print(f"{a.name}: keyframes not picked yet {miss}: run `explore {a.name}` then `pick` (or `serve`)")
            continue
        ns = argparse.Namespace(assets=[str(a.path)], project=args.project, all=False, force=args.force,
                                aseprite=True)
        if a.motion_source is not None:
            rc |= cmd_poses(ns)
        rc |= cmd_parts(ns)
        if a.motion_path is not None:
            rc |= cmd_joints(ns)
        scratch = a.project.scratch(a.name)
        print(f"{a.name}: review the part masks ({a.project.src(a.name) / (a.name + '_parts.aseprite')}, then "
              f"`import-aseprite`) and the skeletons ({scratch / 'joints.png'}, fix joints/<row>.json by hand), then "
              f"`build {a.name}`")
    return rc


def cmd_new(args) -> int:
    """Writes a starting spec for a new character: the output ids, the attack style and the motion source are
    filled in; the subject, identity and keyframe poses are placeholders to write before `explore`."""
    project = Project.find(Path(args.project) if args.project else Path.cwd())
    name = args.name[0]
    path = project.asset_path(name)
    if path.exists():
        print(f"error: {path} already exists", file=sys.stderr)
        return 1
    output: dict = {"type": "sheet", "spriteId": args.sprite}
    if args.weapon is not None:
        output["paperdolls"] = {"weapon": args.weapon}
    spec: dict = {
        "name": name,
        "kind": "hero",
        "about": "TODO: what this asset is and where it is used.",
        "output": output,
        "palette": ["base.hex", f"{name}.hex"],
        "subject": "TODO: one line, e.g. 'A broad-shouldered young warrior'",
        "identity": [
            "TODO: hair, face and eyes",
            "TODO: torso clothing and its colours",
            "TODO: legs and boots",
            "TODO: what is held in each hand, and how",
        ],
        "mirrorRight": False,
        "rig": "biped",
        "attack": args.attack,
        "accent": "#42f0ea",
        "keyframes": {
            "down": {"pose": "stands in a relaxed ready stance, feet apart, TODO: how the weapon is held"},
            "left": {"pose": "stands turned fully sideways toward the left in a ready stance, one foot in front of "
                             "the other, TODO: how the weapon is held",
                     "extra": ["The body is turned ninety degrees, so only the side of the torso, one shoulder and one "
                               "arm are seen, and the legs overlap one behind the other"]},
            "right": {"pose": "stands turned fully sideways toward the right in a ready stance, one foot in front of "
                              "the other, TODO: how the weapon is held",
                      "extra": ["The body is turned ninety degrees, so only the side of the torso, one shoulder and "
                                "one arm are seen, and the legs overlap one behind the other"]},
            "up": {"pose": "stands in a relaxed ready stance, TODO: how the weapon is held"},
        },
    }
    if args.heroes and args.body is not None:
        spec["motion"] = {"heroes": args.heroes, "body": args.body, "file": "poses.json"}
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(spec, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {path}: fill in the TODOs, add {name}.hex to the palettes, then `caption {name}` and `explore {name}`")
    return 0


# ------------------------------------------------------------------------------------------------------ parser


def build_parser() -> argparse.ArgumentParser:
    ap = argparse.ArgumentParser(prog="artgen rd-build", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", action="version", version=TOOL_VERSION)
    sub = ap.add_subparsers(dest="cmd", required=True)

    def common(p, many=True):
        p.add_argument("assets", nargs="*" if many else 1, help="asset names or spec paths (default: all)")
        p.add_argument("--project", help="folder holding art-specs/rd (default: found from the current folder)")
        return p

    p = common(sub.add_parser("caption", help="print the composed captions"))
    p.add_argument("--key")
    p.set_defaults(fn=cmd_caption)

    p = common(sub.add_parser("status", help="picked / missing / stale keyframes and pipeline steps per asset"))
    p.set_defaults(fn=cmd_status)

    p = sub.add_parser("new", help="write a starting spec for a new character")
    p.add_argument("name", nargs=1)
    p.add_argument("--project", help="folder holding art-specs/rd (default: found from the current folder)")
    p.add_argument("--sprite", type=int, required=True, help="sprite sheet id the body is written to")
    p.add_argument("--weapon", type=int, help="paperdoll id the weapon layer is written to")
    p.add_argument("--attack", choices=ATTACK_STYLES, default="slash")
    p.add_argument("--heroes", help="hero spec (from the project root) whose body gives the motion")
    p.add_argument("--body", type=int, help="body id in that hero spec")
    p.set_defaults(fn=cmd_new)

    p = common(sub.add_parser("poses", help="write the motion file from the spec's hero body (artgen hero-poses)"))
    p.add_argument("--force", action="store_true")
    p.set_defaults(fn=cmd_poses)

    p = common(sub.add_parser("prepare", help="after picking: motion file, part masks, skeletons (no GPU)"))
    p.add_argument("--force", action="store_true", help="redo steps that are already done")
    p.set_defaults(fn=cmd_prepare)

    p = common(sub.add_parser("explore", help="(GPU) generate ranked candidates for unpicked keyframes"))
    p.add_argument("--key")
    p.add_argument("-n", type=int)
    p.add_argument("--seed", type=int)
    p.add_argument("--round", type=int, default=0, help="next batch of default seeds")
    p.add_argument("--redo", action="store_true", help="also explore keyframes that are already picked")
    p.set_defaults(fn=cmd_explore)

    p = common(sub.add_parser("edit", help="(GPU) img2img / inpaint candidates from an image"), many=False)
    p.add_argument("--key", required=True, help="keyframe the candidates are for")
    p.add_argument("--from", dest="source", required=True, help="a PNG, or a picked keyframe name (e.g. left)")
    p.add_argument("--strength", type=float, default=0.45, help="0.2 cleans up, 0.45 changes pose, 0.7 redesigns")
    p.add_argument("--mirror", action="store_true", help="mirror the source first (derive right from left)")
    p.add_argument("--keep", help="PNG whose opaque pixels are kept exactly (inpaint the rest)")
    p.add_argument("-n", type=int)
    p.add_argument("--seed", type=int)
    p.add_argument("--round", type=int, default=0)
    p.set_defaults(fn=cmd_edit)

    p = common(sub.add_parser("pick", help="lock a candidate as a keyframe"), many=False)
    p.add_argument("--key", required=True)
    p.add_argument("--candidate", required=True, help="file name (s123.png), stem or seed")
    p.set_defaults(fn=cmd_pick)

    p = common(sub.add_parser("parts", help="write proposed part masks (and an Aseprite file to fix them)"))
    p.add_argument("--force", action="store_true", help="replace existing masks with fresh proposals")
    p.add_argument("--aseprite", action="store_true", help="also write <name>_parts.aseprite")
    p.set_defaults(fn=cmd_parts)

    p = common(sub.add_parser("joints", help="write the keyframes' skeletons for motion transfer (to check or fix)"))
    p.add_argument("--force", action="store_true", help="replace existing joint files with fresh proposals")
    p.set_defaults(fn=cmd_joints)

    p = common(sub.add_parser("build", help="finish, rig and write game files (no GPU)"))
    p.add_argument("--game", help="game folder (default: <project>/game)")
    p.add_argument("--update-ui-heights", action="store_true")
    p.add_argument("--dry-run", action="store_true")
    p.add_argument("--all", action="store_true")
    p.set_defaults(fn=cmd_build)

    p = common(sub.add_parser("export-aseprite", help="write <name>.aseprite for hand clean-up"))
    p.set_defaults(fn=cmd_export_aseprite)

    p = common(sub.add_parser("import-aseprite", help="read edits back as frame overrides and part masks"))
    p.set_defaults(fn=cmd_import_aseprite)

    p = common(sub.add_parser("palette", help="write the asset's palette file from a picked keyframe"), many=False)
    p.add_argument("--from", dest="source", default="down")
    p.set_defaults(fn=cmd_palette)

    p = common(sub.add_parser("lint", help="check built sheets (exit 1 on errors)"))
    p.add_argument("--game")
    p.set_defaults(fn=cmd_lint)

    p = sub.add_parser("serve", help="pick UI: ranked candidates, pick / reject in the browser")
    p.add_argument("--project")
    p.add_argument("--port", type=int, default=7071)
    p.set_defaults(fn=cmd_serve)
    return ap


def main(argv: Optional[list[str]] = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        return int(args.fn(args) or 0)
    except SpecError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    except RuntimeError as e:   # Aseprite missing or failing
        print(f"error: {e}", file=sys.stderr)
        return 1
