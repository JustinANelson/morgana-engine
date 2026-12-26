# Standalone Offline & Single-Player Packaging Evaluation

**Written:** 2026-12-25  
**Status:** Evaluation / Planning Snapshot — no engine changes made yet.  
**Scope:** What it takes to ship a standalone client with a fully playable offline/single-player game across Desktop (Windows, Linux, macOS), Android, iOS, and WebAssembly while preserving the separate dedicated server and client development workflow.  
**Basis:** Repository state as of commit `cdc1b591`.

---

## 1. Architectural Reality & What Already Exists

`client-cpp` (~47.6k LOC C++20/SDL3) is a thin renderer/UI client. Today's offline mode (`AppContext::loadLocalContent` in `client-cpp/src/app/AppWorldAudio.cpp`) only loads and renders a static map you can walk around—there are no NPCs, combat, quests, inventory, Lua scripts, or saving. **100% of gameplay simulation lives in Kotlin/JVM**:

| Module | Files | Lines | Role |
| :--- | ---: | ---: | :--- |
| `core-domain/src/main` | 195 | 38,197 | Pure deterministic simulation, rules, validation, systems |
| `shared-protocol/src/main` | 13 | 2,614 | Packets, JSON/CBOR codec, TLS identity helpers |
| `server-persistence/src/main` | 19 | 2,886 | JSON/SQLite document stores, content loader, schemas, world packs |
| `script-luak/src/main` | 12 | 3,495 | Sandboxed Lua runtime (`net.blueva:luak-core-jvm:26.11`) |
| `server-app/src/main` | 65 | 15,495 | Coordinator, Netty transport, admin API, Swing GUI, plugins, CLI tools |
| `client-cpp/src` | 194 | 47,562 | Native C++20 + SDL3 client, Dear ImGui `F1` editor, audio, renderer |

Shipping a fully playable standalone game without duplicating 60k lines of simulation logic means **packaging the simulation alongside `client-cpp`**.

### Existing Foundations in Our Favor

