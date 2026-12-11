"""Hand clean-up round trip through Aseprite (batch mode + Lua), for a person or an agent using an Aseprite MCP.

export: `<name>.aseprite` with 92 frames (23 columns x 4 rows, row-major: down, left, right, up), one tag per clip and
        direction (`walk_down`, ...), frame durations from the engine's clip timings, and layers
          `reference` (hidden, locked: the build's frames before overrides),
          `body`      (editable: what ships as the sprite sheet),
          `weapon`    (editable, only when the asset exports a weapon paperdoll).
        Also `<name>_parts.aseprite`: one frame per direction with the keyframe (locked) under an editable `parts`
        layer of flat part colours (see rig.PART_COLOURS), for fixing the rig's cut.
import: reads every frame of `body` / `weapon` back; a frame that differs from the build becomes an override in
        `overrides/` (with the hash of the frame it was drawn over); edited `parts` become `parts/<dir>.png`.

Aseprite is found from $ASEPRITE, then PATH.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import tempfile
from pathlib import Path
from typing import Optional

import numpy as np

from .imageops import load_rgba, save_rgba
from .rig import CLIPS, ROWS, labels_to_rgba

FRAME_MS = {"idle": 220, "walk": 135, "attack": 95, "cast": 115, "harvest": 120, "jump": 110, "hurt": 90}

EXPORT_LUA = r"""
local p = app.params
local manifest = json.decode(io.open(p.manifest):read("a"))
local spr = Sprite(manifest.width, manifest.height, ColorMode.RGB)
local layers = {}
spr.layers[1].name = manifest.layers[1]
layers[manifest.layers[1]] = spr.layers[1]
for i = 2, #manifest.layers do
  local l = spr:newLayer()
  l.name = manifest.layers[i]
  layers[l.name] = l
end
for i = 2, #manifest.frames do spr:newEmptyFrame() end
for fi, fr in ipairs(manifest.frames) do
  spr.frames[fi].duration = fr.ms / 1000.0
  for lname, path in pairs(fr.images) do
    local img = Image{ fromFile = path }
    spr:newCel(layers[lname], spr.frames[fi], img, Point(0, 0))
  end
end
for _, t in ipairs(manifest.tags) do
  local tag = spr:newTag(t.from, t.to)
  tag.name = t.name
end
for lname, opts in pairs(manifest.layerOpts) do
  local l = layers[lname]
  if opts.hidden then l.isVisible = false end
  if opts.locked then l.isEditable = false end
  if opts.opacity then l.opacity = opts.opacity end
end
spr:saveAs(p.out)
"""

IMPORT_LUA = r"""
local p = app.params
local spr = app.open(p.file)
local out = {}
for _, l in ipairs(spr.layers) do
  for fi = 1, #spr.frames do
    local cel = l:cel(fi)
    if cel then
      local img = Image(spr.width, spr.height, ColorMode.RGB)
      img:drawImage(cel.image, cel.position)
      local path = p.dir .. "/" .. l.name .. "_" .. (fi - 1) .. ".png"
      img:saveAs(path)
    end
  end
end
"""


class AsepriteMissing(RuntimeError):
    pass


def find_aseprite() -> str:
    env = os.environ.get("ASEPRITE")
    if env and Path(env).is_file():
        return env
    for name in ("aseprite", "aseprite.exe"):
        p = shutil.which(name)
        if p:
            return p
    if os.name == "nt":
        # a PATH entry added after this shell started is only in the registry yet
        try:
            import winreg

            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Environment") as k:
                user_path = os.path.expandvars(winreg.QueryValueEx(k, "Path")[0])
            p = shutil.which("aseprite", path=user_path)
            if p:
                return p
        except OSError:
            pass
    raise AsepriteMissing("Aseprite not found: put it on PATH or set ASEPRITE to aseprite(.exe)")


def _run(script: str, params: dict[str, str]) -> None:
    exe = find_aseprite()
    with tempfile.TemporaryDirectory() as td:
        lua = Path(td) / "s.lua"
        lua.write_text(script, encoding="utf-8")
        cmd = [exe, "-b"]
        for k, v in params.items():
            cmd += ["--script-param", f"{k}={v}"]
        cmd += ["--script", str(lua)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(f"aseprite failed ({r.returncode}): {r.stderr or r.stdout}")


def _posix(p: Path) -> str:
    return str(p.resolve()).replace("\\", "/")


def export_sheet(out: Path, layers: dict[str, dict[str, list[np.ndarray]]], *, hidden=("reference",),
                 locked=("reference",)) -> Path:
    """layers: name -> row -> 23 frames. Frames are laid out row-major with tags per clip and direction."""
    with tempfile.TemporaryDirectory() as td:
        tdp = Path(td)
        frames, tags = [], []
        idx = 0
        for row in ROWS:
            for clip, n in CLIPS:
                tags.append({"name": f"{clip}_{row}", "from": idx + 1, "to": idx + n})
                for k in range(n):
                    images = {}
                    for lname, rows in layers.items():
                        fr = rows.get(row)
                        if fr is None:
                            continue
                        p = tdp / f"{lname}_{idx}.png"
                        save_rgba(fr[idx - ROWS.index(row) * 23], p)
                        images[lname] = _posix(p)
                    frames.append({"ms": FRAME_MS[clip], "images": images})
                    idx += 1
        manifest = {
            "width": 64, "height": 64, "layers": list(layers.keys()), "frames": frames, "tags": tags,
            "layerOpts": {n: {"hidden": n in hidden, "locked": n in locked} for n in layers},
        }
        mp = tdp / "manifest.json"
        mp.write_text(json.dumps(manifest), encoding="utf-8")
        out.parent.mkdir(parents=True, exist_ok=True)
        _run(EXPORT_LUA, {"manifest": _posix(mp), "out": _posix(out)})
    return out


def export_parts(out: Path, keyframes: dict[str, np.ndarray], labels: dict[str, np.ndarray]) -> Path:
    with tempfile.TemporaryDirectory() as td:
        tdp = Path(td)
        frames = []
        for i, row in enumerate(ROWS):
            if row not in keyframes:
                continue
            kp, lp = tdp / f"keyframe_{i}.png", tdp / f"parts_{i}.png"
            save_rgba(keyframes[row], kp)
            save_rgba(labels_to_rgba(labels[row]), lp)
            frames.append({"ms": 500, "images": {"keyframe": _posix(kp), "parts": _posix(lp)}})
        manifest = {"width": 64, "height": 64, "layers": ["keyframe", "parts"], "frames": frames,
                    "tags": [{"name": r, "from": i + 1, "to": i + 1} for i, r in enumerate([r for r in ROWS if r in keyframes])],
                    "layerOpts": {"keyframe": {"locked": True}, "parts": {"opacity": 150}}}
        mp = tdp / "manifest.json"
        mp.write_text(json.dumps(manifest), encoding="utf-8")
        out.parent.mkdir(parents=True, exist_ok=True)
        _run(EXPORT_LUA, {"manifest": _posix(mp), "out": _posix(out)})
    return out


def read_layers(path: Path) -> dict[str, dict[int, np.ndarray]]:
    """layer name -> frame index (0-based) -> RGBA image, for every frame that has a cel."""
    with tempfile.TemporaryDirectory() as td:
        _run(IMPORT_LUA, {"file": _posix(path), "dir": _posix(Path(td))})
        out: dict[str, dict[int, np.ndarray]] = {}
        for p in Path(td).glob("*.png"):
            name, _, idx = p.stem.rpartition("_")
            out.setdefault(name, {})[int(idx)] = load_rgba(p)
        return out
