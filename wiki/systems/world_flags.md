---
type: Simulation System
title: "World Flags"
description: "Server-wide flags (world switches declared in game.json) and the map areas that stay hidden, covered or blocked until one is set, so a goal the whole server reaches can open a place for everyone at once."
tags: [systems, world-flags, maps, events, lua, farming]
code: ["core-domain/src/main/kotlin/com/morgana/domain/systems/WorldFlagSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/game/WorldFlags.kt", "core-domain/src/main/kotlin/com/morgana/domain/sim/WorldSimulation.kt", "core-domain/src/test/kotlin/com/morgana/domain/WorldFlagsTest.kt", "script-luak/src/test/kotlin/com/morgana/script/luak/LuaWorldFlagsTest.kt"]
symbols: ["WorldFlagSystem", "WorldFlagsDefinition", "WorldFlagDefinition", "WorldFlagArea", "WorldFlagCover", "setWorldFlag", "authoredCell"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-16T18:00:00Z }
stale_after: 2027-06-16T00:00:00Z
---

# World Flags

The `worldFlags` system ([optional modules](/server/optional_modules.md), tags: farming, rpg, role-play, survival) gives a game named, server-wide flags and lets parts of maps wait for them. A bridge the town pays for, a road cleared by a project, a gate a story opens: the map file holds the finished place, and the system shows it locked until its flag says otherwise.

## Flags
`game.json` `worldFlags.flags` declares each flag: `id` (1 to 64 of `a-z 0-9 _ . : -`), `name`, `description`. **A flag is the world switch of the same id**, so it is saved in the server state, replayed and hashed with the other world switches, and an [event](/systems/events_quests.md) that sets that world switch sets the flag. Lua reads it with `world.flag(id)` (nil for an id that is not declared) and sets or clears it with `world.set_flag(id, [on])` (the `state` capability). Kotlin uses `WorldSimulation.setWorldFlag(id, on)`, which refuses an undeclared flag and reports whether anything changed.

## Areas
`worldFlags.areas` lists rectangles of one map (`mapId`, `x`, `y`, `width`, `height`, at most 4096 tiles) tied to a `flag`. An area is **locked while its flag is off**, or with `lockedWhenSet: true` while it is on. A locked tile is the tile as the map file has it, with:
- the layers named in `hideLayers` and those drawn from a tileset in `hideTilesets` taken away (a bridge deck),
- `cover` laid on its `layer` (default `MASK_2`): one tile from `tilesetId` at `srcTileX`, `srcTileY` (a fence, rubble),
- with `blocked` (the default), the tile made a blocked tile, which also closes a warp on it.

The look is a run-time tile change ([setTileCell](/systems/scripting.md)), so the map file is never touched and clients get it as ordinary `TilesChanged` updates and in the next map snapshot.

## When it happens
- Every tick each tile of a locked area is set to its locked look, worked out from `authoredCell` (the tile as loaded). A server start, a reloaded map or a flag switched by an event settle on the next tick.
- `setWorldFlag` applies the areas in the same call, so the change and the tiles reach players together.
- When an area unlocks, a tile is put back as the map file has it only while it still shows the locked look: a tile a script changed since is left to that script.

## Validation
`GameDefinitionValidator` checks flag ids (pattern, duplicates), that every area names a declared flag, sizes, and that an area changes something while locked. The content validator checks that the map exists and the rectangle fits on it.

## Not built yet
- Per-player flags (a place only some characters see) and area looks beyond one cover tile.
- An admin view of flags; for now set them with an event, Lua or the server state file.

## Related
- [Villagers](/systems/villagers.md) and [farming](/systems/farming.md): the farming genre's town projects use flags to open new places.
- [Scripting](/systems/scripting.md): run-time tile changes and world text.
