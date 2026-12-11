"""The no-GPU build: committed picks -> finished keyframes -> rigged 23x4 sheet -> overrides -> game files.

Writes only the files an asset spec's `output` names (and its scratch folder), and says which.
"""

from __future__ import annotations

import hashlib
import json
import re
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Optional

import numpy as np

from .finish import FinishReport, finish, fit_icon
from .imageops import binarize, load_rgba, mirror, save_rgba
from .rig import CLIP_START, CLIPS, COLUMNS, PART_IDS, ROWS, Rig, auto_parts, render_row, rgba_to_labels
from .spec import Asset, SpecError

CELL = 64
WEAPON_PARTS = {"weapon_l", "weapon_r"}


@dataclass
class BuildResult:
    asset: str
    written: list[Path] = field(default_factory=list)
    notes: list[str] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)
    keyframes: dict[str, np.ndarray] = field(default_factory=dict)
    finish_reports: dict[str, FinishReport] = field(default_factory=dict)
    sheet: Optional[np.ndarray] = None
    ui_height: Optional[int] = None


def pixels_sha(arr: np.ndarray) -> str:
    return hashlib.sha256(np.ascontiguousarray(arr).tobytes()).hexdigest()[:16]


def _swap_lr(labels: np.ndarray) -> np.ndarray:
    out = labels[:, ::-1].copy()
    pairs = [("arm_l", "arm_r"), ("leg_l", "leg_r"), ("weapon_l", "weapon_r")]
    res = out.copy()
    for a, b in pairs:
        res[out == PART_IDS[a]] = PART_IDS[b]
        res[out == PART_IDS[b]] = PART_IDS[a]
    return res


def keyframe(asset: Asset, key: str, res: BuildResult) -> Optional[np.ndarray]:
    """A finished keyframe (cached in res); `right` falls back to a mirrored `left` when the spec allows it."""
    if key in res.keyframes:
        return res.keyframes[key]
    p = asset.raw_path(key)
    if not p.is_file():
        if key == "right" and asset.mirror_right:
            left = keyframe(asset, "left", res)
            if left is None:
                return None
            res.keyframes[key] = mirror(left)
            return res.keyframes[key]
        res.errors.append(f"{asset.name}: no pick for keyframe '{key}' ({p})")
        return None
    out, rep = finish(load_rgba(p), asset.targets, asset.palette(), anchor_figure=asset.transparent)
    res.finish_reports[key] = rep
    if rep.needs_regen:
        res.errors.append(f"{asset.name}/{key}: {rep.line()}")
    elif rep.notes:
        res.notes.append(f"{asset.name}/{key}: {rep.line()}")
    res.keyframes[key] = out
    return out


def labels_for(asset: Asset, key: str, img: np.ndarray, res: BuildResult) -> np.ndarray:
    p = asset.parts_path(key)
    if p.is_file():
        from PIL import Image

        lab_img = np.asarray(Image.open(p).convert("RGBA"), np.uint8)
        return rgba_to_labels(lab_img, img)
    if key == "right" and asset.mirror_right and not asset.raw_path("right").is_file():
        left = keyframe(asset, "left", res)
        return _swap_lr(labels_for(asset, "left", left, res))
    res.notes.append(f"{asset.name}/{key}: parts proposed automatically (run `rd-build parts` to review)")
    return auto_parts(img, key if key in ("left", "right") else asset.keyframes[key].view, asset.parts_colours)


def accent(asset: Asset) -> tuple[int, int, int]:
    h = str(asset.raw.get("accent", "#42f0ea")).lstrip("#")
    return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def override_path(asset: Asset, row: str, col: int, layer: str = "body") -> Path:
    suffix = "" if layer == "body" else f"_{layer}"
    return asset.overrides_dir / f"{row}_{col:02d}{suffix}.png"


def joints_for(asset: Asset, key: str, img: np.ndarray, labels: np.ndarray, poses: dict) -> dict:
    """The keyframe's skeleton: `joints/<key>.json` when someone fixed it by hand, else proposed from the parts."""
    from .motion import propose_joints

    path = asset.joints_path(key)
    if path.is_file():
        return json.loads(path.read_text(encoding="utf-8"))
    return propose_joints(binarize(img), labels, key, poses["rows"][key]["idle"][0])


