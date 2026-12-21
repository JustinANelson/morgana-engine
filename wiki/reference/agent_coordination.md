---
type: Concept
title: "Multi-LLM Agent Coordination"
description: "Automatic session discovery, same-worktree collision prevention, isolated git worktrees, port allocation, serialized merges, guardrail hooks, and MCP servers shared by Antigravity (Gemini) and Claude Code."
tags: [tooling, workflow, multi-llm, git, mcp]
code: ["tools/agent-coord/lib/store.mjs", "tools/agent-coord/lib/guards.mjs", "tools/agent-coord/lib/git.mjs", "tools/agent-coord/cli.mjs", "tools/agent-coord/mcp.mjs", "tools/agent-coord/hook-antigravity.mjs", "tools/agent-coord/hook-claude.mjs", ".agents/hooks.json", ".claude/settings.json", ".mcp.json", ".agents/mcp_config.json", "scripts/verify.ps1"]
symbols: ["resolveGitContext", "checkConflict", "classifySession", "createWorktree", "isMutatingGitCommand", "formatPeerContext", "allocateWorktreePorts", "acquireMergeLock", "checkPrivateGameStaging", "runCoordTool"]
generated: { by: antigravity/gemini-4-neon, at: 2026-12-15T23:55:00Z }
stale_after: 2027-06-15T00:00:00Z
---

# Multi-LLM Agent Coordination

Morgana Engine supports concurrent development by **Antigravity (Gemini)** and **Claude Code (Claude)** without manual setup or shared-working-tree collisions.

## Architecture

1. **Shared State in Git Common Dir**: All coordination state lives in `<git-common-dir>/agent-coord/` (`.git/agent-coord/`), resolved via pure filesystem traversal in `resolveGitContext`. Because every linked git worktree shares `<git-common-dir>`, both agents see the same registry while `git status` and `git add -A` remain completely unaffected.
2. **Atomic Per-Session Files & Merge Lock**: Each session writes `<git-common-dir>/agent-coord/sessions/<safe-session-id>.json` via temp-file + rename (`writeSession`). Inter-agent notes append to `messages.jsonl`. Serialized merges use an exclusive `merge.lock.json` (`acquireMergeLock` / `releaseMergeLock`).
3. **Symmetric Lifecycle Hooks**:
   - **Antigravity (Gemini)** runs `tools/agent-coord/hook-antigravity.mjs` from `.agents/hooks.json` on `SessionStart`, `PreInvocation`, `PreToolUse`, `PostToolUse`, and `Stop`.
   - **Claude Code (Claude)** runs `tools/agent-coord/hook-claude.mjs` from `.claude/settings.json` on `SessionStart`, `UserPromptSubmit`, `PreToolUse`, `PostToolUse`, `Stop`, and `SessionEnd`.
4. **Fast Pure-FS `PreToolUse` Guard**: `PreToolUse` never spawns `git.exe` for file edits. It reads session JSON files directly, records edited paths in `autoTrackedPaths`, blocks same-worktree edits or mutating `git` commands when a peer is `active` or `idle-dirty`, and emits high-priority cross-worktree warnings on `shared-protocol/` and `client-cpp/src/protocol/`.
5. **Project Guardrails & MCP**:
   - `PreToolUse` blocks `git add` / `git commit` if private game files (`games/trevana-realms/`, `Trevana*`, `Trevena*`, `Fragment*`) are staged or targeted.
   - `PostToolUse` reminds the agent to mirror `shared-protocol/` changes into `client-cpp/src/protocol/` and run `ctest`.
   - Checked-in `.mcp.json` and `.agents/mcp_config.json` expose both `agent-coord` (`tools/agent-coord/mcp.mjs`) and `morgana-ctl` (`tools/morgana-ctl/mcp.mjs`).
6. **Fail-Open**: Both hooks catch unexpected errors and malformed `stdin` and return allow/`{}` so hook failures never block an agent.

## Workflow & Fast Verification

- **Worktree isolation & ports**: `node tools/agent-coord/cli.mjs worktree create <slug>` creates `../Morgana Engine-<slug>` on branch `agent/<slug>`. Run `node tools/agent-coord/cli.mjs ports` to get non-conflicting `--ws-port` / `--admin-port` values for concurrent server runs.
- **Safe merge**: `node tools/agent-coord/cli.mjs worktree merge <slug> --remove` acquires `merge.lock.json`, checks `main` is clean and unowned, merges `--no-ff`, and removes the worktree.
- **One-command handoff**: `node tools/agent-coord/cli.mjs handoff --to <gemini|claude|all> --next "..."` (or MCP `coord_handoff`) packages branch, worktree, `diff --stat`, touched files, and next steps into a structured handoff note.
- **Cross-workspace game-folder support**: `games/AGENTS.md` (with `CLAUDE.md` / `GEMINI.md` pointers) covers agents opened inside `games/<id>/`; `node tools/agent-coord/cli.mjs link-game <game-dir>` links standalone or private game folders to Morgana Engine rules and hooks. Both hooks automatically inject `[morgana-engine-rules]` when an external workspace edits engine files and enforce a one-shot `Stop` commit guard (`[engine-commit-guard]`) if engine files remain uncommitted.
- **Fast scoped verification & CI**: `.\scripts\verify.ps1 -Scope changed` runs only affected Gradle module tests, `wikiLint`, Node tool tests, and `ctest`. `gradle.properties` sets `org.gradle.daemon.idletimeout=300000` to keep daemon memory bounded across worktrees. `.github/workflows/engine-ci.yml` runs `./gradlew check` and both Node tool test suites in CI.
- **Subsystem rules, slash commands & parity checks**: `client-cpp/`, `core-domain/`, and `server-app/` carry scoped `AGENTS.md`/`CLAUDE.md` guides; `.claude/commands/` provides `/verify`, `/new-system`, `/protocol-sync`, `/wiki-sync`, and `/handoff`; `ParityContractTest` enforces `shared-protocol` ↔ `client-cpp` and `LuakSandbox` ↔ `docs/API_REFERENCE.md` parity; `smoke-test/wasm-smoke.mjs` tests the C++20 WASM build headlessly (`--viewports desktop,mobile`).
- **Game-project authoring tools (`tools/game-dev/`, `tools/morgana-ctl/playtest.mjs`)**: `.\new-game.bat` / `node tools/game-dev/cli.mjs create` scaffolds a no-code game project (`blank`, `rpg`, `mmorpg`, `roguelike`, `farming`, `roleplay`; `classic`/`terminal` UI) with `play.ps1`, `GAME_INDEX.md`, `playtests/smoke.json`, and full Gemini + Claude integration; `cli.mjs index <game> --write` refreshes `GAME_INDEX.md`; `cli.mjs check <game>` runs sub-second semantic checks; `PostToolUse` runs `validateGameEdit` for instant JSON/ID/Lua-capability feedback; `tools/morgana-ctl/playtest.mjs` runs declarative JSON playtest scenarios; `.agents/skills/game-authoring/SKILL.md` documents the end-to-end loop.

## Verification

- Unit and integration tests (using temporary git repos and linked worktrees): `node --test tools/agent-coord/test/coord.test.mjs`.
