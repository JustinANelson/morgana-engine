import fs from 'node:fs';
import path from 'node:path';
import { loadGame } from './lib/game-data.mjs';

/**
 * Finds all references to `(type, id)` across collections, maps, game.json, and Lua scripts.
 */
export function findReferences(gameDir, type, id) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) throw new Error(game.gameJsonError);
  const targetId = Number(id);
  const kind = String(type || '').toLowerCase();
  const refs = [];

  if (kind === 'item') {
    for (const e of game.collections.shops || []) {
      for (const r of e.doc?.items || e.doc?.entries || []) {
        if (Number(r?.itemId) === targetId) refs.push(`data/shops/${e.file}`);
      }
    }
    for (const e of game.collections.recipes || []) {
      const outId = Number(e.doc?.outputItemId ?? e.doc?.resultItemId ?? 0);
      if (outId === targetId) refs.push(`data/recipes/${e.file} (output)`);
      for (const ing of e.doc?.ingredients || []) {
        if (Number(ing?.itemId) === targetId) refs.push(`data/recipes/${e.file} (ingredient)`);
      }
    }
    for (const e of game.collections.npcs || []) {
      for (const d of e.doc?.drops || []) {
        if (Number(d?.itemId) === targetId) refs.push(`data/npcs/${e.file} (drop)`);
      }
    }
    for (const e of game.collections.quests || []) {
      for (const r of e.doc?.reward?.items || []) {
        if (Number(r?.itemId) === targetId) refs.push(`data/quests/${e.file} (reward)`);
      }
    }
  } else if (kind === 'npc') {
    for (const e of game.collections.maps || []) {
      for (const sp of e.doc?.npcSpawns || []) {
        if (Number(sp?.npcId) === targetId) refs.push(`data/maps/${e.file} (${sp.x},${sp.y})`);
      }
    }
  } else if (kind === 'map') {
    for (const e of game.collections.maps || []) {
      const m = e.doc || {};
      for (const dir of ['northMapId', 'southMapId', 'eastMapId', 'westMapId']) {
        if (Number(m.neighbors?.[dir]) === targetId) refs.push(`data/maps/${e.file} (${dir})`);
      }
    }
  } else if (kind === 'tileset') {
    for (const e of game.collections.maps || []) {
      for (const p of e.doc?.tiles?.palette || []) {
        if (Number(p?.tilesetId) === targetId) refs.push(`data/maps/${e.file}`);
      }
    }
  }

  // Scan JSON + Lua text for explicit id mentions in events/scripts
  const numRx = new RegExp(`\\b${targetId}\\b`);
  for (const e of game.collections.events || []) {
    if (numRx.test(JSON.stringify(e.doc))) refs.push(`data/events/${e.file} (mention)`);
  }
  for (const s of game.scripts || []) {
    if (numRx.test(s.content || '')) refs.push(`scripts/${s.file} (mention)`);
  }

  return { type: kind, id: targetId, refs: [...new Set(refs)].sort() };
}

/**
 * Finds PNG assets under `assets/{icons,sprites,tilesets}` not referenced by any content document.
 */
export function findOrphanAssets(gameDir) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) throw new Error(game.gameJsonError);

  const usedIcons = new Set();
  for (const e of game.collections.items || []) if (e.doc?.iconId > 0) usedIcons.add(Number(e.doc.iconId));
  for (const e of game.collections.spells || []) if (e.doc?.iconId > 0) usedIcons.add(Number(e.doc.iconId));

  const usedSprites = new Set();
  for (const e of game.collections.npcs || []) if (e.doc?.spriteId > 0) usedSprites.add(Number(e.doc.spriteId));
  for (const e of game.collections.classes || []) if (e.doc?.spriteId > 0) usedSprites.add(Number(e.doc.spriteId));

  const usedTilesets = new Set();
  for (const e of game.collections.maps || []) {
    for (const p of e.doc?.tiles?.palette || []) {
      if (p?.tilesetId > 0) usedTilesets.add(Number(p.tilesetId));
    }
  }

  const orphans = [];
  const check = (cat, usedSet) => {
    const dir = path.join(game.root, 'assets', cat);
    if (!fs.existsSync(dir)) return;
    for (const f of fs.readdirSync(dir).sort()) {
      const m = f.match(/^(\d+)\.png$/i);
      if (m && !usedSet.has(Number(m[1]))) {
        orphans.push(`assets/${cat}/${f}`);
      }
    }
  };

  check('icons', usedIcons);
  check('sprites', usedSprites);
  check('tilesets', usedTilesets);

  return { gameDir: game.root, orphans };
}
