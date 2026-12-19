#!/usr/bin/env bash
# Runs the pixel studio with the RD Flow 64 venv's Python.  tools/pixel-studio/studio.sh <command> [args]
set -euo pipefail
studio="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$studio/../.." && pwd)"
rd="${MORGANA_RDFLOW_DIR:-$repo/artgen/rd/rd-flow-64}"
py="$rd/.venv/bin/python"
[ -x "$py" ] || py="$rd/.venv/Scripts/python.exe"
[ -x "$py" ] || { echo "No RD Flow venv in $rd/.venv. Run tools/pixel-studio/setup.sh first." >&2; exit 1; }
export PYTHONPATH="$studio${PYTHONPATH:+:$PYTHONPATH}"
exec "$py" -m pixelstudio "$@"
