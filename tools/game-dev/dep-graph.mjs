import fs from 'node:fs';
import path from 'node:path';
import { loadGame } from './lib/game-data.mjs';

function addEdge(map, key, kind, role, source) {
  if (!key) return;
  const mapKey = `${kind}:${key}`;
  if (!map.has(mapKey)) {
    map.set(mapKey, { key, kind, writers: new Set(), readers: new Set() });
  }
  const entry = map.get(mapKey);
  if (role === 'write') entry.writers.add(source);
  else entry.readers.add(source);
}

function walkEventCommands(cmds, eventTag, graph) {
  for (const cmd of cmds || []) {
    if (!cmd || typeof cmd !== 'object') continue;
    const t = cmd._type;
    if (t === 'set_switch') addEdge(graph, cmd.switchId, 'switch', 'write', eventTag);
    else if (t === 'set_variable' || t === 'add_variable') addEdge(graph, cmd.variableId, 'var', 'write', eventTag);
    else if (t === 'start_quest' || t === 'complete_quest') addEdge(graph, `quest_${cmd.questId}`, 'quest', 'write', eventTag);
    else if (t === 'if') {
      const conds = [cmd.condition, ...(cmd.extraConditions || [])].filter(Boolean);
      for (const c of conds) {
        if (c.type === 'SWITCH') addEdge(graph, c.key, 'switch', 'read', eventTag);
        else if (c.type === 'VARIABLE') addEdge(graph, c.key, 'var', 'read', eventTag);
        else if (c.type === 'QUEST') addEdge(graph, `quest_${c.targetId}`, 'quest', 'read', eventTag);
      }
      walkEventCommands(cmd.then, eventTag, graph);
      walkEventCommands(cmd.otherwise, eventTag, graph);
    } else if (t === 'dialogue') {
      for (const ch of cmd.choices || []) {
        walkEventCommands(ch.commands, eventTag, graph);
      }
    }
  }
}

/**
 * Analyzes flag, switch, variable, world_text, and quest dependencies across
 * `game.json`, `events/`, `common_events/`, `quests/`, and `scripts/*.lua`.
 */
