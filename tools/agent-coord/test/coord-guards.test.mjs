import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { isLeaveMainBranchCommand, isWorktreeCreateCommand } from '../lib/store.mjs';
import { handle as handleMcp } from '../mcp.mjs';
import { AGY_HOOK, CLAUDE_HOOK, CLI_PATH, cleanupTemp, makeTempRepo, runCli, runHook } from './helpers.mjs';

describe('agent-coord guards and MCP', () => {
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

  test('C++20-only engine root is recognized and engine-protocol triggers protocol-guard', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      fs.mkdirSync(path.join(repoDir, 'engine-domain', 'include'), { recursive: true });
      fs.mkdirSync(path.join(repoDir, 'engine-server', 'src'), { recursive: true });
      fs.mkdirSync(path.join(repoDir, 'engine-protocol', 'include'), { recursive: true });
      fs.writeFileSync(path.join(repoDir, 'AGENTS.md'), '# Engine\n', 'utf8');
      const protoFile = path.join(repoDir, 'engine-protocol', 'include', 'PacketCodec.hpp');
      fs.writeFileSync(protoFile, '#pragma once\n', 'utf8');

      runHook(AGY_HOOK, {
        hookEventName: 'PreInvocation',
        conversationId: 'gem-cpp',
        cwd: repoDir,
      }, repoDir);
      runHook(AGY_HOOK, {
        hookEventName: 'PostToolUse',
        conversationId: 'gem-cpp',
        cwd: repoDir,
        toolCall: { name: 'edit_file', args: { Path: protoFile } },
      }, repoDir);
      const preInv = runHook(AGY_HOOK, {
        hookEventName: 'PreInvocation',
        conversationId: 'gem-cpp',
        cwd: repoDir,
        invocationNum: 1,
      }, repoDir);
      const msg = preInv.injectSteps?.[0]?.systemMessage?.systemMessage || '';
      assert.ok(msg.includes('[protocol-guard]'));

      const stopRes = runHook(AGY_HOOK, {
        hookEventName: 'Stop',
        conversationId: 'gem-cpp',
        cwd: repoDir,
      }, repoDir);
      assert.equal(stopRes.decision, 'continue');
      assert.ok(stopRes.reason.includes('[engine-commit-guard]'));
    } finally {
      cleanupTemp(base);
    }
  });
});
