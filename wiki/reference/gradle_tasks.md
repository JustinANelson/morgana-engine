---
type: Reference
title: "Gradle Tasks"
description: "Every project task a contributor or agent needs, with arguments."
tags: [gradle, tasks]
code: ["CMakeLists.txt", "engine-server/CMakeLists.txt", "tools/repo-check/repo-guards.mjs", "engine-script/CMakeLists.txt", "tools/repo-check/wiki-tool.mjs", "engine-server/src/ContentToolCommands.cpp", "engine-server/src/ContentTool.cpp"]
symbols: ["validate", "validate-scripts", "cmdExportSchemas", "cmdSeed", "replay-diff", "lintWiki", "generateWikiIndex", "pagesAffectedBy", "cmdGrantOwner", "FetchContent_Declare", "ServerStressTool", "playability", "map-patch"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-07T12:00:00Z }
stale_after: 2027-05-06T00:00:00Z
---

# Gradle Tasks (Windows: `.\gradlew.bat`)

`-PcontentArgs` and `-PstressArgs` honour single and double quotes (`splitQuotedArgs`), so values with spaces (a game name or path) work directly.

| Task | Purpose |
| :--- | :--- |
| `check` | Full gate: tests, Android lint, wiki lint ([gate](/playbooks/verification_gate.md)) |
| `test` / `cleanTest test --no-build-cache` | Unit/integration tests (force execution) |
| `:server-app:run` | Run the server (cwd = repo root) |
| `:server-app:stressTest` | Benchmark 20 TPS tick times across ramping player counts (`-PstressArgs="--counts 25,50,100,200 --ticks 400 --layout spread --aoi --sqlite"`; `--wire none|json|cbor` encodes and counts bytes, `--cap N` sets `maxVisiblePlayers`; ends with a `Capacity:` line, see [server capacity](/server/capacity.md)) |
| `:client-desktop:run` | Run the desktop client |
| `:client-android:assembleDebug` | Build the debug APK |
| `:server-app:tiledExport` / `:server-app:tiledImport` | Write maps as Tiled `.tmj` files / validate a Tiled map and save it: `-PcontentArgs="--game games/my-game --file <map.tmj>"` ([Tiled](/content/tiled_conversion.md)) |
| `:server-app:gameDefinition` | Validate `game.json` (or show the built-in Morgana Classic); `-PcontentArgs="--write"` creates `game.json` from the built-in one ([game definition](/domain/game_definition.md)) |
| `:verifyThirdParty` | Check the vendored files in `third-party/` against `third-party/checksums.sha256` (runs before `:script-luak` compiles and in `check`) |
| `:script-luak:test` | Smoke tests for the vendored Luak runtime (loads from `third-party/`, sandbox limits work) |
| `:server-app:mapPatch` | Preview or apply a [map patch](/content/map_patches.md): `-PcontentArgs="--game <dir> --file patch.json [--apply]"`; writes an undo patch |
| `:server-app:playabilityLint` | [Playability lint](/content/playability_lint.md) of every game (or `-PcontentArgs="--game <dir> [--json] [--info]"`); exit 1 on errors; part of `check` |
| `:server-app:validateContent` | Validate `server-data/world`; `-PcontentArgs="--json"` for JSON output; exit 1 on errors |
| `:server-app:validateScripts` | Validate all Lua scripts: `-PcontentArgs="--dir <path>"`; exit 1 on errors |
| `:server-app:replayDiff` | Verify or diff replay logs to pinpoint the first divergent tick and state section: `-PcontentArgs="--file a.json [--other b.json] [--game games/blank] [--json]"` |
| `:server-app:exportContentSchemas` | Write `docs/schemas/*.schema.json` |
| `:server-app:seedWorld` | Seed `server-data/world` with the blank game's content if it has none |
| `:client-web:dist` | Package the minified release web client into `client-web/build/dist/morgana-realms-client-html.zip` for itch.io / static hosting |
| `:distribution:sdk`, `:distribution:sdkZip` | Assemble the developer SDK folder / zip ([build the SDK](/playbooks/build_the_sdk.md)) |
| `distributables` | Build all distributables (SDK zip, Android debug APK, and web client zip) into `build/distributables/` |
| `:server-app:grantOwner` | List a username as Owner in `server-data/owners.txt`: `-PcontentArgs="--user Alice"` ([owner policy](/server/owner_policy.md)) |
| `:dev-tools:wikiLint` | Lint the wiki |
| `:dev-tools:wikiIndex` | Regenerate `wiki/index.md` |
| `:dev-tools:wikiImpact` | Pages affected by changes: `-PwikiArgs="--git HEAD~1"` or file paths |

**Shell tip**: run these from PowerShell. From Git Bash, `gradlew.bat` mis-parses `-P` values that contain spaces (e.g. `-PwikiArgs="--git HEAD~1"`) because the repository path also contains a space.

Tools are implemented in `ContentTool.kt` and `WikiTool.kt` ([server app](/architecture/server_app.md), [dev tools](/architecture/dev_tools.md)).
