---
type: Simulation System
title: "Companions"
description: "Allies that scripts attach to a character (world.set_companions): they follow across maps and instances and fight beside it, in melee or from range, scaling with its level."
tags: [companions, pets, combat, scripting, party]
code: ["engine-domain/include/morgana/domain/content/NpcExtras.hpp", "engine-domain/src/systems/CompanionSystem.cpp", "engine-domain/src/systems/PetSystem.cpp", "tests/cpp/systems_combat_tests.cpp", "engine-domain/include/morgana/domain/game/GameDefinition.hpp", "engine-domain/include/morgana/domain/script/ScriptEffectExtras.hpp", "engine-domain/include/morgana/domain/script/ScriptEffectCore.hpp"]
symbols: ["CompanionTraits", "CompanionSystem", "companionNpcIds", "SetCompanions", "companionDamage", "maxCompanions"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-07T12:00:00Z }
stale_after: 2027-06-07T00:00:00Z
---

# Companions

A companion is an ordinary [NPC](/systems/combat.md) with a `companion` section (`CompanionTraits`) and behavior `FRIENDLY_ROAM` (validated, and an NPC cannot be both a pet and a companion). Where a [pet](/systems/pets.md) is adopted with an item and grows on its own, a companion is chosen by a script: `world.set_companions(player_id, { npc_id, ... })` sets `CharacterState.companionNpcIds` (ids that are not companions and repeats are dropped, the list is cut to `game.json` `maxCompanions`, default 2; an empty table sends them home). Lua reads the list as the player table's `companions`. The system is `CompanionSystem` (`systems/CompanionSystem.kt`, module key `companions`), a tick participant after events.

**The live companion** (`tickCompanions`): each is an NPC instance `companion-<character id>-<npc id>` with `ownerId`, so clients draw it and the monster AI skips it. It appears beside its character (on a free tile), follows within `followDistance`, moves to the new map when the character changes map or instance, is put back beside the character when it is more than `regroupTiles` away and not fighting, and is removed when the character leaves or drops it. Pets and companions share the stepping code (`stepFollowerToward`) and each clears only its own instances.

**Fighting**: while its character is alive, a companion engages a monster within `engageRangeTiles` of the character (one already hunting the character first, then the nearest to the companion). With `attackRangeTiles` 1 it walks up and strikes; with more it strikes from that range (Chebyshev distance) when it has a straight line of sight, otherwise it walks closer. A strike every `attackSpeedTicks` plays `attackAnimationId` on the target and deals `attackDamage` grown by `damagePerOwnerLevelPercent` for each character level above the first (`companionDamage`), through `applyDamageToNpc` as the character, so threat, experience, loot and quests are the character's. Monsters do not attack companions.

**Not built**: companions cannot be hurt or die; they have no skills of their own beyond the one strike; the client shows them as named NPCs (no party-frame entry).
