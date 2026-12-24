#!/usr/bin/env node
// Localization string extractor, merger, and validator for Morgana Engine.
//
// Usage:
//   node tools/i18n/extract.mjs                      # Extract C++ engine strings -> client-cpp/assets/lang/template.json
//   node tools/i18n/extract.mjs --game <dir>         # Extract game content strings -> <dir>/assets/lang/template.json
//   node tools/i18n/extract.mjs --out <path>         # Write template to a custom path
//   node tools/i18n/extract.mjs --merge <file.json>  # Merge extracted keys into an existing catalog without overwriting
//   node tools/i18n/extract.mjs --check <dir>        # Validate all catalogs in <dir> (excluding template.json)
//   node tools/i18n/extract.mjs --audit              # Report bare UI literals, template drift, and catalog coverage
//   node tools/i18n/extract.mjs --audit-strict       # Same as --audit, but exits non-zero on findings or errors

import fs from 'node:fs';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
import { auditClientLocalization } from './audit.mjs';

const PLACEHOLDER_RE = /^[A-Za-z0-9_.-]{1,64}$/;

/** Returns sorted unique `{name}` placeholder names in `text` (ignoring `{{` and `}}` escapes). */
export function extractPlaceholders(text) {
  const out = new Set();
  if (typeof text !== 'string') return [];
  for (let i = 0; i < text.length; i++) {
    if (text[i] === '{' && text[i + 1] === '{') {
      i++;
      continue;
    }
    if (text[i] !== '{') continue;
    const close = text.indexOf('}', i + 1);
    if (close === -1) break;
    const key = text.slice(i + 1, close);
    if (PLACEHOLDER_RE.test(key)) out.add(key);
    i = close;
  }
  return [...out].sort();
}

function unescapeCppString(raw) {
  let out = '';
  for (let i = 0; i < raw.length; i++) {
    const c = raw[i];
    if (c !== '\\' || i + 1 >= raw.length) {
      out += c;
      continue;
    }
    const n = raw[++i];
    if (n === 'n') out += '\n';
    else if (n === 'r') out += '\r';
    else if (n === 't') out += '\t';
    else if (n === '\\') out += '\\';
    else if (n === '"') out += '"';
    else if (n === "'") out += "'";
    else if (n === '0') out += '\0';
    else if (n === 'x') {
      const m = raw.slice(i + 1).match(/^[0-9a-fA-F]{1,2}/);
      if (m) {
        out += String.fromCharCode(parseInt(m[0], 16));
        i += m[0].length;
      } else {
        out += n;
      }
    } else if (n === 'u') {
      const m = raw.slice(i + 1).match(/^[0-9a-fA-F]{4}/);
      if (m) {
        out += String.fromCharCode(parseInt(m[0], 16));
        i += 4;
      } else {
        out += n;
      }
    } else {
      out += n;
    }
  }
  return out;
}

/** Strips C/C++ line and block comments while preserving string literals. */
function stripCppComments(src) {
  let out = '';
  let i = 0;
  while (i < src.length) {
    const c = src[i];
    const n = src[i + 1];
    if (c === '"' || c === "'") {
      const quote = c;
      out += src[i++];
      while (i < src.length) {
        if (src[i] === '\\' && i + 1 < src.length) {
          out += src[i++] + src[i++];
          continue;
        }
        out += src[i];
        if (src[i++] === quote) break;
      }
      continue;
    }
    if (c === '/' && n === '/') {
      while (i < src.length && src[i] !== '\n') i++;
      continue;
    }
    if (c === '/' && n === '*') {
      i += 2;
      while (i < src.length && !(src[i] === '*' && src[i + 1] === '/')) {
        if (src[i] === '\n') out += '\n';
        i++;
      }
      i += 2;
      continue;
    }
    out += src[i++];
  }
  return out;
}

function readStringLiteral(src, start) {
  let i = start;
  let combined = '';
  let foundAny = false;
  while (i < src.length) {
    while (i < src.length && /\s/.test(src[i])) i++;
    if (src[i] !== '"') break;
    foundAny = true;
    i++; // skip opening quote
    let raw = '';
    while (i < src.length) {
      if (src[i] === '\\' && i + 1 < src.length) {
        raw += src[i++] + src[i++];
        continue;
      }
      if (src[i] === '"') {
        i++;
        break;
      }
      raw += src[i++];
    }
    combined += unescapeCppString(raw);
  }
  return foundAny ? { value: combined, next: i } : null;
}

