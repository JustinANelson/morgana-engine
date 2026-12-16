# core-domain Agent Guidelines

Read root `AGENTS.md` and `.agents/skills/new-game-system/SKILL.md` before editing `core-domain/`.

- **Strict purity**: `core-domain` must never touch `java.io.*`, `java.nio.file.*`, sockets, or `System.currentTimeMillis()` (enforced by `EngineBoundaryTest`). Pass ticks/timestamps explicitly and use seeded RNG.
- **ADR 0018 system seams**: Optional gameplay features live as `GameSystem` objects in `core-domain/src/main/kotlin/com/morgana/domain/systems/` installed by `WorldSimulation`. Nothing outside `systems/` may import them except `WorldSimulation`, and every `OptionalModule` must be covered.
- **No hard-coded gameplay numbers (Mandate #12)**: Expose tunable constants (ranges, cooldowns, caps, percentages, cycle lengths) in `game.json` or content data with validated bounds and defaults.
- **Verification**: `.\gradlew.bat :core-domain:test :dev-tools:test`
