import { COLLECTIONS, LUA_CAPABILITY_MAP, extractLuaInfo, loadGame } from './lib/game-data.mjs';
import { extractEngineLuaApi, lintLuaScript } from './lua-tools.mjs';
import { loadEngineSchema, validateAgainstSchema } from './lib/schema-validate.mjs';

function scanEventCommands(cmds, onCmd) {
  if (!Array.isArray(cmds)) return;
  for (const c of cmds) {
    if (!c || typeof c !== 'object') continue;
    onCmd(c);
    if (Array.isArray(c.choices)) {
      for (const ch of c.choices) scanEventCommands(ch?.commands, onCmd);
    }
    if (Array.isArray(c.then)) scanEventCommands(c.then, onCmd);
    if (Array.isArray(c.otherwise)) scanEventCommands(c.otherwise, onCmd);
    if (Array.isArray(c.commands)) scanEventCommands(c.commands, onCmd);
  }
}

function scanMapAttributes(mapDoc, onAttr) {
  const visit = (attr, x, y) => {
    if (!attr || typeof attr !== 'object') return;
    onAttr(attr, x, y);
    if (Array.isArray(attr.extras)) {
      for (const e of attr.extras) visit(e, x, y);
    }
  };
  if (Array.isArray(mapDoc?.tiles?.attributes)) {
    for (const a of mapDoc.tiles.attributes) {
      visit(a, a?.x, a?.y);
    }
  }
  if (Array.isArray(mapDoc?.cells)) {
    for (const c of mapDoc.cells) {
      visit(c?.attribute, c?.x, c?.y);
    }
  }
}

