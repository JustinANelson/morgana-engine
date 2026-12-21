import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { checkClientLocalization } from '../lib/i18n-guard.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const PKG_ROOT = path.resolve(__dirname, '..');
const AGY_HOOK = path.join(PKG_ROOT, 'hook-antigravity.mjs');
const CLAUDE_HOOK = path.join(PKG_ROOT, 'hook-claude.mjs');

function makeTempRepo() {
  const base = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-i18n-guard-'));
  const repoDir = path.join(base, 'repo');
  fs.mkdirSync(repoDir);
  execFileSync('git', ['init', '-b', 'main'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['config', 'user.email', 'test@example.com'], { cwd: repoDir, stdio: 'ignore' });
  execFileSync('git', ['config', 'user.name', 'Test User'], { cwd: repoDir, stdio: 'ignore' });
  return { base, repoDir };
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

describe('i18n-guard', () => {
  test('checkClientLocalization flags bare visible text and missing template keys', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const tplDir = path.join(repoDir, 'client-cpp', 'assets', 'lang');
      fs.mkdirSync(tplDir, { recursive: true });
      fs.writeFileSync(path.join(tplDir, 'template.json'), JSON.stringify({
        language: '',
        name: '',
        strings: { Existing: '' },
      }), 'utf8');

      const uiDir = path.join(repoDir, 'client-cpp', 'src', 'app');
      fs.mkdirSync(uiDir, { recursive: true });

      const cleanFile = path.join(uiDir, 'Clean.cpp');
      fs.writeFileSync(cleanFile, 'drawScaledDebugText(r, 0, 0, 1.0f, tr("Existing"));\n', 'utf8');
      assert.equal(checkClientLocalization(repoDir, cleanFile), null);

      const ignoredFile = path.join(uiDir, 'Ignored.cpp');
      fs.writeFileSync(ignoredFile, 'drawScaledDebugText(r, 0, 0, 1.0f, "Build v1"); // i18n-ignore\n', 'utf8');
      assert.equal(checkClientLocalization(repoDir, ignoredFile), null);

      const dirtyFile = path.join(uiDir, 'Dirty.cpp');
      fs.writeFileSync(dirtyFile, [
        'drawScaledDebugText(r, 0, 0, 1.0f, "Raw Label");',
        'statusBanner = tr("New Untracked Key");',
      ].join('\n') + '\n', 'utf8');
      const notice = checkClientLocalization(repoDir, dirtyFile);
      assert.ok(notice && notice.includes('[i18n-guard]'));
      assert.ok(notice.includes('Raw Label'));
      assert.ok(notice.includes('New Untracked Key'));

      // Non-UI paths are skipped
      const serverFile = path.join(repoDir, 'server-app', 'src', 'main', 'kotlin', 'Foo.kt');
      fs.mkdirSync(path.dirname(serverFile), { recursive: true });
      fs.writeFileSync(serverFile, 'drawScaledDebugText(r, 0, 0, 1.0f, "Raw Label");\n', 'utf8');
      assert.equal(checkClientLocalization(repoDir, serverFile), null);
    } finally {
      fs.rmSync(base, { recursive: true, force: true });
    }
  });

  test('PostToolUse emits [i18n-guard] in Claude Code and Antigravity hooks', () => {
    const { base, repoDir } = makeTempRepo();
    try {
      const uiFile = path.join(repoDir, 'client-cpp', 'src', 'app', 'Hud.cpp');
      fs.mkdirSync(path.dirname(uiFile), { recursive: true });
      fs.writeFileSync(uiFile, 'drawScaledDebugText(r, 0, 0, 1.0f, "Unlocalized HUD");\n', 'utf8');

      const claudeRes = runHook(CLAUDE_HOOK, {
        hook_event_name: 'PostToolUse',
        session_id: 'claude-i18n',
        cwd: repoDir,
        tool_name: 'Write',
        tool_input: { file_path: uiFile },
      }, repoDir);
      assert.ok(claudeRes.hookSpecificOutput?.additionalContext?.includes('[i18n-guard]'));
      assert.ok(claudeRes.hookSpecificOutput?.additionalContext?.includes('Unlocalized HUD'));

      runHook(AGY_HOOK, {
        hookEventName: 'SessionStart',
        conversationId: 'gem-i18n',
        cwd: repoDir,
      }, repoDir);
      const agyPost = runHook(AGY_HOOK, {
        hookEventName: 'PostToolUse',
        conversationId: 'gem-i18n',
        cwd: repoDir,
        toolCall: { name: 'write_file', args: { Path: uiFile } },
      }, repoDir);
      assert.deepEqual(agyPost, {});

      const agyPreInv = runHook(AGY_HOOK, {
        hookEventName: 'PreInvocation',
        conversationId: 'gem-i18n',
        cwd: repoDir,
        invocationNum: 1,
      }, repoDir);
      assert.ok(agyPreInv.injectSteps?.[0]?.systemMessage?.systemMessage?.includes('[i18n-guard]'));
    } finally {
      fs.rmSync(base, { recursive: true, force: true });
    }
  });
});
