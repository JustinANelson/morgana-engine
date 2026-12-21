# agent-coord: Automatic Multi-LLM Coordination

Zero-dependency Node.js (>= 18) coordination layer and MCP server shared automatically by **Antigravity (Gemini)** and **Claude Code (Claude)**.

## How It Works Automatically

Both agents run lifecycle hooks that share state in `<git-common-dir>/agent-coord/` (e.g., `.git/agent-coord/` — shared across all linked git worktrees and never tracked by git):

- **Antigravity (Gemini)** via `.agents/hooks.json` -> `tools/agent-coord/hook-antigravity.mjs` (`SessionStart`, `PreInvocation`, `PreToolUse`, `PostToolUse`, `Stop`)
- **Claude Code (Claude)** via `.claude/settings.json` -> `tools/agent-coord/hook-claude.mjs` (`SessionStart`, `UserPromptSubmit`, `PreToolUse`, `PostToolUse`, `Stop`, `SessionEnd`)

When one agent is active (or stopped with uncommitted changes) in a worktree and the user starts the other agent:

1. **Automatic Awareness**: On `SessionStart` and prompt submission (`PreInvocation` / `UserPromptSubmit`), the incoming agent automatically receives a system/context notice listing active peers, their worktree/branch, task summary, touched files, and any unread inter-agent notes.
2. **Collision Prevention**: On `PreToolUse` (`edit_file`/`write_file`/`Edit`/`Write`/`MultiEdit` or mutating `git` commands in `run_command`/`Bash`), if another blocking peer owns the same worktree, the edit/git command is **denied** with guidance to ask the user first (release a finished peer, share the worktree with `--force`, or approve creating a sibling worktree).
3. **Guardrails**:
   - **Off-Main Confirmation Guard**: `PreToolUse` asks before working outside `main` — creating a worktree (`agent-coord worktree create` or `git worktree add`), branching/switching off `main` (`git checkout -b/-B`, `git switch -c/-C`, or non-`main` target), or editing in a linked worktree / non-`main` branch. Claude Code receives `permissionDecision: 'ask'`; Antigravity receives `decision: 'deny'` so it asks the user first. After user approval, record consent for the current session with `node tools/agent-coord/cli.mjs allow-off-main --session <id>`.
   - **Source-File Size Guard**: `PostToolUse` warns immediately when an edit pushes a source file past the limits or frozen baseline in `config/source-size-limits.json` (800 lines / 40 KB LF-normalized UTF-8; also enforced by `:dev-tools:test` `SourceFileSizeTest`).
   - **Private-Game Leak Guard**: `PreToolUse` denies `git add` / `git commit` if any private game files (`games/trevana-realms/`, `Trevana*`, `Trevena*`, `Fragment*`, etc.) are staged or targeted.
   - **Protocol-Boundary Alerts**: Editing `shared-protocol/` triggers a `PostToolUse` reminder to mirror changes in `client-cpp/src/protocol/` and run `ctest`; cross-worktree protocol edits emit a high-priority warning.
4. **Automatic Release**: On `Stop` / `SessionEnd`, if the worktree is clean and has no manual path claims, the session is marked `done` so peers can immediately use that worktree again. If dirty, it enters `idle-dirty` for a 15-minute grace period (`MORGANA_COORD_IDLE_GRACE_SEC`).
5. **Fail-Open**: Both hooks catch all unexpected errors and fail open so a hook error never bricks an agent.

## CLI Reference

```powershell
# Inspect active sessions, worktrees, and recent notes
node tools/agent-coord/cli.mjs status
node tools/agent-coord/cli.mjs status --json

# Get deterministic non-conflicting server ports for the current worktree
node tools/agent-coord/cli.mjs ports
node tools/agent-coord/cli.mjs ports --json

# Create an isolated sibling worktree on branch agent/<slug> and bind your session to it
node tools/agent-coord/cli.mjs worktree create fix-hud --task "Fix HUD overlap"

# List all git worktrees with their owning sessions and clean/dirty state
node tools/agent-coord/cli.mjs worktree list

# Safely merge a clean worktree branch back into main (using merge.lock.json)
node tools/agent-coord/cli.mjs worktree merge fix-hud --remove

# Check or remove a finished worktree without merging
node tools/agent-coord/cli.mjs worktree finish fix-hud
node tools/agent-coord/cli.mjs worktree finish fix-hud --remove

# Leave a note or handoff message for the other agent
node tools/agent-coord/cli.mjs note --to claude --kind handoff "Server packet v2 merged; ready for client-cpp"
node tools/agent-coord/cli.mjs inbox

# Explicitly claim or force-share a worktree (use --force only when intentionally pairing in one tree)
node tools/agent-coord/cli.mjs claim --task "Pair debugging" --force
# Allow the current session to work outside main (after user approval)
node tools/agent-coord/cli.mjs allow-off-main --session <id>
node tools/agent-coord/cli.mjs release

# Prune old done/stale sessions
node tools/agent-coord/cli.mjs prune --all-stale

# Link a standalone or private game folder to Morgana Engine rules and hooks
node tools/agent-coord/cli.mjs link-game path/to/my-game
```

## MCP Server

Both `.mcp.json` (Claude Code) and `.agents/mcp_config.json` (Antigravity) register `tools/agent-coord/mcp.mjs` alongside `tools/morgana-ctl/mcp.mjs`, exposing `coord_status`, `coord_ports`, `coord_claim`, `coord_release`, `coord_note`, `coord_inbox`, `coord_worktree_list`, `coord_worktree_create`, and `coord_worktree_finish`.

## Tests

```powershell
node --test tools/agent-coord/test/coord.test.mjs
```
