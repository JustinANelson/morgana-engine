import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import {
  DEFAULT_TTL_SECONDS,
  allocateWorktreePorts,
  classifySession,
  getCoordDir,
  isAgentCoordCommand,
  isLeaveMainBranchCommand,
  isMutatingGitCommand,
  isWorktreeCreateCommand,
  normalizePath,
  readSession,
  resolveGitContext,
  writeSession,
} from '../lib/store.mjs';
import { handle as handleMcp } from '../mcp.mjs';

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

      // Claude runs agent-coord worktree create before approval -> asks first
      const wtCmd = `node "${CLI_PATH}" worktree create claude-ui --session claude:claude-1 --agent claude`;
      const claudeAskCoord = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-1',
        cwd: repoDir,
        tool_name: 'Bash',
        tool_input: { command: wtCmd },
      }, repoDir);
      assert.equal(claudeAskCoord.hookSpecificOutput?.permissionDecision, 'ask');
      assert.ok(claudeAskCoord.hookSpecificOutput?.permissionDecisionReason?.includes('allow-off-main'));

      // allow-off-main itself passes freely through Bash PreToolUse
      const allowCmd = `node "${CLI_PATH}" allow-off-main --session claude:claude-1`;
      const claudeAllowCmd = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-1',
        cwd: repoDir,
        tool_name: 'Bash',
        tool_input: { command: allowCmd },
      }, repoDir);
      assert.deepEqual(claudeAllowCmd, {});

      // Actually record user approval via CLI, then worktree create passes Bash PreToolUse
      runCli(['allow-off-main', '--session', 'claude:claude-1'], repoDir);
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

      // Antigravity creates worktree and tries to edit there before approval -> denied by off-main guard
      runCli(['worktree', 'create', 'gem-fix', '--session', 'agy:gem-2', '--agent', 'gemini'], repoDir);
      const gemWtDir = path.join(base, 'repo-gem-fix');
      const agyAskWt = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-2',
        cwd: gemWtDir,
        toolCall: {
          name: 'edit_file',
          args: { Path: path.join(gemWtDir, 'README.md') },
        },
      }, gemWtDir);
      assert.equal(agyAskWt.decision, 'deny');
      assert.ok(agyAskWt.reason.includes('allow-off-main'));

      // After user approves off-main work -> editing in worktree is allowed
      runCli(['allow-off-main', '--session', 'agy:gem-2'], repoDir);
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

  test('allocateWorktreePorts assigns slot 0 to main and offset slots to linked worktrees', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      runCli(['worktree', 'create', 'ports-wt', '--session', 'claude:p1', '--agent', 'claude'], repoDir);
      const wtDir = path.join(base, 'repo-ports-wt');

      const mainPorts = JSON.parse(runCli(['ports', '--json'], repoDir));
      const wtPorts = JSON.parse(runCli(['ports', '--json'], wtDir));

      assert.equal(mainPorts.slot, 0);
      assert.equal(mainPorts.wsPort, 7002);
      assert.equal(mainPorts.adminPort, 7003);

      assert.equal(wtPorts.slot, 1);
      assert.equal(wtPorts.wsPort, 7102);
      assert.equal(wtPorts.adminPort, 7103);

      const fallback = allocateWorktreePorts('c:/some/other/dir', [{ path: repoDir }]);
      assert.ok(fallback.slot >= 1);
    } finally {
      cleanupTemp(base);
    }
  });

  test('worktree merge serializes clean merges into main and refuses when main has active peer', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      // Gemini starts in main
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-merge',
        cwd: repoDir,
      }, repoDir);

      // Claude creates worktree and commits a change
      runCli(['worktree', 'create', 'feat-x', '--session', 'claude:m1', '--agent', 'claude'], repoDir);
      const wtDir = path.join(base, 'repo-feat-x');
      fs.writeFileSync(path.join(wtDir, 'feature.txt'), 'hello\n', 'utf8');
      execFileSync('git', ['add', 'feature.txt'], { cwd: wtDir, stdio: 'ignore' });
      execFileSync('git', ['commit', '-m', 'Add feature.txt'], { cwd: wtDir, stdio: 'ignore' });

      // While Gemini is active in main, merge is refused
      assert.throws(() => {
        runCli(['worktree', 'merge', 'feat-x', '--session', 'claude:m1'], wtDir);
      });

      // Gemini stops cleanly -> merge succeeds and removes worktree
      runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-merge',
        cwd: repoDir,
      }, repoDir);

      const mergeOut = runCli(['worktree', 'merge', 'feat-x', '--remove', '--session', 'claude:m1'], repoDir);
      assert.ok(mergeOut.includes('Merged agent/feat-x into main'));
      assert.ok(fs.existsSync(path.join(repoDir, 'feature.txt')));
      assert.equal(fs.existsSync(wtDir), false);
    } finally {
      cleanupTemp(base);
    }
  });

  test('Protocol-boundary cross-worktree alert and PostToolUse mirror reminder', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      // Gemini active in main
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-proto',
        cwd: repoDir,
      }, repoDir);

      // Claude in linked worktree edits shared-protocol/Packets.kt (approved off-main)
      runCli(['worktree', 'create', 'proto-wt', '--session', 'claude:proto', '--agent', 'claude'], repoDir);
      runCli(['allow-off-main', '--session', 'claude:proto'], repoDir);
      const wtDir = path.join(base, 'repo-proto-wt');
      const protoFile = path.join(wtDir, 'shared-protocol', 'Packets.kt');
      fs.mkdirSync(path.dirname(protoFile), { recursive: true });
      fs.writeFileSync(protoFile, 'package com.morgana.protocol\n', 'utf8');

      const claudePre = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'proto',
        cwd: wtDir,
        tool_name: 'Edit',
        tool_input: { file_path: protoFile },
      }, wtDir);
      assert.equal(claudePre.hookSpecificOutput?.permissionDecision, 'allow');
      assert.ok(claudePre.hookSpecificOutput?.additionalContext?.includes('PROTOCOL BOUNDARY'));

      const claudePost = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PostToolUse',
        session_id: 'proto',
        cwd: wtDir,
        tool_name: 'Edit',
        tool_input: { file_path: protoFile },
      }, wtDir);
      assert.ok(claudePost.hookSpecificOutput?.additionalContext?.includes('client-cpp/src/protocol/'));

      // Antigravity PostToolUse queues reminder for next PreInvocation
      const mainProtoFile = path.join(repoDir, 'shared-protocol', 'Packets.kt');
      const agyPost = runHook(AGY_HOOK, {
        hookEventName: 'PostToolUse',
        conversationId: 'gem-proto',
        cwd: repoDir,
        toolCall: { name: 'edit_file', args: { Path: mainProtoFile } },
      }, repoDir);
      assert.deepEqual(agyPost, {});

      const agyPreInv = runHook(AGY_HOOK, {
        hookEventName: 'PreInvocation',
        conversationId: 'gem-proto',
        cwd: repoDir,
        invocationNum: 1,
      }, repoDir);
      assert.ok(agyPreInv.injectSteps?.[0]?.systemMessage?.systemMessage?.includes('client-cpp/src/protocol/'));
    } finally {
      cleanupTemp(base);
    }
  });

  test('Private-game staging guard blocks git add/commit of Trevana files and allows normal files', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const privFile = path.join(repoDir, 'TrevanaSecretTest.kt');
      fs.writeFileSync(privFile, '// private\n', 'utf8');

      // Claude Bash `git add TrevanaSecretTest.kt` -> denied
      const denyAdd = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-priv',
        cwd: repoDir,
        tool_name: 'Bash',
        tool_input: { command: 'git add TrevanaSecretTest.kt' },
      }, repoDir);
      assert.equal(denyAdd.hookSpecificOutput?.permissionDecision, 'deny');
      assert.ok(denyAdd.hookSpecificOutput?.permissionDecisionReason?.includes('Private-game leak guard'));

      // Antigravity run_command `git add -A` when TrevanaSecretTest.kt is untracked -> denied
      const agyDenyAll = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-priv',
        cwd: repoDir,
        toolCall: { name: 'run_command', args: { CommandLine: 'git add -A' } },
      }, repoDir);
      assert.equal(agyDenyAll.decision, 'deny');
      assert.ok(agyDenyAll.reason.includes('TrevanaSecretTest.kt'));

      // Remove private file and end Gemini session; normal commit allowed
      fs.unlinkSync(privFile);
      runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-priv',
        cwd: repoDir,
      }, repoDir);
      const allowNormal = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-priv',
        cwd: repoDir,
        tool_name: 'Bash',
        tool_input: { command: 'git add README.md' },
      }, repoDir);
      assert.deepEqual(allowNormal, {});
    } finally {
      cleanupTemp(base);
    }
  });

  test('MCP server handles initialize, tools/list, coord_status, and coord_ports', async () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const initRes = await handleMcp({ id: 1, method: 'initialize', params: { protocolVersion: '2025-06-18' } });
      assert.equal(initRes.result.serverInfo.name, 'agent-coord');

      const listRes = await handleMcp({ id: 2, method: 'tools/list' });
      const names = listRes.result.tools.map((t) => t.name);
      assert.ok(names.includes('coord_status'));
      assert.ok(names.includes('coord_ports'));

      const portsRes = await handleMcp({
        id: 3,
        method: 'tools/call',
        params: { name: 'coord_ports', arguments: { cwd: repoDir } },
      });
      assert.equal(portsRes.result.isError, false);
      const parsed = JSON.parse(portsRes.result.content[0].text);
      assert.equal(parsed.wsPort, 7002);

      const handoffRes = await handleMcp({
        id: 4,
        method: 'tools/call',
        params: {
          name: 'coord_handoff',
          arguments: { cwd: repoDir, to: 'claude', from: 'gemini', next: 'Run ctest', status: 'Gradle passed' },
        },
      });
      assert.equal(handoffRes.result.isError, false);
      const handoffMsg = JSON.parse(handoffRes.result.content[0].text);
      assert.equal(handoffMsg.kind, 'handoff');
      assert.ok(handoffMsg.text.includes('next="Run ctest"'));
      assert.ok(handoffMsg.text.includes('status="Gradle passed"'));

      // CLI handoff includes diff stat when file is modified
      fs.writeFileSync(path.join(repoDir, 'README.md'), '# Updated\n', 'utf8');
      const cliOut = runCli(['handoff', '--to', 'gemini', '--agent', 'claude', '--next', 'Commit changes'], repoDir);
      assert.ok(cliOut.includes('README.md'));
      assert.ok(cliOut.includes('next="Commit changes"'));
    } finally {
      cleanupTemp(base);
    }
  });

  test('Stop commit guard blocks uncommitted engine edits one-shot and allows when clean or games-only', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      // Turn repo into a Morgana Engine-shaped root
      fs.mkdirSync(path.join(repoDir, 'core-domain', 'src'), { recursive: true });
      fs.mkdirSync(path.join(repoDir, 'server-app', 'src'), { recursive: true });
      fs.mkdirSync(path.join(repoDir, 'games', 'blank'), { recursive: true });
      fs.writeFileSync(path.join(repoDir, 'AGENTS.md'), '# Root\n', 'utf8');
      execFileSync('git', ['add', '-A'], { cwd: repoDir, stdio: 'ignore' });
      execFileSync('git', ['commit', '-m', 'Add engine layout'], { cwd: repoDir, stdio: 'ignore' });

      // 1. Antigravity edits core-domain/src/Foo.kt and leaves it uncommitted
      const engineFile = path.join(repoDir, 'core-domain', 'src', 'Foo.kt');
      fs.writeFileSync(engineFile, 'class Foo\n', 'utf8');
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-guard',
        cwd: repoDir,
      }, repoDir);
      runHook(AGY_HOOK, {
        hookEventName: 'PostToolUse',
        conversationId: 'gem-guard',
        cwd: repoDir,
        toolCall: { name: 'write_file', args: { Path: engineFile } },
      }, repoDir);

      // First Stop -> blocked ('continue') with engine-commit-guard
      const agyStop1 = runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-guard',
        cwd: repoDir,
        terminationReason: 'NO_TOOL_CALL',
        continuationActive: false,
      }, repoDir);
      assert.equal(agyStop1.decision, 'continue');
      assert.ok(agyStop1.reason.includes('engine-commit-guard'));

      // Second Stop (continuationActive: true) -> allowed so it never loops
      const agyStop2 = runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-guard',
        cwd: repoDir,
        terminationReason: 'NO_TOOL_CALL',
        continuationActive: true,
      }, repoDir);
      assert.equal(agyStop2.decision, 'allow');

      // Commit the engine file -> Stop allows
      execFileSync('git', ['add', '-A'], { cwd: repoDir, stdio: 'ignore' });
      execFileSync('git', ['commit', '-m', 'Add Foo.kt'], { cwd: repoDir, stdio: 'ignore' });
      const agyStopClean = runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-guard',
        cwd: repoDir,
      }, repoDir);
      assert.equal(agyStopClean.decision, 'allow');

      // 2. Claude edits core-domain/src/Bar.kt and leaves it uncommitted
      const engineFile2 = path.join(repoDir, 'core-domain', 'src', 'Bar.kt');
      fs.writeFileSync(engineFile2, 'class Bar\n', 'utf8');
      runHook(CLAUDE_HOOK, {
        hook_event_name: 'SessionStart',
        session_id: 'claude-guard',
        cwd: repoDir,
      }, repoDir);
      runHook(CLAUDE_HOOK, {
        hook_event_name: 'PostToolUse',
        session_id: 'claude-guard',
        cwd: repoDir,
        tool_name: 'Write',
        tool_input: { file_path: engineFile2 },
      }, repoDir);

      const claudeStop1 = runHook(CLAUDE_HOOK, {
        hook_event_name: 'Stop',
        session_id: 'claude-guard',
        cwd: repoDir,
        stop_hook_active: false,
      }, repoDir);
      assert.equal(claudeStop1.decision, 'block');
      assert.ok(claudeStop1.reason.includes('engine-commit-guard'));

      const claudeStop2 = runHook(CLAUDE_HOOK, {
        hook_event_name: 'Stop',
        session_id: 'claude-guard',
        cwd: repoDir,
        stop_hook_active: true,
      }, repoDir);
      assert.deepEqual(claudeStop2, {});
    } finally {
      cleanupTemp(base);
    }
  });

  test('Cross-workspace edit from a game folder injects Morgana Engine rules and triggers Stop guard', () => {
    const { base: engineBase, repoDir: engineDir } = makeTempRepo();
    const { base: gameBase, repoDir: gameDir } = makeTempRepo();
    try {
      // Setup Morgana Engine repo
      fs.mkdirSync(path.join(engineDir, 'core-domain', 'src'), { recursive: true });
      fs.mkdirSync(path.join(engineDir, 'server-app', 'src'), { recursive: true });
      fs.writeFileSync(path.join(engineDir, 'AGENTS.md'), '# Engine Root\n', 'utf8');
      execFileSync('git', ['add', '-A'], { cwd: engineDir, stdio: 'ignore' });
      execFileSync('git', ['commit', '-m', 'Engine layout'], { cwd: engineDir, stdio: 'ignore' });

      // Claude opened in gameDir edits a file inside engineDir
      runHook(CLAUDE_HOOK, {
        hook_event_name: 'SessionStart',
        session_id: 'claude-ext',
        cwd: gameDir,
      }, gameDir);

      const engineFile = path.join(engineDir, 'server-app', 'src', 'Fix.kt');
      fs.writeFileSync(engineFile, 'class Fix\n', 'utf8');
      const postRes = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PostToolUse',
        session_id: 'claude-ext',
        cwd: gameDir,
        tool_name: 'Write',
        tool_input: { file_path: engineFile },
      }, gameDir);
      assert.ok(postRes.hookSpecificOutput?.additionalContext?.includes('[morgana-engine-rules]'));
      assert.ok(postRes.hookSpecificOutput?.additionalContext?.includes('Mandate #8'));

      // Antigravity opened in gameDir edits engineDir -> queues rules for next PreInvocation
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-ext',
        cwd: gameDir,
      }, gameDir);
      runHook(AGY_HOOK, {
        hookEventName: 'PostToolUse',
        conversationId: 'gem-ext',
        cwd: gameDir,
        toolCall: { name: 'write_file', args: { Path: engineFile } },
      }, gameDir);
      const preInv = runHook(AGY_HOOK, {
        hookEventName: 'PreInvocation',
        conversationId: 'gem-ext',
        cwd: gameDir,
        invocationNum: 1,
      }, gameDir);
      assert.ok(preInv.injectSteps?.[0]?.systemMessage?.systemMessage?.includes('[morgana-engine-rules]'));
    } finally {
      cleanupTemp(engineBase);
      cleanupTemp(gameBase);
    }
  });

  test('cli.mjs link-game wires AGENTS.md, CLAUDE.md, GEMINI.md, and hooks idempotently', () => {
    const { base: engineBase, repoDir: engineDir } = makeTempRepo();
    const gameDir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-game-link-'));
    try {
      fs.mkdirSync(path.join(engineDir, 'core-domain'), { recursive: true });
      fs.mkdirSync(path.join(engineDir, 'server-app'), { recursive: true });
      fs.writeFileSync(path.join(engineDir, 'AGENTS.md'), '# Engine\n', 'utf8');

      // Pre-existing AGENTS.md and .claude/settings.json should be preserved
      fs.writeFileSync(path.join(gameDir, 'AGENTS.md'), '# My Custom Game Rules\n', 'utf8');
      fs.mkdirSync(path.join(gameDir, '.claude'), { recursive: true });
      fs.writeFileSync(path.join(gameDir, '.claude', 'settings.json'), JSON.stringify({ customKey: 42 }), 'utf8');

      runCli(['link-game', gameDir, '--engine', engineDir], engineDir);
      // Run twice to verify idempotency
      runCli(['link-game', gameDir, '--engine', engineDir], engineDir);

      const agentsContent = fs.readFileSync(path.join(gameDir, 'AGENTS.md'), 'utf8');
      assert.ok(agentsContent.includes('# My Custom Game Rules'));
      assert.ok(agentsContent.includes('<!-- morgana-engine-link -->'));
      assert.equal(agentsContent.split('<!-- morgana-engine-link -->').length - 1, 1);

      assert.equal(fs.readFileSync(path.join(gameDir, 'CLAUDE.md'), 'utf8').trim(), '@AGENTS.md');
      assert.equal(fs.readFileSync(path.join(gameDir, 'GEMINI.md'), 'utf8').trim(), '@AGENTS.md');

      const agyHooks = JSON.parse(fs.readFileSync(path.join(gameDir, '.agents', 'hooks.json'), 'utf8'));
      assert.ok(agyHooks['agent-coord']?.Stop?.[0]?.command?.includes('hook-antigravity.mjs'));

      const claudeSettings = JSON.parse(fs.readFileSync(path.join(gameDir, '.claude', 'settings.json'), 'utf8'));
      assert.equal(claudeSettings.customKey, 42);
      assert.equal(claudeSettings.hooks.Stop.length, 1);
      assert.ok(claudeSettings.hooks.Stop[0].hooks[0].command.includes('hook-claude.mjs'));
    } finally {
      cleanupTemp(engineBase);
      cleanupTemp(gameDir);
    }
  });

  test('Off-main guard asks before creating worktrees, branching off main, or editing non-main branches', () => {
    // Command classification checks
    assert.equal(isWorktreeCreateCommand('node tools/agent-coord/cli.mjs worktree create fix-ui'), true);
    assert.equal(isWorktreeCreateCommand(`node "${CLI_PATH}" worktree create fix-ui`), true);
    assert.equal(isWorktreeCreateCommand('git worktree add -b feat ../repo-feat'), true);
    assert.equal(isWorktreeCreateCommand('git -C repo worktree add ../repo-feat'), true);
    assert.equal(isWorktreeCreateCommand('git worktree list'), false);
    assert.equal(isWorktreeCreateCommand('node tools/agent-coord/cli.mjs allow-off-main --session claude:1'), false);
    assert.equal(isWorktreeCreateCommand('echo "git worktree add"'), false);

    assert.equal(isLeaveMainBranchCommand('git checkout -b feat'), true);
    assert.equal(isLeaveMainBranchCommand('git checkout -B feat'), true);
    assert.equal(isLeaveMainBranchCommand('git switch -c feat'), true);
    assert.equal(isLeaveMainBranchCommand('git switch -C feat'), true);
    assert.equal(isLeaveMainBranchCommand('git switch feat'), true);
    assert.equal(isLeaveMainBranchCommand('git checkout feat'), true);
    assert.equal(isLeaveMainBranchCommand('git status && git checkout -b feat'), true);
    assert.equal(isLeaveMainBranchCommand('git checkout main'), false);
    assert.equal(isLeaveMainBranchCommand('git switch main'), false);
    assert.equal(isLeaveMainBranchCommand('git checkout -- README.md'), false);
    assert.equal(isLeaveMainBranchCommand('git status'), false);

    const { base, repoDir } = makeTempRepo();
    const { base: otherBase, repoDir: otherDir } = makeTempRepo();
    try {
      // Claude: branching off main -> permissionDecision: 'ask'
      const claudeAskBranch = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-off',
        cwd: repoDir,
        tool_name: 'Bash',
        tool_input: { command: 'git checkout -b feature/test' },
      }, repoDir);
      assert.equal(claudeAskBranch.hookSpecificOutput?.permissionDecision, 'ask');
      assert.ok(claudeAskBranch.hookSpecificOutput?.permissionDecisionReason?.includes('allow-off-main'));

      // Antigravity: creating worktree -> decision: 'deny' asking user first
      const agyAskWt = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-off',
        cwd: repoDir,
        toolCall: {
          name: 'run_command',
          args: { CommandLine: `node "${CLI_PATH}" worktree create gem-temp` },
        },
      }, repoDir);
      assert.equal(agyAskWt.decision, 'deny');
      assert.ok(agyAskWt.reason.includes('allow-off-main'));

      // Cross-repo edit on another repo's main branch does NOT trigger off-main guard
      const crossRepoEdit = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-off',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(otherDir, 'README.md') },
      }, repoDir);
      assert.deepEqual(crossRepoEdit, {});

      // Switch main repo itself to a non-main branch -> editing asks for each agent (when alone in repo)
      execFileSync('git', ['checkout', '-b', 'feature/local'], { cwd: repoDir, stdio: 'ignore' });
      runHook(AGY_HOOK, { hookEventName: 'Stop', conversationId: 'gem-off', cwd: repoDir }, repoDir);

      const claudeAskEdit = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-off',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.equal(claudeAskEdit.hookSpecificOutput?.permissionDecision, 'ask');
      assert.ok(claudeAskEdit.hookSpecificOutput?.permissionDecisionReason?.includes('allow-off-main'));

      const allowOut = runCli(['allow-off-main', '--session', 'claude:claude-off'], repoDir);
      assert.ok(allowOut.includes('Allowed off-main work for session claude:claude-off'));
      const claudeAllowed = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PreToolUse',
        session_id: 'claude-off',
        cwd: repoDir,
        tool_name: 'Edit',
        tool_input: { file_path: path.join(repoDir, 'README.md') },
      }, repoDir);
      assert.deepEqual(claudeAllowed, {});

      // Stop Claude cleanly, then verify Antigravity hits off-main guard until allow-off-main
      runHook(CLAUDE_HOOK, { hook_event_name: 'Stop', session_id: 'claude-off', cwd: repoDir }, repoDir);
      const agyAskEdit = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-off',
        cwd: repoDir,
        toolCall: {
          name: 'edit_file',
          args: { Path: path.join(repoDir, 'README.md') },
        },
      }, repoDir);
      assert.equal(agyAskEdit.decision, 'deny');
      assert.ok(agyAskEdit.reason.includes('allow-off-main'));

      runCli(['allow-off-main', '--session', 'agy:gem-off'], repoDir);
      const agyAllowed = runHook(AGY_HOOK, {
        hookEventName: 'PreToolUse',
        conversationId: 'gem-off',
        cwd: repoDir,
        toolCall: {
          name: 'edit_file',
          args: { Path: path.join(repoDir, 'README.md') },
        },
      }, repoDir);
      assert.deepEqual(agyAllowed, { decision: 'allow' });
    } finally {
      cleanupTemp(base);
      cleanupTemp(otherBase);
    }
  });
});
