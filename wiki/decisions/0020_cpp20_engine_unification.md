---
type: Decision
title: "ADR 0020: Unified C++20 Engine Migration (Lua 5.5.1, Asio/OpenSSL, Lua-Only Plugins)"
description: "Decision to migrate the server, deterministic simulation, persistence, scripting, and CLI from Kotlin/JVM to a unified C++20 CMake workspace using Strangler-Fig differential verification."
tags: [adr, cpp, architecture, scripting, lua, networking]
code: ["CMakeLists.txt", "engine-domain/include/morgana/domain/Fnv1a.hpp", "engine-domain/include/morgana/domain/SchemaReflect.hpp", "engine-domain/include/morgana/domain/game/Formula.hpp", "engine-domain/include/morgana/domain/game/GameDefinitionCore.hpp", "engine-script/include/morgana/script/LuaPatternLimits.hpp", "engine-script/include/morgana/script/LuaPatternLiteralCheck.hpp", "engine-script/include/morgana/script/LuaSandbox.hpp", "engine-script/include/morgana/script/LuaSandboxBindings.hpp", "engine-script/include/morgana/script/LuaScriptValidator.hpp", "engine-script/include/morgana/script/LuaScriptRuntime.hpp", "engine-protocol/include/morgana/protocol/PacketCodec.hpp", "engine-protocol/include/morgana/protocol/PackedMap.hpp", "engine-protocol/include/morgana/protocol/JsonCbor.hpp", "engine-protocol/include/morgana/protocol/CryptoSha256.hpp", "engine-persistence/include/morgana/persistence/SqliteStorage.hpp", "engine-persistence/include/morgana/persistence/MapFileFormat.hpp", "engine-persistence/include/morgana/persistence/WorldPack.hpp", "engine-persistence/include/morgana/persistence/TiledMapConverter.hpp", "engine-server/include/morgana/server/EmbeddedAdminAssets.hpp", "engine-server/cmake/EmbedAdminAssets.cmake", "engine-server/admin/index.html", "client-cpp/src/host/LocalWorldCatalog.cpp", "client-cpp/src/assets/AssetSync.cpp", "client-cpp/src/net/WebSocketClient.hpp", "client-cpp/src/net/WebSocketClient.cpp", "client-cpp/src/offline/OfflineWorldHost.hpp", "client-cpp/src/offline/OfflineWorldHost.cpp", "client-cpp/src/app/AppWorldAudio.cpp", "client-cpp/src/app/AppTickNetwork.cpp", "client-cpp/tests/offline_sim_tests.cpp", "tools/morgana-ctl/server-bin.mjs", "tools/package-native-sdk.mjs", "tools/repo-check/okf.mjs", "tools/repo-check/wiki-tool.mjs", "tools/repo-check/repo-guards.mjs", "tests/cpp/fuzz_security_tests.cpp", ".github/workflows/engine-cpp-ci.yml", ".github/workflows/client-cpp-ci.yml", ".github/workflows/engine-ci.yml"]
symbols: ["Formula", "GameDefinitionCore", "CompiledGameCore", "LuaSandbox", "LuaPatternLimits", "LuaPatternLiteralCheck", "LuaScriptValidator", "LuaScriptRuntime", "PacketCodec", "PackedMap", "JsonCbor", "CryptoSha256", "SqliteDatabase", "MapFileSerializer", "WorldPack", "TiledMapConverter", "fnv1a64Hex", "embeddedAdminAsset", "resolveServerLaunchPlan", "resolveServerBin", "packageNativeSdk", "runFuzzSecurityTests", "OfflineWorldHost", "attachLoopback", "lintWiki", "checkEngineBoundaries", "checkSourceFileSizes"]
generated: { by: antigravity/gemini, at: 2027-01-02T11:10:00Z }
stale_after: 2027-07-01T00:00:00Z
---

# ADR 0020: Unified C++20 Engine Migration

