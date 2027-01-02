#!/bin/sh
# Native C++20 launcher for Morgana Engine (macOS / Linux). Zero-JVM: no Java required.
# With no arguments, launches morgana_server_app on games/blank (--ws-port 7002).
set -e

REPO_ROOT=$(cd "$(dirname "$0")" && pwd)
cd "$REPO_ROOT"

SRV=""
for cand in \
    "$REPO_ROOT/build/cpp/engine-server/morgana_server_app" \
    "$REPO_ROOT/build/cpp/engine-server/Release/morgana_server_app" \
    "$REPO_ROOT/build/cpp/engine-server/RelWithDebInfo/morgana_server_app"; do
    if [ -x "$cand" ]; then
        SRV="$cand"
        break
    fi
done

if [ -z "$SRV" ]; then
    echo "Native morgana_server_app not found. Configure and build with:" >&2
    echo "  cmake -B build/cpp -S . -G Ninja" >&2
    echo "  cmake --build build/cpp --parallel" >&2
    exit 1
fi

if [ "$#" -eq 0 ]; then
    echo "Starting Morgana dedicated server on games/blank (--ws-port 7002). Connect with client-cpp (127.0.0.1:7002) or run ./new-game.sh to create a new game."
    exec "$SRV" --game games/blank --ws-port 7002
else
    exec "$SRV" "$@"
fi
