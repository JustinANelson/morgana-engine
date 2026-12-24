---
type: Simulation System
title: "Turn and Phase Engine"
description: "Deterministic per-map turn order, named phases, off-turn action gating, tile highlight overlays, and multi-unit order hooks (OptionalModule.TURN_ENGINE)."
tags: [systems, strategy, turns, tactics]
code: ["core-domain/src/main/kotlin/com/morgana/domain/game/TurnRules.kt", "core-domain/src/main/kotlin/com/morgana/domain/systems/TurnSystem.kt", "core-domain/src/main/kotlin/com/morgana/domain/sim/WorldSimulation.kt", "core-domain/src/test/kotlin/com/morgana/domain/TurnAndTacticsTest.kt", "client-cpp/src/state/TacticsState.hpp", "client-cpp/src/app/AppTacticsUi.cpp"]
symbols: ["TurnRulesDefinition", "TurnState", "TileHighlight", "TurnSystem", "TURN_ENGINE", "issueUnitOrder", "TacticsState"]
generated: { by: antigravity/gemini, at: 2026-12-24T23:50:00Z }
stale_after: 2027-06-24T00:00:00Z
---

# Turn and Phase Engine

`TurnSystem` (`OptionalModule.TURN_ENGINE`, config key `turnEngine`) is an ADR 0018 [system](/systems/system_seams.md) that layers deterministic turn order, named phases, and off-turn action gating onto any map without affecting real-time games.

## Configuration (`game.json`)
Add an optional `turns` section:
- `enabled` (`false`): enables turn sequences and `/turn` / `/endturn`.
- `turnDurationTicks` (`200`, 10–72000): timer length per turn/phase.
- `phases` (`["player", "enemy"]`, 1–16 unique non-blank strings): ordered phase names.
- `blockActionsOffTurn` (`true`): blocks `MOVE`, `ATTACK`, and `CAST` via `ActionGate` when it is not a character's turn or active phase.
- `autoAdvance` (`false`): advances to the next participant/phase when `ticksRemaining` reaches 0.

Set `ui.multiSelect: true` in `game.json` to enable desktop marquee box selection, Shift-click selection toggling, and right-click `c_unit_order` packets.

## Lua API & Wire Protocol
- Query: `world.turn_state(map_id)`.
- Effects: `world.start_turns(map_id, participants, phase)`, `world.advance_turn(map_id)`, `world.end_turns(map_id)`, `world.set_tile_highlights(player_id, map_id, group, tiles)`, `world.clear_tile_highlights(player_id, group)`.
- Hook: `register.unit_order(function(player, entity_ids, action, tile_x, tile_y, target_id, world) ... end)`.
- Packets: `s_turn_state`, `s_tile_highlights`, and `c_unit_order` (capped to 64 entities).
