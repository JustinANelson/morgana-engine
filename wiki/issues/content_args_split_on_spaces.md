---
type: Known Issue
title: "Content Tool Arguments Are Split on Every Space"
description: "The Gradle content tasks split -PcontentArgs on single spaces with no quoting, so newGame --name 'My Game' names the game 'My and any argument containing a space breaks."
tags: [tooling, gradle, content-tool]
status: draft
code: ["server-app/build.gradle.kts", "server-app/src/main/kotlin/com/morgana/server/tools/ContentTool.kt"]
symbols: ["registerContentTool", "newGameCommand"]
generated: { by: claude-code, at: 2026-12-14T12:00:00Z }
stale_after: 2027-06-14T00:00:00Z
---

# Content Tool Arguments Are Split on Every Space

Found 2026-12-14 while scaffolding a new game. `registerContentTool` in `server-app/build.gradle.kts` passes `contentArgs.split(" ")` to `ContentTool`, so quotes are not honoured. The task's own help text, `newGame -PcontentArgs="--name 'My Game'"`, therefore creates a game called `'My`: the name in `game.json`, the README, the starter map, NPC, class and `main.lua` all read `'My`. `newGameCommand` strips surrounding quotes from the whole value, but by then it holds only the first word. The same split breaks any `--game` or `--dir` path containing a space.

## Workaround
Fix the generated files by hand, or run `ContentTool` directly (`installDist`, then `bin/morgana new-game --name "My Game"`), where the shell does the quoting.

## Suggested fix
Tokenise `contentArgs` with a small quote-aware splitter (single and double quotes, as the help text already implies) in `build.gradle.kts`, and add a `ContentTool` test that a quoted name with spaces reaches `GameScaffolder` whole.
