---
name: multi-llm-coordination
description: Automatic coordination and worktree isolation between Gemini (Antigravity) and Claude (Claude Code) when working concurrently in Morgana Engine.
---

# Multi-LLM Coordination Skill

Morgana Engine runs automatic coordination hooks for both Antigravity (`.agents/hooks.json`) and Claude Code (`.claude/settings.json`) backed by `tools/agent-coord/`.

## When You See a Coordination Notice or Lock

1. **Check status** if you need full details:
   ```powershell
   node tools/agent-coord/cli.mjs status
   ```
2. **Isolate into a sibling worktree** whenever a peer is active in the current worktree:
   ```powershell
   node tools/agent-coord/cli.mjs worktree create <short-slug> --task "<brief task>"
   ```
   This creates `../Morgana Engine-<short-slug>` on branch `agent/<short-slug>` and binds your session to it. Perform all file edits and `git` commands inside that new directory.
3. **Leave handoff notes** when your work touches shared boundaries (e.g. `shared-protocol`, `client-cpp/src/protocol`, `game.json`):
   ```powershell
   node tools/agent-coord/cli.mjs note --to all --kind handoff "<what changed and what to watch for>"
   ```
4. **Finish cleanly** when done:
   - Commit and push your branch (or merge into `main` if `main` has no active peer).
   - Remove the temporary worktree once clean:
     ```powershell
     node tools/agent-coord/cli.mjs worktree finish <short-slug> --remove
     ```
5. **Never bypass without user intent**: Only use `claim --force` if the user explicitly asks both agents to edit the same working tree simultaneously.