**Status**: Accepted 2027-01-01 (owner). **Phase 1 (`engine-domain/`, 212 files / 59,317 lines) complete**; **Phase 2 (`engine-script/`, full Lua 5.5.1 runtime, validator, bindings & registrars) complete**; **Phase 3 (`engine-protocol/` 25 files / 5,258 lines + `engine-persistence/` 37 files / 4,972 lines) complete**; **Phase 4 (`engine-server/` complete — Slices 4A1–4A3 + 4B networking/HTTP/WS/TLS/Runtime/`morgana_server_app`/`morgana_cli`, 113 files / 24,528 lines) complete**; **Phase 5A complete** (embedded Admin Workbench static assets, `client-cpp/` local hosting preferring native `morgana_server_app`, and live C++20 WASM + Playwright smoke parity); **Phase 5B complete** (`morgana-ctl` + `game-dev` native-first cutover, explicit `&tls=0` in `provision_tester`, zero-JVM `tools/package-native-sdk.mjs`, and live native playtest/loadtest verification); **Phase 5C complete** (`JsonCbor` nesting/overflow guards, `HttpCodec` wrap-safe `Content-Length`, strand-serialized `TlsSocketStream`, `MBEDTLS_THREADING_C` with `CRITICAL_SECTION` ALT on Windows / `pthread` on POSIX, clean shutdown ordering, deterministic + `libFuzzer` fuzz targets, 8-thread TLS/WS/Admin stress test, and Linux TSan + libFuzzer CI jobs); **Phase 6A1 complete** (`morgana_protocol_wire` standalone zero-domain target linked directly into `client-cpp/`, deduplicating SHA-256, Base64, MAB1 asset bundling, URL query encoding, CBOR decoding with nesting guard, and protocol version/capability constants); **Phase 6A2 complete** (`morgana_domain`, `morgana_script`, and `morgana_protocol` linked into `client-cpp/`, deduplicating `VisibilityFog`, `GameClock`, and `TilesetRules` onto `morgana_domain`, and adding headless deterministic in-process `OfflineWorldHost` backed by `WorldSimulation` + `LuaScriptRuntime` + `PacketCodec`); **Phase 6A3 complete** (`net::WebSocketClient` platform-independent loopback mode, `AppContext::startOffline()` / `morgana_play_offline` / `--offline` running live playable in-process `OfflineWorldHost` sessions with fixed-timestep ticking, expanded gameplay packet/event coverage, and headless client `--offline` smoke verification); **Phase 6B1 complete** (Admin Workbench assets moved to `engine-server/admin/`, MSVC `/bigobj` fixing CI `C1128`, CI concurrency + `ccache` + `--parallel` hardening, and zero-JVM `tools/repo-check/` porting `:dev-tools` repo guards and OKF wiki tooling into CI); **Phase 6B2 complete** (`tools/agent-coord/` and `scripts/verify.ps1` updated for C++20-only engine roots and `engine-protocol/` guards, plus all 162 OKF `wiki/` pages migrated off legacy Kotlin/Gradle `code:` paths onto C++20 / zero-JVM targets with 0 lint errors) alongside the existing Kotlin/Gradle engine (ready for final Phase 6B3 retirement once C++ CI runs on `a1e088a9` confirm green).

## Context

Morgana Engine currently spans two primary runtimes: Kotlin/JVM (`:core-domain`, `:shared-protocol`, `:server-persistence`, `:server-app`, `:script-luak`) and native C++20 + SDL3 (`client-cpp/`). While the pure deterministic Kotlin core works well, maintaining two runtimes creates:
- Duplicate packet definitions and movement/physics prediction code across Kotlin and C++.
- A Java 17 prerequisite and ~300–512 MB baseline server RAM with 2–4 s cold starts.
- No standalone offline/single-player export on iOS or Emscripten WebAssembly without a separate KMP rewrite ([standalone offline evaluation](/architecture/standalone_offline.md)).
- Higher per-call scripting overhead in JVM-based Luak compared to native C Lua.

## Decision

Migrate the engine backend incrementally into a unified C++20 CMake workspace (`engine-domain/`, `engine-protocol/`, `engine-script/`, `engine-persistence/`, `engine-server/`, `morgana-cli/`) using a **Strangler-Fig differential verification** strategy against the existing Kotlin engine until cutover:

