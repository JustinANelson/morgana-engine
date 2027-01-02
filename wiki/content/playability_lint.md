---
type: Concept
title: "Playability Lint"
description: "Static pass/fail check (roadmap M5) that a whole game can be played: reachability, warp landings, dead ends, quest targets, seams, spawns and choke points."
tags: [content, validation, tooling, mcp, ai]
code: ["engine-domain/src/validation/PlayabilityLint.cpp", "engine-server/include/morgana/server/ContentTool.hpp", "engine-server/src/ContentTool.cpp", "engine-server/include/morgana/server/AdminApi.hpp", "engine-server/src/AdminApi.cpp", "engine-server/include/morgana/server/MorganaWorldCoordinator.hpp", "engine-server/src/MorganaWorldCoordinator.cpp", "engine-server/src/CoordinatorAdminAccounts.cpp", "engine-server/src/CoordinatorAdminContent.cpp", "engine-server/src/CoordinatorAdminWorld.cpp", "tools/morgana-ctl/tools.mjs", "engine-server/src/ContentToolCommands.cpp"]
symbols: ["PlayabilityLint", "PlayabilityReport", "PlayabilityIssue", "PlayabilityOptions", "playability", "playability_lint", "adminPlayability"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-20T12:00:00-05:00 }
stale_after: 2027-06-20T00:00:00-05:00
---

# Playability Lint

`PlayabilityLint.lint(catalog)` (pure, in `core-domain`) walks a game the way a new character would and reports what a player could
never do. The [content validator](/content/validation_rules.md) checks that each document is well formed and that references exist;
the lint checks that the world, taken as a whole, can be played. The same content always gives the same report in the same order.

## How it walks

It floods out from every class start (the lowest map when no class names one), step by step on open tiles, and follows warp tiles,
`warp_player` event steps (from the event's tile or a neighbour), neighbour seams and a generated floor's stairs and exit. A key door
is open only when its key can be obtained (shops, drops, recipes, resources, quest rewards, `give_item` steps, starting kits, floor
loot and item spawns). Maps with a `generator` are laid out at run time, so their tiles count as open and only their exits, monsters,
features and boss count.

## Findings

| Severity | Code | Meaning |
| :--- | :--- | :--- |
| error | `start_blocked` | A class starts on a blocked tile or off the map. |
| error | `warp_into_blocked` | A warp tile or `warp_player` step lands on a blocked tile. |
| warning | `map_unreachable` | No start leads to the map. |
| warning | `dead_end` | A warp leads to a pocket with no way out (only death, a recall item or a script gets the player out). |
| warning | `spawn_unreachable`, `event_unreachable` | An NPC spawn or an interact/touch event sits where no player can get to. |
| warning | `quest_target_unreachable` | A quest's NPC, item, map, resource or recipe input has no reachable source. |
| warning | `recipe_unobtainable` | A recipe needs an item with no source. |
| warning | `seam_not_reciprocal`, `seam_closed`, `seam_mismatch` | Neighbour links that do not link back, an edge blocked along its length, or open rows that meet a wall. |
| warning | `spawn_density`, `spawn_level_jump` | More hostile spawns per 100 open tiles than allowed; a map whose weakest hostile is far above the strongest on the map that leads to it. |
| info | `choke_point` | A single tile that, if blocked, would cut one entrance, exit or start of a map off from another. |

Only errors fail. Lua scripts can warp, spawn and give anything, so whatever a script could explain is a warning; errors are things no
script can repair afterwards. The thresholds (`PlayabilityOptions`: hostiles per 100 tiles, maximum level jump, choke points per map)
tune the report, not the game, so they are tool options rather than `game.json` fields.

## Running it

- `.\gradlew.bat :server-app:playabilityLint` checks every game under `games/` (part of `check`); `-PcontentArgs="--game games/x --json --info"` for one game, as JSON, with choke points.
- Live: `GET /api/lint/playability[?severity=error|warning|info]` on the admin API, and the MCP tool `playability_lint` in `morgana-ctl` (see [agent control](/server/agent_control.md)). The live check includes unsaved `F1` edits.
- The older `tools/morgana-ctl/fuzz-playtest.mjs` remains as an offline heuristic; the lint is the authoritative check.
