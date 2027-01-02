---
type: Reference
title: "Housing (Persisted Home Interiors)"
description: "Per-owner persisted interior instances with upgrade tiers, visitor access policies, and indoor furniture."
tags: [housing, instancing, world_state, systems]
code: ["engine-domain/include/morgana/domain/entity/WorldDocuments.hpp", "engine-domain/include/morgana/domain/game/GameWorldSystems.hpp", "engine-domain/src/systems/HousingSystem.cpp", "engine-persistence/include/morgana/persistence/HomeRepository.hpp", "engine-persistence/src/HomeRepository.cpp"]
symbols: ["OwnedHome", "HomeAccessPolicy", "HomeObjectRecord", "HousingDefinition", "HousingTierDefinition", "HousingSystem", "HomeRepository"]
generated: { by: gemini-4-neon, at: 2026-12-17T18:45:00Z }
stale_after: 2027-06-17T00:00:00Z
---

# Housing (Persisted Home Interiors)

The `housing` optional module (`HousingSystem`, `OptionalModule.HOUSING`) gives each character a persisted home interior (`OwnedHome`) backed by instanced template maps (`MapInstance` with `ownerKey = "home:<ownerId>"`), upgrade tiers, visitor access policies, and indoor furniture persistence (`HomeRepository` under `<data dir>/homes/<ownerId>.json`).

## Rules & Behaviour (`game.json` `housing`)

- **`tiers[]`**: each tier defines `tier`, `name`, `templateMapId` (an `instanced: true` map), `entryX`, `entryY`, and `maxObjects`.
- **`furnitureKinds[]`**: `worldObjects.kinds` IDs reserved for indoors. `HousingSystem` refuses placing them outside a home instance, and refuses placing non-furniture inside a home instance.
- **Access policies (`HomeAccessPolicy`)**: `OWNER_ONLY`, `FRIENDS` (explicit `invitedIds` plus anyone allowed via `/claim allow` on any claim owned by the homeowner), or `PUBLIC`. Tightening access or uninviting a player ejects unauthorized visitors back to their `outsidePosition`.
- **Upgrades**: `HousingSystem.upgradeHome` switches to the new tier's template map, keeps all placed objects that fit in bounds on non-blocked tiles, and migrates any occupants currently inside.
- **Chat commands**: `/house [info]`, `/house access <owner|friends|public>`, `/house invite <name>`, `/house uninvite <name>`, `/house leave`.
- **Lua bindings**: `world.get_home`, `world.home_owner`, `world.ensure_home`, `world.enter_home`, `world.leave_home`, `world.set_home_access`, `world.invite_to_home`, `world.uninvite_from_home`, `world.upgrade_home`.
- **Automatic doormat**: when opening a home instance, if `home_exit` is defined in `worldObjects.kinds` and `(entryX, entryY + 1)` is free, `HousingSystem` places a non-owned `home_exit` object there (it does not count against `maxObjects` and is not saved in `OwnedHome.objects`).
