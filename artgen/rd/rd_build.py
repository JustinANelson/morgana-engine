#!/usr/bin/env python3
"""Entry point for `artgen rd-build` (see rdbuild/cli.py and artgen/rd/README.md)."""

from __future__ import annotations

import os
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
VENV_PYTHON = HERE / "rd-flow-64" / ".venv" / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
GPU_COMMANDS = {"explore", "edit"}


def _maybe_reexec() -> None:
    """GPU commands need the rd-flow-64 venv; everything else runs on whichever Python started us."""
    if not (len(sys.argv) > 1 and sys.argv[1] in GPU_COMMANDS):
        return
    if not VENV_PYTHON.is_file():
        print(f"rd-build {sys.argv[1]} needs the RD Flow 64 venv at {VENV_PYTHON} (see artgen/rd/README.md)",
              file=sys.stderr)
        raise SystemExit(1)
    try:
        if Path(sys.executable).resolve() == VENV_PYTHON.resolve():
            return
    except OSError:
        pass
    import subprocess

    raise SystemExit(subprocess.call([str(VENV_PYTHON), str(Path(__file__).resolve()), *sys.argv[1:]]))


if __name__ == "__main__":
    _maybe_reexec()
    sys.path.insert(0, str(HERE))
    from rdbuild.cli import main

    raise SystemExit(main())
