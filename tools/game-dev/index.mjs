import { COLLECTIONS, extractLuaInfo, loadGame } from './lib/game-data.mjs';

function nextFreeId(docs) {
  let maxId = 0;
  for (const d of docs) {
    const id = Number(d.doc?.id ?? d.fileId ?? 0);
    if (Number.isFinite(id) && id > maxId) maxId = id;
  }
  return maxId + 1;
}

function collectHudSources(gameJson) {
  const sources = new Set();
  const walk = (node) => {
    if (!node || typeof node !== 'object') return;
    if (Array.isArray(node)) {
      for (const item of node) walk(item);
      return;
    }
    for (const [k, v] of Object.entries(node)) {
      if ((k === 'source' || k === 'showWhen' || k === 'enableWhen') && typeof v === 'string' && v.trim()) {
        sources.add(v.trim());
      } else {
        walk(v);
      }
    }
  };
  if (gameJson?.hud) walk(gameJson.hud);
  return [...sources].sort();
}

function extractWarpTargets(mapDoc) {
  const targets = new Set();
  const scanAttr = (attr) => {
    if (!attr || typeof attr !== 'object') return;
    const type = attr._type || attr.type;
    if (type === 'warp' && Number(attr.targetMapId) > 0) {
      targets.add(Number(attr.targetMapId));
    }
    if (Array.isArray(attr.extras)) {
      for (const e of attr.extras) scanAttr(e);
    }
  };
  if (Array.isArray(mapDoc?.tiles?.attributes)) {
    for (const a of mapDoc.tiles.attributes) scanAttr(a);
  }
  if (Array.isArray(mapDoc?.cells)) {
    for (const c of mapDoc.cells) scanAttr(c?.attribute);
  }
  return [...targets].sort((a, b) => a - b);
}

export function generateGameIndex(gameDir) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) {
    throw new Error(game.gameJsonError);
  }
  const gj = game.gameJson || {};
  const lines = [];

  lines.push(`# GAME_INDEX — ${gj.name || gj.id || 'Morgana Game'}`);
  lines.push('');
  lines.push(`- **Game ID**: \`${gj.id || 'unknown'}\``);
  if (gj.ui?.skin) lines.push(`- **UI Skin**: \`${gj.ui.skin}\``);
  if (gj.sprites?.cellWidth) lines.push(`- **Sprite Cell**: ${gj.sprites.cellWidth}x${gj.sprites.cellHeight || gj.sprites.cellWidth}`);
  if (Array.isArray(gj.capabilities)) lines.push(`- **Capabilities**: ${gj.capabilities.map((c) => `\`${c}\``).join(', ')}`);
  if (Array.isArray(gj.modules)) lines.push(`- **Modules**: ${gj.modules.map((m) => `\`${m}\``).join(', ')}`);
  lines.push('');

  lines.push('## Next Free IDs');
  lines.push('| Collection | Count | Next Free ID | File Pattern |');
  lines.push('| :--- | ---: | ---: | :--- |');
  for (const col of COLLECTIONS) {
    const docs = game.collections[col.dir] || [];
    const nextId = nextFreeId(docs);
    lines.push(`| \`${col.dir}\` | ${docs.length} | **${nextId}** | \`data/${col.dir}/${col.prefix}_${String(nextId).padStart(3, '0')}.json\` |`);
  }
  lines.push('');

  // Maps & connectivity
  const maps = game.collections.maps || [];
  if (maps.length > 0) {
    lines.push('## Maps & Connectivity');
    lines.push('| ID | Name | Size | Moral | Neighbors (N/E/S/W) | Warps To |');
    lines.push('| ---: | :--- | :--- | :--- | :--- | :--- |');
    for (const { doc } of maps) {
      const n = doc.neighbors || {};
      const neigh = [n.northMapId || 0, n.eastMapId || 0, n.southMapId || 0, n.westMapId || 0].join('/');
      const warps = extractWarpTargets(doc).join(', ') || '-';
      lines.push(`| ${doc.id} | ${doc.name || ''} | ${doc.width || 0}x${doc.height || 0} | ${doc.moral || ''} | ${neigh} | ${warps} |`);
    }
    lines.push('');
  }

  // Items
  const items = game.collections.items || [];
  if (items.length > 0) {
    lines.push('## Items');
    lines.push('| ID | Name | Type | Price | Icon |');
    lines.push('| ---: | :--- | :--- | ---: | ---: |');
    for (const { doc } of items) {
      lines.push(`| ${doc.id} | ${doc.name || ''} | ${doc.type || ''} | ${doc.price ?? 0} | ${doc.iconId ?? 0} |`);
    }
    lines.push('');
  }

  // NPCs
  const npcs = game.collections.npcs || [];
  if (npcs.length > 0) {
    lines.push('## NPCs');
    lines.push('| ID | Name | Behavior | Level | Sprite | Shop | Event |');
    lines.push('| ---: | :--- | :--- | ---: | ---: | ---: | ---: |');
    for (const { doc } of npcs) {
      lines.push(`| ${doc.id} | ${doc.name || ''} | ${doc.behavior || ''} | ${doc.level ?? 1} | ${doc.spriteId ?? 0} | ${doc.shopId ?? 0} | ${doc.eventId ?? 0} |`);
    }
    lines.push('');
  }

  // Compact tables for remaining populated collections
  for (const colName of ['classes', 'quests', 'shops', 'recipes', 'spells', 'resources', 'events', 'common_events', 'animations', 'action_skills', 'weapon_sets']) {
    const docs = game.collections[colName] || [];
    if (docs.length === 0) continue;
    lines.push(`## ${colName}`);
    for (const { doc, file } of docs) {
      lines.push(`- \`#${doc.id}\` **${doc.name || file}**`);
    }
    lines.push('');
  }

  // Lua inventory
  if (game.scripts.length > 0) {
    const lua = extractLuaInfo(game.scripts);
    lines.push('## Lua Scripts');
    lines.push(`- **Files**: ${game.scripts.map((s) => `\`${s.file}\``).join(', ')}`);
    if (lua.hooks.length > 0) lines.push(`- **Hooks**: ${lua.hooks.map((h) => `\`register.${h}\``).join(', ')}`);
    if (lua.playerVars.length > 0) lines.push(`- **Player Variables**: ${lua.playerVars.map((v) => `\`${v}\``).join(', ')}`);
    if (lua.worldTextKeys.length > 0) lines.push(`- **World Text Keys**: ${lua.worldTextKeys.map((k) => `\`${k}\``).join(', ')}`);
    if (lua.stateKeys.length > 0) lines.push(`- **State Keys**: ${lua.stateKeys.map((k) => `\`${k}\``).join(', ')}`);
    lines.push('');
  }

  // HUD sources
  const hudSources = collectHudSources(gj);
  if (hudSources.length > 0) {
    lines.push('## HUD Sources (`game.json`)');
    lines.push(hudSources.map((s) => `\`${s}\``).join(', '));
    lines.push('');
  }

  return lines.join('\n');
}
