---
type: Simulation System
title: "Farming (soil and crops)"
description: "Till the ground, sow, water and harvest: soil is a world object, a crop lives in its data, and growth is derived from the tick so crops grow while nobody is near."
tags: [systems, farming, world-state, territory, replay]
code: ["core-domain/src/main/kotlin/com/morgana/domain/systems/FarmingSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/game/CropGrowth.kt", "core-domain/src/main/kotlin/com/morgana/domain/game/Farming.kt", "core-domain/src/main/kotlin/com/morgana/domain/sim/SystemSeams.kt", "core-domain/src/test/kotlin/com/morgana/domain/FarmingTest.kt", "client-cpp/src/world/WorldObjectSprites.cpp", "client-cpp/src/world/WorldObjectSprites.hpp"]
symbols: ["FarmingSystem", "CropGrowth", "FarmingDefinition", "CropDefinition", "CropStage", "OutOfSeason", "TileWorkGate", "GroundInteraction", "tileWorkRefusal", "WorldObjectSprites", "ServerTickEstimate"]
generated: { by: claude-code, at: 2026-12-14T18:00:00Z }
stale_after: 2027-06-14T00:00:00Z
---

# Farming (soil and crops)

The `farming` system ([optional modules](/server/optional_modules.md), tag: farming, needs `worldState`) is built as [ADR 0019](/decisions/0019_farming_on_world_objects.md) decided. It adds no state of its own: soil is a [world object](/systems/world_state.md) and a crop lives in that object's `data`, so planting, watering and growth are saved, replayed and claimed like any other placed thing.

## The rules (`game.json` `farming`)
See [game definition](/domain/game_definition.md) for the fields. In short: `soilKind` (a non-blocking `worldObjects` kind), the items that till and water (`tillToolItemIds`, `waterToolItemIds`, carried in the bag or equipped), where the ground may be tilled (`tillableMapIds`, `tillableTileTags` read from [tileset](/content/tilesets.md) tags), where crops grow year-round ignoring seasonal planting and withering rules (`greenhouseMapIds`, `greenhouseTileTags`), how long a watering lasts (`wateredForTicks`, default one `clock` day) and whether neighbours may water (`anyoneMayWater`, default true), and the `crops`.

A crop names its seed and produce items, a yield range, two or more `stages` (each a duration and a sprite tile; **the last stage is ripe**), its `seasons` and what other seasons do (`outOfSeason`: `wither` or `ignore`), `waterGrowthPercent`, `needsWater`, `witherAfterTicks` (neglect, 0 = never), `regrowToStage` (-1 = a harvest clears the soil), `xpReward` and an optional `witheredSprite`.

## Playing it
Every action is an input the engine already had, so keyboard, touch and gamepad work unchanged:

| Doing | Input | Rule |
| :--- | :--- | :--- |
| Till | interact facing bare ground while carrying a till tool | the tile must be tillable and free; the soil is placed through the world-state gates, so a claim stops others tilling inside it |
| Sow | use a crop's seed facing empty soil | in season; the character may work the tile; one seed is used |
| Water | interact facing dry soil (planted or empty) while carrying a water tool | anyone, unless `anyoneMayWater` is false |
| Harvest | interact facing a ripe crop | the character may work the tile; seeded yield, quest progress, XP; regrows or empties the soil |
| Clear | interact facing a withered crop | the character may work the tile |
| Look | interact facing a growing, watered crop (or without a can) | "Parsnip: Sprout (2 of 3), watered, next stage in 5h 20m" in game time |

Bare-ground interaction goes through the new `GroundInteraction` seam, asked after placed objects and usable tile attributes and before the nearby-person fallback, so a hoe tills next to a villager. Without a till tool nothing changes. "May work the tile" is the new `TileWorkGate` seam; `territory` answers it with its build rule (owner, guild for a guild claim, `/claim allow` helpers). See [system seams](/systems/system_seams.md).

## Growth without ticking
`CropGrowth` counts growth points: 100 a tick unwatered (0 if `needsWater`), `waterGrowthPercent` a tick while watered. Each change (sow, water, a regrowing harvest) **banks** the points earned so far and then works out, once, the absolute world tick (`effectiveWorldTick`) on which each stage begins (`stages` in the data) and the tick it withers (`witherAt`: the first season it does not grow in, or `witherAfterTicks` after the last watering runs out if that comes before ripeness). Reading a crop is a lookup, so a field of any size costs nothing per tick and grows while its map is empty and its owner offline. Data keys: `crop`, `planted`, `banked`, `bankedAt`, `wateredUntil` (also kept on empty soil), `lastCare`, `stages`, `witherAt`.

## Clients
The C++ client reads the kinds' sprites and the crops from the game definition it gets at login (`WorldObjectSprites`). It draws a world object's kind sprite (`spriteTilesetId` above 0) and, on soil, the crop's current stage on top, picked from `stages` with its own estimate of the server tick (`ServerTickEstimate`, re-synced from snapshots and pongs). Watered soil is drawn darker. A stage turning over needs no packet; objects are re-sent only when sowing, watering or harvesting changes them. An object with no sprite is still drawn as the placeholder box.

## Related
Townsfolk for a farming game are the [villagers](/systems/villagers.md) systems: daily routines (`npcSchedules`) and friendship (`relationships`). Town projects that open new places for the whole server use [world flags](/systems/world_flags.md).

## Not built yet
- Lua registration for the two new seams (`TileWorkGate`, `GroundInteraction`); a Lua hook for yield and quality. (`world.water_soil(mapId, x, y, [ticks])` is available under `state` so Lua scripts such as sprinklers can water soil.)
- Empty soil reverting to grass; a tool-swing animation; an F1 editor form for the `farming` section (it is authored in `game.json`).

## Rain, Fertilizers, Quality Tiers & Watering-Can Refill
- **Rain auto-watering**: set `"rainWatersSoil": true` (and optional `"rainWaterCheckIntervalTicks"`, default `200`). `FarmingSystem.onTick` waters dry outdoor non-greenhouse soil during `RAIN` weather (no-op when disabled so existing replays stay identical).
- **Fertilizers**: list entries in `"fertilizers"` (`id`, `name`, `itemId`, `speedBonusPercent`, `qualityBonusPercent`, `yieldBonus`). Use on empty or planted soil; cleared on non-regrowing harvest or clear.
- **Crop quality tiers**: optional per-crop `silverProduceItemId`, `goldProduceItemId`, `silverChancePercent`, `goldChancePercent` rolled deterministically via `sim.rng` with active fertilizer's `qualityBonusPercent`.
- **Watering-can capacity & refill**: set `"wateringCanCapacity"` (`> 0`, stored in `ItemStack.durability`) and `"waterRefillTileTags"` (e.g. `["water"]`). Interacting with a water-tagged ground tile refills the carried/equipped can.
