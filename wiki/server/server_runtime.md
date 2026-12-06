---
type: Concept
title: "Server Runtime"
description: "The single assembly point for a running server, shared by the dedicated server and the desktop embedded server."
tags: [server, runtime]
code: ["server-app/src/main/kotlin/com/morgana/server/MorganaServerRuntime.kt", "server-app/src/main/kotlin/com/morgana/server/MorganaServerMain.kt"]
symbols: ["MorganaServerRuntime", "WATCH_ENV", "watchContent", "MorganaServerRuntime.start"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-07T12:00:00Z }
stale_after: 2027-05-06T00:00:00Z
---

# Server Runtime (`MorganaServerRuntime`)

With `MORGANA_RECORD_REPLAY=<file>` set it also records a [replay log](/systems/deterministic_replay.md) written on `close()`.

`MorganaServerRuntime.start(dataDir, port, watchContent)` builds the `MorganaDataStore`, `MorganaWorldCoordinator`, and `MorganaNettyServer`, starts the transport, and (unless `MORGANA_CONTENT_WATCH=off`) the `ContentWatcher` that calls `reloadContent()`. `close()` stops watcher and server; `port` reports the bound port (use 0 in tests).

Used by `MorganaServerMain` (dedicated server); the libGDX `DesktopLauncher` also used it for an embedded local server until that client was retired on 2026-12-06. Pass `--gui` to `MorganaServerMain` to open the optional native Swing desktop control panel (`ServerGuiWindow`: live log console, operator commands, online players, moderation/accounts, and tick/heap charts); omit `--gui` for headless execution. Behavior includes [hot reload](/content/hot_reload.md) and the [owner policy](/server/owner_policy.md). To measure tick time and bandwidth under many clients, see [load testing](/server/load_testing.md).
Test: `SecurityHardeningTest` (file edit is picked up through the runtime). Module overview: [server app](/architecture/server_app.md).

The same web port also serves the data-driven [game wiki](/server/game_wiki.md) at `/wiki/` (items, monsters, maps and a balance report built from the game's data files; off with `"wiki": { "enabled": false }` in `server.json`).
