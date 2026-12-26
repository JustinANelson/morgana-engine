# Morgana Engine

**Morgana Engine** is a multi-genre 2D and 2.5D online game engine for building online RPGs, co-op roguelikes, twin-stick shooters, tactics/turn-based games, farming/life-sim realms, side-view platformers, belt-scrollers, bullet-hell games, and menu/card/visual-novel experiences. The server, simulation, and tools are Kotlin on the JVM (Java 17); the client is a native C++20 + SDL3 program ([`client-cpp/`](./client-cpp/README.md), **v0.57.0**) for Windows, Linux, Android, iOS, and the browser (WebAssembly).

The engine is genre-neutral and deterministic: a game is plain JSON data (`game.json` + `data/`), game-owned art/audio (`assets/`), and sandboxed Lua scripts (`scripts/`). The client downloads a server's game definition, art, and audio when it connects, so one client plays any Morgana game.

> **Play live demos in your browser**: **[justinanelson.github.io/morgana-engine/play/](https://justinanelson.github.io/morgana-engine/play/)** — pick **Morgana Farms**, **Morgana Scrimmage**, or **Project Fragment** (hosted on Railway with automatic TLS; servers sleep when idle and wake on connect).

## Highlights
- **Engine & Game Separation (Core, Systems, Templates, Plugins — ADR 0018)**: the engine knows no particular game. Attributes, vitals, formulas, combat rules, loot tables, run rules, boons, skill trees, UI profiles, and content live in game folders outside the engine. This repository ships only the minimal `games/blank` starter scaffold; playable showcase demos (**Morgana Farms**, **Morgana Scrimmage**, **Project Fragment**) live in the companion **[`morgana-games`](https://github.com/JustinANelson/morgana-games)** repository. Optional gameplay features are modular `GameSystem` objects wired through kernel seams and toggled in `server.json`, extended with sandboxed **Lua 5.5** scripts (`:script-luak`) and trusted Kotlin server plugins (`plugins/`). `EngineBoundaryTest` enforces the split.
- **Deterministic Configurable-Tick Core (`:core-domain`)**: pure Kotlin simulation with a configurable **20 / 30 / 60 TPS** tick rate (`simulation.tickRateHz`), replayable input logs, and state hashing. Supports grid, sub-tile pixel, 2:1 diamond isometric, pointy-top hex, and 2.5D tilted projections with terrain elevation; weighted A* / flow-field pathfinding and tactics reachable-tiles; 2D raycast line-of-sight and per-viewer visibility/fog; side-view platformer & belt-scroller kinematic physics (`KINEMATIC_PHYSICS`); a turn/phase engine (`TURN_ENGINE`) with multi-unit orders and tile highlights; realtime & action combat (combos, hitboxes, dodge i-frames, target defence, PvP scaling), twin-stick aiming & lightweight swarms, and curved/homing bullet-hell projectile patterns. Also includes procedural dungeon floors, instanced co-op runs, boss encounters, arena, random loot affixes, sockets & gems, `+` upgrades, gathering, farming (soil & crops), housing, villagers, pets & companions, multi-tile world objects with tick behaviors, territory claims, world flags, scheduler, boons, skill trees, parties, guilds, friends/ignore, mail, player market, trading, page-based quests/events, and rich declarative UI (`PluginWindow` v3 with retained canvas, drag-and-drop & tweens, `ui.sceneMode: ui_only`).
- **Authoritative Server & Scaling (`:server-app`, `:server-persistence`)**: Netty TCP + WebSocket transport with negotiated binary **CBOR** frames (benchmarked at 750 concurrent players at 20 TPS with `maxVisiblePlayers` 64), automatic TLS with invite-code fingerprint pinning, packet flood & connection limits, moderation & audit logs, atomic JSON persistence with optional SQLite for player data, live hot reload, an Admin Web Panel & REST API, and an auto-generated **Game Wiki** served at `/wiki/`.
- **Native Client (`client-cpp/`, v0.57.0)**: desktop **Local Worlds** tab with one-click local server hosting (`--host-local`), multi-skin UI (`default`, `cozy`, `tactical`), progressive **`SDL_GPU`** backend with 2D raycast shadow-casting lightmap, bloom, and water reflections (graceful `SDL_Renderer` fallback), 2.5D standing walls/props, tall grass & shallow water, parallax layers, decoupled camera modes & screen FX, twin-stick HUD/reticle & client-side action prediction, gamepads (rumble, glyphs, twin-stick), mobile/touch controls, colorblind & accessibility settings, full UTF-8 localization (`en`, `es`, `fr`, `qps` + dynamic font fallback), SHA-256 asset streaming & caching, and the `F1` Dear ImGui live editor (maps, tilesets, lights, map/common events, content & rules forms).
- **Data-First, Git-Friendly & Agent-Ready**: every content definition is a schema-validated JSON file (`docs/schemas/`), editable equally via `F1`, a text editor, Tiled `.tmj` round-trip, map recipes (`:map-builder`), map patches, or scripts through one validation & hot-reload pipeline. Includes static playability lint (`:server-app:playabilityLint`), the `morgana-ctl` CLI & MCP server (inspection, bots, time-travel, snapshots, Lua eval), and plain PNG/OGG/WAV assets under `assets/` (validated by `:server-app:validateArt`). Procedural pixel art, music, SFX, and asset packs are generated externally by the standalone **AssetForge** toolkit.

## Quickstart

> Java 17 is the only requirement for the server: `morgana.bat` (Windows) and `./morgana.sh` (macOS/Linux) download a local Eclipse Temurin JDK 17 into `.toolchain/` if needed, and Gradle's Foojay resolver provisions JDK 17 when you have a newer JDK. The C++ client needs CMake 3.22+, Ninja, and a C++20 compiler (see [`client-cpp/README.md`](./client-cpp/README.md)).

### 1. Start a server with a game
```powershell
# Zero-setup launcher: starts the dedicated server on games/blank (--web)
.\morgana.bat          # macOS / Linux: ./morgana.sh

# Or scaffold a new game folder under games/ (or run a demo from https://github.com/JustinANelson/morgana-games)
.\gradlew.bat :server-app:newGame -PcontentArgs="--name 'My Game' --dir games/my-game"

# Start the dedicated server (TCP 7001; --web turns on the WebSocket port 7002 and browser client)
.\gradlew.bat :server-app:run --args="--game games/my-game --web"
```

### 2. Build and connect the client (or host from Local Worlds)
```powershell
cd client-cpp
cmake -B build -G Ninja
cmake --build build

# Connect to a running server
.\build\morgana_client.exe --connect 127.0.0.1:7002

# Or open the desktop Local Worlds tab / host a local server in one click
.\build\morgana_client.exe --host-local
```

The first account created on the machine running the server automatically becomes **Owner (rank 4)**, so you can press `F1` in the client and build immediately. For remote/shared servers, grant Owner explicitly:
```powershell
.\gradlew.bat :server-app:grantOwner -PcontentArgs="--user Alice"
```

### Verification & Packaging
```powershell
# Full verification gate (all unit/integration tests, schema drift, boundary checks, source size, i18n, wikiLint)
.\gradlew.bat check

# Build the standalone SDK zip (build/distributables/morgana-sdk-<version>.zip)
.\gradlew.bat distributables

# C++ client tests
ctest --test-dir client-cpp/build --output-on-failure

# Validate a game's content, scripts, art, and playability
.\gradlew.bat :server-app:validateContent "-PcontentArgs=--game games/my-game"
.\gradlew.bat :server-app:validateScripts
.\gradlew.bat :server-app:validateArt
.\gradlew.bat :server-app:playabilityLint

# Generate a browsable game wiki and balance report (build/game-wiki/<id>/)
.\gradlew.bat :server-app:gameWiki "-PcontentArgs=--game games/blank"

# Export JSON Schemas for all content types
.\gradlew.bat :server-app:exportContentSchemas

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
- **[docs/PLUGIN_ARCHITECTURE.md](./docs/PLUGIN_ARCHITECTURE.md)** — Trusted Kotlin server plugin architecture and lifecycle
- **[docs/FARMING_AND_HOUSING.md](./docs/FARMING_AND_HOUSING.md)** — Soil, crops, world clock, and persisted home interiors
- **[docs/AGENT_GUIDE.md](./docs/AGENT_GUIDE.md)** — Guide for AI coding agents working with Morgana content and servers
- **[docs/STANDALONE_OFFLINE_EVALUATION.md](./docs/STANDALONE_OFFLINE_EVALUATION.md)** — Evaluation of standalone offline and single-player packaging options
- **[client-cpp/README.md](./client-cpp/README.md)** — The native client: building for each platform, command line, editor, and features
- **[CONTRIBUTING.md](./CONTRIBUTING.md)** — Collaborator & contributor workflow, architecture rules, and PR checklist
- **[docs/DESIGN.md](./docs/DESIGN.md)** & **[docs/ARCHITECTURE.md](./docs/ARCHITECTURE.md)** — Design pillars, module graph, and roadmap
- **[wiki/index.md](./wiki/index.md)** — Full maintenance knowledge base (architecture, systems, playbooks, ADRs)
- **[docs/schemas/](./docs/schemas/)** — JSON Schemas for every content file type