export function analyzeDependencies(gameDir) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) {
    return { ok: false, error: game.gameJsonError, keys: [], orphanedReaders: [], orphanedWriters: [] };
  }

  const graph = new Map();

  for (const flag of game.gameJson?.worldFlags?.flags || []) {
    const id = typeof flag === 'string' ? flag : flag?.id;
    if (id) addEdge(graph, id, 'flag', 'write', 'game.json:worldFlags');
  }

  for (const q of game.collections.quests || []) {
    if (q.doc?.id > 0) addEdge(graph, `quest_${q.doc.id}`, 'quest', 'write', `data/quests/${q.file}`);
  }

  for (const ev of [...(game.collections.events || []), ...(game.collections.common_events || [])]) {
    const tag = ev.file;
    for (const page of ev.doc?.pages || []) {
      if (page.condition?.requiredSwitchId) addEdge(graph, page.condition.requiredSwitchId, 'switch', 'read', tag);
      if (page.condition?.variableId) addEdge(graph, page.condition.variableId, 'var', 'read', tag);
      if (page.condition?.requiredQuestId > 0) addEdge(graph, `quest_${page.condition.requiredQuestId}`, 'quest', 'read', tag);
      walkEventCommands(page.commands, tag, graph);
    }
    if (Array.isArray(ev.doc?.commands)) {
      walkEventCommands(ev.doc.commands, tag, graph);
    }
  }

  for (const s of game.scripts || []) {
    const src = s.content || '';
    const tag = `scripts/${s.file}`;
    for (const m of src.matchAll(/\bworld\.set_variable\s*\([^,]+,\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'var', 'write', tag);
    for (const m of src.matchAll(/\bworld\.get_variable\s*\([^,]+,\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'var', 'read', tag);
    for (const m of src.matchAll(/\bworld\.set_world_text\s*\(\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'world_text', 'write', tag);
    for (const m of src.matchAll(/\bworld\.get_world_text\s*\(\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'world_text', 'read', tag);
    for (const m of src.matchAll(/\bworld\.set_flag\s*\(\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'flag', 'write', tag);
    for (const m of src.matchAll(/\bworld\.flag\s*\(\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'flag', 'read', tag);
    for (const m of src.matchAll(/\bworld\.set_state\s*\(\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'state', 'write', tag);
    for (const m of src.matchAll(/\bworld\.get_state\s*\(\s*["']([^"']+)["']/g)) addEdge(graph, m[1], 'state', 'read', tag);
  }

  const keys = [...graph.values()]
    .map((e) => ({
      key: e.key,
      kind: e.kind,
      writers: [...e.writers].sort(),
      readers: [...e.readers].sort(),
    }))
    .sort((a, b) => a.kind.localeCompare(b.kind) || a.key.localeCompare(b.key));

  const orphanedReaders = keys.filter((k) => k.readers.length > 0 && k.writers.length === 0);
  const orphanedWriters = keys.filter((k) => k.writers.length > 0 && k.readers.length === 0);

  return { ok: true, keys, orphanedReaders, orphanedWriters };
}

export function formatMermaidGraph(dep) {
  const lines = ['flowchart LR'];
  let idx = 0;
  const idMap = new Map();
  const nodeId = (label) => {
    if (!idMap.has(label)) idMap.set(label, `n${++idx}`);
    return idMap.get(label);
  };
  for (const k of dep.keys) {
    const kId = nodeId(`${k.kind}:${k.key}`);
    lines.push(`  ${kId}["${k.kind}: ${k.key.replace(/"/g, "'")}"]`);
    for (const w of k.writers) lines.push(`  ${nodeId(w)}["${w}"] -->|writes| ${kId}`);
    for (const r of k.readers) lines.push(`  ${kId} -->|reads| ${nodeId(r)}["${r}"]`);
  }
  return lines.join('\n') + '\n';
}

function escapeHtml(s) {
  return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

/**
 * Generates an interactive HTML world-seam & warp graph for all maps in `gameDir`.
 */
export function buildWorldMapHtml(gameDir, outPath) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) throw new Error(game.gameJsonError);

  const maps = (game.collections.maps || []).map((m) => m.doc).filter(Boolean);
  const byId = new Map(maps.map((m) => [Number(m.id), m]));

  // Grid placement: BFS from first map using cardinal neighbors, fallback row layout
  const pos = new Map();
  if (maps.length > 0) {
    const queue = [{ id: Number(maps[0].id), gx: 0, gy: 0 }];
    pos.set(Number(maps[0].id), { gx: 0, gy: 0 });
    const dirs = [
      ['northMapId', 0, -1],
      ['southMapId', 0, 1],
      ['eastMapId', 1, 0],
      ['westMapId', -1, 0],
    ];
    while (queue.length > 0) {
      const cur = queue.shift();
      const doc = byId.get(cur.id);
      if (!doc?.neighbors) continue;
      for (const [field, dx, dy] of dirs) {
        const nid = Number(doc.neighbors[field] || 0);
        if (nid > 0 && byId.has(nid) && !pos.has(nid)) {
          pos.set(nid, { gx: cur.gx + dx, gy: cur.gy + dy });
          queue.push({ id: nid, gx: cur.gx + dx, gy: cur.gy + dy });
        }
      }
    }
    let extraX = 0;
    for (const m of maps) {
      const id = Number(m.id);
      if (!pos.has(id)) {
        pos.set(id, { gx: extraX++, gy: 3 });
      }
    }
  }

  let minX = 0, minY = 0, maxX = 0, maxY = 0;
  for (const p of pos.values()) {
    minX = Math.min(minX, p.gx); minY = Math.min(minY, p.gy);
    maxX = Math.max(maxX, p.gx); maxY = Math.max(maxY, p.gy);
  }

  const cellW = 220, cellH = 120, pad = 40;
  const svgW = (maxX - minX + 1) * cellW + pad * 2;
  const svgH = (maxY - minY + 1) * cellH + pad * 2;
  const center = (id) => {
    const p = pos.get(id);
    return { x: pad + (p.gx - minX) * cellW + 90, y: pad + (p.gy - minY) * cellH + 40 };
  };

  const edges = [];
  const oppMap = { northMapId: 'southMapId', southMapId: 'northMapId', eastMapId: 'westMapId', westMapId: 'eastMapId' };
  for (const m of maps) {
    const id = Number(m.id);
    const c1 = center(id);
    for (const [dir, opp] of Object.entries(oppMap)) {
      const tid = Number(m.neighbors?.[dir] || 0);
      if (tid > 0 && byId.has(tid)) {
        const c2 = center(tid);
        const reciprocal = Number(byId.get(tid).neighbors?.[opp] || 0) === id;
        edges.push(`<line x1="${c1.x}" y1="${c1.y}" x2="${c2.x}" y2="${c2.y}" stroke="${reciprocal ? '#4ade80' : '#f87171'}" stroke-width="2" ${reciprocal ? '' : 'stroke-dasharray="5,4"'} />`);
      }
    }
    const warps = [];
    for (const a of m.tiles?.attributes || []) if ((a._type || a.type) === 'warp') warps.push(a);
    for (const c of m.cells || []) if ((c?.attribute?._type || c?.attribute?.type) === 'warp') warps.push(c.attribute);
    for (const w of warps) {
      const tid = Number(w.targetMapId || 0);
      if (tid > 0 && byId.has(tid) && tid !== id) {
        const c2 = center(tid);
        edges.push(`<line x1="${c1.x}" y1="${c1.y}" x2="${c2.x}" y2="${c2.y}" stroke="#38bdf8" stroke-width="1.5" stroke-dasharray="3,3" />`);
      }
    }
  }

  const nodes = maps.map((m) => {
    const id = Number(m.id);
    const c = center(id);
    return `<g><rect x="${c.x - 85}" y="${c.y - 32}" width="170" height="64" rx="8" fill="#182030" stroke="#e0a458" stroke-width="1.5"/><text x="${c.x}" y="${c.y - 6}" text-anchor="middle" fill="#f8fafc" font-size="13" font-weight="600">#${id} ${escapeHtml(m.name || '')}</text><text x="${c.x}" y="${c.y + 14}" text-anchor="middle" fill="#9aa8bf" font-size="11">${m.width || 0}x${m.height || 0}</text></g>`;
  });

  const html = `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><title>${escapeHtml(game.gameJson?.name || 'World')} — Seam &amp; Warp Map</title>
<style>body{font-family:system-ui,sans-serif;background:#0f141e;color:#e6edf7;margin:20px}svg{background:#090c12;border:1px solid #283349;border-radius:8px;max-width:100%;height:auto}.legend{color:#9aa8bf;font-size:13px;margin-bottom:12px}</style>
</head><body>
<h1>${escapeHtml(game.gameJson?.name || 'World')} — Seam &amp; Warp Map</h1>
<p class="legend">Green = reciprocal seam · Red dashed = broken seam · Blue dotted = warp</p>
<svg width="${svgW}" height="${svgH}" viewBox="0 0 ${svgW} ${svgH}">${edges.join('')}${nodes.join('')}</svg>
</body></html>\n`;

  const absOut = path.resolve(outPath);
  fs.mkdirSync(path.dirname(absOut), { recursive: true });
  fs.writeFileSync(absOut, html, 'utf8');
  return { outPath: absOut, mapCount: maps.length };
}
