---
type: Reference
title: "Shipped Showcase Games"
description: "The three public showcase demos shipped under games/ and in the SDK: Morgana Farms, Morgana Scrimmage, and Project Fragment."
tags: [content, showcase, demos, sdk, reference]
code: ["games/morgana-farms/game.json", "games/morgana-scrimmage/game.json", "games/project-fragment/game.json", "game-tests/src/test/kotlin/com/morgana/gametests/ShippedDemosTest.kt", "gradle.properties"]
symbols: ["ShippedDemosTest", "sdkGames"]
generated: { by: antigravity/gemini-neon, at: 2026-12-26T17:15:00-05:00 }
stale_after: 2027-06-26T00:00:00-05:00
---

# Shipped Showcase Games (`games/`)

On 2026-12-26 the earlier demo games (`games/roguelike`, `games/white-river`, and `games/tutorial-village`) were replaced with three newer, more distinct showcase games alongside the minimal [blank game](/content/blank_game.md) template. All four are listed in `sdkGames` in `gradle.properties` and bundled into the SDK zip.

Active development of each showcase game continues in its own standalone repository; `games/<id>/` holds clean shipped snapshots (`game.json`, optional `server.json`, `data/`, `assets/`, `scripts/`, and docs, excluding local caches and provenance/tooling files).

| Folder | Title | Genre & Engine Features Exercised |
| :--- | :--- | :--- |
| `games/morgana-farms/` | **Morgana Farms** | Cozy multiplayer farming & life-sim (`farming`, seasonal world clock, homesteads, villagers, 22 Lua scripts, 20 tilesets, paperdolls, 120 icons, ambient audio). |
| `games/morgana-scrimmage/` | **Morgana Scrimmage** | 30 TPS neon sci-fi twin-stick shooter & roguelike (`simulation.tickRateHz: 30`, `ui.twinStickAim`, `combat.module: "action"`, weapon sets, procedural sectors, bullet-hell bosses, PvP arena, 47 sounds & 8 music tracks). |
| `games/project-fragment/` | **Project Fragment** | Co-op action-RPG roguelike (`combat.module: "action"`, keyword-gated generated dungeon floors, `server.json` module flags, boons, skill trees, companions, boss encounters, 10 Lua scripts, 109 tilesets, 85 sprites). |

## Verification
- `ShippedDemosTest` (`game-tests/`) copies each game (`blank`, `morgana-farms`, `morgana-scrimmage`, `project-fragment`) into a temporary directory, validates content (`ContentValidator`) and Lua scripts (`LuakScriptValidator`), boots `MorganaWorldCoordinator`, spawns a class-1 hero, steps 20 ticks, and checks each game's key configuration invariants.
- `:server-app:validateArt`, `:server-app:playabilityLint`, and `GameWikiTest` (running against `games/project-fragment`) run as part of `.\gradlew.bat check`.
- `tools/game-dev/test/game-dev.test.mjs` exercises `generateGameIndex` and `checkGame` against `games/morgana-farms`.