1. **Desktop child-process host:** `client-cpp/src/host/LocalServerHost.{hpp,cpp}` and `LocalWorldCatalog.{hpp,cpp}` already spawn a local `server-app` process, probe loopback readiness, shut it down cleanly on client exit via `--exit-on-stdin-eof` (`server-app/src/main/kotlin/com/morgana/server/MorganaServerMain.kt`), and protect against orphaned processes on Windows using a Job Object (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`).
2. **Read-only game vs. writable save separation:** `MorganaDataStore(rootDir, gameDir)` (`server-persistence/src/main/kotlin/com/morgana/persistence/MorganaRepositories.kt`) reads `game.json`, `data/`, `scripts/`, and `assets/` from `gameDir` without modifying it (seeding is skipped when `gameDir != rootDir` in `MorganaWorldCoordinator.kt`) while writing accounts, characters, `world-objects/`, `homes/`, and `server-state.json` to `rootDir`.
3. **Loopback bind & ephemeral port support:** `MorganaNettyServer.kt` already honors `MORGANA_BIND_HOST` and port `0` (OS-assigned ephemeral port).
4. **Multiplayer module toggles & UI hiding:** `server.json` `modules` (`wiki/server/optional_modules.md`) and `game.json` `ui` / `hud.hide` (`client-cpp/src/app/AppGameUi.cpp`) already disable and hide Guilds, Friends, Mail, Market, Trading, Parties, Arena, Chat, etc.
5. **Minimal JVM lock-in in `core-domain` and KMP-native Lua:** Across all 195 files (38,197 LOC) in `core-domain/src/main/`, there are only 5 small JVM-specific touchpoints (listed in Section 5), and `net.blueva:luak-core` is already a Kotlin Multiplatform library (`third-party/README.md`).

### Measured Current Runtime Footprint

- `client-cpp/build/morgana_client.exe`: **18.5 MB** (static SDL3 + ImGui + `morgana_core`).
- `server-app` runtime classpath (`distribution/build/sdk/.../lib/`): **55 JARs, 40.8 MB total**:
  - `sqlite-jdbc-3.46.1.3.jar`: **13.5 MB** (optional if using JSON saves).
  - BouncyCastle (`bcprov` 8.2 MB + `bcpkix` 1.1 MB + `bcutil` 0.7 MB): **~9.9 MB** (only needed for TLS certificates; unnecessary for loopback-only offline play).
  - Core engine + Netty + Luak + Kotlin stdlib/coroutines: **~17 MB** (`core-domain` 3.7 MB, `kotlin-stdlib` 1.8 MB, `kotlinx-coroutines-core-jvm` 1.4 MB, `shared-protocol` 1.0 MB, `server-app` 0.8 MB, `luak-core-jvm` 0.8 MB, `netty-*`, etc.).
- Minimal `jlink` JRE 17 (`java.base`, `java.logging`, `java.management`, `java.naming`, `jdk.unsupported` for Netty; excluding `java.desktop`/Swing): **~35–45 MB uncompressed** (substantially smaller zipped).

---

## 2. Comparison of Packaging & Architecture Options

| Option | Target Platforms | Full Engine + Lua Parity | Approx. Overhead (excl. game art) | Cold Start | Effort | Impact on Separate Server/Client Dev |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **A. Bundled `client-cpp` + `server-app` + stripped `jlink` JRE** *(Recommended for Desktop)* | Windows, Linux, macOS | 100% | ~75–95 MB (~55–70 MB trimmed) | ~1.5–3s | **Low–Medium** (1–2 weeks) | None (packaging step only) |
| **B. Bundled `client-cpp` + GraalVM Native Image server** | Windows, Linux, macOS | 100% | ~45–65 MB (no JRE) | ~0.1–0.3s | **Medium** (2–3 weeks; reachability config for Netty/Luak/serialization) | None (packaging step only) |
| **C. Android In-Process ART Server** | Android APK/AAB | 100% | ~25–35 MB (uses Android ART) | ~0.5–1s | **Medium** (2–3 weeks; JNI or localhost WS inside APK) | None (adds Android host module) |
| **D. Kotlin Multiplatform (`core-domain` + `:server-engine` → Native / Wasm)** | Windows, Linux, macOS, Android, **iOS, Web/itch.io** | ~95–100% | ~25–35 MB single binary / WASM bundle | Instant | **High** (5–8 weeks) | Low (dedicated JVM `:server-app` stays intact) |
| **E. Rewrite simulation in C++20** | All | Risk of drift | ~20 MB | Instant | **Very High** (months + dual-engine maintenance) | Severe (doubles maintenance burden) |

**Notes on Option B (GraalVM Native Image):** Requires splitting Swing (`ServerGuiWindow`) out of the offline server artifact and maintaining reflection/reachability metadata for Netty, `kotlinx.serialization`, and Luak. Best treated as a drop-in upgrade over Option A's sidecar launcher once standalone desktop UX is already shipped.

**Notes on Option C (Android):** Android already runs ART (JVM) inside the app (`client-cpp/android/app/build.gradle`), so it does not need a bundled JRE or subprocess. `:core-domain`, `:shared-protocol`, `:script-luak`, and an Android-friendly persistence/coordinator wrapper can be added as Gradle dependencies inside the APK, extracting bundled game assets into `filesDir` and bridging `client-cpp` via localhost WebSocket or JNI packet callbacks (skipping Netty, BouncyCastle, and desktop `sqlite-jdbc`). Requires bumping `minSdk` from `24` to `26` (or enabling core-library desugaring) for `java.nio.file`.

**Notes on Option E (C++20 rewrite):** Not recommended—reimplementing 38k+ LOC of deterministic simulation plus Lua scripting risks subtle divergence from the authoritative server and creates permanent dual-engine maintenance.

---

## 3. Keeping Separate Server & Client Development Intact

Every recommended option keeps **one dedicated server codebase and one `client-cpp` codebase**, with standalone single-player shipping as an optional packaging or build mode:

1. **Packaging-time sidecar (Options A, B, and C):** Day-to-day development stays completely unchanged (`server-app` + `client-cpp` over WebSocket). An optional Gradle packaging task bundles `morgana_client`, the server runtime, `games/<id>/`, and a `standalone.json` manifest into a distributable folder.
2. **Build-time optional embedded library (Option D):** Extract transport-agnostic server simulation/coordinator logic into KMP modules (`jvm` + `native` + `wasmJs`/`js`). Dedicated multiplayer servers continue running the JVM `:server-app` target with Netty unchanged; standalone builds optionally link the compiled server library straight into `client-cpp` via `-DMORGANA_EMBED_SERVER=ON`.

```text
  KMP Common Modules (jvm + native + wasmJs/js)
  ├── :core-domain          (38.2k LOC)  <- pure simulation
  ├── :shared-protocol      (2.6k LOC)   <- packets + JSON codec (tls/ stays jvmMain)
  ├── :script-luak          (3.5k LOC)   <- Lua sandbox using KMP luak-core
  ├── :server-persistence   (ports + JSON codecs in commonMain; SQLite/zip/PBKDF2 in jvmMain)
  └── :server-engine        (~4.5k LOC extracted from server-app: Coordinator + tick/auth/broadcasts)
           │
           ├──► :server-app (JVM only, ~10.5k LOC)
           │      Netty, TLS, SQLite, Admin REST, Swing GUI, Kotlin Plugin JARs, CLI tools
           │      (Dedicated multiplayer server — unchanged)
           │
           └──► :server-embedded (Native C-ABI static lib / WASM-JS module / Android AAR)
                  Optional link into client-cpp via -DMORGANA_EMBED_SERVER=ON
```

On the C++ side, `WebSocketClient.hpp` already exposes a minimal 6-method surface (`connect`, `disconnect`, `isConnected`, `isActive`, `sendText`, `pollMessages`), making it straightforward to introduce an `ITransport` interface switching cleanly between `WebSocketTransport` (online multiplayer / sidecar server) and `EmbeddedServerTransport` (in-process KMP/ART server).

---

## 4. Detailed Implementation Plan — Option A (Standalone Desktop)

### A. Self-Contained Packaging (No Java or Gradle Required)
1. **Bundle a `jlink` JRE instead of downloading at launch:** `distribution/src/bin/launcher.bat` currently downloads Temurin JRE 17 from Adoptium on first run, which breaks offline play. Add a Gradle task (e.g. `:distribution:standaloneGame`) invoking `jlink` to emit a stripped `jre/`, alongside the server JARs, `morgana_client`, `engine_assets/`, and one game folder:
   ```text
   MyGame/
     MyGame.exe          # renamed / icon-stamped morgana_client
     standalone.json     # game id, title, save folder name, single-player flags
     engine_assets/      # ui_font.ttf, lang/*.json
     game/               # read-only game.json, data/, scripts/, assets/
     server/             # jre/ + lib/*.jar (no .bat/cmd wrapper needed)
   ```
2. **Direct binary launch in `LocalServerHost`:** Extend `resolveServerLaunchPlan` (`client-cpp/src/host/LocalWorldCatalog.cpp`) so when `server/jre/bin/java(.exe)` exists next to the executable, it spawns `java` directly with `-cp server/lib/* com.morgana.server.MorganaServerMainKt ...`—eliminating `cmd.exe /c`, shell quoting issues, and the `gradlew` fallback.
3. **Optional slim server distribution:** Split Swing `ServerGuiWindow` out of the offline runtime (dropping `java.desktop` from `jlink`) and make BouncyCastle and `sqlite-jdbc` optional for offline bundles to save ~23 MB (or keep SQLite if single-file `.db` save slots are desired).

### B. Invisible, Conflict-Free Local Networking
1. **Add a `--singleplayer` (or `--loopback-only` / `--no-tcp`) server flag:** `MorganaNettyServer.kt` binds `0.0.0.0` by default, triggering a Windows Defender Firewall prompt on first launch. In single-player mode, force `127.0.0.1`, disable the raw TCP `7001` listener (`client-cpp` uses WebSocket only), and turn off `ConnectionGate` IP bans, TLS certificate generation, `ContentWatcher` (`MORGANA_CONTENT_WATCH=off`), and `AdminHttpServer`.
2. **Use an ephemeral port (`--ws-port 0`):** `LocalServerHost.hpp` currently hardcodes ports `7001` / `7002`. Using port `0` prevents collisions with other apps or second instances; have the server emit a 1-line ready sentinel (e.g. `MORGANA_READY wsPort=<port> token=<nonce>`) to stdout or a temp handshake file that `LocalServerHost` reads before connecting.
3. **Eliminate redundant localhost HTTP asset downloads:** `useServerArt` (`client-cpp/src/app/AppWorldAudio.cpp`) currently downloads the game's art and audio over HTTP from `127.0.0.1:7002` into `%APPDATA%/Morgana/RealmsClient/assets`, duplicating disk space and showing a download bar on first boot. In standalone mode, resolve game assets directly from `<installDir>/game/assets/` via `library.useLocal(bundledGameDir)` and skip `AssetSync`.

### C. OS-Standard Writable Save Directories & Save Slots
1. **Move saves out of the install directory:** `LocalWorldCatalog.cpp` stores worlds under `<workspaceRoot>/worlds/`, which is read-only under `C:\Program Files\`, `/usr/share/`, or macOS `.app/Contents/Resources`. Place save slots under `SDL_GetPrefPath("<Studio>", "<GameId>")/saves/<slot>/` and pass `--game <installDir>/game --data <userSaveDir>/slot_1`.
2. **Unify `SDL_GetPrefPath` identifiers:** `client-cpp/src/main.cpp` currently uses `"Morgana"/"RealmsClient"` for the asset cache and `"MorganaEngine"/"Client"` for logs, and `client-cpp/src/app/AppSettingsI18n.cpp` uses `"MorganaEngine"/"Client"` for settings. Standalone builds should read org/app names from `standalone.json` / `game.json` so shipped games have isolated settings, logs, and saves.
3. **Save slots & graceful flush:** Choose *world-per-slot* (`saves/slot_1/`, independent world flags, crops, housing, quests) or *character-per-slot* (`maxCharacters > 1` in one world). Increase `kGracefulStopWaitMs` in `LocalServerHost.cpp` (currently `3000ms`), add periodic autosave flushing, and expose an explicit **Save Game** button so large worlds are never hard-killed mid-write.

### D. Single-Player UX, Auth, Pause, Security & Branding
1. **Branded Title Screen:** When `standalone.json` is present, replace the Login / Connect / Local Worlds UI (`client-cpp/src/app/AppRenderMenus.cpp`) with a game-branded Title Screen (*Continue*, *New Game*, *Load Save*, *Settings*, *Quit*).
2. **Invisible local authentication:** Pass a per-launch random loopback token from `LocalServerHost` to the server (reusing the `ResumeSessionPacket` / `DevTickets` flow in `CoordinatorAuth.kt`) and auto-create/enter a single local account—skipping username/password entry and PBKDF2 hashing latency.
3. **True simulation pause:** Neither `MorganaNettyServer.kt` nor `MorganaWorldCoordinator.kt` currently supports pausing. Add a single-player-only pause packet (e.g. `c_set_paused`) that skips `stepServerTick` while keeping heartbeat pings alive so the idle timeout never drops the session.
4. **Lock down `F1` editor & Owner rank by default:** `OwnerPolicy.kt` grants `AccessLevel.OWNER` to the first loopback account, and `AppInputEventsWorld.cpp` toggles `editorMode` on `SDLK_F1` unconditionally. Standalone release mode should default to `AccessLevel.PLAYER` (`--no-owner-bootstrap`) and disable `F1` / admin commands unless a developer flag is enabled (optionally stripping `imgui_sdl3` via `-DMORGANA_ENABLE_EDITOR=OFF`).
5. **De-MMO copy & branding:** Replace the hardcoded `"Morgana Realms C++ (SDL3) - " + ctx->game.name` window title in `client-cpp/src/main.cpp`, embed a per-game icon (`.rc` / `.icns` / `.desktop`), and adjust server-centric copy (`"Connecting to Realm..."`, `"Account: Admin"`, `"Logout"` → `"Return to Title"`, chat UI when `ui.chat == false`).

---

## 5. Detailed Implementation Plan & Audit — Option D (Kotlin Multiplatform)

A repository audit shows the engine is already **~90% KMP-ready** thanks to ADR 0001 (pure `core-domain`) and ADR 0013 (Luak behind a port).

### Verified Module-by-Module Audit

1. **`:core-domain` (195 files, 38,197 LOC) → `commonMain`** *(~1–2 days)*  
   Only **5 JVM-specific spots** exist across the entire module:
   - `java.math.BigInteger` in `core-domain/src/main/kotlin/com/morgana/domain/game/Formula.kt` → replace with a small pure-Kotlin 128-bit integer or `expect`/`actual` big-int helper.
   - `java.lang.Long.bitCount(it)` in `core-domain/src/main/kotlin/com/morgana/domain/explore/Exploration.kt` → `it.countOneBits()`.
   - `java.lang.Long.toHexString(h)` in `core-domain/src/main/kotlin/com/morgana/domain/replay/ReplayEngine.kt` → `h.toULong().toString(16)`.
   - Two `java.util.TreeMap` fields in `core-domain/src/main/kotlin/com/morgana/domain/sim/WorldSimulation.kt` → `MutableMap` sorted on deterministic iteration/hashing (or a tiny KMP sorted map).
   - Two JVM `.format(...)` calls in `core-domain/src/main/kotlin/com/morgana/domain/validation/ContentValidation.kt` and `core-domain/src/main/kotlin/com/morgana/domain/social/GuildBankLog.kt` → `padStart(...)`.

2. **`:shared-protocol` (13 files, 2,614 LOC) → `commonMain` + `jvmMain`** *(~1–2 days)*
   - Move `tls/` (`ServerIdentity.kt`, `IdentityTrustManager.kt`) to `jvmMain`.
   - Replace the 4 `Double.doubleToLongBits` / `Float.intBitsToFloat` / `ByteArrayOutputStream` calls in `JsonCbor.kt` with Kotlin stdlib `toBits()` / `fromBits()` and a growable `ByteArray` (or keep CBOR in `jvmMain` and pass JSON strings in-process).

3. **`:script-luak` (12 files, 3,495 LOC) → `commonMain`** *(~2–5 days + target verification)*
   - Contains **zero `java.*` imports**; only `org.slf4j` logging (replace with a logger callback) and two `java.util.TreeMap` calls (`LuakSandbox.kt`, `LuakSandboxConverters.kt`).
   - **Key risk to verify first:** Confirm which KMP targets `net.blueva:luak-core:26.11` publishes (`mingwX64`, `linuxX64`, `macosArm64`, `iosArm64`, `wasmJs`, `js`). Fallback options: compile Luak from its vendored MIT KMP source for missing targets, or plug C Lua 5.4 via `cinterop` on Native/WASM behind the existing `ScriptRuntime` port.

4. **`:server-persistence` (19 files, 2,886 LOC) → KMP Ports + Platform Adapters** *(~1–1.5 weeks)*
   - Move `DocumentCollection`, repositories, `MapFileFormat`, `GameDefinitionLoader`, `ServerConfig`, and `ServerState` to `commonMain` (requiring only `kotlinx.serialization.json` + a minimal file/KV port).
   - Keep `SqliteStorage.kt`, `PasswordHasher.kt` (PBKDF2), `WorldPack.kt` (zip), `TiledMapConverter.kt` (gzip/zlib), and `JavaTimeScheduleCalendar.kt` in `jvmMain`.
   - Add two thin non-JVM adapters: plain JSON filesystem storage for Native (Desktop/iOS via `kotlinx-io` or C callbacks into `std::filesystem`), and bundled `/game` reads + `IndexedDB` writes for Web (itch.io).

5. **Extract `:server-engine` from `:server-app` (~4.5k of 15.5k LOC)** *(~1.5–2 weeks)*
   - Move transport-agnostic server core: `MorganaWorldCoordinator`, `Coordinator*.kt`, `AreaOfInterest`, `MoveInputQueue`, `SeamViews`, `TipService`, `ResumeTokens`, `OwnerPolicy`, and `TrainingPacketHandlers`.
   - Keep JVM/ops infrastructure (~10.5k LOC) in `:server-app`: `MorganaNettyServer`, `admin/`, `gui/`, `tls/`, `plugins/`, `tools/`, `web/`, `ConnectionGate`, `ContentWatcher`, `AsyncPersistenceWriter`.
   - Replace coordinator JVM usages: `java.util.UUID` → `kotlin.uuid.Uuid`; `System.currentTimeMillis()` / `nanoTime()` / `java.time.Clock` → injected `Clock` port; `synchronized(this)` → `kotlinx.atomicfu` lock (or single-threaded stepping in embedded mode); direct `java.nio.file.Files` script/content reads (`MorganaWorldCoordinator.kt`, `CoordinatorAdminAccounts.kt`, `CoordinatorAdminWorld.kt`, `CoordinatorContentReload.kt`) → storage port.

6. **`client-cpp` `ITransport` Bridge** *(~1–1.5 weeks)*
   - Implement `EmbeddedServerTransport` behind `ITransport` (gated by `-DMORGANA_EMBED_SERVER=ON`):
     - **Desktop & iOS (Kotlin/Native):** static library (`libmorgana_server`) exposing ~5 C-ABI functions (`start`, `tick`, `send_packet`, `poll_packets`, `stop`). Zero sockets, zero ports, zero firewall prompts, and instant pause (stop calling `tick()`).
     - **WebAssembly (itch.io):** `:server-engine` compiled to `wasmJs` (or `js(IR)`) running in a Web Worker or on the main thread, bridged to Emscripten via a small JS packet shim.
     - **Android:** KMP `jvm` target linked directly inside the APK via JNI.

7. **Single-Player UX & Packaging Layer** *(~1 week, shared with Option A)*
   - Same `standalone.json`, branded Title Screen, auto-auth, OS save slots, pause, local asset loading, locked-down `F1`/Owner rank, and game branding described in Section 4.

### Honest Caveats of Option D
- **Total effort:** ~5–8 weeks end-to-end (vs. ~1–2 weeks for Option A).
- **CI & cross-compilation:** Kotlin/Native requires a macOS host to build `macosArm64` / `iosArm64` frameworks; native linking is slower and adds ~10–20 MB per ABI.
- **Browser target compatibility:** `wasmJs` requires WasmGC (modern Chrome/Edge/Firefox and Safari 18.2+); `js(IR)` supports older Safari/iOS browsers at lower tight-loop throughput.
- **Lua performance without HotSpot JIT:** Luak runs interpreted on Kotlin/Native and WASM/JS; quest/dialogue/hook scripts are fine, while heavy per-tick Lua AI or bullet-hell emitters should be benchmarked.
- **No JVM plugin `.jar` loading offline:** Embedded Native/WASM builds run data + Lua scripts only (consistent with ADR 0018).

---

## 6. Recommended Staged Path

Because Options A, C, and D share the exact same single-player UX, save-slot layout, and protocol boundary, nothing needs to be thrown away:

1. **Stage 1 — Standalone Desktop (Option A):** Ship Windows/Linux/macOS with `client-cpp` + stripped `jlink` JRE + `server-app --singleplayer`. Zero risk to the separate server/client workflow, 100% engine and Lua fidelity, ~1–2 weeks.
2. **Stage 2 — Android Standalone (Option C, if needed):** Embed the JVM coordinator directly inside the Android APK via ART—still no KMP migration required.
3. **Stage 3 — Universal Single-Binary / iOS / Offline Web (Option D, when needed):** Execute the KMP migration above and swap `LocalServerHost` for `EmbeddedServerTransport` behind `ITransport` while keeping `:server-app` untouched as the dedicated multiplayer server.
