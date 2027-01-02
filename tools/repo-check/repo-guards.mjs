import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const GAME_NAMES = [
  'Lanternfall', 'Hearthvale', 'MorganaClassic', 'morgana-classic', 'Conquer', 'Emberdeep', 'White River', 'WhiteRiver', 'white-river',
  'Trevana', 'Trevena', 'trevena', 'tail4e16', 'morgana-realms', 'tutorial-village', 'Tutorial Village',
  'ProjectFragment', 'project_fragment', 'project-fragment', 'Nullgate', 'NULLGATE', 'dothack', '.hack',
  'MorganaFarms', 'Morgana Farms', 'morgana-farms',
  'MorganaScrimmage', 'Morgana Scrimmage', 'morgana-scrimmage',
];

const CPP_MODULES = ['engine-domain', 'engine-script', 'engine-protocol', 'engine-persistence', 'engine-server'];
const KT_MODULES = ['core-domain', 'shared-protocol', 'server-persistence', 'server-app', 'script-luak', 'plugin-example'];
const SKIP_DIRS = new Set(['build', 'bin', '.git', '.gradle', '.idea', 'node_modules']);

export function measureSourceText(rawText) {
  const normalized = rawText.replace(/\r\n/g, '\n').replace(/\r/g, '\n');
  const bytes = Buffer.byteLength(normalized, 'utf8');
  if (normalized.length === 0) return { lines: 0, bytes: 0 };
  let newlines = 0;
  for (let i = 0; i < normalized.length; i++) {
    if (normalized.charCodeAt(i) === 10) newlines++;
  }
  return { lines: newlines + (normalized.endsWith('\n') ? 0 : 1), bytes };
}

function walkFiles(dir, predicate, out = []) {
  if (!fs.existsSync(dir) || !fs.statSync(dir).isDirectory()) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    if (entry.isDirectory()) {
      if (SKIP_DIRS.has(entry.name)) continue;
      walkFiles(path.join(dir, entry.name), predicate, out);
    } else if (entry.isFile() && predicate(entry.name, path.join(dir, entry.name))) {
      out.push(path.join(dir, entry.name));
    }
  }
  return out;
}

export function checkSourceFileSizes(repoRoot) {
  const rootAbs = path.resolve(repoRoot);
  const configPath = path.join(rootAbs, 'config', 'source-size-limits.json');
  const config = JSON.parse(fs.readFileSync(configPath, 'utf8'));
  const extSet = new Set(config.extensions);
  const ignored = config.ignoredPrefixes ?? [];
  const baseline = config.baseline ?? {};

  const out = execFileSync('git', ['-C', rootAbs, 'ls-files', '-z', '--cached', '--others', '--exclude-standard'], {
    encoding: 'utf8',
    maxBuffer: 64 * 1024 * 1024,
  });
  const seen = new Set();
  const files = [...new Set(out.split('\0').filter(Boolean).map((p) => p.replace(/\\/g, '/')))]
    .filter((rel) => !ignored.some((p) => rel.startsWith(p)))
    .filter((rel) => {
      const dot = rel.lastIndexOf('.');
      const slash = rel.lastIndexOf('/');
      return dot > slash && extSet.has(rel.slice(dot));
    })
    .filter((rel) => {
      const full = path.join(rootAbs, rel);
      return fs.existsSync(full) && fs.statSync(full).isFile();
    })
    .sort();

  const errors = [];
  for (const rel of files) {
    const metrics = measureSourceText(fs.readFileSync(path.join(rootAbs, rel), 'utf8'));
    const cap = baseline[rel];
    if (cap) {
      seen.add(rel);
      if (metrics.lines <= config.maxLines && metrics.bytes <= config.maxBytes) {
        errors.push(`Stale baseline entry: ${rel} (now ${metrics.lines} lines, ${metrics.bytes} B)`);
      } else if (metrics.lines > cap.maxLines || metrics.bytes > cap.maxBytes) {
        errors.push(`Baseline growth: ${rel} (${metrics.lines} lines / ${metrics.bytes} B > ${cap.maxLines} / ${cap.maxBytes})`);
      }
    } else if (metrics.lines > config.maxLines || metrics.bytes > config.maxBytes) {
      errors.push(`File over limit: ${rel} (${metrics.lines} lines / ${metrics.bytes} B > ${config.maxLines} / ${config.maxBytes})`);
    }
  }
  for (const rel of Object.keys(baseline)) {
    if (!seen.has(rel)) errors.push(`Missing baseline entry: ${rel}`);
  }
  return errors;
}

