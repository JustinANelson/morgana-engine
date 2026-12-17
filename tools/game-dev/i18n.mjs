import fs from 'node:fs';
import path from 'node:path';
import { loadGame } from './lib/game-data.mjs';

const TARGET_COLLECTIONS = ['items', 'npcs', 'quests', 'events', 'spells', 'classes', 'recipes', 'shops'];
const STRING_FIELDS = ['name', 'description', 'summary', 'startText', 'inProgressText', 'completionText', 'text', 'label', 'title'];

function collectStringsFromNode(node, prefix, out) {
  if (Array.isArray(node)) {
    node.forEach((item, idx) => collectStringsFromNode(item, `${prefix}[${idx}]`, out));
    return;
  }
  if (!node || typeof node !== 'object') return;
  for (const [k, v] of Object.entries(node)) {
    if (typeof v === 'string' && v.trim() && STRING_FIELDS.includes(k)) {
      out[`${prefix}.${k}`] = v;
    } else if (typeof v === 'object' && v !== null) {
      collectStringsFromNode(v, `${prefix}.${k}`, out);
    }
  }
}

/**
 * Extracts all player-facing strings from `game.json` and content collections into a flat sorted map.
 */
export function extractI18nStrings(gameDir) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) throw new Error(game.gameJsonError);

  const raw = {};
  if (game.gameJson?.name) raw['game.name'] = game.gameJson.name;
  if (game.gameJson?.description) raw['game.description'] = game.gameJson.description;

  for (const col of TARGET_COLLECTIONS) {
    for (const entry of game.collections[col] || []) {
      const id = entry.doc?.id ?? entry.file;
      collectStringsFromNode(entry.doc, `${col}.${id}`, raw);
    }
  }

  const sorted = {};
  for (const k of Object.keys(raw).sort()) {
    sorted[k] = raw[k];
  }
  return sorted;
}

export function writeI18nOutput(strings, outPath) {
  const absOut = path.resolve(outPath);
  fs.mkdirSync(path.dirname(absOut), { recursive: true });
  if (absOut.toLowerCase().endsWith('.csv')) {
    const esc = (s) => `"${String(s).replace(/"/g, '""')}"`;
    const rows = ['key,text', ...Object.entries(strings).map(([k, v]) => `${esc(k)},${esc(v)}`)];
    fs.writeFileSync(absOut, rows.join('\n') + '\n', 'utf8');
  } else {
    fs.writeFileSync(absOut, JSON.stringify(strings, null, 2) + '\n', 'utf8');
  }
  return absOut;
}

export function checkI18nLocale(gameDir, localePath) {
  const base = extractI18nStrings(gameDir);
  const locale = JSON.parse(fs.readFileSync(path.resolve(localePath), 'utf8'));
  const baseKeys = new Set(Object.keys(base));
  const locKeys = new Set(Object.keys(locale));
  const missing = [...baseKeys].filter((k) => !locKeys.has(k) || !String(locale[k] || '').trim());
  const extra = [...locKeys].filter((k) => !baseKeys.has(k));
  return { ok: missing.length === 0, totalKeys: baseKeys.size, missing, extra };
}
