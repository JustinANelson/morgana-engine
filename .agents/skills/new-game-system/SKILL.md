---
name: new-game-system
description: ADR 0018 checklist for adding an optional gameplay system (GameSystem, OptionalModule, WorldSimulation seams, game.json rules, tests, and wiki).
---

# New Game System Checklist (ADR 0018)

Read `wiki/systems/system_seams.md` and `wiki/server/optional_modules.md` before designing a new gameplay system.

## Implementation Steps
1. **Create the `GameSystem` object** in `core-domain/src/main/kotlin/com/morgana/domain/systems/<Name>System.kt`.
   - Implement only the kernel seams it needs.
   - Keep it pure and deterministic; nothing outside `systems/` may import it except `WorldSimulation`.
2. **Register the `OptionalModule`** and wire it in `WorldSimulation.kt`:
   - Every `OptionalModule` must be either an installed `GameSystem` or on the pinned kernel-checked list (enforced by tests).
3. **Add `game.json` configuration** (Mandate #12):
   - Expose any tunable numbers (cooldowns, caps, rates, timers) as validated fields in `game.json` with defaults preserving existing behavior.
4. **Tests**:
   - Add deterministic unit tests in `core-domain/src/test/`.
   - Add end-to-end tests in `game-tests/` using `GameScaffolder` or a public game (never write into `games/` or `server-data/`).
5. **Docs & Wiki**:
   - Add a page under `wiki/systems/`, update `wiki/log.md`, and run `.\gradlew.bat :dev-tools:wikiIndex :dev-tools:wikiLint`.