export function checkEngineBoundaries(repoRoot) {
  const rootAbs = path.resolve(repoRoot);
  const errors = [];
  const relOf = (p) => path.relative(rootAbs, p).replace(/\\/g, '/');

  // 1. No shipped game names in client-cpp or engine modules.
  const cppExts = ['.cpp', '.hpp', '.h', '.c', '.ps1', '.sh', '.cmake'];
  const scanRoots = [
    ...CPP_MODULES.flatMap((m) => [path.join(rootAbs, m, 'include'), path.join(rootAbs, m, 'src')]),
    path.join(rootAbs, 'client-cpp', 'src'),
    path.join(rootAbs, 'client-cpp', 'tests'),
    path.join(rootAbs, 'client-cpp', 'scripts'),
  ];
  const cppFiles = scanRoots.flatMap((r) => walkFiles(r, (name) => cppExts.some((e) => name.endsWith(e))));
  const clientCmake = path.join(rootAbs, 'client-cpp', 'CMakeLists.txt');
  if (fs.existsSync(clientCmake)) cppFiles.push(clientCmake);

  for (const fp of cppFiles) {
    const text = fs.readFileSync(fp, 'utf8');
    const hit = GAME_NAMES.find((g) => text.includes(g));
    if (hit) errors.push(`Game name '${hit}' in ${relOf(fp)}`);
  }

  // 2. engine-domain purity (zero OS/fs/unordered/upper-layer includes).
  const bannedDomainTokens = [
    '<filesystem>', '<windows.h>', '<winsock2.h>', '<unistd.h>', '<pthread.h>',
    'std::unordered_map', 'std::unordered_set', 'morgana/server/', 'morgana/persistence/',
  ];
  const domainFiles = [
    ...walkFiles(path.join(rootAbs, 'engine-domain', 'include'), (n) => n.endsWith('.hpp') || n.endsWith('.h')),
    ...walkFiles(path.join(rootAbs, 'engine-domain', 'src'), (n) => n.endsWith('.cpp') || n.endsWith('.hpp')),
  ];
  for (const fp of domainFiles) {
    const lines = fs.readFileSync(fp, 'utf8').split(/\r?\n/);
    for (const line of lines) {
      const trimmed = line.trimStart();
      if (trimmed.startsWith('//') || trimmed.startsWith('*')) continue;
      for (const tok of bannedDomainTokens) {
        if (trimmed.includes(tok)) errors.push(`Forbidden '${tok}' in ${relOf(fp)}: ${trimmed}`);
      }
    }
  }

  // 3. Remaining Kotlin engine modules must not name shipped games.
  for (const m of KT_MODULES) {
    const ktFiles = walkFiles(path.join(rootAbs, m, 'src', 'main'), (n) => n.endsWith('.kt'));
    for (const fp of ktFiles) {
      const text = fs.readFileSync(fp, 'utf8');
      const hit = GAME_NAMES.find((g) => text.includes(g));
      if (hit) errors.push(`Game name '${hit}' in ${relOf(fp)}`);
    }
  }
  return errors;
}

export function checkRepoHygiene(repoRoot) {
  const rootAbs = path.resolve(repoRoot);
  const errors = [];
  const legacyPrefix = /^(?:data\s+|sealed\s+|enum\s+|value\s+|abstract\s+)?(?:class|interface|object)\s+(?:Mirage|Fade|Jerrath)\w*/;
  const ktFiles = walkFiles(rootAbs, (n) => n.endsWith('.kt') || n.endsWith('.kts'));
  for (const fp of ktFiles) {
    const rel = path.relative(rootAbs, fp).replace(/\\/g, '/');
    const base = path.basename(fp);
    if (rel.includes('/com/fade/')) errors.push(`Stale com/fade path: ${rel}`);
    if (base.startsWith('Mirage') || base.startsWith('Fade') || base.startsWith('Jerrath')) {
      errors.push(`Legacy class file name: ${rel}`);
    }
    const lines = fs.readFileSync(fp, 'utf8').split(/\r?\n/);
    for (const line of lines) {
      if (line.startsWith('package com.fade') || line.startsWith('import com.fade')) {
        errors.push(`Legacy com.fade import/package in ${rel}`);
        break;
      }
      if (legacyPrefix.test(line.trim())) {
        errors.push(`Legacy type name in ${rel}: ${line.trim()}`);
        break;
      }
    }
  }
  return errors;
}

function main() {
  const root = path.resolve('.');
  const all = [
    ...checkSourceFileSizes(root),
    ...checkEngineBoundaries(root),
    ...checkRepoHygiene(root),
  ];
  for (const err of all) console.error(`ERROR: ${err}`);
  console.log(`repo-guards: ${all.length} violation(s)`);
  process.exit(all.length > 0 ? 1 : 0);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main();
}
