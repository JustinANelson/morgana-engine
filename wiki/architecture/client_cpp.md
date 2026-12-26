---
type: Module
title: "Module: client-cpp"
description: "The native C++20 + SDL3 client: the engine's only client since v0.29, for Windows, Linux, Android, iOS and the browser."
tags: [module, client, cpp]
code: ["client-cpp/CMakeLists.txt", "client-cpp/src", "client-cpp/src/state/WorldState.hpp", "client-cpp/tests/core_tests.cpp", "client-cpp/scripts", ".github/workflows/client-cpp-ci.yml"]
symbols: ["WorldState", "SeamEntityMotion", "AudioEngine", "MapRenderer", "UiSkin", "ClientSettings", "GamepadProfile", "ClientLog", "MapEditSession", "EventEditSession", "ContentFormSession", "AssetSync", "MORGANA_CLIENT_VERSION"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-06T12:00:00-05:00 }
stale_after: 2027-06-06T00:00:00-05:00
---

# Module: `client-cpp`

A CMake project (not a Gradle module) holding the native client. It replaced the libGDX client (`:client-core`, `:client-desktop`,
`:client-android`, `:client-web`, `:client-net-netty`), which was removed on 2026-12-06; the wiki pages for those modules and the
`client/` pages that describe libGDX classes are kept as history (see [ADR 0003](/decisions/0003_kotlin_libgdx_shared_client.md)).
User-facing build and usage notes live in `client-cpp/README.md`. What the retirement left unfinished (launchers, SDK, local hosting) is tracked in [libGDX retirement leftovers](/issues/libgdx_retirement_leftovers.md).

## Shape
- C++20, SDL3 (window, input, gamepads, audio device), Dear ImGui (the `F1` editor), stb_vorbis (Ogg). Dependencies are fetched by CMake.
- One executable, `morgana_client`, over a static library `morgana_core` that the test binary `morgana_core_tests` also links.
- Platforms: Windows and Linux (native), Android (`client-cpp/android/`, `scripts/build-android.ps1`), iOS (`ios/ios-toolchain.cmake`,
  `scripts/build-ios.sh`) and WebAssembly through Emscripten (`scripts/build-itch.ps1`; the page is generic: a world picker from `web/servers.json`, with title and skin from the game it connects to). `MORGANA_CLIENT_VERSION` in `CMakeLists.txt`
  stamps the build; CI builds and tests Linux and Windows.
- Native touch controls (`src/ui/TouchControlsLayout.*`, `main.cpp` `#ifndef __EMSCRIPTEN__`): Android renders an SDL3 touch overlay matching the mobile browser shell (`web/index.html`) — floating left-thumb joystick, bottom-right radial attack/skills/dash/context/potion cluster, safe-area insets via `SDL_GetWindowSafeArea`, and top-right `Menu` button + drawer.

## Talking to the server
It speaks the JSON wire format of [`:shared-protocol`](/architecture/shared_protocol.md) over WebSocket only (`src/net/WebSocketClient`,
native, Android OkHttp JNI bridge with cached `MorganaNetBridge` class ref, Apple `NSURLSession`, and browser), so it needs the server's WebSocket port ([web client](/architecture/client_web.md) for the server side). Without `--connect` or a local `--game` folder (including on Android), the client opens a native `ClientScreen::LOGIN` form (server, TLS toggle, username, password; last server/TLS/username persisted in `ClientSettings`) instead of falling through to an empty world. Online, the
game definition, content catalog and maps come from the server (`s_auth_res`, `s_map_snapshot`, live admin updates), and art and audio are
downloaded from the asset manifest, verified by SHA-256 and cached (`src/assets/AssetSync`). Offline it reads a local game folder.

## State and rendering
`src/state/WorldState` applies server packets and interpolates entities. Entities on neighbouring maps arrive in `s_seam_view`
([seamless world](/systems/seamless_world.md)) and are interpolated through `WorldState::seamMotion` (`SeamEntityMotion`, keyed `p:`/`n:`
plus the id, snapping when a jump is over four tiles), so they move smoothly across a border instead of stepping at the seam-view rate.
`src/render/MapRenderer` draws layers, autotiles, flips and turns, shadows, particles, 2D lighting with map point lights, weather and
the minimap; `UiSkin` and `FontRenderer` (loading TTF bytes via `SDL_LoadFile`, compatible with Android `AssetManager` APK assets) draw the HUD, with Android HiDPI logical scaling derived from `SDL_GetWindowDisplayScale`.

## Audio
`src/audio/AudioEngine`: music with crossfade, sound effects with pitch variation, footsteps by tile material (falling back to a quiet
synthesized step), and feedback sounds queued by `WorldState::pendingSounds` (hit and crit on damage floating text, a click when a UI
window opens) and by the attack code (swing, bow or spell by the equipped weapon's `weaponType`).

## Editor
`F1` opens the Dear ImGui editor for Mapper rank and above: the map editor (`MapEditSession`), event and common-event editors
(`EventEditSession`) and content and rules forms (`ContentFormSession`). Saves go through the server's validation like any other edit
([F1 editor](/client/f1_editor.md)).

## Settings and diagnostics
`ClientSettings` persists volume, zoom, auto-loot, auto-gather, the auto-potion threshold, screen shake, rumble, TV safe area,
colorblind palette and UI scale. `GamepadProfile` maps controllers to buttons and glyphs. `ClientLog` writes a rotating diagnostics log.

## Local hosting (desktop)
Desktop builds (Windows, Linux, macOS) include a **Local Worlds** tab on the Login screen (`src/host/LocalWorldCatalog.{hpp,cpp}`, `src/host/LocalServerHost.{hpp,cpp}`, `src/app/AppLocalHostUi.cpp`) and CLI flags `--host-local <id-or-path>`, `--workspace <dir>`, and `--host-port <wsPort>`. Saved worlds under `worlds/` and game templates under `games/` (with isolated `worlds/local-<folder>` save directories) can be created, deleted, hosted, and joined in one click. The host prefers packaged `server-app` launchers and falls back to `gradlew :server-app:run`, passing `--exit-on-stdin-eof` for graceful save-on-exit shutdown (backed by a Windows Job Object kill-on-close guard). Android, iOS, and WebAssembly stub `LocalServerHost::isSupported()` to `false`. For shipping a self-contained offline/single-player game across desktop, mobile, and WebAssembly, see the [standalone offline packaging evaluation](/architecture/standalone_offline.md).

## Tests
`client-cpp/tests/core_tests.cpp` (run with `ctest --test-dir client-cpp/build`): packet decoding, `WorldState` (including seam motion
and audio feedback), map data, settings, zoom, gamepad profiles and the editor sessions. It is not part of `.\gradlew.bat check`.