function skipWhitespace(src, i) {
  while (i < src.length && /\s/.test(src[i])) i++;
  return i;
}

function isIdentChar(c) {
  return !!c && /[A-Za-z0-9_]/.test(c);
}

/**
 * Extracts `tr`, `trf`, `N_`, `trc`, and `trn` calls with string literals from C++ source text.
 * Returns `{ strings: Record<string, string|string[]>, contexts: Record<string, Record<string, string>> }`.
 */
export function extractCppStringsFromSource(sourceText, into = { strings: new Map(), contexts: new Map(), warnings: [] }) {
  const src = stripCppComments(sourceText);
  const fnNames = ['trc', 'trn', 'trf', 'tr', 'N_'];

  for (let i = 0; i < src.length; i++) {
    const c = src[i];
    if (c === '"' || c === "'") {
      const quote = c;
      i++;
      while (i < src.length) {
        if (src[i] === '\\' && i + 1 < src.length) {
          i += 2;
          continue;
        }
        if (src[i] === quote) break;
        i++;
      }
      continue;
    }

    if (isIdentChar(src[i - 1])) continue;
    // Skip method/member definitions in headers like `tr(std::string_view ...)`
    if (src[i - 1] === ':' && src[i - 2] === ':') {
      // Allow `morgana::i18n::tr("...")`
    } else if (src[i - 1] === '.') {
      // Allow `loc.tr("...")`
    }

    let matched = null;
    for (const fn of fnNames) {
      if (src.startsWith(fn, i) && !isIdentChar(src[i + fn.length])) {
        const after = skipWhitespace(src, i + fn.length);
        if (src[after] === '(') {
          matched = { fn, argStart: after + 1 };
          break;
        }
      }
    }
    if (!matched) continue;

    // Skip function declarations/definitions (`const std::string& tr(std::string_view`)
    const before = src.slice(Math.max(0, i - 16), i).trimEnd();
    if (before.endsWith('inline') || before.endsWith('char*') || before.endsWith('string&') || before.endsWith('std::string')) {
      continue;
    }

    const arg1Pos = skipWhitespace(src, matched.argStart);
    const lit1 = readStringLiteral(src, arg1Pos);
    if (!lit1) {
      i = matched.argStart - 1;
      continue;
    }

    if (matched.fn === 'tr' || matched.fn === 'trf' || matched.fn === 'N_') {
      if (lit1.value.length > 0 && !into.strings.has(lit1.value)) {
        into.strings.set(lit1.value, '');
      }
      i = lit1.next - 1;
    } else if (matched.fn === 'trc') {
      const comma = skipWhitespace(src, lit1.next);
      if (src[comma] === ',') {
        const lit2 = readStringLiteral(src, comma + 1);
        if (lit2 && lit2.value.length > 0) {
          if (!into.contexts.has(lit1.value)) into.contexts.set(lit1.value, new Map());
          const ctxMap = into.contexts.get(lit1.value);
          if (!ctxMap.has(lit2.value)) ctxMap.set(lit2.value, '');
          i = lit2.next - 1;
          continue;
        }
      }
      i = lit1.next - 1;
    } else if (matched.fn === 'trn') {
      const comma = skipWhitespace(src, lit1.next);
      if (src[comma] === ',') {
        const lit2 = readStringLiteral(src, comma + 1);
        if (lit2 && lit1.value.length > 0) {
          into.strings.set(lit1.value, ['', '']);
          i = lit2.next - 1;
          continue;
        }
      }
      if (lit1.value.length > 0 && !into.strings.has(lit1.value)) {
        into.strings.set(lit1.value, ['', '']);
      }
      i = lit1.next - 1;
    }
  }
  return into;
}

function walkFiles(dir, exts, out = []) {
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      walkFiles(full, exts, out);
    } else if (exts.includes(path.extname(entry.name))) {
      out.push(full);
    }
  }
  return out;
}

function sortedTemplate(stringsMap, contextsMap) {
  const strings = {};
  for (const key of [...stringsMap.keys()].sort((a, b) => a.localeCompare(b))) {
    strings[key] = stringsMap.get(key);
  }
  const contexts = {};
  for (const ctx of [...contextsMap.keys()].sort((a, b) => a.localeCompare(b))) {
    const inner = {};
    const innerMap = contextsMap.get(ctx);
    for (const key of [...innerMap.keys()].sort((a, b) => a.localeCompare(b))) {
      inner[key] = innerMap.get(key);
    }
    contexts[ctx] = inner;
  }
  const result = { language: '', name: '', strings };
  if (Object.keys(contexts).length > 0) result.contexts = contexts;
  return result;
}

