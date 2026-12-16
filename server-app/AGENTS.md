# server-app Agent Guidelines

Read root `AGENTS.md` and `wiki/server/coordinator.md` before editing `server-app/`.

- **Single synchronized coordinator (ADR 0004)**: All world state mutations, persistence triggers, and packet dispatches serialize through `MorganaWorldCoordinator`.
- **Replay gap recording**: Any external/admin mutation (`adminWarp`, `adminGive`, `adminReload`, `postScriptMail`) must record a replay gap when applicable.
- **Hot-reload rollback**: Content edits via `AdminApi` (`contentPut`) must validate, hot-reload, and roll back cleanly on failure.
- **Admin API security**: `--agent` / `--dev-login` / `--admin-port` are loopback-only developer modes; never weaken bearer token or constant-time checks.
- **Tests**: Never write into `games/` or `server-data/`. Use temp directories and `GameScaffolder`.
- **Verification**: `.\gradlew.bat :server-app:test`
