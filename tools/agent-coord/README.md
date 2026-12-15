# agent-coord: Automatic Multi-LLM Coordination

Zero-dependency Node.js (>= 18) coordination layer shared automatically by **Antigravity (Gemini)** and **Claude Code (Claude)**.

## How It Works Automatically

Both agents run lifecycle hooks that share state in `<git-common-dir>/agent-coord/` (e.g., `.git/agent-coord/` — shared across all linked git worktrees and never tracked by git):

- **Antigravity (Gemini)** via `.agents/hooks.json` -> `tools/agent-coord/hook-antigravity.mjs` (`SessionStart`, `PreInvocation`, `PreToolUse`, `Stop`)
- **Claude Code (Claude)** via `.claude/settings.json` -> `tools/agent-coord/hook-claude.mjs` (`SessionStart`, `UserPromptSubmit`, `PreToolUse`, `Stop`, `SessionEnd`)

When one agent is active (or stopped with uncommitted changes) in a worktree and the user starts the other agent:

1. **Automatic Awareness**: On `SessionStart` and prompt submission (`PreInvocation` / `UserPromptSubmit`), the incoming agent automatically receives a system/context notice listing active peers, their worktree/branch, task summary, touched files, and any unread inter-agent notes.
2. **Collision Prevention**: On `PreToolUse` (`edit_file`/`write_file`/`Edit`/`Write`/`MultiEdit` or mutating `git` commands in `run_command`/`Bash`), if another blocking peer owns the same worktree, the edit/git command is **denied** with the exact command to spin up an isolated sibling worktree.
3. **Automatic Release**: On `Stop` / `SessionEnd`, if the worktree is clean and has no manual path claims, the session is marked `done` so peers can immediately use that worktree again. If dirty, it enters `idle-dirty` for a 15-minute grace period (`MORGANA_COORD_IDLE_GRACE_SEC`).
4. **Fail-Open**: Both hooks catch all unexpected errors and fail open so a hook error never bricks an agent.

## CLI Reference

```powershell
# Inspect active sessions, worktrees, and recent notes
node tools/agent-coord/cli.mjs status
node tools/agent-coord/cli.mjs status --json

# Create an isolated sibling worktree on branch agent/<slug> and bind your session to it
node tools/agent-coord/cli.mjs worktree create fix-hud --task "Fix HUD overlap"

# List all git worktrees with their owning sessions and clean/dirty state
node tools/agent-coord/cli.mjs worktree list

# Check or remove a finished worktree
node tools/agent-coord/cli.mjs worktree finish fix-hud
node tools/agent-coord/cli.mjs worktree finish fix-hud --remove

# Leave a note or handoff message for the other agent
node tools/agent-coord/cli.mjs note --to claude --kind handoff "Server packet v2 merged; ready for client-cpp"
node tools/agent-coord/cli.mjs inbox

# Explicitly claim or force-share a worktree (use --force only when intentionally pairing in one tree)
node tools/agent-coord/cli.mjs claim --task "Pair debugging" --force
node tools/agent-coord/cli.mjs release

# Prune old done/stale sessions
node tools/agent-coord/cli.mjs prune --all-stale
```

## Tests

```powershell
node --test tools/agent-coord/test/coord.test.mjs
```
