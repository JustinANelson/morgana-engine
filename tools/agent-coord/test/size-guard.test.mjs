import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { checkSourceFileSize, measureSourceText } from '../lib/size-guard.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PKG_ROOT = path.resolve(__dirname, '..');
const AGY_HOOK = path.join(PKG_ROOT, 'hook-antigravity.mjs');
const CLAUDE_HOOK = path.join(PKG_ROOT, 'hook-claude.mjs');

function makeTempRepo() {
  const base = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-size-guard-'));
  const repoDir = path.join(base, 'repo');
  fs.mkdirSync(repoDir);
  execFileSync('git', ['init', '-b', 'main'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['config', 'user.email', 'test@example.com'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['config', 'user.name', 'Test User'], { cwd: repoDir, stdio: 'ignore' });
  return { base, repoDir };
}

function writeLimitsConfig(repoDir, config) {
  fs.mkdirSync(path.join(repoDir, 'config'), { recursive: true });
  fs.writeFileSync(path.join(repoDir, 'config', 'source-size-limits.json'), JSON.stringify(config, null, 2) + '\n', 'utf8');
}

function runHook(scriptPath, payloadObj, cwd) {
  const out = execFileSync(process.execPath, [scriptPath], {
    cwd,
    input: JSON.stringify(payloadObj),
    encoding: 'utf8',
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  return JSON.parse(out.trim());
}

describe('source-size-guard', () => {
  test('measureSourceText normalizes CRLF/CR/LF and counts lines and UTF-8 bytes', () => {
    assert.deepEqual(measureSourceText(''), { lines: 0, bytes: 0 });
    assert.deepEqual(measureSourceText('a'), { lines: 1, bytes: 1 });
    assert.deepEqual(measureSourceText('a\n'), { lines: 1, bytes: 2 });
    assert.deepEqual(measureSourceText('a\r\nb\r\n'), { lines: 2, bytes: 4 });
    assert.deepEqual(measureSourceText('a\nb\n'), { lines: 2, bytes: 4 });
    assert.deepEqual(measureSourceText('a\rb'), { lines: 2, bytes: 3 });
  });

  test('checkSourceFileSize enforces global limits, frozen baseline caps, and ignored prefixes', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      writeLimitsConfig(repoDir, {
        maxLines: 5,
        maxBytes: 40,
        extensions: ['.kt', '.mjs'],
        ignoredPrefixes: ['third-party/', 'games/'],
        baseline: {
          'src/legacy.kt': { maxLines: 8, maxBytes: 80 },
        },
      });

      const okFile = path.join(repoDir, 'src', 'ok.kt');
      fs.mkdirSync(path.dirname(okFile), { recursive: true });
      fs.writeFileSync(okFile, '1\n2\n3\n', 'utf8');
      assert.equal(checkSourceFileSize(repoDir, okFile), null);

      const tooManyLines = path.join(repoDir, 'src', 'lines.kt');
      fs.writeFileSync(tooManyLines, '1\n2\n3\n4\n5\n6\n', 'utf8');
      const linesMsg = checkSourceFileSize(repoDir, tooManyLines);
      assert.ok(linesMsg && linesMsg.includes('[source-size-guard]'));
      assert.ok(linesMsg.includes('limit'));

      const tooManyBytes = path.join(repoDir, 'src', 'bytes.mjs');
      fs.writeFileSync(tooManyBytes, 'x'.repeat(45) + '\n', 'utf8');
      const bytesMsg = checkSourceFileSize(repoDir, tooManyBytes);
      assert.ok(bytesMsg && bytesMsg.includes('[source-size-guard]'));
      assert.ok(bytesMsg.includes('46 bytes'));

      const legacyFile = path.join(repoDir, 'src', 'legacy.kt');
      fs.writeFileSync(legacyFile, '1\n2\n3\n4\n5\n6\n7\n8\n', 'utf8');
      assert.equal(checkSourceFileSize(repoDir, legacyFile), null);

      fs.writeFileSync(legacyFile, '1\n2\n3\n4\n5\n6\n7\n8\n9\n', 'utf8');
      const legacyMsg = checkSourceFileSize(repoDir, legacyFile);
      assert.ok(legacyMsg && legacyMsg.includes('frozen baseline'));

      const ignoredGame = path.join(repoDir, 'games', 'demo', 'big.kt');
      fs.mkdirSync(path.dirname(ignoredGame), { recursive: true });
      fs.writeFileSync(ignoredGame, '1\n2\n3\n4\n5\n6\n7\n8\n9\n', 'utf8');
      assert.equal(checkSourceFileSize(repoDir, ignoredGame), null);

      const ignoredThirdParty = path.join(repoDir, 'third-party', 'lib.kt');
      fs.mkdirSync(path.dirname(ignoredThirdParty), { recursive: true });
      fs.writeFileSync(ignoredThirdParty, '1\n2\n3\n4\n5\n6\n7\n8\n9\n', 'utf8');
      assert.equal(checkSourceFileSize(repoDir, ignoredThirdParty), null);
    } finally {
      fs.rmSync(base, { recursive: true, force: true });
    }
  });

  test('PostToolUse emits [source-size-guard] in Claude Code and Antigravity hooks', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      writeLimitsConfig(repoDir, {
        maxLines: 5,
        maxBytes: 100,
        extensions: ['.kt'],
        ignoredPrefixes: ['third-party/', 'games/'],
        baseline: {},
      });
      const bigFile = path.join(repoDir, 'src', 'Huge.kt');
      fs.mkdirSync(path.dirname(bigFile), { recursive: true });
      fs.writeFileSync(bigFile, '1\n2\n3\n4\n5\n6\n', 'utf8');

      // Claude Code PostToolUse emits additionalContext immediately
      const claudeRes = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PostToolUse',
        session_id: 'claude-size',
        cwd: repoDir,
        tool_name: 'Write',
        tool_input: { file_path: bigFile },
      }, repoDir);
      assert.ok(claudeRes.hookSpecificOutput?.additionalContext?.includes('[source-size-guard]'));
      assert.ok(claudeRes.hookSpecificOutput?.additionalContext?.includes('src/Huge.kt'));

      // Antigravity PostToolUse queues reminder for next PreInvocation
      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-size',
        cwd: repoDir,
      }, repoDir);
      const agyPost = runHook(AGY_HOOK, {
        hookEventName: 'PostToolUse',
        conversationId: 'gem-size',
        cwd: repoDir,
        toolCall: { name: 'write_file', args: { Path: bigFile } },
      }, repoDir);
      assert.deepEqual(agyPost, {});

      const agyPreInv = runHook(AGY_HOOK, {
        hookEventName: 'PreInvocation',
        conversationId: 'gem-size',
        cwd: repoDir,
        invocationNum: 1,
      }, repoDir);
      assert.ok(agyPreInv.injectSteps?.[0]?.systemMessage?.systemMessage?.includes('[source-size-guard]'));
    } finally {
      fs.rmSync(base, { recursive: true, force: true });
    }
  });
});
