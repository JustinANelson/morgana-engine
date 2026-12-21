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
import { AGY_HOOK, CLAUDE_HOOK, CLI_PATH, cleanupTemp, makeTempRepo, runCli, runHook } from './helpers.mjs';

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
});
