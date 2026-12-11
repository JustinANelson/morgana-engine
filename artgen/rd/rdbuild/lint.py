"""Sprite lint for rd-built assets: the checks a sheet must pass before it ships.

Errors fail `rd-build lint`; warnings are printed. Checks run on the files in the game, so a hand edit made outside
the pipeline is caught too.
"""

from __future__ import annotations

import json
from dataclasses import dataclass, field
from pathlib import Path
from typing import Optional

import numpy as np

from .imageops import bbox, colours, load_rgba, srgb_to_oklab
from .rig import CLIP_START, CLIPS, COLUMNS, ROWS
from .score import identity_distance
from .spec import Asset

CELL = 64
LOOPING = ("idle", "walk")


@dataclass
class LintResult:
    asset: str
    errors: list[str] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)


def _cells(sheet: np.ndarray, row: int) -> list[np.ndarray]:
    return [sheet[row * CELL:(row + 1) * CELL, c * CELL:(c + 1) * CELL] for c in range(COLUMNS)]


def lint_sheet(asset: Asset, sheet: np.ndarray, res: LintResult) -> None:
    t = asset.targets
    if sheet.shape[:2] != (CELL * len(ROWS), CELL * COLUMNS):
        res.errors.append(f"sheet is {sheet.shape[1]}x{sheet.shape[0]}, expected {CELL * COLUMNS}x{CELL * len(ROWS)}")
        return
    alpha = np.unique(sheet[..., 3])
    if not set(alpha.tolist()) <= {0, 255}:
        res.errors.append("semi-transparent pixels")
    pal = asset.palette()
    if pal is not None and len(pal):
        allowed = {tuple(c) for c in pal.tolist()}
        extra = [c for c in colours(sheet).tolist() if tuple(c) not in allowed]
        if extra:
            res.errors.append(f"{len(extra)} colour(s) outside the palette, e.g. #{extra[0][0]:02x}{extra[0][1]:02x}{extra[0][2]:02x}")
    n_col = len(colours(sheet))
    if n_col > t.get("maxColors", 999) + 8:   # effects add a few colours over a keyframe's budget
        res.warnings.append(f"{n_col} colours in the sheet (budget {t['maxColors']})")
    idle_refs = {}
    for r, row in enumerate(ROWS):
        cells = _cells(sheet, r)
        for c, cell in enumerate(cells):
            if bbox(cell) is None:
                res.errors.append(f"{row} column {c} is empty")
        idle_refs[row] = cells[0]
        for clip in LOOPING:
            s = CLIP_START[clip]
            n = dict(CLIPS)[clip]
            feet = [bbox(cells[s + k])[3] for k in range(n) if bbox(cells[s + k]) is not None]
            if feet and max(feet) - min(feet) > 1 and clip == "idle":
                res.errors.append(f"{row} {clip}: feet move {max(feet) - min(feet)}px (max 1)")
            elif feet and max(feet) - min(feet) > 2:
                res.warnings.append(f"{row} {clip}: feet move {max(feet) - min(feet)}px")
        b = bbox(cells[0])
        if b is not None and "height" in t:
            h = b[3] - b[1] + 1
            if abs(h - t["height"]) > t.get("heightTolerance", 2) + 1:
                res.errors.append(f"{row} idle stands {h}px tall (target {t['height']})")
            if b[3] != t.get("footY", 60):
                res.warnings.append(f"{row} idle feet on row {b[3]} (target {t.get('footY', 60)})")
    if "down" in idle_refs:
        for row in ("left", "right", "up"):
            d = identity_distance(idle_refs[row], idle_refs["down"])
            if d > 0.45:
                res.errors.append(f"{row} looks like a different character from down (colour distance {d:.2f})")
            elif d > 0.3:
                res.warnings.append(f"{row} colours drift from down ({d:.2f})")


def lint(asset: Asset, game: Optional[Path]) -> LintResult:
    res = LintResult(asset.name)
    out = asset.output
    kind = out.get("type", "sheet")
    for k in asset.missing_keys():
        res.errors.append(f"no pick for keyframe '{k}'")
    for k in asset.stale_keys():
        res.warnings.append(f"caption for '{k}' changed since it was picked")
    if game is None:
        return res
    if kind == "sheet" and out.get("spriteId"):
        p = game / "assets" / "sprites" / f"{int(out['spriteId'])}.png"
        if not p.is_file():
            res.errors.append(f"{p} missing (run rd-build build)")
        else:
            lint_sheet(asset, load_rgba(p), res)
        _check_procedural_claims(asset, game, res)
    elif kind == "icon" and out.get("iconId"):
        p = game / "assets" / "icons" / f"{int(out['iconId'])}.png"
        if not p.is_file():
            res.errors.append(f"{p} missing (run rd-build build)")
        else:
            img = load_rgba(p)
            size = int(out.get("size", 64))
            if img.shape[:2] != (size, size):
                res.errors.append(f"icon is {img.shape[1]}x{img.shape[0]}, expected {size}x{size}")
    return res


def _check_procedural_claims(asset: Asset, game: Path, res: LintResult) -> None:
    """Warn when a procedural art spec would also write this sprite id (it would overwrite the rd-built sheet)."""
    sid = int(asset.output["spriteId"])
    specs = asset.project.root / "art-specs"
    for name, key in (("heroes.json", "bodies"), ("monsters.json", "monsters"), ("objects.json", "objects")):
        p = specs / name
        if not p.is_file():
            continue
        data = json.loads(p.read_text(encoding="utf-8"))
        for e in data.get(key, []):
            if int(e.get("id", -1)) == sid and e.get("sheet", True):
                res.errors.append(f"art-specs/{name} also draws sprite {sid}: set \"sheet\": false there")
    wid = asset.output.get("paperdolls", {}).get("weapon")
    hp = specs / "heroes.json"
    if wid and hp.is_file():
        for g in json.loads(hp.read_text(encoding="utf-8")).get("gear", []):
            if int(g.get("id", -1)) == int(wid):
                res.errors.append(f"art-specs/heroes.json also draws paperdoll {wid}: remove that gear entry")