1. **Scripting — Official C Lua 5.5.1** (vendored via CMake `FetchContent` from `lua/lua` tag `v5.5.1`):
   - 100% compatible with existing Morgana Lua 5.5 scripts and [API reference](../../docs/API_REFERENCE.md).
   - Hardened sandbox (`LuaSandbox`): custom `lua_Alloc` hard memory cap (default 8 MB), `LUA_MASKCOUNT` instruction budget uncatchable by `pcall`, stripped dangerous globals (`io`, `os`, `package`, `require`, `dofile`, `loadfile`, `load`, `loadstring`, `debug`, `collectgarbage`, `math.random`, `math.randomseed`), text-only loading (`"t"`), address-sanitized `tostring`/`error`, and ReDoS-bounded `string.find`/`match`/`gmatch`/`gsub` (`LuaPatternLimits`).
2. **Server Networking & Crypto (Phase 4) — Standalone Asio + HTTP/WS + Mbed TLS 3.6.5**:
   - Replaces Netty and BouncyCastle with a single portable C++20 async loop (Standalone Asio `asio-1-32-0`) handling raw TCP, WebSocket (JSON/CBOR + `miniz` RFC 7692 `permessage-deflate`), Admin/Studio HTTP, automatic self-signed X.509v3 TLS 1.3/1.2 certificates (Mbed TLS 3.6.5, Apache-2.0 LTS, zero external system SDK dependency), SHA-256 invite fingerprint pinning, and PBKDF2-HMAC-SHA256.
3. **Server Plugins — Retire JVM JAR `PluginManager`; standardize on sandboxed Lua 5.5 seams**:
   - Eliminates unportable native `.dll`/`.so` ABI hazards and keeps all gameplay extensions sandboxed, cross-platform, and replay-deterministic (aligning with [ADR 0018](/decisions/0018_core_systems_plugins_templates_terminology.md)).
4. **Zero-Drift Schemas & Determinism**:
   - `SchemaReflect.hpp` drives JSON, CBOR, and JSON Schema (draft 2020-12) emission from one struct field list (`schemaFields()`).
   - `engine-domain/` forbids `std::unordered_map`/`std::unordered_set`, uses checked 64-bit / 128-bit integer arithmetic with zero signed-overflow UB (including `INT64_MIN % -1 == 0` matching JVM), and is verified under ASan + UBSan CI.

## Phase 0 Scope

Implemented in this decision's initial slice:
- Root `CMakeLists.txt` with `MORGANA_ENABLE_SANITIZERS` option and `FetchContent` for `nlohmann/json` (`v3.11.3`) and `lua/lua` (`v5.5.1`).
- `engine-domain/`: `Fnv1a.hpp`, `SchemaReflect.hpp`, `Formula.{hpp,cpp}`, `GameDefinitionCore.{hpp,cpp}` (`BlankGameCore`, `CompiledGameCore`).
- `engine-script/`: `LuaPatternLimits.hpp`, `LuaSandbox.{hpp,cpp}`.
- `tests/cpp/`: C++ unit tests (`morgana_engine_tests`) and JSON diff oracle (`morgana_diff_oracle`).
- `core-domain/.../CppPhase0DifferentialTest.kt`: live Kotlin-vs-C++ parity test for formulas, FNV-1a hashes, and `BlankGame`.
- `.github/workflows/engine-cpp-ci.yml`: Linux ASan+UBSan and Windows Release CI jobs.

## Alternatives Considered

- **Hard-forking Godot 4**: Rejected — trades away Morgana's deterministic kernel, universal client security model, lightweight server density, and clean ~100k LOC codebase for a 3–4M+ LOC upstream merge burden.
- **Porting everything to Rust**: Rejected for the client because C++20 + SDL3 has superior native app-store, Dear ImGui, and Emscripten WASM infrastructure; keeping Rust on the server would preserve two languages/toolchains instead of unifying onto C++20.
- **Roblox Luau instead of C Lua 5.5.1**: Deferred — Luau's Lua 5.1 base would require adapting existing Lua 5.5 scripts and docs during differential verification.
- **Wasmtime (WASI) binary plugins**: Deferred — adds heavy dependencies before concrete demand beyond fast native C Lua 5.5 seams.

## Consequences

- Kotlin/Gradle remains the authoritative reference oracle throughout Phases 0–5 until full replay, schema, and wire parity are proven.
- Internet-facing C++ server code must pass ASan/UBSan/TSan and continuous fuzzing (libFuzzer) before retiring the JVM server.
- Existing `client-cpp/` remains untouched and independently buildable during Phase 0.
