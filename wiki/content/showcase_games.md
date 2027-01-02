---
type: Reference
title: "Showcase Games (morgana-games)"
description: "The three public showcase demos live in the separate JustinANelson/morgana-games repo: Morgana Farms, Morgana Scrimmage, and Project Fragment."
tags: [content, showcase, demos, sdk, reference]
code: ["games/blank/game.json", "tests/cpp/script_runtime_tests.cpp", "CMakeLists.txt", "tests/cpp/CMakeLists.txt"]
symbols: ["testBlankGameScriptEndToEnd", "morgana_engine_tests"]
generated: { by: antigravity/gemini-neon, at: 2026-12-26T17:26:00-05:00 }
stale_after: 2027-06-26T00:00:00-05:00
---

# Showcase Games (`JustinANelson/morgana-games`)

On 2026-12-26 the earlier demo games (`roguelike`, `white-river`, and `tutorial-village`) were removed and the three newer showcase games were extracted into a separate public repository — **[`JustinANelson/morgana-games`](https://github.com/JustinANelson/morgana-games)** — so `morgana-engine` and its SDK (`sdkGames=blank`) ship only the minimal [blank game](/content/blank_game.md) starter scaffold.

Active development of each game continues in its own standalone repository; `morgana-games` hosts the public demo snapshots (`morgana-farms/`, `morgana-scrimmage/`, `project-fragment/`).

| Folder | Title | Genre & Engine Features Exercised |
| :--- | :--- | :--- |
| `morgana-farms/` | **Morgana Farms** | Cozy multiplayer farming & life-sim (`farming`, seasonal world clock, homesteads, villagers, 22 Lua scripts, 20 tilesets, paperdolls, 120 icons, ambient audio). |
| `morgana-scrimmage/` | **Morgana Scrimmage** | 30 TPS neon sci-fi twin-stick shooter & roguelike (`simulation.tickRateHz: 30`, `ui.twinStickAim`, `combat.module: "action"`, weapon sets, procedural sectors, bullet-hell bosses, PvP arena, 47 sounds & 8 music tracks). |
| `project-fragment/` | **Project Fragment** | Co-op action-RPG roguelike (`combat.module: "action"`, keyword-gated generated dungeon floors, `server.json` module flags, boons, skill trees, companions, boss encounters, 10 Lua scripts, 109 tilesets, 85 sprites). |

## Verification
- `ShippedDemosTest` (`game-tests/`) always validates and ticks `games/blank`, and automatically validates `../morgana-games/<id>` (via `Assumptions.assumeTrue`) whenever `morgana-games` is checked out beside `morgana-engine`.
- `:server-app:validateArt`, `:server-app:playabilityLint`, and `GameWikiTest` (running against `games/blank`) run unconditionally in `.\gradlew.bat check`.
- `tools/game-dev/test/game-dev.test.mjs` exercises `generateGameIndex` and `checkGame` against `games/blank`.