/** Extracts all translatable strings from a C++ source directory (e.g. `client-cpp/src`). */
export function extractCppStrings(srcDir) {
  const acc = { strings: new Map(), contexts: new Map(), warnings: [] };
  const files = walkFiles(srcDir, ['.cpp', '.hpp', '.h']).sort();
  for (const file of files) {
    // Skip Localization.hpp declarations/comments and i18n unit test files.
    const norm = file.replace(/\\/g, '/');
    if (norm.endsWith('/i18n/Localization.hpp') || norm.endsWith('/i18n/Localization.cpp')) continue;
    const text = fs.readFileSync(file, 'utf8');
    extractCppStringsFromSource(text, acc);
  }
  return sortedTemplate(acc.strings, acc.contexts);
}

function addText(stringsMap, val) {
  if (typeof val === 'string' && val.trim().length > 0 && !stringsMap.has(val)) {
    stringsMap.set(val, '');
  }
}

function readJsonSafe(file) {
  try {
    return JSON.parse(fs.readFileSync(file, 'utf8'));
  } catch {
    return null;
  }
}

function extractEventCommands(commands, stringsMap) {
  if (!Array.isArray(commands)) return;
  for (const cmd of commands) {
    if (!cmd || typeof cmd !== 'object') continue;
    addText(stringsMap, cmd.speaker);
    addText(stringsMap, cmd.speakerName);
    addText(stringsMap, cmd.text);
    addText(stringsMap, cmd.message);
    addText(stringsMap, cmd.title);
    addText(stringsMap, cmd.prompt);
    if (Array.isArray(cmd.choices)) {
      for (const ch of cmd.choices) {
        if (typeof ch === 'string') addText(stringsMap, ch);
        else if (ch && typeof ch === 'object') {
          addText(stringsMap, ch.label);
          addText(stringsMap, ch.text);
          extractEventCommands(ch.commands, stringsMap);
        }
      }
    }
    extractEventCommands(cmd.then, stringsMap);
    extractEventCommands(cmd.else, stringsMap);
    extractEventCommands(cmd.commands, stringsMap);
    extractEventCommands(cmd.thenCommands, stringsMap);
    extractEventCommands(cmd.elseCommands, stringsMap);
  }
}

