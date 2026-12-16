Implement a new optional gameplay system following ADR 0018:
1. Read `wiki/systems/system_seams.md`, `wiki/server/optional_modules.md`, and `.agents/skills/new-game-system/SKILL.md`.
2. Add the `GameSystem` object under `core-domain/src/main/kotlin/com/morgana/domain/systems/` and install it in `WorldSimulation`.
3. Register its `OptionalModule` and expose tunable gameplay constants in `game.json` with validated ranges and defaults (Mandate #12).
4. Add unit/integration tests in `core-domain/src/test/` and `game-tests/`, plus a wiki page under `wiki/systems/` and a `wiki/log.md` entry.
5. Verify with `.\gradlew.bat :dev-tools:wikiIndex check`.
