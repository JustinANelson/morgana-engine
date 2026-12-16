#!/usr/bin/env bash
set -euo pipefail
REPO_ROOT="$(cd "$(dirname "$0")" && pwd)"
if ! command -v node >/dev/null 2>&1; then
  echo "Node.js 18+ is required to run the Morgana Game Generator." >&2
  exit 1
fi
exec node "$REPO_ROOT/tools/game-dev/cli.mjs" create "$@"
