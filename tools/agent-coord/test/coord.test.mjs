import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import {
  DEFAULT_TTL_SECONDS,
  classifySession,
  getCoordDir,
  isAgentCoordCommand,
  isMutatingGitCommand,
  normalizePath,
  readSession,
  resolveGitContext,
  writeSession,
} from '../lib/store.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PKG_ROOT = path.resolve(__dirname, '..');
const AGY_HOOK = path.join(PKG_ROOT, 'hook-antigravity.mjs');
const CLAUDE_HOOK = path.join(PKG_ROOT, 'hook-claude.mjs');
const CLI_PATH = path.join(PKG_ROOT, 'cli.mjs');

function makeTempRepo() {
  const base = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-coord-test-'));
  const repoDir = path.join(base, 'repo');
  fs.mkdirSync(repoDir);
  execFileSync('git', ['init', '-b', 'main'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['config', 'user.email', 'test@example.com'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['config', 'user.name', 'Test User'], { cwd: repoDir, stdio: 'ignore' });
  fs.writeFileSync(path.join(repoDir, 'README.md'), '# Test Repo\n', 'utf8');
  execFileSync('git', ['add', 'README.md'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['commit', '-m', 'Initial commit'], { cwd: repoDir, stdio: 'ignore' });
  return { base, repoDir };
}

function cleanupTemp(base) {
  try {
    fs.rmSync(base, { recursive: true, force: true });
  } catch {
    // Best-effort cleanup on Windows
  }
}

function runHook(scriptPath, payloadObj, cwd) {
  const input = typeof payloadObj === 'string' ? payloadObj : JSON.stringify(payloadObj);
  const out = execFileSync(process.execPath, [scriptPath], {
    cwd,
    input,
    encoding: 'utf8',
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  return JSON.parse(out.trim());
}

function runCli(args, cwd) {
  return execFileSync(process.execPath, [CLI_PATH, ...args], {
    cwd,
    encoding: 'utf8',
    stdio: ['ignore', 'pipe', 'pipe'],
  });
}

describe('agent-coord', () => {
  test('resolveGitContext resolves same gitCommonDir from main repo and linked worktree', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const wtDir = path.join(base, 'repo-wt');
      execFileSync('git', ['worktree', 'add', '-b', 'agent/wt', wtDir], { cwd: repoDir, stdio: 'ignore' });

      const mainCtx = resolveGitContext(repoDir);
      const wtCtx = resolveGitContext(wtDir);

      assert.ok(mainCtx);
      assert.ok(wtCtx);
      assert.equal(mainCtx.gitCommonDir, wtCtx.gitCommonDir);
      assert.equal(mainCtx.branch, 'main');
      assert.equal(wtCtx.branch, 'agent/wt');
      assert.notEqual(mainCtx.worktree, wtCtx.worktree);

      // Non-existent nested file still resolves via existing ancestor
      const nestedCtx = resolveGitContext(path.join(wtDir, 'new-dir', 'sub'));
      assert.equal(nestedCtx.worktree, wtCtx.worktree);
    } finally {
      cleanupTemp(base);
    }
  });

  test('command classification distinguishes mutating git, read-only git, and agent-coord cli', () => {
    assert.equal(isAgentCoordCommand('node tools/agent-coord/cli.mjs worktree create fix-ui'), true);
    assert.equal(isMutatingGitCommand('git status'), false);
    assert.equal(isMutatingGitCommand('git diff --stat'), false);
    assert.equal(isMutatingGitCommand('git log -n 5'), false);
    assert.equal(isMutatingGitCommand('git branch -a'), false);
    assert.equal(isMutatingGitCommand('git commit -m "wip"'), true);
    assert.equal(isMutatingGitCommand('git checkout -b foo'), true);
    assert.equal(isMutatingGitCommand('git -C repo add .'), true);
    assert.equal(isMutatingGitCommand('git status && git push origin main'), true);
  });

  test('Gemini active in main -> Claude warned at SessionStart/UserPromptSubmit, blocked in main, allowed in worktree', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      // Gemini starts session and edits README.md
      const agyStart = runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-1',
        cwd: repoDir,
        modelName: 'gemini-4-neon',
        lastUserInput: 'Refactor combat loop',
      }, repoDir);
      assert.deepEqual(agyStart, {});

      const agyEdit = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-1',
        cwd: repoDir,
        toolCall: {
          name: 'edit_file',
          args: { Path: path.join(repoDir, 'README.md') },
        },
      }, repoDir);
      assert.deepEqual(agyEdit, { decision: 'allow' });

      // Claude starts in the same repo
      const claudeStart = runHook(CLAUDE_HOOK, {
        hook_event_name: 'SessionStart',
        session_id: 'claude-1',
        cwd: repoDir,
      }, repoDir);
      assert.ok(claudeStart.hookSpecificOutput?.additionalContext?.includes('gemini'));
      assert.ok(claudeStart.hookSpecificOutput?.additionalContext?.includes('worktree create'));

      // Claude tries to Edit in main -> denied
      const claudeDeny = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-1',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.equal(claudeDeny.hookSpecificOutput?.permissionDecision, 'deny');
      assert.ok(claudeDeny.hookSpecificOutput?.permissionDecisionReason?.includes('worktree create'));

      // Claude runs agent-coord worktree create -> allowed by Bash PreToolUse
      const wtCmd = `node "${CLI_PATH}" worktree create claude-ui --session claude:claude-1 --agent claude`;
      const claudeAllowCoord = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-1',
        cwd: repoDir,
        tool_name: 'Bash',
        tool_input: { command: wtCmd },
      }, repoDir);
      assert.deepEqual(claudeAllowCoord, {});

      // Actually create the worktree via CLI
      const wtOut = runCli(['worktree', 'create', 'claude-ui', '--session', 'claude:claude-1', '--agent', 'claude'], repoDir);
      assert.ok(wtOut.includes('agent/claude-ui'));

      const newWtDir = path.join(base, 'repo-claude-ui');
      assert.ok(fs.existsSync(newWtDir));

      // Claude edits README.md inside the new worktree -> allowed, with overlap warning because Gemini touched README.md
      const claudeAllowWt = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-1',
        cwd: newWtDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(newWtDir, 'README.md') },
      }, newWtDir);
      assert.equal(claudeAllowWt.hookSpecificOutput?.permissionDecision, 'allow');
      assert.ok(claudeAllowWt.hookSpecificOutput?.additionalContext?.includes('README.md'));
    } finally {
      cleanupTemp(base);
    }
  });

  test('Reverse symmetry: Claude active in main -> Antigravity PreToolUse denies edit_file and mutating git, allows git status and worktree edit', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      runHook(CLAUDE_HOOK, {
        hook_event_name: 'SessionStart',
        session_id: 'claude-2',
        cwd: repoDir,
      }, repoDir);
      runHook(CLAUDE_HOOK, {
        hook_event_name: 'UserPromptSubmit',
        session_id: 'claude-2',
        cwd: repoDir,
        prompt: 'Add quest validation',
      }, repoDir);

      // Antigravity tries edit_file in main -> denied with strict protojson shape
      const agyDenyEdit = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-2',
        cwd: repoDir,
        toolCall: {
          name: 'edit_file',
          args: { Path: path.join(repoDir, 'README.md') },
        },
      }, repoDir);
      assert.equal(agyDenyEdit.decision, 'deny');
      assert.ok(agyDenyEdit.reason.includes('claude'));

      // Antigravity tries git commit -> denied
      const agyDenyGit = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-2',
        cwd: repoDir,
        toolCall: {
          name: 'run_command',
          args: { CommandLine: 'git commit -m "oops"' },
        },
      }, repoDir);
      assert.equal(agyDenyGit.decision, 'deny');

      // Antigravity runs git status -> allowed
      const agyAllowStatus = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-2',
        cwd: repoDir,
        toolCall: {
          name: 'run_command',
          args: { CommandLine: 'git status' },
        },
      }, repoDir);
      assert.deepEqual(agyAllowStatus, { decision: 'allow' });

      // Antigravity creates worktree and edits there -> allowed
      runCli(['worktree', 'create', 'gem-fix', '--session', 'agy:gem-2', '--agent', 'gemini'], repoDir);
      const gemWtDir = path.join(base, 'repo-gem-fix');
      const agyAllowWt = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-2',
        cwd: gemWtDir,
        toolCall: {
          name: 'edit_file',
          args: { Path: path.join(gemWtDir, 'README.md') },
        },
      }, gemWtDir);
      assert.deepEqual(agyAllowWt, { decision: 'allow' });
    } finally {
      cleanupTemp(base);
    }
  });

  test('Stop / SessionEnd: clean worktree releases lock, dirty worktree keeps idle-dirty lock', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-stop',
        cwd: repoDir,
      }, repoDir);

      // Make worktree dirty
      fs.writeFileSync(path.join(repoDir, 'README.md'), '# Modified\n', 'utf8');
      runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-stop',
        cwd: repoDir,
      }, repoDir);

      // Claude should still be blocked because Gemini's worktree is dirty
      const claudeBlocked = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-stop',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.equal(claudeBlocked.hookSpecificOutput?.permissionDecision, 'deny');

      // Clean worktree and Stop again -> status becomes done -> Claude unblocked
      execFileSync('git', ['checkout', '--', 'README.md'], { cwd: repoDir, stdio: 'ignore' });
      runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-stop',
        cwd: repoDir,
      }, repoDir);

      const claudeAllowed = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-stop',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.deepEqual(claudeAllowed, {});
    } finally {
      cleanupTemp(base);
    }
  });

  test('Stale TTL expiry does not block peers', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const ctx = resolveGitContext(repoDir);
      const coordDir = getCoordDir(ctx.gitCommonDir);
      const oldTime = new Date(Date.now() - (DEFAULT_TTL_SECONDS + 120) * 1000).toISOString();
      writeSession(coordDir, {
        sessionId: 'agy:stale-1',
        agent: 'gemini',
        worktree: ctx.worktree,
        branch: ctx.branch,
        status: 'active',
        dirty: false,
        forceOverride: false,
        task: 'Old abandoned task',
        claimedPaths: [],
        autoTrackedPaths: [],
        startedAt: oldTime,
        updatedAt: oldTime,
        ttlSeconds: DEFAULT_TTL_SECONDS,
      });

      const readBack = readSession(coordDir, 'agy:stale-1');
      assert.equal(classifySession(readBack), 'stale');

      const claudeAllowed = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-fresh',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.deepEqual(claudeAllowed, {});
    } finally {
      cleanupTemp(base);
    }
  });

  test('Inter-agent notes are delivered once on UserPromptSubmit and not repeated', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-note',
        cwd: repoDir,
      }, repoDir);
      runCli(['note', '--to', 'claude', '--kind', 'handoff', '--agent', 'gemini', 'Protocol v2 is ready'], repoDir);

      // First prompt receives the note
      const turn1 = runHook(CLAUDE_HOOK, {
        hook_event_name: 'UserPromptSubmit',
        session_id: 'claude-note',
        cwd: repoDir,
        prompt: 'Check status',
      }, repoDir);
      assert.ok(turn1.hookSpecificOutput?.additionalContext?.includes('Protocol v2 is ready'));

      // Second prompt with no state change does not repeat the same note
      const turn2 = runHook(CLAUDE_HOOK, {
        hook_event_name: 'UserPromptSubmit',
        session_id: 'claude-note',
        cwd: repoDir,
        prompt: 'Continue',
      }, repoDir);
      assert.deepEqual(turn2, {});
    } finally {
      cleanupTemp(base);
    }
  });

  test('CLI commands: status --json, claim --force, worktree list/finish --remove, prune', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-cli',
        cwd: repoDir,
      }, repoDir);

      // Force claim allows Claude to share main worktree
      runCli(['claim', '--force', '--session', 'claude:force-1', '--agent', 'claude', '--task', 'Pair edit'], repoDir);
      const claudeAllowed = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'force-1',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.deepEqual(claudeAllowed, {});

      // Worktree create, list, finish --remove
      runCli(['worktree', 'create', 'temp-wt', '--session', 'claude:wt-clean', '--agent', 'claude'], repoDir);
      const listOut = runCli(['worktree', 'list'], repoDir);
      assert.ok(listOut.includes('agent/temp-wt'));

      const finishOut = runCli(['worktree', 'finish', 'temp-wt', '--remove'], repoDir);
      assert.ok(finishOut.includes('Removed clean worktree'));

      const statusJson = JSON.parse(runCli(['status', '--json'], repoDir));
      assert.equal(normalizePath(statusJson.worktree), normalizePath(repoDir));
      assert.ok(Array.isArray(statusJson.sessions));

      const pruneOut = runCli(['prune', '--all-stale'], repoDir);
      assert.ok(pruneOut.includes('Pruned'));
    } finally {
      cleanupTemp(base);
    }
  });

  test('Both hooks fail open on malformed stdin JSON', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const agyRes = runHook(AGY_HOOK, '{not valid json', repoDir);
      assert.deepEqual(agyRes, {});

      const claudeRes = runHook(CLAUDE_HOOK, '{not valid json', repoDir);
      assert.deepEqual(claudeRes, {});
    } finally {
      cleanupTemp(base);
    }
  });
});
