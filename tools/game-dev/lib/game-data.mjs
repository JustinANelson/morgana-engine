import fs from 'node:fs';
import path from 'node:path';

export const COLLECTIONS = [
  { dir: 'maps', prefix: 'map' },
  { dir: 'classes', prefix: 'class' },
  { dir: 'items', prefix: 'item' },
  { dir: 'npcs', prefix: 'npc' },
  { dir: 'spells', prefix: 'spell' },
  { dir: 'shops', prefix: 'shop' },
  { dir: 'resources', prefix: 'resource' },
  { dir: 'recipes', prefix: 'recipe' },
  { dir: 'quests', prefix: 'quest' },
  { dir: 'events', prefix: 'event' },
  { dir: 'common_events', prefix: 'common_event' },
  { dir: 'animations', prefix: 'anim' },
  { dir: 'action_skills', prefix: 'action_skill' },
  { dir: 'weapon_sets', prefix: 'weapon_set' },
  { dir: 'tilesets', prefix: 'tileset' },
];

export const COLLECTION_BY_DIR = Object.fromEntries(COLLECTIONS.map((c) => [c.dir, c]));

export const LUA_CAPABILITY_MAP = {
  damage_player: 'damage',
  damage_npc: 'damage',
  heal_player: 'heal',
  heal_npc: 'heal',
  give_item: 'inventory',
  remove_item: 'inventory',
  warp_player: 'teleport',
  broadcast: 'message',
  send_message: 'message',
  open_window: 'message',
  close_window: 'message',
  npc_say: 'message',
  send_mail: 'message',
  floating_text: 'visual',
  trigger_animation: 'visual',
  animation: 'visual',
  skill_effect: 'visual',
  spawn_projectile: 'projectile',
  award_xp: 'progression',
  set_variable: 'progression',
  set_run_seed: 'progression',
  consume_vital: 'vital',
  place_object: 'state',
  remove_object: 'state',
  damage_object: 'state',
  heal_object: 'state',
  set_object_data: 'state',
  water_soil: 'state',
  set_world_text: 'state',
  set_companions: 'state',
  spawn_npc: 'state',
  remove_npc: 'state',
  despawn_npcs: 'state',
  reset_map: 'state',
  schedule_once: 'state',
  cancel_schedule: 'state',
  set_tile: 'tiles',
  set_tile_attribute: 'tiles',
  restore_tile: 'tiles',
};

export function findGameRoot(startPath) {
  if (!startPath) return null;
  let current = path.resolve(startPath);
  while (!fs.existsSync(current)) {
    const parent = path.dirname(current);
    if (parent === current) return null;
    current = parent;
  }
  try {
    if (!fs.statSync(current).isDirectory()) {
      current = path.dirname(current);
    }
  } catch {
    return null;
  }
  while (true) {
    if (fs.existsSync(path.join(current, 'game.json'))) {
      return current;
    }
    const parent = path.dirname(current);
    if (parent === current) break;
    current = parent;
  }
  return null;
}

function listNumericAssets(assetsDir, sub) {
  const dir = path.join(assetsDir, sub);
  if (!fs.existsSync(dir)) return { present: false, ids: new Set() };
  const ids = new Set();
  for (const name of fs.readdirSync(dir)) {
    const m = name.match(/^(\d+)\.png$/i);
    if (m) ids.add(Number(m[1]));
  }
  return { present: true, ids };
}

export function loadGame(gameDir) {
  const root = path.resolve(gameDir);
  const gameJsonPath = path.join(root, 'game.json');
  let gameJson = null;
  let gameJsonError = null;
  if (!fs.existsSync(gameJsonPath)) {
    gameJsonError = `Missing game.json in ${root}`;
  } else {
    try {
      gameJson = JSON.parse(fs.readFileSync(gameJsonPath, 'utf8'));
    } catch (err) {
      gameJsonError = `Invalid game.json: ${err.message}`;
    }
  }

  const collections = {};
  const parseErrors = [];
  for (const col of COLLECTIONS) {
    const colDir = path.join(root, 'data', col.dir);
    const docs = [];
    if (fs.existsSync(colDir)) {
      const files = fs.readdirSync(colDir).filter((f) => f.endsWith('.json')).sort();
      for (const file of files) {
        const full = path.join(colDir, file);
        try {
          const doc = JSON.parse(fs.readFileSync(full, 'utf8'));
          const m = file.match(/^([a-z_]+)_(\d+)\.json$/);
          docs.push({
            file,
            path: full,
            prefix: m ? m[1] : null,
            fileId: m ? Number(m[2]) : null,
            doc,
          });
        } catch (err) {
          parseErrors.push({ file: `data/${col.dir}/${file}`, error: err.message });
        }
      }
    }
    collections[col.dir] = docs;
  }

  const scripts = [];
  const scriptsDir = path.join(root, 'scripts');
  if (fs.existsSync(scriptsDir)) {
    for (const file of fs.readdirSync(scriptsDir).filter((f) => f.endsWith('.lua')).sort()) {
      const full = path.join(scriptsDir, file);
      scripts.push({ file, path: full, content: fs.readFileSync(full, 'utf8') });
    }
  }

  const assetsDir = path.join(root, 'assets');
  const assets = {
    icons: listNumericAssets(assetsDir, 'icons'),
    sprites: listNumericAssets(assetsDir, 'sprites'),
    tilesets: listNumericAssets(assetsDir, 'tilesets'),
    projectiles: listNumericAssets(assetsDir, 'projectiles'),
    animations: listNumericAssets(assetsDir, 'animations'),
  };

  return { root, gameJson, gameJsonError, collections, parseErrors, scripts, assets };
}

export function extractLuaInfo(scripts) {
  const hooks = new Set();
  const worldCalls = new Set();
  const playerVars = new Set();
  const worldTextKeys = new Set();
  const stateKeys = new Set();

  for (const s of scripts) {
    const src = s.content || '';
    for (const m of src.matchAll(/\bregister\.([a-z0-9_]+)\b/g)) {
      hooks.add(m[1]);
    }
    for (const m of src.matchAll(/\bworld\.([a-z0-9_]+)\s*\(/g)) {
      worldCalls.add(m[1]);
    }
    for (const m of src.matchAll(/\bworld\.set_variable\s*\([^,]+,\s*["']([^"']+)["']/g)) {
      playerVars.add(m[1]);
    }
    for (const m of src.matchAll(/\bworld\.(?:set_world_text|get_world_text)\s*\(\s*["']([^"']+)["']/g)) {
      worldTextKeys.add(m[1]);
    }
    for (const m of src.matchAll(/\bworld\.(?:set_state|get_state)\s*\(\s*["']([^"']+)["']/g)) {
      stateKeys.add(m[1]);
    }
  }

  return {
    hooks: [...hooks].sort(),
    worldCalls: [...worldCalls].sort(),
    playerVars: [...playerVars].sort(),
    worldTextKeys: [...worldTextKeys].sort(),
    stateKeys: [...stateKeys].sort(),
  };
}
