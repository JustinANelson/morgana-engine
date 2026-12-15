---
name: project-architecture
description: Architectural guidelines, module boundaries, ADR 0018 system seams, and domain invariants for Morgana ORPG. Read this skill before designing new modules or refactoring boundaries.
---

# Morgana ORPG Architecture Skill

## Core Mandates
1. **Domain Purity (`core-domain`)**: Keep `core-domain` pure and deterministic — no filesystem I/O, no network transport, no wall-clock reads (`System.currentTimeMillis`), and no knowledge of `server-app`, `server-persistence`, `script-luak`, or `client-cpp`. Pass ticks/timestamps explicitly and use seeded RNG.
2. **Systems Reach the Kernel Only Through Seams (ADR 0018)**: Optional gameplay features live as `GameSystem` objects in `core-domain/src/main/kotlin/com/morgana/domain/systems/` installed by `WorldSimulation`. Nothing outside `systems/` imports them except `WorldSimulation`, and every `OptionalModule` is either an installed system or on the pinned kernel-checked list (both tested by `EngineBoundaryTest` / module seam tests).
3. **No Hard-Coded Gameplay Numbers**: Any value a game designer might tune (cycle length, range, cooldown, damage constant, cap, percentage) belongs in `game.json` or content JSON with a validated range and a default equal to the previous behavior — never a `const` in `core-domain`.
4. **Protocol Mirroring**: Wire packets in `shared-protocol/src/main/kotlin/com/morgana/protocol/Packets.kt` must be mirrored in `client-cpp/src/protocol/Packets.hpp` and `Packets.cpp`.
5. **Data First, GUI Optional**: World content must be authorable as schema-versioned JSON files and via the `F1` editor through the same validation pipeline (`ContentValidation.kt`).
6. **Never Write Into `games/` or `server-data/` in Tests**: Use temp directories and `GameScaffolder`. Never commit private game files (`games/trevana-realms/`, `Trevana*`, `Trevena*`, `Fragment*`).

## Checklist When Adding a Feature
- [ ] Does it respect module boundaries (`docs/ARCHITECTURE.md`) and `EngineBoundaryTest`?
- [ ] Are state mutations deterministic and covered by unit/integration tests in `<module>/src/test/kotlin/`, `game-tests/`, or `client-cpp/tests/`?
- [ ] Were `client-cpp/src/protocol/` and `ctest` updated if `shared-protocol/` changed?
- [ ] Did you read relevant `wiki/` pages first and update affected pages + `wiki/log.md` (`wikiIndex` + `wikiLint`)?
