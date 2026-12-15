---
name: content-and-scripting
description: Author and validate data-driven JSON content, schemas, hot-reload status, and sandboxed Lua scripts in Morgana ORPG.
---

# Content & Lua Scripting Skill

## Data-Driven Content Layout
World content lives as plain JSON under `games/<game-id>/data/<collection>/<prefix>_<id:3>.json` (e.g., `items/item_001.json`, `maps/map_001.json`).
- **Never overwrite hand-edited game data** with generator scripts (Mandate #9).
- **Schemas**: `docs/schemas/<collection>.schema.json` (regenerate via `.\gradlew.bat :server-app:exportContentSchemas` whenever content models change; a test fails if stale).
- **Validate**:
  ```powershell
  .\gradlew.bat :server-app:validateContent
  ```
- **Hot Reload**: When a server is running, saving content or scripts triggers reload and writes `<game>/.reload-status.json` (`applied`, `changed`, `rejected`, `warnings`, `restartRequired`).

## Sandboxed Lua Scripting (`script-luak`)
- Lua scripts live in `<game>/scripts/*.lua` and execute inside `LuakSandbox.kt` (`script-luak/`).
- **Queries** read `ScriptWorldView` synchronously.
- **Mutations** emit `ScriptEffect` values gated by declared script capabilities and are applied deterministically after the hook returns (so a query in the same hook still sees the pre-effect state).
- When adding a new Lua function:
  1. Add query/effect types in `core-domain` (`ScriptWorldView` / `ScriptEffect`).
  2. Wire the Lua binding and capability check in `script-luak/.../LuakSandbox.kt`.
  3. Apply the effect in `WorldSimulation.kt` (or coordinator if persistence/side-effect).
  4. Document it in `docs/API_REFERENCE.md` and test in `LuaWorldStateTest` / `LuakSandboxTest`.