/** Extracts translatable strings from a game directory (`game.json` and `data/`). */
export function extractGameStrings(gameDir) {
  const stringsMap = new Map();
  const contextsMap = new Map();

  const gameJson = readJsonSafe(path.join(gameDir, 'game.json'));
  if (gameJson && typeof gameJson === 'object') {
    addText(stringsMap, gameJson.name);
    for (const a of gameJson.attributes ?? []) {
      addText(stringsMap, a?.name);
      addText(stringsMap, a?.shortName);
    }
    for (const v of gameJson.vitals ?? []) {
      addText(stringsMap, v?.name);
      addText(stringsMap, v?.shortName);
    }
    for (const s of gameJson.equipmentSlots ?? []) addText(stringsMap, s?.label);
    for (const p of gameJson.equipmentPassives ?? []) {
      addText(stringsMap, p?.name);
      addText(stringsMap, p?.passiveName);
      addText(stringsMap, p?.passiveDescription);
    }
    for (const r of gameJson.hud?.readouts ?? []) {
      addText(stringsMap, r?.label);
      addText(stringsMap, r?.tooltip);
    }
    for (const b of gameJson.hud?.buttons ?? []) {
      addText(stringsMap, b?.label);
      addText(stringsMap, b?.tooltip);
    }
    const ui = gameJson.ui ?? {};
    for (const t of [ui.townLabel, ui.wildsLabel, ui.ghostTitle, ui.ghostText, ui.commandWheel?.label]) addText(stringsMap, t);
    for (const words of [ui.buttonLabels, ui.menu?.labels, ui.commandWheel?.badges, ui.desktop?.labels, ui.desktop?.objectives]) {
      for (const t of Object.values(words ?? {})) addText(stringsMap, t);
    }
    for (const c of ui.commandWheel?.commands ?? []) {
      addText(stringsMap, c?.label);
      addText(stringsMap, c?.short);
    }
    addText(stringsMap, ui.desktop?.watermark);
    addText(stringsMap, ui.desktop?.enterLabel);
    for (const n of ui.desktop?.news ?? []) {
      addText(stringsMap, n?.title);
      addText(stringsMap, n?.body);
    }
    for (const t of ui.desktop?.threads ?? []) {
      addText(stringsMap, t?.title);
      addText(stringsMap, t?.category);
      for (const p of t?.posts ?? []) addText(stringsMap, p?.text);
    }
    for (const r of [...(ui.desktop?.replies ?? []), ...(ui.desktop?.counters ?? [])]) addText(stringsMap, r?.label);
    if (gameJson.appearance && typeof gameJson.appearance === 'object') {
      for (const listKey of ['skinTones', 'eyeColors', 'hairColors', 'shirtColors', 'pantsColors', 'hairStyles', 'shirtStyles', 'pantsStyles']) {
        for (const o of gameJson.appearance[listKey] ?? []) addText(stringsMap, o?.name);
      }
    }
  }

  const dataDir = path.join(gameDir, 'data');
  const folders = [
    ['items', (j) => { addText(stringsMap, j.name); addText(stringsMap, j.description); }],
    ['shops', (j) => { addText(stringsMap, j.name); }],
    ['spells', (j) => { addText(stringsMap, j.name); }],
    ['quests', (j) => {
      addText(stringsMap, j.name);
      addText(stringsMap, j.summary);
      for (const o of j.objectives ?? []) addText(stringsMap, o?.description);
    }],
    ['recipes', (j) => { addText(stringsMap, j.name); }],
    ['resources', (j) => { addText(stringsMap, j.name); }],
    ['animations', (j) => { addText(stringsMap, j.name); }],
    ['action_skills', (j) => { addText(stringsMap, j.name); addText(stringsMap, j.shortName); }],
    ['weapon_sets', (j) => { addText(stringsMap, j.name); }],
    ['npcs', (j) => { addText(stringsMap, j.name); addText(stringsMap, j.title); }],
    ['maps', (j) => { addText(stringsMap, j.name); }],
    ['classes', (j) => { addText(stringsMap, j.name); addText(stringsMap, j.description); }],
    ['events', (j) => {
      extractEventCommands(j.commands, stringsMap);
      for (const page of j.pages ?? []) extractEventCommands(page?.commands, stringsMap);
    }],
  ];

  for (const [folder, fn] of folders) {
    const dir = path.join(dataDir, folder);
    if (!fs.existsSync(dir)) continue;
    for (const entry of fs.readdirSync(dir).sort()) {
      if (!entry.endsWith('.json')) continue;
      const obj = readJsonSafe(path.join(dir, entry));
      if (obj && typeof obj === 'object') fn(obj);
    }
  }

  return sortedTemplate(stringsMap, contextsMap);
}

/** Merges new keys from `template` into `existing` without overwriting existing translations. */
export function mergeCatalog(template, existing) {
  const out = { ...existing };
  const mergedStrings = {};
  const oldStrings = existing.strings ?? {};
  const allStringKeys = new Set([...Object.keys(template.strings ?? {}), ...Object.keys(oldStrings)]);
  for (const k of [...allStringKeys].sort((a, b) => a.localeCompare(b))) {
    if (Object.prototype.hasOwnProperty.call(oldStrings, k)) {
      mergedStrings[k] = oldStrings[k];
    } else {
      mergedStrings[k] = template.strings[k];
    }
  }
  out.strings = mergedStrings;

  const oldContexts = existing.contexts ?? {};
  const tplContexts = template.contexts ?? {};
  const allCtxKeys = new Set([...Object.keys(tplContexts), ...Object.keys(oldContexts)]);
  if (allCtxKeys.size > 0) {
    const mergedContexts = {};
    for (const ctx of [...allCtxKeys].sort((a, b) => a.localeCompare(b))) {
      const oldInner = oldContexts[ctx] ?? {};
      const tplInner = tplContexts[ctx] ?? {};
      const innerKeys = new Set([...Object.keys(tplInner), ...Object.keys(oldInner)]);
      const mergedInner = {};
      for (const k of [...innerKeys].sort((a, b) => a.localeCompare(b))) {
        mergedInner[k] = Object.prototype.hasOwnProperty.call(oldInner, k) ? oldInner[k] : tplInner[k];
      }
      mergedContexts[ctx] = mergedInner;
    }
    out.contexts = mergedContexts;
  }
  return out;
}

function sameArray(a, b) {
  return a.length === b.length && a.every((v, i) => v === b[i]);
}