def motion_rows(asset: Asset, res: BuildResult, *, split_weapons: bool) -> tuple[dict[str, list[np.ndarray]], dict[str, list[np.ndarray]]]:
    """Rows animated by motion transfer from the poser's joints (see motion.py)."""
    from .motion import MotionRig, effects, load_poses

    poses = load_poses(asset.motion_path)
    body_rows: dict[str, list[np.ndarray]] = {}
    weapon_rows: dict[str, list[np.ndarray]] = {}
    for row in ROWS:
        img = keyframe(asset, row, res)
        if img is None:
            continue
        labels = labels_for(asset, row, img, res)
        mr = MotionRig(img, labels, row, poses, joints=joints_for(asset, row, img, labels, poses), attack=asset.attack)
        frames = mr.all_frames()
        effects(mr, Rig(img, labels, row, attack=asset.attack, accent=accent(asset)), frames)
        flat = [mf for clip, n in CLIPS for mf in frames.get(clip, [])[:n]]
        if split_weapons:
            body = []
            for mf in flat:
                b = mf.image.copy()
                b[mf.weapons[..., 3] == 255] = 0
                body.append(b)
            body_rows[row] = body
            weapon_rows[row] = [mf.weapons for mf in flat]
        else:
            body_rows[row] = [mf.image for mf in flat]
    return body_rows, weapon_rows


def rig_rows(asset: Asset, res: BuildResult, *, split_weapons: bool) -> tuple[dict[str, list[np.ndarray]], dict[str, list[np.ndarray]]]:
    body_rows: dict[str, list[np.ndarray]] = {}
    weapon_rows: dict[str, list[np.ndarray]] = {}
    if asset.motion_path is not None:
        if not asset.motion_path.is_file():
            raise SpecError(f"{asset.name}: motion file {asset.motion_path} not found (write it with artgen hero-poses)")
        body_rows, weapon_rows = motion_rows(asset, res, split_weapons=split_weapons)
    for row in ROWS:
        if row in body_rows:
            continue
        img = keyframe(asset, row, res)
        if img is None:
            continue
        labels = labels_for(asset, row, img, res)
        rig = Rig(img, labels, row, attack=asset.attack, accent=accent(asset))
        if split_weapons:
            body_rows[row] = render_row(rig, exclude=WEAPON_PARTS)
            weapon_rows[row] = render_row(rig, only=WEAPON_PARTS)
        else:
            body_rows[row] = render_row(rig)
    # action keyframes replace single frames: "<clip>_<dir>" with "frame": index in the clip
    for key, kf in asset.keyframes.items():
        if "_" not in key or key.split("_")[0] not in CLIP_START:
            continue
        clip, row = key.split("_", 1)
        if row not in body_rows:
            continue
        img = keyframe(asset, key, res)
        if img is None:
            continue
        col = CLIP_START[clip] + int(kf.frame or 0)
        if split_weapons:
            labels = labels_for(asset, key, img, res)
            body = img.copy()
            body[np.isin(labels, [PART_IDS[w] for w in WEAPON_PARTS])] = 0
            weap = img.copy()
            weap[~np.isin(labels, [PART_IDS[w] for w in WEAPON_PARTS])] = 0
            body_rows[row][col], weapon_rows[row][col] = body, weap
        else:
            body_rows[row][col] = img
    return body_rows, weapon_rows


def apply_overrides(asset: Asset, rows: dict[str, list[np.ndarray]], layer: str, res: BuildResult) -> int:
    manifest_p = asset.overrides_dir / "manifest.json"
    manifest = json.loads(manifest_p.read_text(encoding="utf-8")) if manifest_p.is_file() else {}
    n = 0
    for row, frames in rows.items():
        for col in range(len(frames)):
            p = override_path(asset, row, col, layer)
            if not p.is_file():
                continue
            base_sha = manifest.get(p.name)
            if base_sha and base_sha != pixels_sha(frames[col]):
                res.notes.append(f"{asset.name}: override {p.name} was drawn over a frame that has since changed; check it")
            frames[col] = load_rgba(p)
            n += 1
    return n


def assemble(rows: dict[str, list[np.ndarray]]) -> np.ndarray:
    sheet = np.zeros((CELL * len(ROWS), CELL * COLUMNS, 4), np.uint8)
    for r, row in enumerate(ROWS):
        for c, fr in enumerate(rows.get(row, [])):
            sheet[r * CELL:(r + 1) * CELL, c * CELL:(c + 1) * CELL] = fr
    return sheet


def visible_height(sheet: np.ndarray) -> int:
    cell = sheet[:CELL, :CELL, 3]
    ys = np.nonzero(cell.any(axis=1))[0]
    return int(CELL - ys.min()) if len(ys) else 0


def frame_rows(asset: Asset, res: BuildResult) -> tuple[dict[str, list[np.ndarray]], dict[str, list[np.ndarray]]]:
    """The final frames (rig + action keyframes + overrides) without writing anything: used by build and export."""
    split = bool(asset.output.get("paperdolls", {}).get("weapon"))
    body, weap = rig_rows(asset, res, split_weapons=split)
    # effects (smears, rings, flashes) are drawn in fixed colours: snap every frame to the asset's palette
    pal = asset.palette()
    if pal is not None and len(pal):
        from .imageops import remap_palette
        for rows in (body, weap):
            for row in rows:
                rows[row] = [remap_palette(f, pal)[0] for f in rows[row]]
    apply_overrides(asset, body, "body", res)
    if split:
        apply_overrides(asset, weap, "weapon", res)
    return body, weap


