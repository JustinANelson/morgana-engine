import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import { checkEngineBoundaries, checkRepoHygiene, checkSourceFileSizes, measureSourceText } from '../repo-guards.mjs';

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');

test('measureSourceText normalizes line endings and counts LF UTF-8 bytes', () => {
  assert.deepEqual(measureSourceText(''), { lines: 0, bytes: 0 });
  assert.deepEqual(measureSourceText('a'), { lines: 1, bytes: 1 });
  assert.deepEqual(measureSourceText('a\n'), { lines: 1, bytes: 2 });
  assert.deepEqual(measureSourceText('a\r\nb\r\n'), { lines: 2, bytes: 4 });
  assert.deepEqual(measureSourceText('a\nb\n'), { lines: 2, bytes: 4 });
  assert.deepEqual(measureSourceText('a\rb'), { lines: 2, bytes: 3 });
});

test('source files stay within configured line and byte limits', () => {
  const errs = checkSourceFileSizes(REPO_ROOT);
  assert.deepEqual(errs, []);
});

test('engine boundaries and domain purity hold across C++ and Kotlin modules', () => {
  const errs = checkEngineBoundaries(REPO_ROOT);
  assert.deepEqual(errs, []);
});

test('repository hygiene passes with no legacy com.fade or pre-rename names', () => {
  const errs = checkRepoHygiene(REPO_ROOT);
  assert.deepEqual(errs, []);
});

test('client localization audit reports zero template drift and zero catalog errors', () => {
  const out = execFileSync(process.execPath, [path.join(REPO_ROOT, 'tools', 'i18n', 'extract.mjs'), '--audit'], {
    cwd: REPO_ROOT,
    encoding: 'utf8',
  });
  assert.match(out, /Template drift: 0 missing, 0 stale/);
  assert.doesNotMatch(out, /[1-9]\d* error\(s\)/);
});
