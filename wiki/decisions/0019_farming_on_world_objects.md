---
type: Decision
title: "ADR 0019: Farming on World Objects"
description: "Revises ADR 0015 step B: crops become a content collection whose growth state lives on one world object per farmed tile, derived from the tick, instead of persisted growing resource nodes."
tags: [adr, farming, world-state, roadmap]
code: ["core-domain/src/main/kotlin/com/morgana/domain/systems/WorldStateSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/entity/WorldObject.kt", "core-domain/src/main/kotlin/com/morgana/domain/systems/TerritorySystem.kt", "client-cpp/src/render/MapRenderer.cpp", "core-domain/src/main/kotlin/com/morgana/domain/systems/FarmingSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/game/CropGrowth.kt"]
symbols: ["WorldObject", "WorldObjectKind", "WorldStateSystem", "TerritorySystem", "FarmingSystem", "CropGrowth", "TileWorkGate", "GroundInteraction"]
generated: { by: claude-code, at: 2026-12-14T12:00:00Z }
stale_after: 2027-06-14T00:00:00Z
---

# ADR 0019: Farming on World Objects

**Status**: Accepted 2026-12-14 (owner). Built 2026-12-14 with the amendments below ([farming](/systems/farming.md)). Revises step B of [ADR 0015](/decisions/0015_plots_crops_and_housing_plan.md); steps A (clock, built) and C (homes) stand. First consumer: a private farming game with one-hour days, crops that grow while players are offline, and homestead lots on shared maps.

**Context**: ADR 0015 planned crops as *growing resource nodes*, which needed resource node state to be persisted for the first time through a new `WorldStateRepository`. Since then the engine gained:
- **World state** ([world state](/systems/world_state.md)): `WorldObject`s placed on a tile, saved per map, hashed for replay, changed only by recorded inputs, with a free-form `data` map for a system's own keys, and `WorldObjectGate` / `WorldObjectObserver` seams.
- **Territory** ([territory](/systems/territory.md)): claims built on world objects, with owner-only building, `/claim allow` for helpers and piece caps. This is a homestead lot with co-op farmhands.
- **The scheduler**, for real-time events (festivals, market days).

So the persistence ADR 0015 B planned to build already exists, in a more general form. Two gaps remain: crops need a schema richer than a world-object kind, and the C++ client draws every world object as a placeholder box labelled with its kind (`MapRenderer.cpp`), ignoring `spriteTilesetId` / `spriteTileX` / `spriteTileY`.

**Decision**:
1. **Crops are content**: a new `crops` collection (`data/crops/`, schema, validator, F1 editor), not fields on `WorldObjectKind` and not resource nodes. A crop has a seed item, ordered stages (each a duration in ticks and a sprite tile; the last is ripe), `seasons` (empty = all year), what happens out of season (`wither`, `pause` or `ignore`), `waterGrowthPercent` (growth rate while watered, 100 = watering does nothing), `needsWater` and `witherAfterTicks` (both off by default, the ADR 0015 gradient), `regrowToStage`, and a harvest (item, seeded amount range, quality weights).
2. **One world object per farmed tile.** A hoe on a `tillable` tile places a non-blocking object of a kind tagged `soil`. Planting writes the crop into that object's `data` (crop id, planted tick, growth banked so far, the tick it was banked, watered-until tick, quality seed). Harvest clears or regrows it; an empty soil object can revert after a data-set time. This respects world state's one-object-per-tile rule and needs no replace step between "tilled" and "planted".
3. **Growth is derived, never ticked.** Progress at tick *t* = banked progress + (*t* - banked tick) at 100% + the watered part of that span at `waterGrowthPercent`, in integers. Watering banks the progress and sets a new watered-until tick, so a field of thousands of plots costs nothing per tick and growth continues while the owner is offline or the map is empty. Season rules read `WorldClock` at *t*. The same function runs in the server, a replay and the client.
4. **The client derives the stage too.** With each soil object the server sends its stage boundaries as absolute ticks and the stage sprite tiles; the client picks the current one from its `serverTick` estimate, as it already does for the clock and weather. Objects are re-sent only when something changes them (till, plant, water, harvest), not when a stage turns over.
5. **The client draws world objects from their sprite**: `spriteTilesetId` / tile for a kind, the stage sprite for soil holding a crop, falling back to today's box when the tileset or tile is missing. Every world-state game benefits, not only farming.
6. **Ownership comes from territory.** A homestead lot is a claim; `/claim allow` adds farmhands. Public allotments are soil outside any claim. The farming system adds no ownership rules of its own.
7. **It is a system**: `FarmingSystem` in `systems/`, `OptionalModule` `farming` with genre tag `farming`, requiring `worldState`. Tools and seeds use the existing facing and use-item paths (`UseInventorySlot`, `InteractFacing`), so touch controls work. Every tunable (rates, revert time, watering-can capacity) is data, per engine rule 12. A Lua hook can override yield and quality.

**Amendments while building (2026-12-14)**:
- *Crops live in `game.json` (`farming.crops`), not a `data/crops/` collection.* The client already receives the whole game definition at login and content validation already cross-checks `game.json` against items (as for `gearUpgrade` and `promotion`), so a collection would have added a dozen files (repository, catalog packet, schema, editor kind) for nothing the section does not do. The section is authored as JSON and edited through the game-rules form; a dedicated F1 form is not built yet.
- *Out of season* is `wither` or `ignore`; `pause` is dropped (a paused crop would need its stage ticks re-sent at every season change, against point 4). Quality weights and the Lua yield hook are not built.
- *Instead of a stage-sprite list per object, the soil's `data` holds the absolute stage start ticks (`stages`) and `witherAt`*; sprites come from the crop in the game definition. Neglect wither counts from the last watering running out.
- *Two seams were added*: `GroundInteraction` (bare ground in front of a character, so a hoe tills: asked after objects and tile attributes, before nearby people) and `TileWorkGate` (may this character work this tile; territory answers with its build rule). Tools are item id lists in the section rather than a new tool type. Tilling may be limited to maps and tileset tags.
- Empty soil reverting and watering-can capacity are not built.

**Consequences**:
- ADR 0015's `WorldStateRepository` for resource nodes is not built for farming. Wild nodes losing their regrow timers on restart stays a separate issue.
- Watering is a world-object data write and replays like any other input.
- Rain watering crops, sprinklers (objects that water a radius at dawn) and fertiliser are later data on the same model.
- Owned homes (ADR 0015 C) keep their plan; their in-world lot half is now a territory claim.

**Work, in order**: (1) client draws world objects from sprites; (2) `crops` content, schema, validator, F1 editor fields; (3) `FarmingSystem` with till, plant, water, harvest, clear, with tests for derivation, season rules, watering, regrow, ownership through claims, module off, save/load mid-growth and replay equality; (4) client stage derivation; (5) documentation and the farming genre starter.

**Alternatives considered**:
- *Growing resource nodes* (ADR 0015 B as written): reuses harvesting, but needs a second persistence path for node state and cannot hold per-plot watering without one.
- *Growth fields on `WorldObjectKind`*: one kind per crop per stage, no home for harvest or season rules, and planting would have to replace the soil object.
- *Ticking crops each day*: simple, but costs work per plot and is wrong for players who are offline across many days.