def build(asset: Asset, game: Optional[Path], *, update_ui_heights: bool = False, dry_run: bool = False) -> BuildResult:
    res = BuildResult(asset.name)
    out = asset.output
    scratch = asset.project.scratch(asset.name)
    kind = out.get("type", "sheet")

    if kind == "sheet":
        body, weap = frame_rows(asset, res)
        if len(body) < len(ROWS):
            res.errors.append(f"{asset.name}: missing rows {[r for r in ROWS if r not in body]}")
            return res
        sheet = assemble(body)
        res.sheet = sheet
        res.ui_height = visible_height(sheet)
        if not dry_run:
            res.written.append(save_rgba(sheet, scratch / f"{asset.name}_sheet.png"))
            if game is not None and out.get("spriteId"):
                res.written.append(save_rgba(sheet, game / "assets" / "sprites" / f"{int(out['spriteId'])}.png"))
            wid = out.get("paperdolls", {}).get("weapon")
            if wid:
                wsheet = assemble(weap)
                res.written.append(save_rgba(wsheet, scratch / f"{asset.name}_weapon.png"))
                if game is not None:
                    res.written.append(save_rgba(wsheet, game / "assets" / "paperdolls" / f"{int(wid)}.png"))
            # gear fitted to another body would sit wrong on this one: a transparent per-body variant hides it
            # (paperdolls/<id>_b<body>.png, read by the engine instead of <id>.png on that body)
            if game is not None and out.get("spriteId"):
                for pid in out.get("hidePaperdolls", []):
                    res.written.append(save_rgba(np.zeros_like(sheet),
                                                 game / "assets" / "paperdolls" / f"{int(pid)}_b{int(out['spriteId'])}.png"))
            if game is not None and update_ui_heights and out.get("spriteId"):
                p = update_game_ui_heights(game, {int(out["spriteId"]): res.ui_height})
                if p:
                    res.written.append(p)
    elif kind in ("icon", "still"):
        key = next(iter(asset.keyframes))
        p = asset.raw_path(key)
        if not p.is_file():
            res.errors.append(f"{asset.name}: no pick for keyframe '{key}' ({p})")
            return res
        if kind == "icon":
            size = int(out.get("size", 64))
            img, rep = fit_icon(load_rgba(p), size, float(asset.targets.get("fill", 0.8)), asset.palette())
            dest = game / "assets" / "icons" / f"{int(out['iconId'])}.png" if game is not None and out.get("iconId") else None
        else:
            img, rep = finish(load_rgba(p), asset.targets, asset.palette(), anchor_figure=asset.transparent)
            dest = game / "assets" / out["path"] if game is not None and out.get("path") else None
        ov = asset.overrides_dir / f"{key}.png"
        if ov.is_file():
            img = load_rgba(ov)
        res.finish_reports[key] = rep
        res.keyframes[key] = img
        if rep.needs_regen:
            res.errors.append(f"{asset.name}/{key}: {rep.line()}")
        elif rep.notes:
            res.notes.append(f"{asset.name}/{key}: {rep.line()}")
        if not dry_run:
            res.written.append(save_rgba(img, scratch / f"{asset.name}.png"))
            if dest is not None:
                res.written.append(save_rgba(img, dest))
    stale = asset.stale_keys()
    if stale:
        res.notes.append(f"{asset.name}: caption changed since pick for {stale} (re-explore or re-pick)")
    return res


_UI_RE = re.compile(r'("uiHeights"\s*:\s*)\{[^{}]*\}', re.S)


def update_game_ui_heights(game: Path, heights: dict[int, int]) -> Optional[Path]:
    """Merge heights into game.json `sprites.uiHeights`, keeping the rest of the file as it is."""
    gj = game / "game.json"
    if not gj.is_file() or not heights:
        return None
    raw = gj.read_text(encoding="utf-8")
    data = json.loads(raw)
    existing = {int(k): int(v) for k, v in data.get("sprites", {}).get("uiHeights", {}).items()}
    if all(existing.get(k) == v for k, v in heights.items()):
        return None
    existing.update(heights)
    m = _UI_RE.search(raw)
    if not m:
        return None
    line_start = raw.rfind("\n", 0, m.start()) + 1
    indent = re.match(r"[ \t]*", raw[line_start:m.start()]).group(0)
    inner = indent + "    "
    body = "{\n" + ",\n".join(f'{inner}"{k}": {v}' for k, v in sorted(existing.items())) + f"\n{indent}}}"
    gj.write_text(raw[:m.start()] + m.group(1) + body + raw[m.end():], encoding="utf-8")
    return gj
