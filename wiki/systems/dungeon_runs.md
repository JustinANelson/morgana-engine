---
type: Simulation System
title: "Dungeon Runs and Co-op Death Rules"
description: "Run tracking on generated floors (seed, depth, timer, outcome), extraction and roguelite state, permadeath, ghosts, wipes, spectating and the disconnect grace."
tags: [roguelike, dungeons, instancing, death]
code: ["core-domain/src/main/kotlin/com/morgana/domain/game/RunRules.kt", "core-domain/src/main/kotlin/com/morgana/domain/systems/RunLifecycleSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/game/Ghost.kt", "core-domain/src/main/kotlin/com/morgana/domain/sim/InstanceSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/sim/WorldEvents.kt", "shared-protocol/src/main/kotlin/com/morgana/protocol/Packets.kt", "shared-protocol/src/main/kotlin/com/morgana/protocol/ServerPackets.kt", "core-domain/src/test/kotlin/com/morgana/domain/RunLifecycleSystemTest.kt", "core-domain/src/test/kotlin/com/morgana/domain/GhostTest.kt"]
symbols: ["RunRulesDefinition", "RunStateMode", "PermadeathMode", "DungeonRunState", "PreRunSnapshot", "RunLifecycleSystem", "GhostDefinition", "SpectateChanged", "SpectateTarget", "disconnectGraceTicks", "emptySinceTick"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-20T12:00:00Z }
stale_after: 2027-06-20T00:00:00Z
---

# Dungeon Runs and Co-op Death Rules

A **run** is one party's trip through [generated floors](/systems/procedural_floors.md) in an [instanced dungeon](/systems/instancing.md). It is opt-in: `game.json` `"runs": { ... }` (`RunRulesDefinition`) turns on `RunLifecycleSystem` (`systems/RunLifecycleSystem.kt`, module `runLifecycle`). Without the section nothing below happens except ghosts and `/spectate`.

**The run document** (`DungeonRunState` on `WorldSimulation.activeRuns`, keyed by the instance owner, hashed for [replay](/systems/deterministic_replay.md)): the floor seed, start tick, time limit, depth (distinct generated floors visited), kills, deaths, members and, for the extraction and roguelite modes, each member's `PreRunSnapshot`. It starts on the first tick a player stands on a generated floor and gains members and floors as they arrive. `/run` reports it; `/seed <n>` (with `allowCustomSeed`) or the Lua `world.set_run_seed` fixes the next floor's seed, so a seed is shareable.

**Endless descents** (`runs.countRepeatFloors`, default false): depth counts the different floor maps a run has visited, so two floors whose stairs lead to each other stop at depth 2. With the flag on, every floor the run opens counts, and `scaling.percentPerDepth` ([instancing](/systems/instancing.md)) keeps growing up to `InstanceScaling.MAX_DEPTH`.

**How a run ends** (outcome on `RunEnded`, with a summary notice):

| Outcome | When |
|---|---|
| `TIMEOUT` | `timeLimitTicks` (0 = none) has passed since the start |
| `WIPED` | with `wipeEndsRun` (default true), everyone on the run's floors is dead or a ghost |
| `EXTRACTED` | nobody is left on the floors and someone left alive |
| `ABANDONED` | nobody is left on the floors and nobody left alive |

**Disconnect grace** (`runs.disconnectGraceTicks`, 0..72000, default 0, 2026-12-20): when nobody is left on the floors but a member is only offline, the run waits this long (`DungeonRunState.emptySinceTick`) before it is judged, so a dropped connection does not abandon it. A member who logs back in while the floor is open lands back on it (`InstanceSystem`: instance members return to their copy), which clears the wait. Keep it within `instances.emptyTicks`, or the empty floor closes first and the returning player is put outside. With 0 a run ends the moment its floors are empty, as before. Test: `RunLifecycleSystemTest`.

**What a run keeps** (`stateMode`): `PERSISTENT` (default) keeps everything; `EXTRACTION` keeps the items, levels and XP gained only on `EXTRACTED` and restores the snapshot otherwise; `EPHEMERAL` restores the snapshot whatever the outcome, keeping only `metaCurrencyItemIds` (and switches and variables).

**Permadeath** (`permadeath`, outside safe arenas): `OFF`; `LOCK` marks the character `fallen` (kept on the account for a graveyard, cannot enter the world); `DELETE` removes it. Both emit `CharacterPermadeath`.

**Downed state and revive** (`game.json` `ghost`, `GhostDefinition`, `GhostTest`): a player who dies becomes a ghost where they fell. A ghost walks but cannot fight or be fought, can be revived by a spell with `revivePercent`, may `/revive` alone after `selfReviveAfterTicks`, and `/release`s home (or is released after `autoReleaseTicks`). With the ghost section's `wipeEndsRun`, a generated floor where nobody stands sends the fallen home.

**Spectating** (2026-12-20): a fallen or ghost player types `/spectate` to watch the nearest living party member on their map (else the nearest living player), `/spectate <name>` for someone in particular and `/spectate off` to stop. The simulation only emits `SpectateChanged`; the server sends `s_spectate` (`ServerPacket.SpectateTarget`) and the client's camera follows that player while they are on the map and standing, falling back to the player's own character otherwise. The server hands the camera back (`s_spectate` with no id) when the spectator is alive again, and the client also drops it on a map change. Test: `GhostTest`.

Difficulty by party size, level, tier and depth is on [instancing](/systems/instancing.md); boss fights are on [boss encounters](/systems/boss_encounters.md).
