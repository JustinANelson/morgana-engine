#!/usr/bin/env node
// Static reachability & softlock fuzzer for Morgana Engine games.
// Checks map/warp reachability, blocked/out-of-bounds warp destinations, item obtainability, and event dead-ends.
import fs from 'node:fs';
import path from 'node:path';

function readJsonDir(dir) {
  if (!fs.existsSync(dir)) return [];
  const out = [];
  for (const file of fs.readdirSync(dir).sort()) {
    if (!file.endsWith('.json')) continue;
    try {
      out.push({ file, doc: JSON.parse(fs.readFileSync(path.join(dir, file), 'utf8')) });
    } catch { /* skip malformed JSON; game-dev check reports syntax errors */ }
  }
  return out;
}

function isTileBlocked(mapDoc, x, y) {
  const attrs = mapDoc.tiles?.attributes || [];
  const rows = mapDoc.tiles?.attributeRows || [];
  if (y < 0 || y >= rows.length) return false;
  const cols = String(rows[y]).split(',');
  if (x < 0 || x >= cols.length) return false;
  const idx = Number(cols[x] || 0);
  return idx > 0 && attrs[idx - 1]?._type === 'blocked';
}

function extractWarps(mapDoc) {
  const warps = [];
  const attrs = mapDoc.tiles?.attributes || [];
  const rows = mapDoc.tiles?.attributeRows || [];
  for (let y = 0; y < rows.length; y++) {
    const cols = String(rows[y]).split(',');
    for (let x = 0; x < cols.length; x++) {
      const idx = Number(cols[x] || 0);
      const a = idx > 0 ? attrs[idx - 1] : null;
      if (a && a._type === 'warp' && Number(a.targetMapId) > 0) {
        warps.push({ fromX: x, fromY: y, targetMapId: Number(a.targetMapId), targetX: Number(a.targetX ?? 0), targetY: Number(a.targetY ?? 0) });
      }
    }
  }
  for (const dir of ['northMapId', 'southMapId', 'eastMapId', 'westMapId']) {
    const tid = Number(mapDoc.neighbors?.[dir] || 0);
    if (tid > 0) warps.push({ fromX: -1, fromY: -1, targetMapId: tid, targetX: -1, targetY: -1, neighbor: dir });
  }
  return warps;
}

/**
 * Analyzes a game directory for softlocks: unreachable maps, bad warp landings, unobtainable required items,
 * and broken event/dialogue references.
 */
