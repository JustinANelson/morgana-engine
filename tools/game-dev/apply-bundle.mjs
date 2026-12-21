// Transactional multi-file content bundle applier with symbolic "$collection:slug" ID allocation,
// automatic rollback if checkGame() reports any validation error, bundled scenario tests, and an undo record.
import fs from 'node:fs';
import path from 'node:path';
import { checkGame } from './check.mjs';

const COLLECTION_PREFIX = {
  maps: { token: 'map', filePrefix: 'map' },
  classes: { token: 'class', filePrefix: 'class' },
  items: { token: 'item', filePrefix: 'item' },
  npcs: { token: 'npc', filePrefix: 'npc' },
  events: { token: 'event', filePrefix: 'event' },
  common_events: { token: 'common_event', filePrefix: 'common_event' },
  quests: { token: 'quest', filePrefix: 'quest' },
  shops: { token: 'shop', filePrefix: 'shop' },
  recipes: { token: 'recipe', filePrefix: 'recipe' },
  spells: { token: 'spell', filePrefix: 'spell' },
  resources: { token: 'resource', filePrefix: 'resource' },
  animations: { token: 'anim', filePrefix: 'anim' },
};

/** Bundle keys that are not content collections. */
const META_KEYS = new Set(['name', 'description', 'tests']);

/** Where bundled scenario tests are kept in a game, one file per test; `runGameScenarios` runs them all. */
export const SCENARIO_DIR = path.join('tests', 'scenarios');
/** Default folder for undo records; listed in .gitignore. */
export const UNDO_DIR = '.bundle-undo';

const TOKEN_TO_COL = Object.fromEntries(Object.entries(COLLECTION_PREFIX).map(([col, v]) => [v.token, col]));

function nextFreeId(dir) {
  let maxId = 0;
  if (fs.existsSync(dir)) {
    for (const file of fs.readdirSync(dir)) {
      if (!file.endsWith('.json')) continue;
      const m = file.match(/(\d+)\.json$/);
      if (m) maxId = Math.max(maxId, Number(m[1]));
      try {
        const doc = JSON.parse(fs.readFileSync(path.join(dir, file), 'utf8'));
        if (Number(doc.id) > maxId) maxId = Number(doc.id);
      } catch { /* ignore */ }
    }
  }
  return maxId + 1;
}

function resolveTokens(value, symbols) {
  if (typeof value === 'string') {
    if (symbols.has(value)) return symbols.get(value);
    return value.replace(/\$([a-z_]+:[a-zA-Z0-9_-]+)/g, (full) => (symbols.has(full) ? String(symbols.get(full)) : full));
  }
  if (Array.isArray(value)) return value.map((v) => resolveTokens(v, symbols));
  if (value && typeof value === 'object') {
    const out = {};
    for (const [k, v] of Object.entries(value)) out[k] = resolveTokens(v, symbols);
    return out;
  }
  return value;
}

function safeSlug(s) {
  return String(s).replace(/[^a-zA-Z0-9_-]/g, '_').slice(0, 64) || 'test';
}

function restore(backups) {
  for (const b of [...backups].reverse()) {
    try {
      if (b.existed) fs.writeFileSync(b.file, b.prev);
      else if (fs.existsSync(b.file)) fs.unlinkSync(b.file);
    } catch { /* ignore */ }
  }
}

/**
 * Plans a bundle without touching disk: allocated ids, every file it would write and its resolved document.
 * Bundle shape: { name?, description?, items: { slug: {...} }, quests: {...}, maps: {...}, ..., tests: { slug: scenario } }.
 * "$item:slug" (and "$map:", "$npc:", ...) anywhere in a document or a test is replaced by the allocated id.
 */
export function planContentBundle(gameDir, bundle) {
  const absGame = path.resolve(gameDir);
  const symbols = new Map();
  const planned = [];
  const unknown = [];
  for (const [colName, entries] of Object.entries(bundle || {})) {
    if (META_KEYS.has(colName)) continue;
    const meta = COLLECTION_PREFIX[colName];
    if (!meta) { unknown.push(colName); continue; }
    if (!entries || typeof entries !== 'object') continue;
    const colDir = path.join(absGame, 'data', colName);
    let cursor = nextFreeId(colDir);
    for (const [slug, doc] of Object.entries(entries)) {
      const explicitId = Number(doc?.id);
      const id = Number.isInteger(explicitId) && explicitId > 0 ? explicitId : cursor++;
      if (id >= cursor) cursor = id + 1;
      symbols.set(`$${meta.token}:${slug}`, id);
      planned.push({ colName, slug, id, file: path.join(colDir, `${meta.filePrefix}_${String(id).padStart(3, '0')}.json`), rawDoc: doc });
    }
  }
  const files = planned.map((p) => ({ ...p, doc: { ...resolveTokens(p.rawDoc, symbols), id: p.id } }));
  for (const [slug, scenario] of Object.entries(bundle?.tests || {})) {
    const doc = resolveTokens({ name: slug, ...scenario }, symbols);
    files.push({ colName: 'tests', slug, id: 0, file: path.join(absGame, SCENARIO_DIR, `${safeSlug(slug)}.json`), doc });
  }
  return { absGame, symbols, files, unknown };
}