function checkEntry(where, sourceKey, value, errors) {
  const expectedPh = extractPlaceholders(sourceKey);
  if (typeof value === 'string') {
    if (value === '') return false; // untranslated
    const actualPh = extractPlaceholders(value);
    if (!sameArray(expectedPh, actualPh)) {
      errors.push(`${where}: placeholders mismatch (expected {${expectedPh.join('}, {')}}, got {${actualPh.join('}, {')}})`);
    }
    return true;
  }
  if (Array.isArray(value)) {
    if (!value.every((f) => typeof f === 'string')) {
      errors.push(`${where}: plural forms must all be strings`);
      return false;
    }
    const nonEmpty = value.filter((f) => f.length > 0);
    if (nonEmpty.length === 0) return false;
    value.forEach((form, idx) => {
      if (!form) return;
      const actualPh = extractPlaceholders(form);
      if (!sameArray(expectedPh, actualPh)) {
        errors.push(`${where}[${idx}]: placeholders mismatch (expected {${expectedPh.join('}, {')}}, got {${actualPh.join('}, {')}})`);
      }
    });
    return true;
  }
  errors.push(`${where}: value must be a string or an array of plural strings`);
  return false;
}

/** Validates one parsed catalog object against an optional template object. */
export function checkCatalog(catalog, template = null, label = 'catalog') {
  const errors = [];
  if (!catalog || typeof catalog !== 'object' || Array.isArray(catalog)) {
    return { errors: [`${label}: root must be a JSON object`], translated: 0, total: 0 };
  }
  if (typeof catalog.language !== 'string' || catalog.language.trim() === '') {
    errors.push(`${label}: missing or empty "language" string`);
  }
  if (catalog.strings !== undefined && (typeof catalog.strings !== 'object' || catalog.strings === null || Array.isArray(catalog.strings))) {
    errors.push(`${label}: "strings" must be an object`);
  }
  if (catalog.contexts !== undefined && (typeof catalog.contexts !== 'object' || catalog.contexts === null || Array.isArray(catalog.contexts))) {
    errors.push(`${label}: "contexts" must be an object`);
  }

  let translated = 0;
  let total = 0;
  const strings = catalog.strings && typeof catalog.strings === 'object' && !Array.isArray(catalog.strings) ? catalog.strings : {};
  for (const [k, v] of Object.entries(strings)) {
    if (checkEntry(`${label}: strings["${k}"]`, k, v, errors)) {
      if (!template || Object.prototype.hasOwnProperty.call(template.strings ?? {}, k)) translated++;
    }
  }
  const contexts = catalog.contexts && typeof catalog.contexts === 'object' && !Array.isArray(catalog.contexts) ? catalog.contexts : {};
  for (const [ctx, table] of Object.entries(contexts)) {
    if (!table || typeof table !== 'object' || Array.isArray(table)) {
      errors.push(`${label}: contexts["${ctx}"] must be an object`);
      continue;
    }
    for (const [k, v] of Object.entries(table)) {
      if (checkEntry(`${label}: contexts["${ctx}"]["${k}"]`, k, v, errors)) {
        if (!template || Object.prototype.hasOwnProperty.call(template.contexts?.[ctx] ?? {}, k)) translated++;
      }
    }
  }

  if (template) {
    total += Object.keys(template.strings ?? {}).length;
    for (const table of Object.values(template.contexts ?? {})) total += Object.keys(table).length;
  } else {
    total += Object.keys(strings).length;
    for (const table of Object.values(contexts)) {
      if (table && typeof table === 'object' && !Array.isArray(table)) total += Object.keys(table).length;
    }
    // Re-count translated across catalog itself when no template is given.
    translated = 0;
    for (const v of Object.values(strings)) {
      if (typeof v === 'string' ? v.length > 0 : Array.isArray(v) && v.some((s) => typeof s === 'string' && s.length > 0)) translated++;
    }
    for (const table of Object.values(contexts)) {
      if (!table || typeof table !== 'object' || Array.isArray(table)) continue;
      for (const v of Object.values(table)) {
        if (typeof v === 'string' ? v.length > 0 : Array.isArray(v) && v.some((s) => typeof s === 'string' && s.length > 0)) translated++;
      }
    }
  }

  return { errors, translated, total };
}

