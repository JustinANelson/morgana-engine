// Transactional multi-file content bundle applier with symbolic "$collection:slug" ID allocation
// and automatic rollback if checkGame() reports any validation error.
import fs from 'node:fs';
import path from 'node:path';
import { checkGame } from './check.mjs';

const COLLECTION_PREFIX = {
  items: { token: 'item', filePrefix: 'item' },
  npcs: { token: 'npc', filePrefix: 'npc' },
  events: { token: 'event', filePrefix: 'event' },
  quests: { token: 'quest', filePrefix: 'quest' },
  shops: { token: 'shop', filePrefix: 'shop' },
  recipes: { token: 'recipe', filePrefix: 'recipe' },
  spells: { token: 'spell', filePrefix: 'spell' },
  resources: { token: 'resource', filePrefix: 'resource' },
};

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
    return value.replace(/\$([a-z]+:[a-zA-Z0-9_-]+)/g, (full) => (symbols.has(full) ? String(symbols.get(full)) : full));
  }
  if (Array.isArray(value)) return value.map((v) => resolveTokens(v, symbols));
  if (value && typeof value === 'object') {
    const out = {};
    for (const [k, v] of Object.entries(value)) out[k] = resolveTokens(v, symbols);
    return out;
  }
  return value;
}

/**
 * Applies a bundle JSON ({ items: { "slug": { ... } }, quests: { ... }, ... }) transactionally.
 * Allocates free integer IDs, resolves "$item:slug" placeholders, validates via checkGame(), and rolls back on failure.
 */
export function applyContentBundle(gameDir, bundle, { dryRun = false } = {}) {
  const absGame = path.resolve(gameDir);
  const symbols = new Map();
  const nextIds = {};
  const planned = [];

  // Phase 1: allocate deterministic IDs for every symbolic entry in the bundle.
  for (const [colName, entries] of Object.entries(bundle || {})) {
    const meta = COLLECTION_PREFIX[colName];
    if (!meta || !entries || typeof entries !== 'object') continue;
    const colDir = path.join(absGame, 'data', colName);
    let cursor = nextIds[colName] ?? nextFreeId(colDir);
    for (const [slug, doc] of Object.entries(entries)) {
      const explicitId = Number(doc?.id);
      const id = Number.isInteger(explicitId) && explicitId > 0 ? explicitId : cursor++;
      if (id >= cursor) cursor = id + 1;
      symbols.set(`$${meta.token}:${slug}`, id);
      const file = path.join(colDir, `${meta.filePrefix}_${String(id).padStart(3, '0')}.json`);
      planned.push({ colName, slug, id, file, rawDoc: doc });
    }
    nextIds[colName] = cursor;
  }

  // Phase 2: resolve all symbolic references recursively.
  const resolved = planned.map((p) => {
    const doc = resolveTokens(p.rawDoc, symbols);
    doc.id = p.id;
    return { ...p, doc };
  });

  if (dryRun) {
    return {
      ok: true,
      dryRun: true,
      allocated: Object.fromEntries(symbols.entries()),
      files: resolved.map((r) => r.file),
    };
  }

  // Phase 3: write atomically with backup snapshot for full rollback on checkGame failure.
  const backups = [];
  try {
    for (const r of resolved) {
      fs.mkdirSync(path.dirname(r.file), { recursive: true });
      const existed = fs.existsSync(r.file);
      backups.push({ file: r.file, existed, prev: existed ? fs.readFileSync(r.file, 'utf8') : null });
      fs.writeFileSync(r.file, JSON.stringify(r.doc, null, 2));
    }

    const check = checkGame(absGame);
    if (!check.ok) {
      for (const b of backups.reverse()) {
        if (b.existed) fs.writeFileSync(b.file, b.prev);
        else if (fs.existsSync(b.file)) fs.unlinkSync(b.file);
      }
      return {
        ok: false,
        rolledBack: true,
        errors: check.errors,
        warnings: check.warnings,
      };
    }

    return {
      ok: true,
      rolledBack: false,
      allocated: Object.fromEntries(symbols.entries()),
      files: resolved.map((r) => r.file),
      warnings: check.warnings,
    };
  } catch (err) {
    for (const b of backups.reverse()) {
      try {
        if (b.existed) fs.writeFileSync(b.file, b.prev);
        else if (fs.existsSync(b.file)) fs.unlinkSync(b.file);
      } catch { /* ignore */ }
    }
    return { ok: false, rolledBack: true, errors: [String(err.message || err)] };
  }
}

export { TOKEN_TO_COL };
