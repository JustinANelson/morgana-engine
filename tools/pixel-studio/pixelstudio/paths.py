"""Where things live. Every location can be overridden by an environment variable."""

from __future__ import annotations

import os
import shutil
from pathlib import Path

STUDIO_DIR = Path(__file__).resolve().parent.parent          # tools/pixel-studio
REPO_DIR = STUDIO_DIR.parent.parent


def rdflow_dir() -> Path:
    """The RD Flow 64 checkout (gitignored; `setup.ps1` clones it)."""
    return Path(os.environ.get("MORGANA_RDFLOW_DIR", REPO_DIR / "artgen" / "rd" / "rd-flow-64"))


def cache_dir() -> Path:
    return Path(os.environ.get("MORGANA_PIXEL_CACHE", REPO_DIR / "build" / "pixel-studio" / "cache"))


def runs_dir() -> Path:
    return Path(os.environ.get("MORGANA_PIXEL_RUNS", REPO_DIR / "build" / "pixel-studio" / "runs"))


def aseprite_exe() -> str | None:
    """MORGANA_ASEPRITE or ASEPRITE_PATH (as aseprite-sync uses), then `aseprite` on PATH, then usual install folders."""
    for var in ("MORGANA_ASEPRITE", "ASEPRITE_PATH"):
        env = os.environ.get(var)
        if env and Path(env).exists():
            return env
    found = shutil.which("aseprite")
    if found:
        return found
    for p in (r"C:\Program Files\Aseprite\Aseprite.exe", r"C:\Program Files (x86)\Steam\steamapps\common\Aseprite\Aseprite.exe",
              "/Applications/Aseprite.app/Contents/MacOS/aseprite", "/usr/bin/aseprite"):
        if Path(p).exists():
            return p
    return None
