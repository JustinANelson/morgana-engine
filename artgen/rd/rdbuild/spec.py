"""Asset specs, the shared style file, caption composition and the lock file.

A game keeps:

    art-specs/rd/style.json            shared style blocks, view sentences and size targets per asset kind
    art-specs/rd/assets/<name>.json    one asset: subject, identity sentences, keyframes, output ids
    art-specs/palettes/*.hex           master palettes
    art-src/rd/<name>/                 committed: lock.json, raw/ picks, parts/ masks, overrides/, <name>.aseprite
    build/rd/<name>/                   scratch: candidates, reports (gitignored)

Captions are never written by hand one by one: subject + pose, identity, view, framing, background and rendering are
joined in the order RD Flow 64 was trained on (see rd-flow-64/PROMPTING.md), so one identity edit reaches every view.
"""

from __future__ import annotations

import hashlib
import json
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Optional

import numpy as np

from . import TOOL_VERSION
from .imageops import read_hex_file

DIRECTIONS = ("down", "left", "right", "up")
VIEW_FOR_DIRECTION = {"down": "front", "left": "left", "right": "right", "up": "back"}

DEFAULT_TARGETS = {
    "hero": {"height": 46, "heightTolerance": 2, "footY": 60, "centerX": 32, "maxColors": 32},
    "monster": {"height": 40, "heightTolerance": 3, "footY": 60, "centerX": 32, "maxColors": 32},
    "icon": {"fill": 0.8, "maxColors": 24},
    "prop": {"height": 48, "heightTolerance": 4, "footY": 62, "centerX": 32, "maxColors": 32},
    "portrait": {"maxColors": 48},
}


class SpecError(ValueError):
    pass


def sha(text: str) -> str:
    return hashlib.sha256(text.encode("utf-8")).hexdigest()[:16]


def file_sha(path: Path) -> str:
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()[:16]


@dataclass
class Project:
    """Where a game keeps its rd-build files. `root` is the folder holding `art-specs/`."""

    root: Path

    @staticmethod
    def find(start: Path) -> "Project":
        cur = start.resolve()
        if cur.is_file():
            cur = cur.parent
        for p in [cur, *cur.parents]:
            if (p / "art-specs" / "rd").is_dir():
                return Project(p)
        raise SpecError(f"no art-specs/rd folder above {start}")

    @property
    def specs(self) -> Path:
        return self.root / "art-specs" / "rd"

    @property
    def style_path(self) -> Path:
        return self.specs / "style.json"

    @property
    def palettes(self) -> Path:
        return self.root / "art-specs" / "palettes"

    def asset_path(self, name: str) -> Path:
        return self.specs / "assets" / f"{name}.json"

    def src(self, name: str) -> Path:
        return self.root / "art-src" / "rd" / name

    def scratch(self, name: str) -> Path:
        return self.root / "build" / "rd" / name

    def all_assets(self) -> list[Path]:
        d = self.specs / "assets"
        return sorted(d.glob("*.json")) if d.is_dir() else []


@dataclass
class Keyframe:
    key: str            # "down", "left", "right", "up", or "<clip>_<dir>" for an action keyframe
    view: str           # "front", "back", "left", "right", "three-quarter", ...
    pose: str           # the pose sentence fragment (after the subject)
    extra: list[str] = field(default_factory=list)   # extra sentences only this keyframe needs
    frame: Optional[int] = None                       # for action keyframes: which frame of the clip it replaces
    candidates: Optional[int] = None


