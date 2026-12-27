import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { LUA_CAPABILITY_MAP } from './lib/game-data.mjs';

const DEFAULT_ENGINE_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../..');

const FALLBACK_REGISTER_HOOKS = [
  'action', 'action_gate', 'combat', 'combat_observer', 'command',
  'event_command', 'event_condition', 'formula', 'item_use', 'may_fight',
  'monster', 'npc_talk', 'object_gate', 'object_use', 'on_enter_tile',
  'on_interrupt', 'on_kill', 'plugin', 'requirement', 'schedule', 'tick', 'warp',
];

const FALLBACK_FORBIDDEN_GLOBALS = [
  'io', 'os', 'package', 'require', 'dofile', 'loadfile',
  'load', 'loadstring', 'debug', 'collectgarbage',
];

const WORLD_PROPERTIES = new Set(['tick', 'now_ms', 'clock']);

/**
 * Extracts Morgana Engine's Lua API surface (`register.*`, `world.*`, and forbidden globals)
 * directly from `script-luak` Kotlin sources when available, with a built-in fallback.
 */
export function extractEngineLuaApi(engineRoot = DEFAULT_ENGINE_ROOT) {
  const luakDir = path.join(engineRoot, 'script-luak/src/main/kotlin/com/morgana/script/luak');

  const registerHooks = new Set();
  const worldMembers = new Set();
  const worldDocs = {};
  const forbiddenGlobals = new Set();
  let source = 'fallback';

  if (fs.existsSync(luakDir)) {
    const ktFiles = fs.readdirSync(luakDir).filter((f) => f.endsWith('.kt')).sort();
    const combinedSrc = ktFiles.map((f) => fs.readFileSync(path.join(luakDir, f), 'utf8')).join('\n');
    source = 'engine-sources';

    for (const m of combinedSrc.matchAll(/reg\.set\("([a-z0-9_]+)"/g)) {
      registerHooks.add(m[1]);
    }
    const lines = combinedSrc.split(/\r?\n/);
    for (let i = 0; i < lines.length; i++) {
      const m = lines[i].match(/world\.set\("([a-z0-9_]+)"/);
      if (!m) continue;
      const name = m[1];
      worldMembers.add(name);
      // Capture adjacent // comment lines describing the signature.
      const commentLines = [];
      for (let j = i - 1; j >= Math.max(0, i - 4); j--) {
        const t = lines[j].trim();
        if (t.startsWith('//')) commentLines.unshift(t.slice(2).trim());
        else if (t === '') continue;
        else break;
      }
      if (commentLines.length > 0 && !worldDocs[name]) {
        worldDocs[name] = commentLines.join(' ');
      }
    }

    const forbiddenMatch = combinedSrc.match(/FORBIDDEN_GLOBALS\s*=\s*listOf\(([\s\S]*?)\)/);
    if (forbiddenMatch) {
      for (const m of forbiddenMatch[1].matchAll(/"([a-z0-9_]+)"/g)) {
        forbiddenGlobals.add(m[1]);
      }
    }
  }

  if (registerHooks.size === 0) {
    for (const h of FALLBACK_REGISTER_HOOKS) registerHooks.add(h);
  }
  if (forbiddenGlobals.size === 0) {
    for (const g of FALLBACK_FORBIDDEN_GLOBALS) forbiddenGlobals.add(g);
  }

  return {
    source,
    registerHooks: [...registerHooks].sort(),
    worldMembers: [...worldMembers].sort(),
    worldDocs,
    worldProperties: [...WORLD_PROPERTIES].filter((p) => worldMembers.size === 0 || worldMembers.has(p)).sort(),
    forbiddenGlobals: [...forbiddenGlobals].sort(),
  };
}

/**
 * Strips Lua comments and string literals so static checks do not produce false positives.
 * Preserves line structure by replacing stripped spans with spaces (keeping newlines).
 */
export function stripLuaCommentsAndStrings(src) {
  let out = '';
  let i = 0;
  const n = src.length;

  while (i < n) {
    const ch = src[i];

    // Comments: --[[...]] or --...
    if (ch === '-' && src[i + 1] === '-') {
      const longOpen = src.slice(i + 2).match(/^\[(=*)\[/);
      if (longOpen) {
        const eq = longOpen[1];
        const closeTag = `]${eq}]`;
        const start = i + 2 + longOpen[0].length;
        const end = src.indexOf(closeTag, start);
        const stop = end === -1 ? n : end + closeTag.length;
        out += src.slice(i, stop).replace(/[^\n]/g, ' ');
        i = stop;
        continue;
      }
      const nl = src.indexOf('\n', i);
      const stop = nl === -1 ? n : nl;
      out += ' '.repeat(stop - i);
      i = stop;
      continue;
    }

    // Long strings: [[...]] or [=[...]=]
    if (ch === '[') {
      const longOpen = src.slice(i).match(/^\[(=*)\[/);
      if (longOpen) {
        const eq = longOpen[1];
        const closeTag = `]${eq}]`;
        const start = i + longOpen[0].length;
        const end = src.indexOf(closeTag, start);
        const stop = end === -1 ? n : end + closeTag.length;
        out += src.slice(i, stop).replace(/[^\n]/g, ' ');
        i = stop;
        continue;
      }
    }

    // Short strings: "..." or '...'
    if (ch === '"' || ch === "'") {
      const quote = ch;
      let j = i + 1;
      while (j < n) {
        if (src[j] === '\\') {
          j += 2;
          continue;
        }
        if (src[j] === quote || src[j] === '\n') {
          if (src[j] === quote) j++;
          break;
        }
        j++;
      }
      out += ' '.repeat(j - i);
      i = j;
      continue;
    }

    out += ch;
    i++;
  }

  return out;
}

/**
 * Static linter for Morgana Engine sandboxed Lua scripts.
 * Checks for forbidden sandbox globals and unknown `register.*` / `world.*` calls.
 */
export function lintLuaScript(fileName, source, api = extractEngineLuaApi()) {
  const errors = [];
  const warnings = [];
  const clean = stripLuaCommentsAndStrings(source || '');
  const tag = `scripts/${fileName}`;

  const forbiddenNamespaces = new Set(
    (api.forbiddenGlobals || []).filter((g) => ['io', 'os', 'package', 'debug'].includes(g)),
  );
  const forbiddenCalls = new Set(
    (api.forbiddenGlobals || []).filter((g) => !forbiddenNamespaces.has(g)),
  );

  if (forbiddenNamespaces.size > 0) {
    const nsPattern = new RegExp(`\\b(${[...forbiddenNamespaces].join('|')})\\s*[.:]`, 'g');
    const seen = new Set();
    for (const m of clean.matchAll(nsPattern)) {
      if (!seen.has(m[1])) {
        seen.add(m[1]);
        errors.push(`${tag}: uses sandbox-forbidden library "${m[1]}"`);
      }
    }
  }

  if (forbiddenCalls.size > 0) {
    const callPattern = new RegExp(`(^|[^.\\w])(${[...forbiddenCalls].join('|')})\\s*\\(`, 'gm');
    const seen = new Set();
    for (const m of clean.matchAll(callPattern)) {
      if (!seen.has(m[2])) {
        seen.add(m[2]);
        errors.push(`${tag}: calls sandbox-forbidden global "${m[2]}()"`);
      }
    }
  }

  const mathRand = clean.match(/\bmath\.(random|randomseed)\b/);
  if (mathRand) {
    errors.push(`${tag}: uses disabled "math.${mathRand[1]}" (use world.random instead)`);
  }

  if (api.registerHooks && api.registerHooks.length > 0) {
    const validHooks = new Set(api.registerHooks);
    const seen = new Set();
    for (const m of clean.matchAll(/\bregister\.([a-zA-Z_][a-zA-Z0-9_]*)\b/g)) {
      const hook = m[1];
      if (!validHooks.has(hook) && !seen.has(hook)) {
        seen.add(hook);
        warnings.push(`${tag}: unknown register hook "register.${hook}"`);
      }
    }
  }

  if (api.worldMembers && api.worldMembers.length > 0) {
    const validWorld = new Set(api.worldMembers);
    const seen = new Set();
    for (const m of clean.matchAll(/\bworld\.([a-zA-Z_][a-zA-Z0-9_]*)\b/g)) {
      const member = m[1];
      if (!validWorld.has(member) && !seen.has(member)) {
        seen.add(member);
        warnings.push(`${tag}: unknown world member "world.${member}"`);
      }
    }
  }

  return { errors, warnings };
}

/**
 * Generates LuaLS `---@meta` definitions (`types/morgana.lua`) and `.luarc.json`
 * from Morgana Engine's Lua API.
 */
export function generateLuaTypes(gameDir, opts = {}) {
  const absDir = path.resolve(gameDir);
  const api = opts.api || extractEngineLuaApi(opts.engineRoot);

  const lines = [
    '---@meta',
    '-- Auto-generated by Morgana Engine (game-dev lua-types). Do not edit by hand.',
    '',
    '---@class MorganaClock',
    '---@field day integer',
    '---@field day_of_season integer',
    '---@field season string',
    '---@field season_index integer',
    '---@field year integer',
    '---@field time_of_day integer',
    '---@field phase string',
    '---@field light number',
    '---@field text string',
    '',
    '---@class MorganaWorld',
  ];

  for (const member of api.worldMembers) {
    const doc = api.worldDocs?.[member];
    const cap = LUA_CAPABILITY_MAP[member];
    if (doc) lines.push(`--- ${doc}`);
    if (cap) lines.push(`--- Requires capability: "${cap}" in game.json.`);
    if (member === 'clock') {
      lines.push('---@field clock MorganaClock');
    } else if (member === 'tick' || member === 'now_ms') {
      lines.push(`---@field ${member} integer`);
    } else {
      lines.push(`---@field ${member} fun(...): any`);
    }
  }

  lines.push('');
  lines.push('---@class MorganaRegister');
  for (const hook of api.registerHooks) {
    lines.push(`---@field ${hook} fun(...)`);
  }

  lines.push('');
  lines.push('---@type MorganaRegister');
  lines.push('register = {}');
  lines.push('');
  lines.push('---@type table<string, any>');
  lines.push('shared = {}');
  lines.push('');
  lines.push('---@type MorganaWorld');
  lines.push('world = {}');
  lines.push('');

  const metaContent = lines.join('\n');

  const luarcPath = path.join(absDir, '.luarc.json');
  let luarcObj = {
    $schema: 'https://raw.githubusercontent.com/LuaLS/vscode-lua/master/setting/schema.json',
    'runtime.version': 'Lua 5.2',
    'workspace.library': ['types'],
    'workspace.checkThirdParty': false,
    'diagnostics.globals': ['register', 'shared', 'world'],
  };

  if (!opts.force && fs.existsSync(luarcPath)) {
    try {
      const existing = JSON.parse(fs.readFileSync(luarcPath, 'utf8'));
      luarcObj = { ...existing, ...luarcObj };
      const libs = Array.isArray(existing['workspace.library']) ? existing['workspace.library'] : [];
      if (!libs.includes('types')) {
        luarcObj['workspace.library'] = [...libs, 'types'];
      } else {
        luarcObj['workspace.library'] = libs;
      }
    } catch {
      // Replace malformed .luarc.json cleanly
    }
  }

  const luarcContent = JSON.stringify(luarcObj, null, 2) + '\n';
  const typesPath = path.join(absDir, 'types', 'morgana.lua');

  if (opts.write) {
    fs.mkdirSync(path.dirname(typesPath), { recursive: true });
    fs.writeFileSync(typesPath, metaContent, 'utf8');
    fs.writeFileSync(luarcPath, luarcContent, 'utf8');
  }

  return {
    api,
    typesPath,
    luarcPath,
    metaContent,
    luarcContent,
    wrote: Boolean(opts.write),
  };
}
