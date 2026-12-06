---
type: Architecture
title: "Module Graph and Dependency Rules"
description: "The Gradle module layout, who may depend on whom, and why the boundaries exist."
tags: [architecture, gradle]
code: ["settings.gradle.kts", "core-domain/build.gradle.kts", "shared-protocol/build.gradle.kts", "server-persistence/build.gradle.kts", "server-app/build.gradle.kts", "script-luak/build.gradle.kts", "plugin-example/build.gradle.kts", "dev-tools/build.gradle.kts", "tilegen/build.gradle.kts"]
symbols: ["kotlinx-serialization-core", "netty-all"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-07T12:00:00Z }
stale_after: 2027-05-06T00:00:00Z
---

# Module Graph and Dependency Rules

```
client-cpp (CMake, C++20 + SDL3) ==WebSocket/JSON==> server-app   (no Gradle dependency; speaks the shared-protocol wire format)
shared-protocol --> core-domain
game-art --> tilegen    (tooling for the bundled games; no engine module depends on it)
map-builder --> core-domain, server-persistence, tilegen  (tooling; no engine module depends on it)
script-luak --> luak-core-jvm (vendored in third-party/)
server-app --> server-persistence --> core-domain
server-app --> shared-protocol, core-domain, script-luak
dev-tools  (standalone: snakeyaml only)
```

## Actual Gradle dependencies (verified against the build files)
| Module | Depends on |
| :--- | :--- |
| `core-domain` | kotlinx-serialization-core (`api`) only |
| `shared-protocol` | core-domain (`api`), serialization json + cbor |
| `server-persistence` | core-domain (`api`), serialization json |
| `server-app` | core-domain, shared-protocol, server-persistence, Netty, coroutines, SLF4J, Logback (runtime) |
| `map-builder` | core-domain + server-persistence + tilegen; compiles map recipes into map files ([map-builder](/architecture/map_builder.md)) |
| `game-tests` | Tests of the bundled games' content (test-only module; engine tests never depend on a game) |
| `tilegen` | Kotlin stdlib only; procedural 32x32 tile generation ([tilegen](/architecture/tilegen.md)) |
| `game-art` | tilegen; per-game sprite kits and exporters ([game-art](/architecture/game_art.md)) |
| `script-luak` | the only module that may depend on Luak (vendored, checksum-pinned); today only smoke tests, the script host and its `ScriptRuntime` port arrive in phase 2 |
| `client-cpp` | Not a Gradle module: a CMake project (SDL3, Dear ImGui) that talks to the server over WebSocket with the JSON wire format ([client-cpp](/architecture/client_cpp.md)) |
| `plugin-example` | compile-only against server-app, core-domain and shared-protocol; builds `hello-plugin.jar`, an example [server plugin](/playbooks/write_a_server_plugin.md) that is never part of the server |
| `dev-tools` | snakeyaml (tooling only) |

## Rules
- **Engine/game boundary**: engine modules never name a shipped game or build `games/` paths beyond the listed tooling files; `EngineBoundaryTest` (`:dev-tools`) enforces it and lists the known exceptions, which may only shrink ([ADR 0013](/decisions/0013_engine_game_split_and_lua_scripting.md)).
- `:core-domain` must never import Netty, filesystem, or clock APIs ([core domain](/architecture/core_domain.md)).
- The server stays authoritative; the C++ client only predicts its own movement and interpolates the rest ([client-cpp](/architecture/client_cpp.md)).
- Persistence is behind the `DocumentCollection` port ([persistence layout](/server/persistence_layout.md)).
- Adding a module requires: an entry in `settings.gradle.kts`, a row here, and a module page in this section.

The libGDX client modules (`client-core`, `client-desktop`, `client-android`, `client-web`, `client-net-netty`) were removed on 2026-12-06; the C++ client shares no code with the Kotlin modules, so protocol changes must be mirrored in `client-cpp/src/protocol` ([add a packet](/playbooks/add_packet.md)).
