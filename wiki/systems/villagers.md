---
type: Simulation System
title: "Villagers (schedules and relationships)"
description: "Townsfolk who keep a daily routine on the clock and walk between maps, and friendship with them earned by a daily talk and gifts they love or hate."
tags: [systems, farming, npcs, relationships, schedules, lua]
code: ["core-domain/src/main/kotlin/com/morgana/domain/systems/NpcScheduleSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/systems/RelationshipSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/game/Villagers.kt", "core-domain/src/main/kotlin/com/morgana/domain/sim/SystemSeams.kt", "core-domain/src/test/kotlin/com/morgana/domain/VillagerSystemsTest.kt", "script-luak/src/test/kotlin/com/morgana/script/luak/LuaVillagerTest.kt"]
symbols: ["NpcScheduleSystem", "RelationshipSystem", "NpcSchedulesDefinition", "NpcRoutine", "NpcStop", "RelationshipsDefinition", "VillagerDefinition", "GiftTaste", "GiftTastePoints", "Friendship", "NpcInteraction", "runNpcTalk"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-16T12:00:00Z }
stale_after: 2027-06-16T00:00:00Z
---

# Villagers (schedules and relationships)

Two [optional systems](/server/optional_modules.md) (tags: farming, rpg, roleplay) for life-sim towns. They are independent: a game may have schedules without friendship or the other way round.

## Schedules (`npcSchedules`)
`game.json` `npcSchedules.routines` lists, per NPC id, the `stops` of its day: `{ at: "07:30", mapId, x, y, facing }`. A stop is in force from its time until the next one; before the day's first stop the last one of the previous day holds. An NPC may have several routines limited by `seasons` (names from `clock.seasons`) and `weekdays` (1 to 7, counted from each season's first day); the first that applies wins, and on a day none applies the NPC stays where it is. Needs a [clock](/systems/scheduler.md).

`NpcScheduleSystem` (a `TickParticipant` after the NPCs, and a `MonsterBehavior` whose `holdsStill` keeps the kernel's wandering off these NPCs) keeps **one copy** of each scheduled NPC in the world, instance id `villager-<npcId>`. A missing copy (a fresh server, a reset map) is placed straight at the stop in force. Every `moveSpeedTicks` of the NPC it takes one step along a shortest four-way path (the map's walls, NPC-avoid tiles, doors and placed objects count; people do not) towards the stop. A stop on another map is reached through warp tiles: the system finds the first map on a shortest chain of warps (content maps only) and walks to the nearest warp tile leading there, then moves the NPC to the warp's target tile. Someone standing on the next tile holds the NPC back; after `stuckTicks` (default 100, 0 = never) it walks through them, and standing beside an occupied stop counts as arrived. A stop that cannot be reached puts the NPC there at once.

All its state is the NPC's [map instance](/systems/npc_ai.md) (tile, map, last move tick), so saving, replays and the state hash see it. Content validation refuses a scheduled NPC that a map also spawns, and checks the stops' maps and tiles.

## Relationships (`relationships`)
`game.json` `relationships.villagers` lists the NPCs friendship counts with, each with item ids it `loved`, `liked`, `disliked` and `hated` (anything else is `otherwise`, default neutral) and an optional birthday (`birthdaySeason`, `birthdayDay`). The rules: `pointsPerHeart` (250), `maxHearts` (10), `talkPoints` for the first talk of each in-game day (20), `giftsPerDay` (1) and `giftsPerWeek` (2, 0 = no weekly limit) per villager, `tastePoints` (80 / 45 / 20 / -20 / -40) and `birthdayPercent` (800).

`RelationshipSystem` keeps a `Friendship` per villager on the character (`CharacterState.friendships`: points, the day of the last talk, the day's and week's gift counts). Talking to a villager goes through the new `NpcInteraction` seam: the day's first talk earns `talkPoints` (shown as floating text to the talker) and the talk goes on to the greeting, shop or a script. A gift (`WorldSimulation.giveGift`, `world.give_gift`) takes one item from the bag. Points stay between 0 and `pointsPerHeart * maxHearts`; crossing a heart tells the player. Nothing decays: staying away costs nothing. A week is seven in-game days from day 0.

## Lua
`register.npc_talk{ npcs, talk }` takes a talk over (a villager's own window); `world.friendship`, `world.gift_preview` and `world.npc_schedule` are queries; `world.give_gift`, `world.add_friendship` and `world.open_shop` are effects. See `docs/API_REFERENCE.md`. Heart events, dialogue and gift windows are the game's: the engine gives the numbers.

## Tests
`VillagerSystemsTest` (placement, walking across maps through a warp, waiting and walking through, no wandering, off switch, identical replays, validation, talk points, gift tastes and limits, birthdays, caps) and `LuaVillagerTest` (the talk hook, queries and gift effect).