@dataclass
class Asset:
    name: str
    kind: str
    subject: str
    identity: list[str]
    keyframes: dict[str, Keyframe]
    output: dict[str, Any]
    palette_files: list[str]
    mirror_right: bool
    rig: str
    attack: str
    parts_colours: dict[str, list[str]]
    secondary: list[str]
    raw: dict[str, Any]
    path: Path
    project: Project
    style: dict[str, Any]

    # ------------------------------------------------------------------------------------------------ style lookups
    @property
    def kind_style(self) -> dict[str, Any]:
        return self.style.get("kinds", {}).get(self.kind, {})

    @property
    def transparent(self) -> bool:
        return bool(self.raw.get("transparent", self.kind_style.get("transparent", self.kind != "portrait")))

    @property
    def targets(self) -> dict[str, Any]:
        t = dict(DEFAULT_TARGETS.get(self.kind, {}))
        t.update(self.kind_style.get("targets", {}))
        t.update(self.raw.get("targets", {}))
        return t

    @property
    def guidance(self) -> float:
        return float(self.raw.get("guidance", self.kind_style.get("guidance", 4.0)))

    @property
    def candidates(self) -> int:
        return int(self.raw.get("candidates", self.kind_style.get("candidates", 16)))

    def palette(self) -> Optional[np.ndarray]:
        if not self.palette_files:
            return None
        # the asset's own palette (the last file) comes from its picked front view; until it exists nothing is locked,
        # so the first exploration is free to choose its colours
        if not (self.project.palettes / self.palette_files[-1]).is_file():
            return None
        cols = [read_hex_file(self.project.palettes / f) for f in self.palette_files
                if (self.project.palettes / f).is_file()]
        cols = [c for c in cols if len(c)]
        if not cols:
            return None
        return np.unique(np.concatenate(cols), axis=0)

    # ------------------------------------------------------------------------------------------------------ caption
    def caption(self, key: str) -> str:
        kf = self.keyframes[key]
        ks = self.kind_style
        view = ks.get("views", {}).get(kf.view, "")
        parts = [f"{self.subject.rstrip('.')} {kf.pose.rstrip('.')}."]
        parts += [s.rstrip(".") + "." for s in self.identity]
        parts += [s.rstrip(".") + "." for s in kf.extra]
        for block in (view, ks.get("proportions", ""), ks.get("framing", "")):
            if block:
                parts.append(block.strip())
        if self.transparent:
            parts.append("The whole subject is visible with a clear margin on every side and nothing cut off. "
                         "The background is transparent.")
        elif ks.get("background"):
            parts.append(ks["background"].strip())
        if ks.get("rendering"):
            parts.append(ks["rendering"].strip())
        text = " ".join(p for p in parts if p)
        return " ".join(text.split())

    def caption_sha(self, key: str) -> str:
        return sha(self.caption(key))

    # -------------------------------------------------------------------------------------------------- lock file
    @property
    def lock_path(self) -> Path:
        return self.project.src(self.name) / "lock.json"

    def lock(self) -> dict[str, Any]:
        if self.lock_path.is_file():
            return json.loads(self.lock_path.read_text(encoding="utf-8"))
        return {"tool": TOOL_VERSION, "asset": self.name, "keyframes": {}}

    def save_lock(self, lock: dict[str, Any]) -> Path:
        lock["tool"] = TOOL_VERSION
        lock["asset"] = self.name
        self.lock_path.parent.mkdir(parents=True, exist_ok=True)
        self.lock_path.write_text(json.dumps(lock, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        return self.lock_path

    def raw_path(self, key: str) -> Path:
        return self.project.src(self.name) / "raw" / f"{key}.png"

    def parts_path(self, key: str) -> Path:
        return self.project.src(self.name) / "parts" / f"{key}.png"

    @property
    def motion_path(self) -> Optional[Path]:
        """The poser's joints (`artgen hero-poses`) that animate this asset, or None for the cutout clips. The spec's
        `"motion"` is either a file in the asset's source folder, or `{"heroes": <hero spec, from the project root>,
        "body": <id>, "file": "poses.json"}`, from which `rd-build poses` writes that file."""
        m = self.raw.get("motion")
        if not m:
            return None
        if isinstance(m, dict):
            return self.project.src(self.name) / str(m.get("file", "poses.json"))
        return self.project.src(self.name) / str(m)

    @property
    def motion_source(self) -> Optional[tuple[Path, int]]:
        """(hero spec, body id) the motion file is exported from, when the spec names them."""
        m = self.raw.get("motion")
        if isinstance(m, dict) and m.get("heroes") and m.get("body") is not None:
            return self.project.root / str(m["heroes"]), int(m["body"])
        return None

    def joints_path(self, key: str) -> Path:
        return self.project.src(self.name) / "joints" / f"{key}.json"

    @property
    def overrides_dir(self) -> Path:
        return self.project.src(self.name) / "overrides"

    @property
    def aseprite_path(self) -> Path:
        return self.project.src(self.name) / f"{self.name}.aseprite"

    def stale_keys(self) -> list[str]:
        """Keyframes whose caption changed since they were picked."""
        lk = self.lock().get("keyframes", {})
        return [k for k in self.keyframes if k in lk and lk[k].get("caption_sha") != self.caption_sha(k)]

    def missing_keys(self) -> list[str]:
        return [k for k in self.required_keys() if not self.raw_path(k).is_file()]

    def required_keys(self) -> list[str]:
        out_type = self.output.get("type", "sheet")
        if out_type == "sheet":
            keys = ["down", "left", "up"] + ([] if self.mirror_right else ["right"])
            return keys
        return [next(iter(self.keyframes))]


def load_style(project: Project) -> dict[str, Any]:
    if not project.style_path.is_file():
        return {"kinds": {}}
    return json.loads(project.style_path.read_text(encoding="utf-8"))


def load_asset(path: Path | str, project: Optional[Project] = None) -> Asset:
    p = Path(path)
    if not p.is_file():
        raise SpecError(f"asset spec not found: {p}")
    project = project or Project.find(p)
    raw = json.loads(p.read_text(encoding="utf-8"))
    style = load_style(project)
    for req in ("name", "kind", "subject", "keyframes"):
        if req not in raw:
            raise SpecError(f"{p}: missing '{req}'")
    kfs: dict[str, Keyframe] = {}
    for key, k in raw["keyframes"].items():
        view = k.get("view") or VIEW_FOR_DIRECTION.get(key.split("_")[-1], "front")
        kfs[key] = Keyframe(key=key, view=view, pose=k.get("pose", ""), extra=list(k.get("extra", [])),
                            frame=k.get("frame"), candidates=k.get("candidates"))
    identity = raw.get("identity", [])
    if isinstance(identity, str):
        identity = [identity]
    out = raw.get("output", {"type": "sheet"})
    if out.get("type", "sheet") not in ("sheet", "icon", "still"):
        raise SpecError(f"{p}: output.type must be sheet, icon or still")
    return Asset(
        name=raw["name"], kind=raw["kind"], subject=raw["subject"], identity=list(identity), keyframes=kfs,
        output=out, palette_files=list(raw.get("palette", [])), mirror_right=bool(raw.get("mirrorRight", True)),
        rig=raw.get("rig", "biped"), attack=raw.get("attack", "slash"),
        parts_colours=dict(raw.get("partColours", {})), secondary=list(raw.get("secondary", [])),
        raw=raw, path=p, project=project, style=style,
    )


def resolve_asset(arg: str, cwd: Optional[Path] = None) -> Asset:
    """An asset by spec path, or by name inside the project that holds the current folder."""
    p = Path(arg)
    if p.suffix == ".json" and p.is_file():
        return load_asset(p)
    project = Project.find(cwd or Path.cwd())
    return load_asset(project.asset_path(arg), project)
