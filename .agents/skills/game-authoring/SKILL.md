---
name: game-authoring
description: End-to-end agentic workflow for authoring, validating, visually inspecting, and playtesting Morgana Engine games (such as ProjectFragment, Morgana Farms, or public games).
---

# Game Authoring & Verification Skill

## 1. Orient With `GAME_INDEX.md` Before Editing
Generate or refresh the game's compact manifest so you never guess IDs, variable names, or map seams:
```powershell
node tools/game-dev/cli.mjs index <game-dir> --write
```
Read `<game-dir>/GAME_INDEX.md` to see **Next Free IDs**, existing items/NPCs/maps/quests, Lua `set_variable` / `world_text` keys, and HUD sources.

## 2. Edit Content, Scripts, or `game.json`
- Never overwrite hand-edited game data with generator scripts (Mandate #9).
- Keep private game files (`games/trevana-realms/`, `Trevana*`, `Trevena*`, `Fragment*`) out of engine commits (Mandate #11).
- If a task requires changing Morgana Engine code (`client-cpp/`, `server-app/`, `core-domain/`, etc.), verify, update `wiki/log.md`, commit, and push the engine repo (Mandate #8).

## 3. Fast Semantic & Content Validation
```powershell
node tools/game-dev/cli.mjs check <game-dir>
.\gradlew.bat :server-app:validateContent "-PcontentArgs=--game <game-dir>"
```

## 4. Visual Map & Multi-Viewport HUD Self-Verification
- After editing a map, render it with overlays and inspect the PNG directly:
  ```powershell
  python tools/map-tools/render_map.py <game-dir>/data/maps/map_001.json --blocked --spawns --grid --out build/map_check.png
  ```
- After editing `game.json` HUD/UI or `client-cpp/`, screenshot both desktop (`1280x720`) and mobile (`390x844`) views:
  ```powershell
  node smoke-test/wasm-smoke.mjs --game <game-dir> --viewports desktop,mobile
  ```

## 5. Declarative Playtests
Keep JSON playtest scenarios in `<game-dir>/playtests/*.json` and run them via `morgana-ctl`:
```powershell
node tools/morgana-ctl/playtest.mjs <game-dir>/playtests/<scenario>.json --game <game-dir>
```
