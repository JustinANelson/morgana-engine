import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
export const PKG_ROOT = path.resolve(__dirname, '..');
export const AGY_HOOK = path.join(PKG_ROOT, 'hook-antigravity.mjs');
export const CLAUDE_HOOK = path.join(PKG_ROOT, 'hook-claude.mjs');
export const CLI_PATH = path.join(PKG_ROOT, 'cli.mjs');

export function makeTempRepo() {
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

export function cleanupTemp(base) {
  try {
    fs.rmSync(base, { recursive: true, force: true });
  } catch {
    // Best-effort cleanup on Windows
  }
}

export function runHook(scriptPath, payloadObj, cwd) {
  const input = typeof payloadObj === 'string' ? payloadObj : JSON.stringify(payloadObj);
  const out = execFileSync(process.execPath, [scriptPath], {
    cwd,
    input,
    encoding: 'utf8',
    stdio: ['pipe', 'pipe', 'pipe'],
  });
  return JSON.parse(out.trim());
}

export function runCli(args, cwd) {
  return execFileSync(process.execPath, [CLI_PATH, ...args], {
    cwd,
    encoding: 'utf8',
    stdio: ['ignore', 'pipe', 'pipe'],
  });
}
