# Morgana C++ Client (`client-cpp`)

The native C++20 + SDL3 client for **Morgana Engine** games. Since v0.29 it is the engine's only client: the libGDX
modules (`:client-core`, `:client-desktop`, `:client-android`, `:client-web`, `:client-net-netty`) were retired in favour of it.
One code base builds for Windows, Linux, Android, iOS and the browser (WebAssembly via Emscripten).

Current version: **0.57.0** (`MORGANA_CLIENT_VERSION` in `CMakeLists.txt`, shown in the title bar and the diagnostics log).

## Prerequisites
- CMake 3.24+
- Ninja + a C++20 compiler (WinLibs GCC UCRT, Clang, or MSVC)
- SDL3, Dear ImGui and the other dependencies are fetched by CMake (`build/_deps/`)

## Build and test (desktop)
```powershell
cmake -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```
`morgana_core_tests` (`tests/core_tests.cpp`) covers the protocol decoder, `WorldState`, map data, settings, gamepad profiles and the editor sessions.

## Other platforms
| Platform | Command | Output |
| :--- | :--- | :--- |
| Web / itch.io | `.\scripts\build-itch.ps1 [-GameDir <game>] [-Servers <list.json>]` (needs emsdk) | `dist/<game>-web-itch.zip`: one generic page with a world picker (`web/servers.json`); `-GameDir` is only the offline game |
| Linux | `bash scripts/build-linux.sh` | `dist/morgana-client-linux-x86_64.tar.gz` (with `linux/morgana-client.desktop`) |
| Android | `.\scripts\build-android.ps1` (needs `ANDROID_HOME`) | APK from the Gradle wrapper project in `android/` |
| iOS | `bash scripts/build-ios.sh [simulator|device]` (macOS + Xcode) | Xcode build using `ios/ios-toolchain.cmake` |

CI (`.github/workflows/client-cpp-ci.yml`) builds and tests the Linux and Windows clients on every push that touches `client-cpp/`.

