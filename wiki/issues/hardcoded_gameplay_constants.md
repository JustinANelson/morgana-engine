---
type: Known Issue
title: "Gameplay Numbers Still Hard-Coded in the Engine"
description: "Constants in core-domain that a game designer might want to change but that still need a code change: the action-combat combo grace, social list limits and a few internal timings. Most of the first audit is fixed."
tags: [configuration, game-definition, gap, mandate]
code: ["engine-domain/src/sim/InventoryInteract.cpp", "engine-domain/src/sim/InventoryItems.cpp", "engine-domain/src/sim/EconomySystem.cpp", "engine-domain/include/morgana/domain/item/ItemAndInventory.hpp", "engine-domain/src/item/ItemAndInventory.cpp", "engine-domain/include/morgana/domain/combat/ActionCombatRules.hpp", "engine-domain/src/combat/ActionCombatRules.cpp", "engine-domain/include/morgana/domain/social/GuildRules.hpp", "engine-domain/src/social/GuildRules.cpp", "engine-domain/include/morgana/domain/game/GameTimeAndFarming.hpp", "engine-domain/src/game/GameTimeAndFarming.cpp", "engine-domain/include/morgana/domain/game/GameCoreRules.hpp", "engine-domain/include/morgana/domain/item/GearRules.hpp"]
symbols: ["harvest", "shop", "pickup", "kDefaultMaxSlots", "kMaxMembers", "actionComboGraceTicks", "maxMembers", "GearRules", "GameplayTuning", "WorldClock"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-24T12:00:00Z }
stale_after: 2027-05-23T00:00:00Z
---

# Gameplay Numbers Still Hard-Coded in the Engine

Mandate 12 in `AGENTS.md`: a value a game designer could want to differ belongs in `game.json` with a validated range and a default equal to today's behaviour. Found 2026-11-24 while configuring a survival game on the engine, where the day/night split and the broken-gear penalty could not be set without a code change. Those two are fixed (see the [game definition](/domain/game_definition.md): `clock` phase boundaries and `durability.brokenStatPercent`), and a rarity can now have weight 0. A grep of `core-domain` for numeric constants found the rest; this is a first pass, not an exhaustive audit.

| Constant | Where | Value | Why a game would change it |
| :--- | :--- | :-: | :--- |
| `LAST_SEEN_STAMP_TICKS`, `TICKS_PER_HOUR` | `sim/CombatSystem.kt` | 200, 72000 | Internal timing; probably fine as constants |
| Melee/ranged/spell formulas | `game.json` `combat` | | Already data |

**Fixed 2026-12-27** (in `game.json` `tuning`): action-combat combo grace (`actionComboGraceTicks`, default 20, 0..60; also read by `ActionCombatValidation`), friends list cap (`maxFriends`, default 100, 1..1000), ignore list cap (`maxIgnored`, default 100, 1..1000), and mailbox capacity (`maxMailboxSize`, default 50, 1..500).

**Fixed 2026-12-15** (in `game.json` `tuning`): gathering sweet-spot window (`gatherSweetSpotTicks`, default 6), power bonus (`gatherSweetSpotPowerBonus`, default 1), and XP multiplier (`gatherSweetSpotXpPercent`, default 150).

**Fixed 2026-11-24** (now `game.json` `tuning`, see [game definition](/domain/game_definition.md)): harvest cooldown, shop and pickup range, unarmed damage, the `+` level values (and a percentage form), guild size, party size (the engine had no limit) and the action-combat target size. The old constants (`HARVEST_COOLDOWN_TICKS`, `SHOP_RANGE_TILES`, `GROUND_PICKUP_RANGE_TILES`, `ItemStack.PLUS_*`, `GuildRules.MAX_MEMBERS`, `ActionCombatRules.TARGET_RADIUS`) remain as the documented defaults. Earlier the same day: the clock phase boundaries, `durability.brokenStatPercent` and zero-weight rarities.

## Suggested order
1. Make the combo grace tunable together with its validator limit.
2. Friends, ignore list and mailbox limits, if a game needs them.
3. Keep auditing: grep `core-domain` for numeric `const val`s and inline literals in rules whenever a new system is added.

When one is moved into `game.json`, remove its row, update [game definition](/domain/game_definition.md), and add a test that the default is unchanged.
