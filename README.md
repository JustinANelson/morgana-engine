# Morgana Engine

**Morgana Engine** is a 2D game engine for online RPGs and co-op dungeon crawlers in the spirit of Mirage Source and Player Worlds. The server, simulation and tools are Kotlin on the JVM; the client is a native C++20 + SDL3 program ([`client-cpp/`](./client-cpp/README.md)) for Windows, Linux, Android, iOS and the browser (WebAssembly). The engine is genre-neutral and deterministic: a game is plain JSON data (`game.json` + `data/`), game-owned art/audio (`assets/`), and sandboxed Lua scripts (`scripts/`). The client downloads a server's game, art and audio when it connects, so one client plays any Morgana game.

## Highlights
- **Engine and game are separate**: the engine knows no particular game. Attributes, vitals, formulas, combat rules, loot tables, run rules, boons, skill trees, and content live in a game folder under `games/` (`games/blank`, `games/tutorial-village`, `games/roguelike`, `games/white-river`), customized with sandboxed Lua scripts. `EngineBoundaryTest` enforces the split.
- **Deterministic 20 TPS Core (`:core-domain`)**: Pure Kotlin simulation covering grid & sub-tile movement, a seamless world of placed maps (monsters chase across borders), realtime & action combat (combos, hitboxes, dodge i-frames, piercing projectiles, ground-targeted AoEs, weapon-type skill kits), procedural dungeon floors, instanced co-op runs, random loot affixes, sockets and gems, deterministic `+` composition, gathering with sweet-spot timing, boons, skill trees, parties, guilds, trading, and page-based quests/events.
- **Native client (`client-cpp/`)**: skinned HUD, 2D lighting and weather, particles, gamepads with rumble and glyphs, touch, colorblind palette, asset streaming with SHA-256 caching, and the `F1` live editor (Dear ImGui): maps, tilesets, lights, map and common events, and content and rules forms, all saved through the server's validation.
- **Data First, Git-Friendly (`:server-persistence`)**: Every content definition is a schema-validated JSON file on disk (optional SQLite for player data), editable equally via `F1`, a text editor, Tiled, map recipes (`:map-builder`), or scripts through one validation & hot-reload pipeline.
- **Data-driven assets**: games ship plain PNG/OGG/WAV files under `assets/` (validated by `:server-app:validateArt`). Procedural pixel art, music, SFX, and asset packs are generated externally by the standalone **AssetForge** toolkit.

## Quickstart

> Java 17 is the only requirement for the server: `morgana.bat` (Windows) and `./morgana.sh` (macOS/Linux) download a local Eclipse Temurin JDK 17 into `.toolchain/` if needed, and Gradle's Foojay resolver provisions JDK 17 when you have a newer JDK. The C++ client needs CMake 3.24+, Ninja and a C++20 compiler (see [`client-cpp/README.md`](./client-cpp/README.md)).

### 1. Start a server with a game
```powershell
# Scaffold a new game folder under games/ (or use games/blank, games/tutorial-village, games/roguelike)
.\gradlew.bat :server-app:newGame -PcontentArgs="--name 'My Game' --dir games/my-game"

# Start the dedicated server (TCP 7001; --web turns on the WebSocket port 7002 the client uses)
.\gradlew.bat :server-app:run --args="--game games/my-game --web"
```

### 2. Build and connect the client
```powershell
cd client-cpp
cmake -B build -G Ninja
cmake --build build
.\build\morgana_client.exe --connect 127.0.0.1:7002
```

The first account created on the machine running the server automatically becomes **Owner (rank 4)**, so you can press `F1` in the client and build immediately. For remote/shared servers, grant Owner explicitly:
```powershell
.\gradlew.bat :server-app:grantOwner -PcontentArgs="--user Alice"
```

> The launchers' no-argument mode and the release/SDK packaging still target the retired libGDX client; see [wiki/issues/libgdx_retirement_leftovers.md](./wiki/issues/libgdx_retirement_leftovers.md).

### Verification & Packaging
```powershell
# Full verification gate (all unit/integration tests, schema drift, boundary checks, wikiLint)
.\gradlew.bat check

# C++ client tests
ctest --test-dir client-cpp/build --output-on-failure

# Validate a game's content, scripts, and art
.\gradlew.bat :server-app:validateContent "-PcontentArgs=--game games/my-game"
.\gradlew.bat :server-app:validateScripts
.\gradlew.bat :server-app:validateArt

# Export JSON Schemas for all content types
.\gradlew.bat :server-app:exportContentSchemas

# Client builds for other platforms (web/itch.io, Linux, Android, iOS)
.\client-cpp\scripts\build-itch.ps1
.\client-cpp\scripts\build-android.ps1
```

## Documentation
- **[docs/GETTING_STARTED.md](./docs/GETTING_STARTED.md)** â€” Make your first game in 15 minutes using only the `F1` editors
- **[docs/BUILD_A_ROGUELIKE_IN_F1.md](./docs/BUILD_A_ROGUELIKE_IN_F1.md)** â€” Build a co-op roguelike dungeon crawler in `F1` (floors, bosses, loot, runs, permadeath, boons, skill trees, action combat)
- **[docs/MAKE_A_TILE_GAME.md](./docs/MAKE_A_TILE_GAME.md)** â€” Make a tile-based game: tile size, tileset art and documents, autotiles, maps in F1, Tiled, recipes or text, and tile rules in Lua
- **[docs/CREATOR_GUIDE.md](./docs/CREATOR_GUIDE.md)** â€” CLI, JSON, and Lua workflow for building and distributing independent games
- **[docs/API_REFERENCE.md](./docs/API_REFERENCE.md)** â€” Sandboxed Lua scripting & plugin seam reference
- **[docs/GENRES_AND_MODULES.md](./docs/GENRES_AND_MODULES.md)** â€” Core, Systems, Templates, and Plugins overview
- **[client-cpp/README.md](./client-cpp/README.md)** â€” The native client: building for each platform, command line, editor and features
- **[CONTRIBUTING.md](./CONTRIBUTING.md)** â€” Collaborator & contributor workflow, architecture rules, and PR checklist
- **[docs/DESIGN.md](./docs/DESIGN.md)** & **[docs/ARCHITECTURE.md](./docs/ARCHITECTURE.md)** â€” Design pillars, module graph, and roadmap
- **[wiki/index.md](./wiki/index.md)** â€” Full maintenance knowledge base (architecture, systems, playbooks, ADRs)
- **[docs/schemas/](./docs/schemas/)** â€” JSON Schemas for every content file type