export function checkGame(gameDir) {
  const game = loadGame(gameDir);
  const errors = [];
  const warnings = [];

  if (game.gameJsonError) {
    errors.push(game.gameJsonError);
    return { ok: false, errors, warnings, stats: {} };
  }

  for (const pe of game.parseErrors) {
    errors.push(`${pe.file}: invalid JSON (${pe.error})`);
  }

  const gj = game.gameJson || {};
  if (!gj.id) warnings.push('game.json: missing "id"');
  if (!gj.name) warnings.push('game.json: missing "name"');

  // Schema-validate game.json when docs/schemas/game.schema.json is present
  const gameSchema = loadEngineSchema('game');
  if (gameSchema) {
    for (const err of validateAgainstSchema(gj, gameSchema).slice(0, 12)) {
      errors.push(`game.json${err}`);
    }
  }

  // Index documents by collection -> id -> doc and schema-validate each document
  const byId = {};
  for (const col of COLLECTIONS) {
    const map = new Map();
    const colSchema = loadEngineSchema(col.dir);
    for (const entry of game.collections[col.dir] || []) {
      const id = Number(entry.doc?.id ?? 0);
      if (entry.fileId !== null && id !== entry.fileId) {
        errors.push(`data/${col.dir}/${entry.file}: doc.id (${id}) does not match filename id (${entry.fileId})`);
      }
      if (!entry.doc?.name || !String(entry.doc.name).trim()) {
        warnings.push(`data/${col.dir}/${entry.file}: missing or empty "name"`);
      }
      if (colSchema) {
        for (const err of validateAgainstSchema(entry.doc, colSchema).slice(0, 8)) {
          errors.push(`data/${col.dir}/${entry.file}${err}`);
        }
      }
      if (id > 0) map.set(id, entry);
    }
    byId[col.dir] = map;
  }

  // NPCs cross-refs
  for (const entry of game.collections.npcs || []) {
    const d = entry.doc;
    const tag = `data/npcs/${entry.file}`;
    if (d.shopId > 0 && !byId.shops.has(d.shopId)) errors.push(`${tag}: unknown shopId ${d.shopId}`);
    if (d.eventId > 0 && !byId.events.has(d.eventId)) errors.push(`${tag}: unknown eventId ${d.eventId}`);
    for (const spId of d.spellIds || []) {
      if (spId > 0 && !byId.spells.has(spId)) errors.push(`${tag}: unknown spellId ${spId}`);
    }
    for (const drop of d.drops || []) {
      if (drop?.itemId > 0 && !byId.items.has(drop.itemId)) errors.push(`${tag}: drop references unknown itemId ${drop.itemId}`);
    }
    if (game.assets.sprites.present && d.spriteId > 0 && !game.assets.sprites.ids.has(d.spriteId)) {
      warnings.push(`${tag}: assets/sprites/${d.spriteId}.png not found`);
    }
  }

  // Items asset check
  for (const entry of game.collections.items || []) {
    const d = entry.doc;
    if (game.assets.icons.present && d.iconId > 0 && !game.assets.icons.ids.has(d.iconId)) {
      warnings.push(`data/items/${entry.file}: assets/icons/${d.iconId}.png not found`);
    }
  }

  // Shops cross-refs
  for (const entry of game.collections.shops || []) {
    const d = entry.doc;
    const entries = d.items || d.entries || [];
    for (const row of entries) {
      const itemId = Number(row?.itemId ?? 0);
      if (itemId > 0 && !byId.items.has(itemId)) {
        errors.push(`data/shops/${entry.file}: unknown itemId ${itemId}`);
      }
    }
  }

  // Recipes cross-refs
  for (const entry of game.collections.recipes || []) {
    const d = entry.doc;
    const tag = `data/recipes/${entry.file}`;
    const outId = Number(d.outputItemId ?? d.resultItemId ?? 0);
    if (outId > 0 && !byId.items.has(outId)) errors.push(`${tag}: unknown output itemId ${outId}`);
    for (const ing of d.ingredients || []) {
      const ingId = Number(ing?.itemId ?? 0);
      if (ingId > 0 && !byId.items.has(ingId)) errors.push(`${tag}: unknown ingredient itemId ${ingId}`);
    }
  }

  // Maps: bounds, spawns, neighbors, warps, tilesets
  for (const entry of game.collections.maps || []) {
    const m = entry.doc;
    const tag = `data/maps/${entry.file}`;
    const w = Number(m.width || 0);
    const h = Number(m.height || 0);

    for (const sp of m.npcSpawns || []) {
      if (sp.npcId > 0 && !byId.npcs.has(sp.npcId)) {
        errors.push(`${tag}: npcSpawn references unknown npcId ${sp.npcId}`);
      }
      if (w > 0 && h > 0 && (sp.x < 0 || sp.y < 0 || sp.x >= w || sp.y >= h)) {
        errors.push(`${tag}: npcSpawn (${sp.x},${sp.y}) is out of bounds (${w}x${h})`);
      }
    }

    const neigh = m.neighbors || {};
    const pairs = [
      ['northMapId', 'southMapId'],
      ['southMapId', 'northMapId'],
      ['eastMapId', 'westMapId'],
      ['westMapId', 'eastMapId'],
    ];
    for (const [dir, opp] of pairs) {
      const targetId = Number(neigh[dir] || 0);
      if (targetId > 0) {
        const target = byId.maps.get(targetId);
        if (!target) {
          warnings.push(`${tag}: ${dir} references missing map ${targetId}`);
        } else if (Number(target.doc.neighbors?.[opp] || 0) !== Number(m.id)) {
          warnings.push(`${tag}: ${dir}=${targetId} is not reciprocal (map ${targetId} has ${opp}=${target.doc.neighbors?.[opp] || 0})`);
        }
      }
    }

    scanMapAttributes(m, (attr) => {
      const type = attr._type || attr.type;
      if (type === 'warp') {
        const tmId = Number(attr.targetMapId || 0);
        if (tmId > 0) {
          const target = byId.maps.get(tmId);
          if (!target) {
            warnings.push(`${tag}: warp targets missing map ${tmId}`);
          } else {
            const tw = Number(target.doc.width || 0);
            const th = Number(target.doc.height || 0);
            const tx = Number(attr.targetX ?? 0);
            const ty = Number(attr.targetY ?? 0);
            if (tw > 0 && th > 0 && (tx < 0 || ty < 0 || tx >= tw || ty >= th)) {
              errors.push(`${tag}: warp destination (${tx},${ty}) is out of bounds for map ${tmId} (${tw}x${th})`);
            }
          }
        }
      }
    });

    if (game.assets.tilesets.present && Array.isArray(m.tiles?.palette)) {
      for (const p of m.tiles.palette) {
        const tid = Number(p?.tilesetId || 0);
        if (tid > 0 && !game.assets.tilesets.ids.has(tid)) {
          warnings.push(`${tag}: assets/tilesets/${tid}.png not found`);
        }
      }
    }
  }

  // Quests cross-refs
  for (const entry of game.collections.quests || []) {
    const q = entry.doc;
    const tag = `data/quests/${entry.file}`;
    for (const obj of q.objectives || []) {
      const tId = Number(obj?.targetId || 0);
      if (tId <= 0) continue;
      if (obj.type === 'KILL_NPC' && !byId.npcs.has(tId)) errors.push(`${tag}: objective references unknown npcId ${tId}`);
      if (obj.type === 'TALK_TO_NPC' && !byId.npcs.has(tId)) errors.push(`${tag}: objective references unknown npcId ${tId}`);
      if (obj.type === 'COLLECT_ITEM' && !byId.items.has(tId)) errors.push(`${tag}: objective references unknown itemId ${tId}`);
      if (obj.type === 'HARVEST_RESOURCE' && !byId.resources.has(tId)) errors.push(`${tag}: objective references unknown resourceId ${tId}`);
      if (obj.type === 'CRAFT_RECIPE' && !byId.recipes.has(tId)) errors.push(`${tag}: objective references unknown recipeId ${tId}`);
      if (obj.type === 'VISIT_MAP' && !byId.maps.has(tId)) warnings.push(`${tag}: objective references missing mapId ${tId}`);
    }
    for (const rew of q.reward?.items || []) {
      if (Number(rew?.itemId || 0) > 0 && !byId.items.has(Number(rew.itemId))) {
        errors.push(`${tag}: reward references unknown itemId ${rew.itemId}`);
      }
    }
    if (Number(q.reward?.teachSpellId || 0) > 0 && !byId.spells.has(Number(q.reward.teachSpellId))) {
      errors.push(`${tag}: reward references unknown teachSpellId ${q.reward.teachSpellId}`);
    }
  }

  // Spells cross-refs
  for (const entry of game.collections.spells || []) {
    const s = entry.doc;
    const tag = `data/spells/${entry.file}`;
    if (Number(s.animationId || 0) > 0 && byId.animations.size > 0 && !byId.animations.has(Number(s.animationId))) {
      warnings.push(`${tag}: references unknown animationId ${s.animationId}`);
    }
  }

  // Resources cross-refs
  for (const entry of game.collections.resources || []) {
    const r = entry.doc;
    const tag = `data/resources/${entry.file}`;
    if (Number(r.rewardItemId || 0) > 0 && !byId.items.has(Number(r.rewardItemId))) {
      errors.push(`${tag}: unknown rewardItemId ${r.rewardItemId}`);
    }
    for (const drop of r.bonusDrops || []) {
      if (Number(drop?.itemId || 0) > 0 && !byId.items.has(Number(drop.itemId))) {
        errors.push(`${tag}: bonusDrop references unknown itemId ${drop.itemId}`);
      }
    }
  }

  // Classes cross-refs
  for (const entry of game.collections.classes || []) {
    const c = entry.doc;
    const tag = `data/classes/${entry.file}`;
    if (Number(c.startMapId || 0) > 0 && byId.maps.size > 0 && !byId.maps.has(Number(c.startMapId))) {
      errors.push(`${tag}: unknown startMapId ${c.startMapId}`);
    }
    for (const st of c.startingItems || []) {
      const iid = Number(st?.itemId ?? st ?? 0);
      if (iid > 0 && !byId.items.has(iid)) errors.push(`${tag}: startingItems references unknown itemId ${iid}`);
    }
    for (const spId of c.startingSpellIds || []) {
      if (Number(spId) > 0 && !byId.spells.has(Number(spId))) errors.push(`${tag}: startingSpellIds references unknown spellId ${spId}`);
    }
  }

  // Events & Common Events command cross-refs
  const checkCmdRefs = (tag, c) => {
    const t = c._type || c.pkt;
    if ((t === 'give_item' || t === 'take_item') && Number(c.itemId || 0) > 0 && !byId.items.has(Number(c.itemId))) {
      errors.push(`${tag}: ${t} references unknown itemId ${c.itemId}`);
    } else if ((t === 'start_quest' || t === 'complete_quest') && Number(c.questId || 0) > 0 && !byId.quests.has(Number(c.questId))) {
      errors.push(`${tag}: ${t} references unknown questId ${c.questId}`);
    } else if (t === 'open_shop' && Number(c.shopId || 0) > 0 && !byId.shops.has(Number(c.shopId))) {
      errors.push(`${tag}: open_shop references unknown shopId ${c.shopId}`);
    } else if (t === 'teach_spell' && Number(c.spellId || 0) > 0 && !byId.spells.has(Number(c.spellId))) {
      errors.push(`${tag}: teach_spell references unknown spellId ${c.spellId}`);
    } else if (t === 'warp_player' && Number(c.mapId || 0) > 0 && byId.maps.size > 0 && !byId.maps.has(Number(c.mapId))) {
      warnings.push(`${tag}: warp_player references missing mapId ${c.mapId}`);
    } else if (t === 'run_common_event' && Number(c.commonEventId || 0) > 0 && !byId.common_events.has(Number(c.commonEventId))) {
      errors.push(`${tag}: run_common_event references unknown commonEventId ${c.commonEventId}`);
    }
  };
  for (const entry of game.collections.events || []) {
    const tag = `data/events/${entry.file}`;
    for (const page of entry.doc?.pages || []) {
      scanEventCommands(page?.commands, (c) => checkCmdRefs(tag, c));
    }
  }
  for (const entry of game.collections.common_events || []) {
    scanEventCommands(entry.doc?.commands, (c) => checkCmdRefs(`data/common_events/${entry.file}`, c));
  }

  // Farming crops cross-refs
  for (const crop of gj.farming?.crops || []) {
    const cid = crop?.id || '?';
    for (const key of ['seedItemId', 'produceItemId', 'silverProduceItemId', 'goldProduceItemId']) {
      const iid = Number(crop?.[key] || 0);
      if (iid > 0 && !byId.items.has(iid)) {
        errors.push(`game.json: farming crop "${cid}" ${key} references unknown itemId ${iid}`);
      }
    }
  }

  // Lua capability & static lint check
  if (game.scripts.length > 0) {
    if (Array.isArray(gj.capabilities)) {
      const caps = new Set(gj.capabilities);
      const lua = extractLuaInfo(game.scripts);
      for (const fn of lua.worldCalls) {
        const reqCap = LUA_CAPABILITY_MAP[fn];
        if (reqCap && !caps.has(reqCap)) {
          errors.push(`scripts/*.lua calls world.${fn}() which requires capability "${reqCap}" in game.json`);
        }
      }
    }
    const luaApi = extractEngineLuaApi();
    for (const script of game.scripts) {
      const lint = lintLuaScript(script.file, script.content, luaApi);
      errors.push(...lint.errors);
      warnings.push(...lint.warnings);
    }
  }

  // HUD clock check
  if (gj.hud && !gj.clock) {
    const hudText = JSON.stringify(gj.hud);
    if (/"clock:[a-z]+"/i.test(hudText)) {
      warnings.push('game.json: hud references clock:* source(s) without a "clock" section');
    }
  }

  return {
    ok: errors.length === 0,
    errors,
    warnings,
    stats: {
      maps: byId.maps.size,
      items: byId.items.size,
      npcs: byId.npcs.size,
      quests: byId.quests.size,
      scripts: game.scripts.length,
    },
  };
}