## Online and offline
Connected to a server (`--connect host:port`, the server's WebSocket port; `--tls` for `wss`), the client takes the game definition,
content and maps from the server, and downloads art and audio from the server's asset manifest, checking each file's SHA-256 and caching it
(a folder on desktop, IndexedDB on the web; `--cache <dir>` to choose the folder). One client therefore shows whatever game the server runs.
Without `--connect` it views a local game folder.

| Argument | Meaning |
| :--- | :--- |
| `--connect host:port` | Join a server over WebSocket |
| `--tls` | Use `wss://` |
| `--user`, `--pass`, `--char` | Log in and pick a character automatically |
| `--game <dir>` | Local game folder to view offline |
| `--map <id>` | Starting map when offline |
| `--cache <dir>` | Asset cache folder |
| `--host-local` | Open directly on the desktop Local Worlds tab / host a local server |
| `--lang <tag>` | Override UI language (`en`, `es`, `fr`, `qps`, etc.) |
| `--gpu` | Prefer progressive `SDL_GPU` rendering backend (falls back gracefully to `SDL_Renderer`) |
| `--smoke` | Render a few frames and exit (used by CI) |

```powershell
.\build\morgana_client.exe --connect 127.0.0.1:7002 --user Alice --pass secret
.\build\morgana_client.exe --game ..\games\morgana-farms --map 1
```

## Features
- **Presentation**: multi-skin UI (`default`, `cozy`, `tactical` in `render/UiSkin`), outlined nameplates, target reticle, decluttered HUD and a native desktop HUD bar, modal
  dimming, animated live-world backdrop on the title screen, canopy translucency, ground shadows, particles, camera shake and look-ahead,
  2D additive lighting with map-authored point lights, optional `SDL_GPU` shadow-casting lightmap / bloom / water reflections, 2:1 diamond isometric & hex projections, 2.5D tilted standing walls/props, tall grass & shallow water, parallax layers, storm lightning, ambient motes, color-coded minimap, zoom steps (`Auto`/0.75x/1x/1.5x/2x/2.5x/3x).
- **Local Worlds & Localization**: desktop **Local Worlds** tab to create, delete, host, and join saved realms with one click; full UTF-8 localization (`i18n/`) with CLDR plurals, pseudo-localization (`qps`), dynamic script font fallback, and server-delivered language packs.
- **Seamless world**: entities on neighbouring maps (the server's `s_seam_view`) are interpolated like local ones (`WorldState::seamMotion`),
  so monsters and players walk smoothly across map borders.
- **Combat and items**: action-combat tokens (LMB/RMB/F and combos), weapon-type skill kits, per-weapon attack sounds, hit/crit sounds,
  stat comparison tooltips with the four item pillars (base, quality, `+` level, sockets/gems), cooldown sweeps, status pills, sockets and
  gems UI, auto-potion threshold (Off / 35% / 50%), auto-loot and tap-to-auto-gather.
- **Input**: keyboard and mouse, touch (tap to walk, interact and gather), native SDL gamepads with rumble, a cross-hotbar, UI navigation
  and per-controller button glyphs (`core/GamepadProfile`), and a quick-chat wheel.
- **Audio**: music crossfades, pitch variation, footsteps by material, UI clicks, combat sounds (`audio/AudioEngine`, Ogg via stb_vorbis).
- **Accessibility and comfort**: colorblind palette, UI scale, TV safe area, screen shake and rumble toggles, ephemeral chat. Settings
  persist (`core/ClientSettings`).
- **Lifecycle**: sleep/resume on mobile and background tabs, reconnect with resume tokens, a rotating diagnostics log (`core/ClientLog`,
  512 KB) for bug reports.
- **Character creation and appearance**: clickable creation form (name, class, hair, skin, shirt, pants), a real text box on the web and
  phones, and an in-game appearance window (`G`).

## In-game editor (`F1`)
Mapper rank and above press `F1` for the Dear ImGui editor, which saves through the same server validation as JSON files:
- **Map editor** (`editor/MapEditSession`, `MapEditorUi`): layers, brush/rect/fill, flips and turns, autotiles, a tileset picker, map
  properties and point lights, undo/redo (`Ctrl+Z` / `Ctrl+Y`), saved with `c_admin_save_map`.
- **Event editors** (`EventEditSession`, `EventEditorUi`): map events (pages, triggers, conditions, command lists) and common events.
- **Content and rules forms** (`ContentFormSession`, `ContentEditorUi`): items, NPCs, spells, shops, recipes, quests, weapon sets and the
  other content types, with a raw JSON view, list editors for shop entries, recipe ingredients, quest objectives and weapon-set bindings,
  and game rules / optional modules.

## Keys (in the world)
`WASD`/arrows walk, `E` interact, `I` inventory, `P` character, `Q` quests, `K` crafting, `U` skills, `L` social, `B` market,
`G` appearance, `O` settings, `T` trade with target, `M` mute, `V` minimap, `Z` zoom, `N` day/night preview, `F1` editor.

## Source layout
| Folder | Contents |
| :--- | :--- |
| `src/protocol` | JSON packet decoding/encoding matching `:shared-protocol` |
| `src/state` | `WorldState`: authoritative snapshots, interpolation, floating text, particles, pending sounds |
| `src/net` | WebSocket client (native and browser), HTTP fetcher, Apple networking |
| `src/assets` | Asset store and manifest sync (SHA-256 cache) |
| `src/render` | Map renderer, paper-doll composer, fonts, UI skin |
| `src/audio` | Audio engine |
| `src/world` | Map data (packed palette/runs, lights) |
| `src/core` | Settings, zoom, gamepad profiles, diagnostics log |
| `src/editor` | `F1` editor sessions and UI |

Engine-side documentation: [`wiki/architecture/client_cpp.md`](../wiki/architecture/client_cpp.md).