/**
 * Applies a bundle transactionally: writes every document and test, runs checkGame(), and puts everything back if it fails.
 * On success writes an undo record (to `undoOut`, or `<game>/.bundle-undo/<name>.json`) that `undoContentBundle` applies.
 */
export function applyContentBundle(gameDir, bundle, { dryRun = false, undoOut = null } = {}) {
  const { absGame, symbols, files, unknown } = planContentBundle(gameDir, bundle);
  if (unknown.length) return { ok: false, rolledBack: false, errors: [`Unknown bundle section(s): ${unknown.join(', ')}`] };
  const tests = files.filter((f) => f.colName === 'tests').map((f) => f.file);
  if (dryRun) {
    return { ok: true, dryRun: true, allocated: Object.fromEntries(symbols.entries()), files: files.map((r) => r.file), tests };
  }

  const backups = [];
  try {
    for (const r of files) {
      fs.mkdirSync(path.dirname(r.file), { recursive: true });
      const existed = fs.existsSync(r.file);
      backups.push({ file: r.file, existed, prev: existed ? fs.readFileSync(r.file, 'utf8') : null });
      fs.writeFileSync(r.file, JSON.stringify(r.doc, null, 2));
    }

    const check = checkGame(absGame);
    if (!check.ok) {
      restore(backups);
      return { ok: false, rolledBack: true, errors: check.errors, warnings: check.warnings };
    }

    const undoPath = path.resolve(undoOut || path.join(absGame, UNDO_DIR, `${safeSlug(bundle?.name || 'bundle')}.json`));
    fs.mkdirSync(path.dirname(undoPath), { recursive: true });
    fs.writeFileSync(undoPath, JSON.stringify({ name: bundle?.name || '', gameDir: absGame, backups }, null, 2));
    return {
      ok: true,
      rolledBack: false,
      allocated: Object.fromEntries(symbols.entries()),
      files: files.map((r) => r.file),
      tests,
      undoPath,
      warnings: check.warnings,
    };
  } catch (err) {
    restore(backups);
    return { ok: false, rolledBack: true, errors: [String(err.message || err)] };
  }
}

/** Puts back every file an applied bundle wrote (deleting the ones it created) from its undo record, then deletes the record. */
export function undoContentBundle(undoPath) {
  const abs = path.resolve(undoPath);
  if (!fs.existsSync(abs)) return { ok: false, errors: [`No undo record at ${abs}`] };
  const record = JSON.parse(fs.readFileSync(abs, 'utf8'));
  restore(record.backups || []);
  fs.unlinkSync(abs);
  return { ok: true, restored: (record.backups || []).map((b) => b.file) };
}

/**
 * Applies a bundle and proves it on a running server: reloads the live content, runs each bundled scenario test, and when
 * any test fails puts the files back and reloads again. `runScenario(scenario, api)` and `api` are the live tools.
 */
export async function applyBundleAndTest(gameDir, bundle, api, runScenario, { undoOut = null } = {}) {
  const applied = applyContentBundle(gameDir, bundle, { undoOut });
  if (!applied.ok) return applied;
  const reload = async () => { try { return await api.post('/api/reload'); } catch (e) { return { ok: false, message: String(e.message || e) }; } };
  const reloaded = await reload();
  if (reloaded && reloaded.ok === false) {
    undoContentBundle(applied.undoPath);
    await reload();
    return { ...applied, ok: false, rolledBack: true, errors: [`The server refused the content: ${reloaded.message || ''}`] };
  }
  const results = [];
  for (const file of applied.tests) {
    const scenario = JSON.parse(fs.readFileSync(file, 'utf8'));
    results.push(await runScenario(scenario, api));
  }
  const failed = results.filter((r) => !r.ok);
  if (failed.length) {
    undoContentBundle(applied.undoPath);
    await reload();
    return { ...applied, ok: false, rolledBack: true, testResults: results, errors: failed.map((f) => `${f.name}: ${f.failures.join('; ')}`) };
  }
  return { ...applied, testResults: results };
}

export { TOKEN_TO_COL };
