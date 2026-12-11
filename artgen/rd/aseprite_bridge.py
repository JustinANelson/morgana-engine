#!/usr/bin/env python3
"""Aseprite CLI bridge for exporting 23x4 sheets to .aseprite and round-tripping edits back to PNG."""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
from pathlib import Path
from typing import Optional

RD_DIR = Path(__file__).resolve().parent
LUA_SCRIPT = RD_DIR / "export_aseprite.lua"


def resolve_aseprite(override: Optional[str] = None) -> Optional[Path]:
    """Locate aseprite.exe / aseprite binary."""
    candidates: list[str] = []
    if override:
        candidates.append(override)
    env_exe = os.environ.get("ASEPRITE_EXE")
    if env_exe:
        candidates.append(env_exe)
    which = shutil.which("aseprite")
    if which:
        candidates.append(which)
    candidates.extend(
        [
            r"C:\Users\jnels\Projects\aseprite\build\bin\aseprite.exe",
            r"C:\Program Files\Aseprite\Aseprite.exe",
            r"C:\Program Files (x86)\Steam\steamapps\common\Aseprite\Aseprite.exe",
        ]
    )
    for c in candidates:
        p = Path(c)
        if p.is_file():
            return p
    return None


def export_to_aseprite(
    sheet_png: Path,
    out_ase: Path,
    palette_hex: Optional[Path] = None,
    aseprite_exe: Optional[Path] = None,
) -> Path:
    exe = aseprite_exe or resolve_aseprite()
    if exe is None:
        raise FileNotFoundError("aseprite executable not found on PATH or standard locations")
    out_ase.parent.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["ASE_MODE"] = "import_png"
    env["ASE_INPUT_PNG"] = str(sheet_png.resolve())
    env["ASE_OUTPUT_ASE"] = str(out_ase.resolve())
    env["ASE_PALETTE_HEX"] = str(palette_hex.resolve()) if palette_hex and palette_hex.is_file() else ""

    res = subprocess.run(
        [str(exe), "--batch", "--script", str(LUA_SCRIPT.resolve())],
        env=env,
        capture_output=True,
        text=True,
    )
    if res.returncode != 0:
        raise RuntimeError(f"Aseprite export failed ({res.returncode}): {res.stderr or res.stdout}")
    return out_ase


def import_from_aseprite(
    in_ase: Path,
    out_sheet_png: Path,
    aseprite_exe: Optional[Path] = None,
) -> Path:
    exe = aseprite_exe or resolve_aseprite()
    if exe is None:
        raise FileNotFoundError("aseprite executable not found on PATH or standard locations")
    out_sheet_png.parent.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env["ASE_MODE"] = "export_png"
    env["ASE_INPUT_ASE"] = str(in_ase.resolve())
    env["ASE_OUTPUT_PNG"] = str(out_sheet_png.resolve())

    res = subprocess.run(
        [str(exe), "--batch", "--script", str(LUA_SCRIPT.resolve())],
        env=env,
        capture_output=True,
        text=True,
    )
    if res.returncode != 0:
        raise RuntimeError(f"Aseprite import failed ({res.returncode}): {res.stderr or res.stdout}")
    return out_sheet_png


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        prog="artgen rd-aseprite",
        description="Convert between 23x4 engine hero PNG sheets and tagged 4-layer .aseprite files.",
    )
    sub = ap.add_subparsers(dest="subcmd", required=True)

    p_exp = sub.add_parser("to-aseprite", help="Import a 1472x256 sheet PNG into a tagged .aseprite project")
    p_exp.add_argument("--sheet", required=True, help="Input 1472x256 PNG")
    p_exp.add_argument("--out", required=True, help="Output .aseprite file")
    p_exp.add_argument("--palette", default="", help="Optional .hex palette file")

    p_imp = sub.add_parser("to-png", help="Export a 4-layer 23-frame .aseprite project back to 1472x256 PNG")
    p_imp.add_argument("--aseprite", required=True, help="Input .aseprite file")
    p_imp.add_argument("--out", required=True, help="Output 1472x256 PNG")

    args = ap.parse_args(argv)
    if args.subcmd == "to-aseprite":
        pal = Path(args.palette) if args.palette else None
        out = export_to_aseprite(Path(args.sheet), Path(args.out), palette_hex=pal)
        print(f"Wrote Aseprite project: {out}")
    else:
        out = import_from_aseprite(Path(args.aseprite), Path(args.out))
        print(f"Exported engine sheet: {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
