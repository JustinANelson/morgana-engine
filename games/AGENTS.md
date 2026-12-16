# Morgana Engine — Games Workspace Rules

You are working inside `games/` of the **Morgana Engine** repository. Read `../AGENTS.md` for the full engine rules.

## Critical Rules When Working From a Game Folder

1. **If you modify Morgana Engine code** (`../client-cpp/`, `../server-app/`, `../core-domain/`, `../shared-protocol/`, `../script-luak/`, `../server-persistence/`, `../tools/`, etc.):
   - **Always Verify, Commit, and Push (Mandate #8)**: Do not leave finished engine changes uncommitted in the engine working tree. Run `.\gradlew.bat check` (and `ctest --test-dir client-cpp/build --output-on-failure` if `client-cpp/` or `shared-protocol/` changed), update `../wiki/log.md` if behavior changed, then **commit and push** the engine repository to `origin` before finishing.
   - **Mirror wire protocol changes**: Any change in `../shared-protocol/.../Packets.kt` must be mirrored in `../client-cpp/src/protocol/`.
   - **No hard-coded gameplay numbers (Mandate #12)**: Keep game-specific tuning in `game.json` or content JSON, never as constants in `core-domain`.

2. **If you only modify game content** (`games/<id>/data/`, `assets/`, `scripts/`, `game.json`):
   - Log game-scoped changes in `games/<id>/CHANGELOG.md` (not `../wiki/log.md`).
   - **Private games** (such as `games/trevana-realms/`) are gitignored — never add private game files, tests (`Trevana*`, `Trevena*`, `Fragment*`), or specs to engine commits (Mandate #11).
   - **Never overwrite hand-edited game data** with generator scripts (Mandate #9).