export function analyzeGameReachability(gameDir) {
  const abs = path.resolve(gameDir);
  const dataDir = path.join(abs, 'data');
  const maps = new Map(readJsonDir(path.join(dataDir, 'maps')).map((m) => [Number(m.doc.id), m.doc]));
  const classes = readJsonDir(path.join(dataDir, 'classes')).map((c) => c.doc);
  const items = new Map(readJsonDir(path.join(dataDir, 'items')).map((i) => [Number(i.doc.id), i.doc]));
  const npcs = readJsonDir(path.join(dataDir, 'npcs')).map((n) => n.doc);
  const shops = readJsonDir(path.join(dataDir, 'shops')).map((s) => s.doc);
  const recipes = readJsonDir(path.join(dataDir, 'recipes')).map((r) => r.doc);
  const quests = readJsonDir(path.join(dataDir, 'quests')).map((q) => q.doc);
  const events = readJsonDir(path.join(dataDir, 'events')).map((e) => e.doc);
  const resources = readJsonDir(path.join(dataDir, 'resources')).map((r) => r.doc);

  let gameJson = {};
  const gjPath = path.join(abs, 'game.json');
  if (fs.existsSync(gjPath)) {
    try { gameJson = JSON.parse(fs.readFileSync(gjPath, 'utf8')); } catch { /* ignore */ }
  }

  const errors = [];
  const warnings = [];

  // 1. Map & warp reachability BFS
  const startMaps = new Set();
  for (const c of classes) if (Number(c.startMapId) > 0 && maps.has(Number(c.startMapId))) startMaps.add(Number(c.startMapId));
  if (startMaps.size === 0 && maps.size > 0) startMaps.add([...maps.keys()].sort((a, b) => a - b)[0]);

  const reachable = new Set(startMaps);
  const queue = [...startMaps];
  while (queue.length > 0) {
    const mid = queue.shift();
    const mapDoc = maps.get(mid);
    if (!mapDoc) continue;
    for (const w of extractWarps(mapDoc)) {
      const target = maps.get(w.targetMapId);
      if (!target) {
        errors.push({ code: 'WARP_MISSING_MAP', mapId: mid, targetMapId: w.targetMapId, hint: `Warp on map ${mid} points to missing map ${w.targetMapId}.` });
        continue;
      }
      if (!w.neighbor) {
        if (w.targetX < 0 || w.targetY < 0 || w.targetX >= Number(target.width || 0) || w.targetY >= Number(target.height || 0)) {
          errors.push({ code: 'WARP_OUT_OF_BOUNDS', mapId: mid, targetMapId: w.targetMapId, x: w.targetX, y: w.targetY, hint: `Warp lands outside map ${w.targetMapId} bounds.` });
        } else if (isTileBlocked(target, w.targetX, w.targetY)) {
          errors.push({ code: 'WARP_INTO_BLOCKED', mapId: mid, targetMapId: w.targetMapId, x: w.targetX, y: w.targetY, hint: `Warp from map ${mid} lands on a blocked tile (${w.targetX},${w.targetY}) on map ${w.targetMapId}.` });
        }
      }
      if (!reachable.has(w.targetMapId)) {
        reachable.add(w.targetMapId);
        queue.push(w.targetMapId);
      }
    }
  }

  for (const [mid, mapDoc] of maps.entries()) {
    if (!reachable.has(mid) && !mapDoc.instanced) {
      warnings.push({ code: 'MAP_UNREACHABLE', mapId: mid, name: mapDoc.name || '', hint: `Map ${mid} (${mapDoc.name || 'unnamed'}) is not reachable from any class start map via warps or neighbors.` });
    }
  }

  // 2. Item obtainability
  const obtainable = new Set();
  for (const s of shops) for (const row of (s.items || s.entries || [])) if (Number(row.itemId) > 0) obtainable.add(Number(row.itemId));
  for (const n of npcs) for (const d of (n.drops || [])) if (Number(d.itemId) > 0) obtainable.add(Number(d.itemId));
  for (const r of recipes) if (Number(r.resultItemId ?? r.outputItemId) > 0) obtainable.add(Number(r.resultItemId ?? r.outputItemId));
  for (const res of resources) if (Number(res.rewardItemId ?? res.itemId) > 0) obtainable.add(Number(res.rewardItemId ?? res.itemId));
  for (const crop of (gameJson.farming?.crops || [])) {
    if (Number(crop.produceItemId) > 0) obtainable.add(Number(crop.produceItemId));
    if (Number(crop.silverProduceItemId) > 0) obtainable.add(Number(crop.silverProduceItemId));
    if (Number(crop.goldProduceItemId) > 0) obtainable.add(Number(crop.goldProduceItemId));
    if (Number(crop.seedItemId) > 0) obtainable.add(Number(crop.seedItemId));
  }
  for (const c of classes) for (const sid of (c.startingItemIds || [])) if (Number(sid) > 0) obtainable.add(Number(sid));
  for (const ev of events) {
    for (const page of (ev.pages || [])) {
      for (const cmd of (page.commands || [])) {
        if (String(cmd._type || cmd.type || '').toLowerCase().includes('giveitem') && Number(cmd.itemId) > 0) obtainable.add(Number(cmd.itemId));
      }
    }
  }

  for (const r of recipes) {
    for (const ing of (r.ingredients || r.inputs || [])) {
      const iid = Number(ing.itemId || 0);
      if (iid > 0 && items.has(iid) && !obtainable.has(iid)) {
        warnings.push({ code: 'RECIPE_ITEM_UNOBTAINABLE', recipeId: r.id, itemId: iid, hint: `Recipe ${r.id} requires item ${iid} (${items.get(iid)?.name || ''}) with no detected shop/drop/recipe/resource/event source.` });
      }
    }
  }
  for (const q of quests) {
    for (const obj of (q.objectives || [])) {
      const t = String(obj.type || '').toUpperCase();
      if ((t === 'COLLECT' || t === 'ITEM' || t === 'DELIVER') && Number(obj.targetId) > 0 && !obtainable.has(Number(obj.targetId))) {
        warnings.push({ code: 'QUEST_ITEM_UNOBTAINABLE', questId: q.id, itemId: Number(obj.targetId), hint: `Quest ${q.id} asks for item ${obj.targetId} with no detected source.` });
      }
    }
  }

  // 3. Event dead-end / broken label checks
  for (const ev of events) {
    for (let pi = 0; pi < (ev.pages || []).length; pi++) {
      const cmds = ev.pages[pi].commands || [];
      const labels = new Set(cmds.filter((c) => c._type === 'label' || c.type === 'label').map((c) => String(c.name || c.label || '')));
      for (const c of cmds) {
        const type = String(c._type || c.type || '');
        if ((type === 'jump' || type === 'goto') && c.label && !labels.has(String(c.label))) {
          errors.push({ code: 'EVENT_BROKEN_LABEL', eventId: ev.id, page: pi, label: c.label, hint: `Event ${ev.id} page ${pi} jumps to missing label '${c.label}'.` });
        }
      }
    }
  }

  return {
    ok: errors.length === 0,
    stats: { maps: maps.size, reachableMaps: reachable.size, items: items.size, obtainableItems: obtainable.size, quests: quests.length, events: events.length },
    errors,
    warnings,
  };
}

if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1'))) {
  const args = process.argv.slice(2);
  const gameDir = args.find((a) => !a.startsWith('--'));
  if (!gameDir || args.includes('--help')) {
    console.log('Usage: node tools/morgana-ctl/fuzz-playtest.mjs <game-dir> [--out report.json]');
    process.exit(0);
  }
  const report = analyzeGameReachability(gameDir);
  const outIdx = args.indexOf('--out');
  if (outIdx >= 0 && args[outIdx + 1]) {
    fs.writeFileSync(path.resolve(args[outIdx + 1]), JSON.stringify(report, null, 2));
  }
  console.log(JSON.stringify(report, null, 2));
  process.exit(report.ok ? 0 : 1);
}
