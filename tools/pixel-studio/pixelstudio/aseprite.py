"""Aseprite bridge: candidates into a reviewable .aseprite, sketches and masks out of one, results back in as layers.

Runs Aseprite headless (`-b`) with `lua/studio.lua`. Nothing here overwrites a person's file unless asked:
`write_back` writes `<name>.rd.aseprite` beside the original by default.
"""

from __future__ import annotations

import json
import subprocess
import tempfile
from pathlib import Path
from typing import Optional, Sequence

import numpy as np

from . import ops, palettes, paths

LUA = paths.STUDIO_DIR / "lua" / "studio.lua"


class AsepriteError(RuntimeError):
    pass


def _exe(explicit: Optional[str] = None) -> str:
    exe = explicit or paths.aseprite_exe()
    if not exe:
        raise AsepriteError("Aseprite not found: set MORGANA_ASEPRITE (or ASEPRITE_PATH) or put aseprite on PATH")
    return exe


def run_script(params: dict, exe: Optional[str] = None, timeout: int = 120) -> dict:
    args = [_exe(exe), "-b"]
    for k, v in params.items():
        args += ["--script-param", f"{k}={v}"]
    args += ["--script", str(LUA)]
    proc = subprocess.run(args, capture_output=True, text=True, timeout=timeout)
    for line in (proc.stdout or "").splitlines():
        if line.startswith("STUDIO "):
            res = json.loads(line[len("STUDIO "):])
            if not res.get("ok"):
                raise AsepriteError(res.get("error", "Aseprite script failed"))
            return res
    raise AsepriteError(f"Aseprite gave no result (exit {proc.returncode}): {(proc.stderr or proc.stdout)[-400:]}")


def _gpl(pal: Optional[np.ndarray], tmp: Path) -> str:
    if pal is None or not len(pal):
        return ""
    return str(palettes.write_gpl(pal, tmp / "palette.gpl"))


def review(pngs: Sequence[str | Path], out: str | Path, labels: Optional[Sequence[str]] = None,
           palette: Optional[np.ndarray] = None, exe: Optional[str] = None) -> dict:
    """One .aseprite with a frame and a tag per candidate (flip frames to compare, paint over the keeper)."""
    with tempfile.TemporaryDirectory() as tmp:
        return run_script({"op": "review", "pngs": ";".join(str(Path(p).resolve()) for p in pngs),
                           "labels": ";".join(labels or []), "out": str(Path(out).resolve()),
                           "palette": _gpl(palette, Path(tmp))}, exe)


def new_sketch(out: str | Path, w: int = 64, h: int = 64, palette: Optional[np.ndarray] = None,
               exe: Optional[str] = None) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        return run_script({"op": "sketch", "out": str(Path(out).resolve()), "w": w, "h": h,
                           "palette": _gpl(palette, Path(tmp))}, exe)


def extract(file: str | Path, frame: int = 1, exe: Optional[str] = None) -> tuple[np.ndarray, Optional[np.ndarray]]:
    """(the flattened sketch RGBA, the mask as a bool array or None). Sketches larger than 64 x 64 are fitted to the
    model's 64 x 64 input; a mask then needs a 64 x 64 sketch so the two stay aligned."""
    with tempfile.TemporaryDirectory() as tmp:
        sk, mk = Path(tmp) / "sketch.png", Path(tmp) / "mask.png"
        res = run_script({"op": "extract", "file": str(Path(file).resolve()), "frame": frame,
                          "sketch": str(sk), "mask": str(mk)}, exe)
        img = ops.load(sk)
        mask = None
        if res.get("mask") and mk.exists():
            mask = ops.load(mk)[..., 0] >= 128
    if img.shape[:2] != (64, 64):
        if mask is not None:
            raise AsepriteError("a mask needs a 64 x 64 sketch (the model draws at 64 x 64)")
        img = ops.fit_to_64(img)
    return img, mask


def write_back(file: str | Path, pngs: Sequence[str | Path], labels: Sequence[str], frame: int = 1,
               in_place: bool = False, exe: Optional[str] = None) -> dict:
    src = Path(file).resolve()
    out = src if in_place else src.with_name(src.stem + ".rd" + src.suffix)
    return run_script({"op": "writeback", "file": str(src), "out": str(out), "frame": frame,
                       "pngs": ";".join(str(Path(p).resolve()) for p in pngs), "labels": ";".join(labels)}, exe)
