---
type: Architecture
title: "Standalone Offline and Single-Player Packaging Evaluation"
description: "Architectural evaluation of shipping a standalone offline/single-player Morgana game across desktop, Android, iOS, and WebAssembly while preserving the separate server and client workflow."
tags: [architecture, standalone, offline, singleplayer, packaging, kmp]
status: draft
code:
  - client-cpp/src/host/LocalServerHost.hpp
  - client-cpp/src/host/LocalWorldCatalog.hpp
  - client-cpp/src/net/WebSocketClient.hpp
  - engine-server/include/morgana/server/ServerMain.hpp
  - engine-server/src/ServerMain.cpp
  - engine-server/include/morgana/server/MorganaTcpServer.hpp
  - engine-server/src/MorganaTcpServer.cpp
  - engine-persistence/include/morgana/persistence/MorganaRepositories.hpp
  - engine-persistence/src/MorganaRepositories.cpp
symbols:
  - "LocalServerHost"
  - "resolveServerLaunchPlan"
  - "WebSocketClient"
  - "MorganaNettyServer"
  - "MorganaDataStore"
generated: { by: antigravity/gemini, at: 2026-12-25T20:45:00-05:00 }
stale_after: 2027-06-25T00:00:00-05:00
---

# Standalone Offline and Single-Player Packaging Evaluation

Recorded 2026-12-25 (commit `cdc1b591`). The standalone one-off evaluation memo was pruned from `docs/` on 2026-12-27; this wiki page preserves the summary. No engine code changes were made as part of this evaluation.

## Why Packaging the Server Is Required

The [native C++ client](/architecture/client_cpp.md) (~47.6k LOC) is a thin renderer/UI client; its current `--game` offline mode only views a static map with no NPCs, combat, quests, Lua scripts, or saving. All gameplay simulation resides in Kotlin/JVM (~60k LOC across `:core-domain`, `:shared-protocol`, `:server-persistence`, `:script-luak`, and `:server-app`).

Several prerequisites already exist:
- **Desktop local server lifecycle:** `LocalServerHost` and `resolveServerLaunchPlan` ([Local Worlds](/client/local_worlds.md)) already spawn `server-app` with `--exit-on-stdin-eof` and a Windows Job Object guard.
- **Read-only game vs. writable save split:** `MorganaDataStore(rootDir, gameDir)` separates game assets/content from persisted saves.
- **Loopback bind & ephemeral ports:** `MorganaNettyServer` supports `MORGANA_BIND_HOST` and port `0`.
- **Module & UI gating:** `server.json` `modules` ([optional modules](/server/optional_modules.md)) and `game.json` `ui` / `hud.hide` already hide multiplayer systems.
- **Low JVM coupling in core:** `:core-domain` has only 5 minor JVM touchpoints across 38.2k LOC, and `luak-core` is already Kotlin Multiplatform ([ADR 0013](/decisions/0013_engine_game_split_and_lua_scripting.md)).

## Evaluated Options

| Option | Platforms | Overhead (excl. art) | Cold Start | Effort | Separate Server/Client Dev |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **A. Sidecar `server-app` + stripped `jlink` JRE** | Win, Linux, macOS | ~75–95 MB (~55–70 MB trimmed) | ~1.5–3s | 1–2 weeks | Unchanged (packaging only) |
| **B. Sidecar `server-app` + GraalVM Native Image** | Win, Linux, macOS | ~45–65 MB | ~0.1–0.3s | 2–3 weeks | Unchanged (packaging only) |
| **C. Android in-process ART server** | Android APK/AAB | ~25–35 MB | ~0.5–1s | 2–3 weeks | Unchanged (adds Android host) |
| **D. Kotlin Multiplatform embedded library** | Desktop, Android, **iOS, Web/itch.io** | ~25–35 MB | Instant | 5–8 weeks | Dedicated JVM `:server-app` stays intact |
| **E. Rewrite simulation in C++20** | All | ~20 MB | Instant | Months | Dual-engine maintenance risk |

Measured baseline (2026-12-25): `morgana_client.exe` is 18.5 MB; `server-app` runtime classpath is 55 JARs / 40.8 MB (`sqlite-jdbc` 13.5 MB, BouncyCastle ~9.9 MB, core engine + Netty + Luak + Kotlin stdlib ~17 MB); minimal `jlink` JRE 17 is ~35–45 MB uncompressed.

## Preserving the Separate Server and Client Workflow

Both recommended models keep dedicated server development intact:
- **Packaging-time sidecar (Options A/B/C):** An optional Gradle packaging task bundles `morgana_client`, the server runtime, `games/<id>/`, and a `standalone.json` manifest.
- **Build-time optional embedded library (Option D):** Extracting `:server-engine` (~4.5k LOC) and making `:core-domain`, `:shared-protocol` (sans `tls/`), `:script-luak`, and persistence ports multiplatform lets JVM `:server-app` remain the dedicated multiplayer server while standalone builds optionally link an embedded library behind a 6-method `ITransport` interface matching `WebSocketClient`.

## Key Gaps Shared Across Standalone Modes

1. **Direct local launcher & `--singleplayer` mode:** Spawn bundled `jre/bin/java` directly without `cmd.exe`/`gradlew`, bind `127.0.0.1` (avoid Windows Firewall prompts), disable raw TCP/TLS/watcher/admin, and use `--ws-port 0` with a ready sentinel.
2. **Bypass localhost HTTP asset sync:** Resolve bundled `game/assets/` directly instead of duplicating them into the client cache.
3. **OS-standard writable save slots:** Store saves under `SDL_GetPrefPath` (and unify `"Morgana"/"RealmsClient"` vs. `"MorganaEngine"/"Client"` identifiers).
4. **Single-player UX & lockdown:** Branded Title Screen, auto-auth loopback token, true simulation pause (`c_set_paused`), disabling `OwnerPolicy` loopback-owner bootstrap and unconditional `F1` editor access in release builds, and per-game window title/icon.

## Staged Recommendation

1. **Stage 1 (Desktop):** Option A (`jlink` JRE sidecar + `--singleplayer` + standalone UX).
2. **Stage 2 (Android, if needed):** Option C (in-process ART coordinator inside the APK).
3. **Stage 3 (iOS / offline Web / single binary):** Option D (KMP `:server-engine` behind `ITransport`, keeping data + Lua plugins per [ADR 0018](/decisions/0018_core_systems_plugins_templates_terminology.md)).

See the notes above for the JVM portability summary and caveats.

**Update (2027-01-01):** [ADR 0020](/decisions/0020_cpp20_engine_unification.md) supersedes the staged JVM/KMP packaging path above by committing to migrate the server, deterministic simulation, persistence, and scripting into a unified C++20 engine (with official C Lua 5.5.1), enabling native offline/single-player builds across desktop, mobile, and WebAssembly.
