# game-dev: Fast LLM Tooling for Morgana Games

Zero-dependency Node.js (>= 18) utilities for authoring and verifying Morgana Engine games (such as `games/white-river`, `games/roguelike`, `games/trevana-realms`, or standalone game folders).

## Commands

```powershell
# Interactive no-code game generator (or pass flags)
.\new-game.bat
node tools/game-dev/cli.mjs create --name "Starlight Valley" --genre farming --skin classic

# Generate GAME_INDEX.md (next free IDs, entity tables, map graph, Lua hooks/vars, HUD sources)
node tools/game-dev/cli.mjs index games/white-river --write

# Run sub-second semantic checks (JSON syntax, id==filename, cross-refs, map bounds/warps, Lua capabilities/lint, assets)
node tools/game-dev/cli.mjs check games/white-river
node tools/game-dev/cli.mjs check games/white-river --json

# Generate LuaLS type stubs (types/morgana.lua + .luarc.json) from engine-script C++20 sources
node tools/game-dev/cli.mjs lua-types games/white-river --write

# Inspect PNG assets, validate tile/cell dimensions, compute sprites.uiHeights, and generate an HTML contact sheet
node tools/game-dev/cli.mjs assets games/white-river --write-ui-heights --sheet build/assets-sheet.html

# Non-destructive spatial map patching, transactional content bundles, isolated sandboxes, and unified MCP
node tools/game-dev/cli.mjs patch-map games/white-river/data/maps/map_001.json --ops ops.json --dry-run
node tools/game-dev/cli.mjs apply-bundle games/white-river --bundle quest_bundle.json --dry-run
node tools/game-dev/cli.mjs sandbox games/white-river --dry-run
node tools/game-dev/cli.mjs mcp

# Compile branching .dlg dialogue scripts into EventDefinition JSON files (never overwrites unless --force)
node tools/game-dev/cli.mjs dialogue dialogues/ --out games/white-river/data/events

# Watch data/scripts/dialogues and auto-check + reload a running --agent server
node tools/game-dev/cli.mjs watch games/white-river --admin http://127.0.0.1:7003 --data server-data

# Audit economy loops, inspect flag/var dependencies, or render world seam map
node tools/game-dev/cli.mjs economy games/white-river
node tools/game-dev/cli.mjs graph games/white-river --out build/deps.mmd
node tools/game-dev/cli.mjs world-map games/white-river --out build/world-map.html

# i18n, reference/orphan finder, balance curve sim, and dialogue decompiler
node tools/game-dev/cli.mjs i18n extract games/white-river --out build/strings.json
node tools/game-dev/cli.mjs refs games/white-river --orphans
node tools/game-dev/cli.mjs balance-sim games/white-river --max-level 10
node tools/game-dev/cli.mjs dialogue-decompile games/white-river/data/events/event_001.json

# Export a validated standalone game bundle (server-only, native client, or wasm; --allow-partial skips missing runtimes)
node tools/game-dev/cli.mjs export games/white-river --out build/export/white-river --target native --zip [--allow-partial]
```

> Procedural pixel art, music, SFX, illustration, atlas packing, sheet import, PNG optimization, Aseprite sync, and art/audio QA tools have moved to the standalone **AssetForge** toolkit.

## Automatic `PostToolUse` Validation

When a game folder is linked via `node tools/agent-coord/cli.mjs link-game <game-dir>` (or inside `Morgana Engine`), editing `data/**/*.json`, `scripts/*.lua`, or `game.json` triggers `validateGameEdit()` in `tools/game-dev/lib/validate-edit.mjs` to catch syntax errors, ID mismatches, missing Lua capabilities, and `.reload-status.json` rejections immediately.

## Tests

```powershell
node --test tools/game-dev/test/*.test.mjs
```
