---
type: Simulation System
title: "2D Kinematic Physics"
description: "Deterministic SIDE_VIEW platformer and BELT_Z altitude/juggle physics (PhysicsSystem, OptionalModule.KINEMATIC_PHYSICS)."
tags: [systems, physics, action]
code:
  - "core-domain/src/main/kotlin/com/morgana/domain/game/PhysicsRules.kt"
  - "core-domain/src/main/kotlin/com/morgana/domain/sim/KinematicPhysics.kt"
  - "core-domain/src/main/kotlin/com/morgana/domain/systems/PhysicsSystem.kt"
symbols: ["PhysicsMode", "PhysicsDefinition", "KinematicBody", "PhysicsSystem"]
generated: { by: antigravity, at: 2026-12-24T23:55:00-05:00 }
stale_after: 2027-06-24T00:00:00Z
---

# 2D Kinematic Physics

Optional ADR 0018 system (`OptionalModule.KINEMATIC_PHYSICS`, config key `kinematicPhysics`) adding deterministic kinematic physics without changing default top-down games or replays.

## Modes (`game.json` -> `physics.mode`)

- **`TOP_DOWN`** (default): inert; existing top-down movement and replay hashes remain identical.
- **`SIDE_VIEW`**: gravity, horizontal ground/air acceleration and friction, coyote time (`coyoteTicks`), jump buffering (`jumpBufferTicks`), air jumps (`maxAirJumps`), `one_way_platform` tiles (solid from above, jump-through from below, `Down + Space` drop-through), and `ladder` tiles (gravity disabled while climbing).
- **`BELT_Z`**: horizontal movement plane plus continuous `altitudePx` gravity, jumping, air juggles, and optional floor bounce (`bouncePercent`).

## Lua API

- `world.physics_impulse(entityId, vx, vy)` — applies a velocity impulse to a player or live NPC (requires `state` capability).
- `world.physics_state(entityId)` — returns `{ vx, vy, altitude_px, grounded, on_ladder }` or `nil`.

## Wire & Client Sync

- `WorldPosition.altitudePx` (omitted when `0`) and `ServerPacket.NpcMoved` field `az` carry vertical altitude to `client-cpp`.
- `client-cpp` parses `physics` metadata, `one_way_platform` / `ladder` tile flags, smoothly interpolates `visAltitudePx`, lifts rendered sprites, and scales ground shadows by altitude.
