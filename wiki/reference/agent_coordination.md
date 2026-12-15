---
type: Concept
title: "Multi-LLM Agent Coordination"
description: "Automatic session discovery, same-worktree collision prevention, isolated git worktrees, and inter-agent notes shared by Antigravity (Gemini) and Claude Code."
tags: [tooling, workflow, multi-llm, git]
code: ["tools/agent-coord/lib/store.mjs", "tools/agent-coord/lib/git.mjs", "tools/agent-coord/cli.mjs", "tools/agent-coord/hook-antigravity.mjs", "tools/agent-coord/hook-claude.mjs", ".agents/hooks.json", ".claude/settings.json"]
symbols: ["resolveGitContext", "checkConflict", "classifySession", "createWorktree", "isMutatingGitCommand", "formatPeerContext"]
generated: { by: antigravity/gemini-4-neon, at: 2026-12-15T22:35:00Z }
stale_after: 2027-06-15T00:00:00Z
---

# Multi-LLM Agent Coordination

Morgana Engine supports concurrent development by **Antigravity (Gemini)** and **Claude Code (Claude)** without manual setup or shared-working-tree collisions.

## Architecture

1. **Shared State in Git Common Dir**: All coordination state lives in `<git-common-dir>/agent-coord/` (`.git/agent-coord/`), resolved via pure filesystem traversal in `resolveGitContext`. Because every linked git worktree shares `<git-common-dir>`, both agents see the same registry while `git status` and `git add -A` remain completely unaffected.
2. **Atomic Per-Session Files**: Each session writes `<git-common-dir>/agent-coord/sessions/<safe-session-id>.json` via temp-file + rename (`writeSession`). Inter-agent notes append to `messages.jsonl`.
3. **Symmetric Lifecycle Hooks**:
   - **Antigravity (Gemini)** runs `tools/agent-coord/hook-antigravity.mjs` from `.agents/hooks.json` on `SessionStart`, `PreInvocation`, `PreToolUse`, and `Stop`.
   - **Claude Code (Claude)** runs `tools/agent-coord/hook-claude.mjs` from `.claude/settings.json` on `SessionStart`, `UserPromptSubmit`, `PreToolUse`, `Stop`, and `SessionEnd`.
4. **Fast Pure-FS `PreToolUse` Guard**: `PreToolUse` never spawns `git.exe`. It reads session JSON files directly, records edited paths in `autoTrackedPaths`, blocks same-worktree edits or mutating `git` commands when a peer is `active` or `idle-dirty`, and emits non-blocking overlap warnings if two agents in different worktrees touch the same relative file.
5. **Fail-Open**: Both hooks catch unexpected errors and malformed `stdin` and return allow/`{}` so hook failures never block an agent.

## Workflow

- **Automatic detection**: When Gemini is working in `main` and Claude is started (or vice versa), Claude's `SessionStart` and `UserPromptSubmit` receive the peer notice and `PreToolUse` denies edits in `main` with the exact `worktree create` command.
- **Worktree isolation**: Running `node tools/agent-coord/cli.mjs worktree create <slug>` creates a sibling directory (`../Morgana Engine-<slug>`) on branch `agent/<slug>` and binds the session to it.
- **Handoff & cleanup**: Agents can exchange notes via `cli.mjs note --to <gemini|claude|all> "..."`. On `Stop` / `SessionEnd`, a clean worktree with no manual claims automatically marks the session `done`, releasing the lock.

## Verification

- Unit and integration tests (using temporary git repos and linked worktrees): `node --test tools/agent-coord/test/coord.test.mjs`.
