---
type: Playbook
title: "Run Locally"
description: "Start the server and clients, seed data, and find the right ports and directories."
tags: [playbook, dev]
code: ["AGENTS.md", "engine-server/CMakeLists.txt", "engine-server/src/ContentTool.cpp"]
symbols: ["cmdSeed", "morgana_server_app"]
generated: { by: antigravity/gemini, at: 2027-01-02T11:33:00Z }
stale_after: 2027-07-02T00:00:00Z
---

# Run Locally

```powershell
# Build C++20 server, CLI, and native client
cmake -B build/cpp -S . -G Ninja
cmake --build build/cpp --parallel
cmake -B client-cpp/build -S client-cpp -G Ninja
cmake --build client-cpp/build --parallel

# Run dedicated server on games/blank (TCP 7001, WebSocket 7002)
.\morgana.bat
# Or explicitly:
.\build\cpp\engine-server\morgana_server_app.exe --game games/blank --ws-port 7002

# Connect with native client (or run --offline for in-process OfflineWorldHost)
.\client-cpp\build\morgana_client.exe --connect 127.0.0.1:7002
.\client-cpp\build\morgana_client.exe --game games/blank --offline

# Optional CLI operations via morgana_cli
.\build\cpp\engine-server\morgana_cli.exe seed --data server-data
.\build\cpp\engine-server\morgana_cli.exe validate --game games/blank
```
- Data directory: `<repo>/server-data` (gitignored).
- The first account created on the machine running the server (or via Local Worlds) is Owner: press `F1` to edit. For a remote server, run `morgana_cli grant-owner --user Alice` first ([owner policy](/server/owner_policy.md), [F1 editor](/client/f1_editor.md)).
- Android APK builds use `client-cpp\scripts\build-android.ps1` (which invokes `client-cpp\android\gradlew.bat assembleDebug`); the Android emulator reaches the PC server at `10.0.2.2:7001` ([android](/architecture/client_android.md)).
- Port stuck: `lsof -i :7001`, `fuser -k 7001/tcp` (see `AGENTS.md` for tooling).
- Desktop client: the **Local Worlds** tab (`--host-local`) manages local realms under `<repo>/worlds/<name>/` (gitignored; [world library](/server/world_library.md)). Share a world with `morgana_cli export-world-pack` ([world packs](/content/world_packs.md)).
- Switch off optional systems (trading, guilds, ...) per world with `morgana_cli modules` / `server.json` ([optional modules](/server/optional_modules.md)).
- Store accounts/characters in SQLite instead of JSON files: stop the server, run `morgana_cli storage --migrate sqlite`, restart ([persistence layout](/server/persistence_layout.md)).
- Encrypted play: worlds created from Local Worlds use TLS for every non-local connection automatically; use **Copy Invite Code for Friends** to share one. For a dedicated server set `"tls": {"mode": "required"}` in `server.json` and run `morgana_cli tls info` for the invite ([TLS](/server/tls.md)).
- Public servers: connection limits and IP bans are on by default; tune them with `connections` in `server.json` and manage bans in game with `/ipban`, `/ipunban`, `/ipbans` ([connection limits](/server/connection_limits.md)). Everything from this machine (loopback) is exempt.
- Reset the world: stop the server, delete `server-data/`, restart ([blank game](/content/blank_game.md)).
- Before pushing: [verification gate](/playbooks/verification_gate.md).
