# game-dev: Fast LLM Tooling for Morgana Games

Zero-dependency Node.js (>= 18) utilities for authoring and verifying Morgana Engine games (such as `games/white-river`, `games/roguelike`, `games/trevana-realms`, or standalone game folders).

## Commands

```powershell
# Interactive no-code game generator (or pass flags)
.\new-game.bat
node tools/game-dev/cli.mjs create --name "Starlight Valley" --genre farming --skin classic

# Generate GAME_INDEX.md (next free IDs, entity tables, map graph, Lua hooks/vars, HUD sources)
node tools/game-dev/cli.mjs index games/white-river --write

# Run sub-second semantic checks (JSON syntax, id==filename, cross-refs, map bounds/warps, Lua capabilities, assets)
node tools/game-dev/cli.mjs check games/white-river
node tools/game-dev/cli.mjs check games/white-river --json

# Inspect PNG assets, validate tile/cell dimensions, compute sprites.uiHeights, and generate an HTML contact sheet
node tools/game-dev/cli.mjs assets games/white-river --write-ui-heights --sheet build/assets-sheet.html

# Export a validated standalone game bundle (server-only, native client, or wasm)
node tools/game-dev/cli.mjs export games/white-river --out build/export/white-river --target native --zip
```

## Automatic `PostToolUse` Validation

When a game folder is linked via `node tools/agent-coord/cli.mjs link-game <game-dir>` (or inside `Morgana Engine`), editing `data/**/*.json`, `scripts/*.lua`, or `game.json` triggers `validateGameEdit()` in `tools/game-dev/lib/validate-edit.mjs` to catch syntax errors, ID mismatches, missing Lua capabilities, and `.reload-status.json` rejections immediately.

## Tests

```powershell
node --test tools/game-dev/test/*.test.mjs
```
