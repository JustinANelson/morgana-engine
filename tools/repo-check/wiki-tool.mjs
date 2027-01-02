import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { generateWikiIndex, listConcepts, stringList } from './okf.mjs';

export const KNOWN_TYPES = new Set([
  'Overview', 'Glossary', 'Architecture', 'Module', 'Concept', 'Simulation System',
  'Content Type', 'Protocol', 'Decision', 'Playbook', 'Reference', 'Known Issue',
]);

const TEXT_EXTENSIONS = new Set([
  'kt', 'kts', 'java', 'cpp', 'cc', 'c', 'hpp', 'h',
  'mjs', 'js', 'ts', 'py', 'lua', 'cmake',
  'json', 'md', 'xml', 'properties', 'yml', 'yaml', 'txt', 'toml', 'css', 'html',
]);

const SCHEME_RE = /^[a-zA-Z][a-zA-Z0-9+.-]*:/;
const LINK_RE = /\[[^\]]*\]\(([^)\s]+)(?:\s+"[^"]*")?\)/g;
const FENCE_RE = /```[\s\S]*?```/g;
const INLINE_CODE_RE = /`[^`\n]*`/g;
const ISO_OFFSET_RE = /^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}(?::\d{2}(?:\.\d+)?)?(?:Z|[+-]\d{2}:\d{2})$/;
const ISO_DATE_RE = /^\d{4}-\d{2}-\d{2}$/;
const FILE_NAME_RE = /^[a-z0-9][a-z0-9_-]*\.md$/;

export function extractLinkTargets(markdown) {
  const cleaned = markdown.replace(FENCE_RE, '').replace(INLINE_CODE_RE, '');
  const out = [];
  for (const m of cleaned.matchAll(LINK_RE)) out.push(m[1]);
  return out;
}

function parseIsoInstantMs(raw) {
  if (typeof raw !== 'string' || !ISO_OFFSET_RE.test(raw)) return null;
  const ms = Date.parse(raw);
  return Number.isNaN(ms) ? null : ms;
}

function collectTextFiles(targetPath) {
  const stat = fs.statSync(targetPath);
  if (stat.isFile()) return [targetPath];
  const out = [];
  const walk = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      const norm = full.replace(/\\/g, '/');
      if (entry.isDirectory()) {
        if (norm.includes('/build/') || norm.includes('/.gradle/') || entry.name === 'build' || entry.name === '.gradle') continue;
        walk(full);
      } else if (entry.isFile()) {
        const dot = entry.name.lastIndexOf('.');
        const ext = dot >= 0 ? entry.name.slice(dot + 1) : '';
        if (TEXT_EXTENSIONS.has(ext) && fs.statSync(full).size < 2_000_000) out.push(full);
      }
    }
  };
  walk(targetPath);
  return out;
}

export function lintWiki(wikiDir, repoRoot, todayIso = new Date().toISOString().slice(0, 10)) {
  const issues = [];
  const add = (severity, file, message) => issues.push({ severity, file, message, toString: () => `${severity} wiki/${file}: ${message}` });
  const error = (file, msg) => add('ERROR', file, msg);
  const warn = (file, msg) => add('WARNING', file, msg);

  if (!fs.existsSync(wikiDir) || !fs.statSync(wikiDir).isDirectory()) {
    error('', `wiki directory '${wikiDir}' not found`);
    return issues;
  }

  const rootAbs = path.resolve(repoRoot);
  const wikiAbs = path.resolve(wikiDir);
  const concepts = listConcepts(wikiAbs);
  const todayLimitMs = Date.parse(`${todayIso}T00:00:00Z`);

  const checkTimestamp = (file, field, value) => {
    const s = value === null || value === undefined ? '' : String(value);
    if (!s.trim()) {
      error(file, `\`${field}\` is required`);
      return;
    }
    if (parseIsoInstantMs(s) === null) {
      error(file, `\`${field}\` must be ISO 8601 with an explicit offset, e.g. 2026-11-07T12:00:00Z (got '${s}')`);
    }
  };

  const lintLinksIn = (rel, filePath, body) => {
    for (const target of extractLinkTargets(body)) {
      const clean = target.split('#')[0].split('?')[0];
      if (!clean || SCHEME_RE.test(clean)) continue;
      const resolved = clean.startsWith('/') ? path.resolve(wikiAbs, clean.slice(1)) : path.resolve(path.dirname(filePath), clean);
      if (!fs.existsSync(resolved)) error(rel, `broken link '${target}'`);
    }
  };

  for (const c of concepts) {
    const f = c.relPath;
    if (c.parseError) {
      error(f, c.parseError);
      continue;
    }
    if (!c.type) error(f, 'frontmatter needs a non-empty `type` (the only field OKF requires)');
    else if (!KNOWN_TYPES.has(c.type)) warn(f, `unrecognized type '${c.type}' (known: ${[...KNOWN_TYPES].join(', ')})`);
    if (typeof c.meta.title !== 'string' || !c.meta.title.trim()) error(f, 'missing `title`');
    if (!c.description) error(f, 'missing `description` (one sentence; used in the index)');
    else if (c.description.includes('\n') || c.description.length > 220) warn(f, '`description` should be a single sentence under 220 characters');
    if (stringList(c.meta, 'tags').length === 0) warn(f, 'missing `tags`');
    if (!FILE_NAME_RE.test(f.split('/').pop())) warn(f, 'file names should be lowercase snake_case or kebab-case');
    const status = c.meta.status === null || c.meta.status === undefined ? null : String(c.meta.status);
    if (status !== null && !new Set(['draft', 'stable', 'deprecated']).has(status)) {
      error(f, `\`status\` must be draft, stable, or deprecated (got '${status}')`);
    }

    const gen = c.meta.generated;
    if (!gen || typeof gen !== 'object' || Array.isArray(gen)) {
      error(f, 'missing `generated: {by, at}` provenance');
    } else {
      if (typeof gen.by !== 'string' || !gen.by.trim()) error(f, '`generated.by` is required');
      checkTimestamp(f, 'generated.at', gen.at);
      const verified = c.meta.verified;
      let entries = [];
      if (verified === null || verified === undefined) entries = [];
      else if (Array.isArray(verified)) entries = verified;
      else if (typeof verified === 'object') entries = [verified];
      else error(f, '`verified` must be a list of {by, at}');
      entries.forEach((entry, idx) => {
        if (!entry || typeof entry !== 'object' || typeof entry.by !== 'string' || !entry.by.trim()) {
          error(f, `\`verified[${idx}].by\` is required`);
        } else {
          checkTimestamp(f, `verified[${idx}].at`, entry.at);
        }
      });
    }

    if (c.meta.stale_after !== null && c.meta.stale_after !== undefined) {
      const raw = String(c.meta.stale_after);
      const ms = parseIsoInstantMs(raw);
      if (ms === null) error(f, `\`stale_after\` must be an ISO 8601 instant (got '${raw}')`);
      else if (status !== 'deprecated' && ms <= todayLimitMs) {
        warn(f, `page is past \`stale_after\` (${raw}); re-verify it against the code and bump the date`);
      }
    }

    const codePaths = stringList(c.meta, 'code');
    const symbols = stringList(c.meta, 'symbols');
    const resolved = [];
    for (const p of codePaths) {
      const candidate = path.resolve(rootAbs, p);
      if (candidate !== rootAbs && !candidate.startsWith(rootAbs + path.sep)) {
        error(f, `\`code\` path '${p}' escapes the repository`);
        continue;
      }
      if (!fs.existsSync(candidate)) error(f, `\`code\` path '${p}' does not exist (renamed or deleted? update the page)`);
      else resolved.push(candidate);
    }
    if (symbols.length > 0 && codePaths.length === 0) error(f, '`symbols` requires `code` paths to search');
    if (resolved.length > 0 && symbols.length > 0) {
      const corpus = resolved.flatMap((r) => collectTextFiles(r)).map((fp) => {
        try { return fs.readFileSync(fp, 'utf8'); } catch { return ''; }
      }).join('\n');
      for (const sym of symbols) {
        if (!corpus.includes(sym)) error(f, `symbol '${sym}' not found under ${codePaths.join(', ')} (renamed or removed? update the page)`);
      }
    }

    lintLinksIn(f, c.path, c.body);
    if (c.body.split('\n').length > 400) warn(f, 'page exceeds 400 lines; consider splitting it');
  }

  // Duplicate titles
  const byTitle = new Map();
  for (const c of concepts) {
    if (c.parseError) continue;
    const k = c.title.toLowerCase();
    if (!byTitle.has(k)) byTitle.set(k, []);
    byTitle.get(k).push(c);
  }
  for (const [t, list] of byTitle.entries()) {
    if (list.length > 1) warn(list[0].relPath, `duplicate title '${t}' also used by ${list.slice(1).map((x) => x.relPath).join(', ')}`);
  }

  // Orphans
  const inbound = new Set();
  for (const c of concepts) {
    for (const target of extractLinkTargets(c.body)) {
      const clean = target.split('#')[0];
      if (!clean || SCHEME_RE.test(clean)) continue;
      const resolved = clean.startsWith('/') ? path.resolve(wikiAbs, clean.slice(1)) : path.resolve(path.dirname(c.path), clean);
      const rel = path.relative(wikiAbs, resolved).replace(/\\/g, '/');
      if (rel && !rel.startsWith('..') && rel !== c.relPath) inbound.add(rel);
    }
  }
  for (const c of concepts) {
    if (!c.parseError && c.type !== 'Overview' && !inbound.has(c.relPath)) {
      warn(c.relPath, 'orphan: no other page links here (only the index does); link it from a related page');
    }
  }

  // Index check
  const indexFile = path.join(wikiAbs, 'index.md');
  if (!fs.existsSync(indexFile)) {
    error('index.md', 'missing; generate with: node tools/repo-check/wiki-tool.mjs index');
  } else {
    const expected = generateWikiIndex(concepts.filter((c) => !c.parseError));
    const actual = fs.readFileSync(indexFile, 'utf8').replace(/\r\n/g, '\n');
    if (actual.trimEnd() !== expected.trimEnd()) {
      error('index.md', 'out of date; regenerate with: node tools/repo-check/wiki-tool.mjs index');
    }
    lintLinksIn('index.md', indexFile, actual);
  }

  // Log check
  const logFile = path.join(wikiAbs, 'log.md');
  if (!fs.existsSync(logFile)) {
    error('log.md', 'missing; every change to the wiki is recorded here (newest first)');
  } else {
    const logText = fs.readFileSync(logFile, 'utf8').replace(/\r\n/g, '\n');
    const headings = [...logText.matchAll(/^## (.+)$/gm)].map((m) => m[1].trim());
    const valid = [];
    for (const h of headings) {
      if (!ISO_DATE_RE.test(h)) error('log.md', `heading '## ${h}' is not an ISO date (YYYY-MM-DD)`);
      else valid.push(h);
    }
    if (valid.length === 0 && headings.length === 0) warn('log.md', 'no dated entries');
    for (let i = 1; i < valid.length; i++) {
      if (valid[i - 1] < valid[i]) {
        error('log.md', 'entries must be newest first');
        break;
      }
    }
    const latest = valid.length > 0 ? valid.reduce((a, b) => (a > b ? a : b)) : null;
    if (latest) {
      let newestPage = null;
      for (const c of concepts) {
        const stamps = [];
        if (c.meta.generated && typeof c.meta.generated === 'object' && c.meta.generated.at) stamps.push(String(c.meta.generated.at));
        const v = c.meta.verified;
        const vList = Array.isArray(v) ? v : (v && typeof v === 'object' ? [v] : []);
        for (const e of vList) if (e && typeof e === 'object' && e.at) stamps.push(String(e.at));
        for (const s of stamps) {
          if (parseIsoInstantMs(s) !== null) {
            const d = s.slice(0, 10);
            if (!newestPage || d > newestPage) newestPage = d;
          }
        }
      }
      if (newestPage && newestPage > latest) {
        warn('log.md', `newest page timestamp (${newestPage}) is after the latest log entry (${latest}); add a log entry`);
      }
    }
  }

  return issues;
}

export function pagesAffectedBy(concepts, changedPaths) {
  const normalized = changedPaths.map((p) => p.replace(/\\/g, '/').replace(/^\.\//, ''));
  const hits = [];
  for (const c of concepts) {
    const entries = stringList(c.meta, 'code').map((e) => e.replace(/\\/g, '/').replace(/\/$/, ''));
    const matched = normalized.filter((ch) => entries.some((e) => ch === e || ch.startsWith(`${e}/`)));
    if (matched.length > 0) hits.push({ concept: c, hits: matched });
  }
  return hits;
}

function optionValue(args, name) {
  const idx = args.indexOf(name);
  return idx >= 0 ? args[idx + 1] ?? null : null;
}

function main() {
  const [command, ...rest] = process.argv.slice(2);
  const wikiDir = path.resolve(optionValue(rest, '--wiki') ?? 'wiki');
  const repoRoot = path.resolve('.');
  if (command === 'lint') {
    const issues = lintWiki(wikiDir, repoRoot);
    for (const iss of issues) console.log(iss.toString());
    const errors = issues.filter((i) => i.severity === 'ERROR').length;
    console.log(`wiki: ${listConcepts(wikiDir).length} page(s), ${errors} error(s), ${issues.length - errors} warning(s)`);
    process.exit(errors > 0 ? 1 : 0);
  }
  if (command === 'index') {
    const concepts = listConcepts(wikiDir).filter((c) => !c.parseError);
    const out = path.join(wikiDir, 'index.md');
    fs.writeFileSync(out, generateWikiIndex(concepts), 'utf8');
    console.log(`Wrote ${out} (${concepts.length} pages)`);
    process.exit(0);
  }
  if (command === 'impact') {
    const paths = [];
    const gitRef = optionValue(rest, '--git');
    if (gitRef) {
      const diff = execFileSync('git', ['diff', '--name-only', gitRef], { encoding: 'utf8' });
      for (const line of diff.split(/\r?\n/)) if (line.trim()) paths.push(line.trim());
    }
    for (let i = 0; i < rest.length; i++) {
      if (rest[i] === '--git' || rest[i] === '--wiki') i++;
      else paths.push(rest[i]);
    }
    const affected = pagesAffectedBy(listConcepts(wikiDir), paths);
    if (affected.length === 0) console.log(`No wiki pages reference the ${paths.length} changed path(s).`);
    for (const { concept, hits } of affected) console.log(`${concept.relPath}  <-  ${hits.join(', ')}`);
    process.exit(0);
  }
  console.error('Usage: node tools/repo-check/wiki-tool.mjs lint | index | impact [--git <ref>] [paths...] [--wiki <dir>]');
  process.exit(2);
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  main();
}
