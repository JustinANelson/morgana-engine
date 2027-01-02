# Morgana Engine

**Morgana Engine** is a multi-genre 2D and 2.5D online game engine for building online RPGs, co-op roguelikes, twin-stick shooters, tactics/turn-based games, farming/life-sim realms, side-view platformers, belt-scrollers, bullet-hell games, and menu/card/visual-novel experiences. The entire engine — deterministic simulation, sandboxed **Lua 5.5.1** scripting, wire protocol, persistence, authoritative server, CLI, and native SDL3 client ([`client-cpp/`](./client-cpp/README.md), **v0.57.0**) — is a unified, zero-JVM **C++20** CMake codebase targeting Windows, Linux, Android, iOS, and the browser (WebAssembly).

The engine is genre-neutral and deterministic: a game is plain JSON data (`game.json` + `data/`), game-owned art/audio (`assets/`), and sandboxed Lua scripts (`scripts/`). The client downloads a server's game definition, art, and audio when it connects — and can also host games offline in-process via `OfflineWorldHost` — so one client plays any Morgana game.

> **Play live demos in your browser**: **[justinanelson.github.io/morgana-engine/play/](https://justinanelson.github.io/morgana-engine/play/)** — pick **Morgana Farms**, **Morgana Scrimmage**, or **Project Fragment** (hosted on Railway with automatic TLS; servers sleep when idle and wake on connect).

## Highlights
- **Engine & Game Separation (Core, Systems, Templates, Plugins — ADR 0018 & ADR 0020)**: the engine knows no particular game. Attributes, vitals, formulas, combat rules, loot tables, run rules, boons, skill trees, UI profiles, and content live in game folders outside the engine. This repository ships only the minimal `games/blank` starter scaffold; playable showcase demos (**Morgana Farms**, **Morgana Scrimmage**, **Project Fragment**) live in the companion **[`morgana-games`](https://github.com/JustinANelson/morgana-games)** repository. Optional gameplay features are modular `GameSystem` objects wired through kernel seams and toggled in `server.json`, extended with sandboxed **Lua 5.5.1** scripts (`engine-script/`). `tools/repo-check/repo-guards.mjs` enforces the split.
- **Deterministic Configurable-Tick Core (`engine-domain/`)**: pure C++20 simulation with a configurable **20 / 30 / 60 TPS** tick rate (`simulation.tickRateHz`), replayable input logs, and state hashing. Supports grid, sub-tile pixel, 2:1 diamond isometric, pointy-top hex, and 2.5D tilted projections with terrain elevation; weighted A* / flow-field pathfinding and tactics reachable-tiles; 2D raycast line-of-sight and per-viewer visibility/fog; side-view platformer & belt-scroller kinematic physics (`KINEMATIC_PHYSICS`); a turn/phase engine (`TURN_ENGINE`) with multi-unit orders and tile highlights; realtime & action combat (combos, hitboxes, dodge i-frames, target defence, PvP scaling), twin-stick aiming & lightweight swarms, and curved/homing bullet-hell projectile patterns. Also includes procedural dungeon floors, instanced co-op runs, boss encounters, arena, random loot affixes, sockets & gems, `+` upgrades, gathering, farming (soil & crops), housing, villagers, pets & companions, multi-tile world objects with tick behaviors, territory claims, world flags, scheduler, boons, skill trees, parties, guilds, friends/ignore, mail, player market, trading, page-based quests/events, and rich declarative UI (`PluginWindow` v3).
- **Authoritative Zero-JVM Server & Scaling (`engine-server/`, `engine-persistence/`, `engine-protocol/`)**: Standalone Asio TCP + WebSocket transport with negotiated binary **CBOR** frames and `permessage-deflate`, automatic X.509v3 TLS via Mbed TLS 3.6.5 with invite-code fingerprint pinning, packet flood & connection limits, moderation & audit logs, atomic JSON persistence with optional SQLite for player data, live hot reload, an embedded Admin Web Panel & REST API (`engine-server/admin/`), and an auto-generated **Game Wiki** served at `/wiki/`.
- **Native Client & Offline Play (`client-cpp/`, v0.57.0)**: desktop **Local Worlds** tab with one-click native `morgana_server_app` hosting (`--host-local`), in-process `OfflineWorldHost` (`--offline` on desktop & `morgana_play_offline` on WebAssembly), multi-skin UI (`default`, `cozy`, `tactical`), progressive **`SDL_GPU`** backend with 2D raycast shadow-casting lightmap, bloom, and water reflections (graceful `SDL_Renderer` fallback), 2.5D standing walls/props, tall grass & shallow water, parallax layers, decoupled camera modes & screen FX, twin-stick HUD/reticle & client-side action prediction, gamepads (rumble, glyphs, twin-stick), mobile/touch controls, colorblind & accessibility settings, full UTF-8 localization (`en`, `es`, `fr`, `qps` + dynamic font fallback), SHA-256 asset streaming & caching, and the `F1` Dear ImGui live editor (maps, tilesets, lights, map/common events, content & rules forms).
- **Data-First, Git-Friendly & Agent-Ready**: every content definition is a schema-validated JSON file (`docs/schemas/`), editable equally via `F1`, the Browser Studio (`/studio/`), a text editor, Tiled `.tmj` round-trip, map patches, or scripts through one validation & hot-reload pipeline. Includes static playability lint (`morgana_cli`), the `morgana-ctl` CLI & MCP server (inspection, bots, time-travel, snapshots, Lua eval), and plain PNG/OGG/WAV assets under `assets/`.

## Quickstart

> Requires **CMake 3.22+**, **Ninja**, and a **C++20** compiler (GCC, Clang, or MSVC). Node.js 18+ is used for optional repo guards and game-authoring CLIs. No Java / JVM required (Android APK packaging keeps its own wrapper in `client-cpp/android/`).

### 1. Build the engine server & CLI
```powershell
cmake -B build/cpp -S . -G Ninja
cmake --build build/cpp --parallel

# Run the dedicated server on games/blank (WebSocket port 7002)
.\morgana.bat          # macOS / Linux: ./morgana.sh

# Or scaffold a new game folder (or run a demo from https://github.com/JustinANelson/morgana-games)
.\new-game.bat         # macOS / Linux: ./new-game.sh
```

### 2. Build and connect the client (or play offline in-process)
```powershell
cmake -B client-cpp/build -S client-cpp -G Ninja
cmake --build client-cpp/build --parallel

# Connect to a running server
.\client-cpp\build\morgana_client.exe --connect 127.0.0.1:7002

# Play offline in-process (no separate server process required)
.\client-cpp\build\morgana_client.exe --game games/blank --offline

# Or open the desktop Local Worlds tab / host a local server in one click
.\client-cpp\build\morgana_client.exe --host-local
```

### Verification & Packaging
```powershell
# Scoped verification runner (changed files, or -Scope full)
.\scripts\verify.ps1 -Scope full

# C++20 engine & client tests
ctest --test-dir build/cpp --output-on-failure
ctest --test-dir client-cpp/build --output-on-failure

# Repo guards (file size limits, engine-domain purity, boundary & hygiene checks) and OKF wiki lint
node tools/repo-check/repo-guards.mjs
node tools/repo-check/wiki-tool.mjs lint

# Validate a game's content, scripts, art, and playability
.\build\cpp\engine-server\morgana_cli.exe validate --game games/blank
.\build\cpp\engine-server\morgana_cli.exe game-wiki --game games/blank
.\build\cpp\engine-server\morgana_cli.exe export-schemas

# Package a zero-JVM standalone native SDK zip (configured via config/sdk-games.json)
node tools/package-native-sdk.mjs --version 0.57.0 --with-client --zip

# Audit client localization catalogs (en template, es, fr)
node tools/i18n/extract.mjs --audit

# Client builds for other platforms (web/itch.io, Linux, Android, iOS)
.\client-cpp\scripts\build-itch.ps1
.\client-cpp\scripts\build-android.ps1
bash client-cpp/scripts/build-linux.sh
bash client-cpp/scripts/build-ios.sh
```

## Documentation
- **[docs/GETTING_STARTED.md](./docs/GETTING_STARTED.md)** — Make your first game using the `F1` editors
- **[docs/BUILD_A_ROGUELIKE_IN_F1.md](./docs/BUILD_A_ROGUELIKE_IN_F1.md)** — Build a co-op roguelike dungeon crawler in `F1` (floors, bosses, loot, runs, permadeath, boons, skill trees, action combat)
- **[docs/MAKE_A_TILE_GAME.md](./docs/MAKE_A_TILE_GAME.md)** — Make a tile-based game: tile size, tileset art and documents, autotiles, maps in F1, Tiled, recipes or text, and tile rules in Lua
- **[docs/CREATOR_GUIDE.md](./docs/CREATOR_GUIDE.md)** — CLI, JSON, and Lua workflow for building and distributing independent games
- **[docs/GAME_DEFINITION.md](./docs/GAME_DEFINITION.md)** — Complete `game.json` reference (stats, formulas, UI profiles, lighting, physics, simulation tick rate, rules)
- **[docs/API_REFERENCE.md](./docs/API_REFERENCE.md)** — Sandboxed Lua scripting & plugin seam reference
- **[docs/GENRES_AND_MODULES.md](./docs/GENRES_AND_MODULES.md)** — Core, Systems, Templates, and Plugins overview
- **[docs/FARMING_AND_HOUSING.md](./docs/FARMING_AND_HOUSING.md)** — Soil, crops, world clock, and persisted home interiors
- **[docs/AGENT_GUIDE.md](./docs/AGENT_GUIDE.md)** — Guide for AI coding agents working with Morgana content and servers
- **[client-cpp/README.md](./client-cpp/README.md)** — The native client: building for each platform, command line, editor, and features
- **[CONTRIBUTING.md](./CONTRIBUTING.md)** — Collaborator & contributor workflow, architecture rules, and PR checklist
- **[docs/DESIGN.md](./docs/DESIGN.md)** & **[docs/ARCHITECTURE.md](./docs/ARCHITECTURE.md)** — Design pillars, module graph, and roadmap
- **[wiki/index.md](./wiki/index.md)** — Full maintenance knowledge base (architecture, systems, playbooks, ADRs)
- **[docs/schemas/](./docs/schemas/)** — JSON Schemas for every content file type