function parseArgs(argv) {
  const opts = { game: null, out: null, merge: null, check: null, audit: false, auditStrict: false };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--game' && i + 1 < argv.length) opts.game = argv[++i];
    else if (a === '--out' && i + 1 < argv.length) opts.out = argv[++i];
    else if (a === '--merge' && i + 1 < argv.length) opts.merge = argv[++i];
    else if (a === '--check' && i + 1 < argv.length) opts.check = argv[++i];
    else if (a === '--audit') opts.audit = true;
    else if (a === '--audit-strict') { opts.audit = true; opts.auditStrict = true; }
    else if (a === '--help' || a === '-h') opts.help = true;
    else throw new Error(`Unknown argument: ${a}`);
  }
  return opts;
}

function runCheckDir(dirPath) {
  const dir = path.resolve(dirPath);
  if (!fs.existsSync(dir)) {
    console.error(`Directory not found: ${dir}`);
    return true;
  }
  const tplPath = path.join(dir, 'template.json');
  const template = fs.existsSync(tplPath) ? JSON.parse(fs.readFileSync(tplPath, 'utf8')) : null;
  const files = fs.readdirSync(dir).filter((f) => f.endsWith('.json') && f !== 'template.json').sort();
  let hadErrors = false;
  for (const file of files) {
    const full = path.join(dir, file);
    let parsed;
    try {
      parsed = JSON.parse(fs.readFileSync(full, 'utf8'));
    } catch (ex) {
      console.error(`${file}: invalid JSON: ${ex.message}`);
      hadErrors = true;
      continue;
    }
    const res = checkCatalog(parsed, template, file);
    const pct = res.total > 0 ? Math.round((res.translated / res.total) * 100) : 100;
    console.log(`${file}: ${res.translated}/${res.total} (${pct}%) translated, ${res.errors.length} error(s)`);
    for (const e of res.errors) console.error(`  ${e}`);
    if (res.errors.length > 0) hadErrors = true;
  }
  if (files.length === 0) console.log(`No catalogs found in ${dir} (excluding template.json).`);
  return hadErrors;
}

function main() {
  const opts = parseArgs(process.argv.slice(2));
  if (opts.help) {
    console.log('Usage: node tools/i18n/extract.mjs [--game <dir>] [--out <path>] [--merge <catalog.json>] [--check <dir>] [--audit] [--audit-strict]');
    return;
  }

  if (opts.audit) {
    const res = auditClientLocalization(process.cwd());
    console.log(`=== Client Localization Audit ===`);
    console.log(`Suspected bare visible literals: ${res.findings.length}`);
    for (const f of res.findings) {
      console.log(`  ${f.file}:${f.line} [${f.sink}] "${f.text}"`);
    }
    console.log(`Template drift: ${res.missingTemplateKeys.length} missing, ${res.staleTemplateKeys.length} stale`);
    for (const k of res.missingTemplateKeys) console.log(`  MISSING: "${k}"`);
    for (const k of res.staleTemplateKeys) console.log(`  STALE: "${k}"`);
    console.log(`Catalogs (client-cpp/assets/lang):`);
    const catalogErrors = runCheckDir(path.join(process.cwd(), 'client-cpp', 'assets', 'lang'));
    if (opts.auditStrict && (res.findings.length > 0 || res.missingTemplateKeys.length > 0 || catalogErrors)) {
      process.exit(1);
    }
    return;
  }

  if (opts.check) {
    if (runCheckDir(opts.check)) process.exit(1);
    return;
  }

  const template = opts.game
    ? extractGameStrings(path.resolve(opts.game))
    : extractCppStrings(path.resolve('client-cpp/src'));

  if (opts.merge) {
    const target = path.resolve(opts.merge);
    const existing = JSON.parse(fs.readFileSync(target, 'utf8'));
    const merged = mergeCatalog(template, existing);
    fs.writeFileSync(target, JSON.stringify(merged, null, 2) + '\n', 'utf8');
    console.log(`Merged ${Object.keys(template.strings).length} string(s) into ${target}`);
    return;
  }

  const outPath = opts.out
    ? path.resolve(opts.out)
    : opts.game
      ? path.resolve(opts.game, 'assets', 'lang', 'template.json')
      : path.resolve('client-cpp', 'assets', 'lang', 'template.json');

  fs.mkdirSync(path.dirname(outPath), { recursive: true });
  fs.writeFileSync(outPath, JSON.stringify(template, null, 2) + '\n', 'utf8');
  const ctxCount = Object.values(template.contexts ?? {}).reduce((n, t) => n + Object.keys(t).length, 0);
  console.log(`Wrote ${Object.keys(template.strings).length} string(s) and ${ctxCount} context string(s) to ${outPath}`);
}

if (import.meta.url === pathToFileURL(process.argv[1] || '').href) {
  main();
}
