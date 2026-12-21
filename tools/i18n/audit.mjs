// Shared C++ player-visible text & template-sync auditor for Morgana Engine.

import fs from 'node:fs';
import path from 'node:path';
import { extractCppStrings, extractCppStringsFromSource } from './extract.mjs';

const CLIENT_UI_PREFIXES = [
  'client-cpp/src/app/',
  'client-cpp/src/ui/',
  'client-cpp/src/render/',
  'client-cpp/src/state/',
];

const VISIBLE_CALL_SINKS = new Set([
  'drawScaledDebugText',
  'drawModalHeader',
  'drawMapText',
  'drawOutlinedMapText',
  'SDL_RenderDebugText',
  'addChatLine',
  'pushToast',
]);

const VISIBLE_STRUCT_SINKS = new Set(['ToastEntry']);

const VISIBLE_ASSIGN_SINKS = new Set(['statusBanner', 'zoneBannerName']);

const I18N_WRAPPERS = new Set(['tr', 'trc', 'trf', 'trn', 'N_']);

const NON_TRANSLATABLE_TOKENS = new Set([
  'ESC', 'TAB', 'ALT', 'CTRL', 'SHIFT', 'LMB', 'RMB', 'MMB', 'WASD',
  'FPS', 'HP', 'MP', 'XP', 'OK', 'ID', 'N/A', 'INFO', 'GOOD', 'WARN',
  'BAD', 'ERROR', 'SYSTEM', 'MAP', 'GUILD', 'PARTY', 'WHISPER', 'NPC',
]);

const HEX_COLOR_RE = /^#[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$/;
const URL_OR_PATH_RE = /^(?:https?:\/\/|wss?:\/\/|\/[A-Za-z0-9_.-])|(?:\.(?:png|jpg|ogg|wav|ttf|otf|ttc|json|lua))$/i;

/** Returns true when `relPath` (POSIX, repo-relative) is a C++ client UI/render/state source file. */
export function isClientUiPath(relPath) {
  const norm = String(relPath ?? '').replace(/\\/g, '/');
  if (!/\.(?:cpp|hpp|h)$/.test(norm)) return false;
  return CLIENT_UI_PREFIXES.some((prefix) => norm.startsWith(prefix));
}

function unescapeCppString(raw) {
  return raw
    .replace(/\\n/g, '\n')
    .replace(/\\r/g, '\r')
    .replace(/\\t/g, '\t')
    .replace(/\\"/g, '"')
    .replace(/\\\\/g, '\\');
}

function shouldIgnoreLiteral(value) {
  const trimmed = value.trim();
  if (trimmed.length < 2) return true;
  if (!/[A-Za-z]{2,}/.test(trimmed)) return true;
  if (HEX_COLOR_RE.test(trimmed)) return true;
  if (URL_OR_PATH_RE.test(trimmed)) return true;
  if (NON_TRANSLATABLE_TOKENS.has(trimmed.replace(/:+$/, '').toUpperCase())) return true;
  // Format fragments like " / " or "x " or "Lv." that carry no full word by themselves
  if (/^[A-Za-z]{1,2}\.$/.test(trimmed)) return true;
  return false;
}

/**
 * Tokenizes C++ source into identifiers, punctuation, and string literals while skipping comments.
 * Preserves 1-based line numbers and whether each line contains `i18n-ignore`.
 */
function tokenizeCpp(sourceText) {
  const tokens = [];
  const ignoredLines = new Set();
  const rawLines = String(sourceText ?? '').replace(/\r\n/g, '\n').replace(/\r/g, '\n').split('\n');
  rawLines.forEach((line, idx) => {
    if (line.includes('i18n-ignore')) ignoredLines.add(idx + 1);
  });

  const src = rawLines.join('\n');
  let i = 0;
  let line = 1;
  let lineStart = true;
  let inInclude = false;

  while (i < src.length) {
    const c = src[i];
    const n = src[i + 1];

    if (c === '\n') {
      line++;
      lineStart = true;
      inInclude = false;
      i++;
      continue;
    }
    if (c === ' ' || c === '\t') {
      i++;
      continue;
    }
    if (lineStart && c === '#') {
      const rest = src.slice(i, i + 12);
      if (/^#\s*include\b/.test(rest)) inInclude = true;
    }
    lineStart = false;

    if (c === '/' && n === '/') {
      while (i < src.length && src[i] !== '\n') i++;
      continue;
    }
    if (c === '/' && n === '*') {
      i += 2;
      while (i < src.length && !(src[i] === '*' && src[i + 1] === '/')) {
        if (src[i] === '\n') line++;
        i++;
      }
      i += 2;
      continue;
    }
    if (inInclude) {
      i++;
      continue;
    }
    if (c === "'") {
      i++;
      while (i < src.length) {
        if (src[i] === '\\' && i + 1 < src.length) { i += 2; continue; }
        if (src[i] === '\n') line++;
        if (src[i++] === "'") break;
      }
      continue;
    }
    if (c === '"') {
      const litLine = line;
      i++;
      let raw = '';
      while (i < src.length) {
        if (src[i] === '\\' && i + 1 < src.length) {
          raw += src[i++] + src[i++];
          continue;
        }
        if (src[i] === '\n') line++;
        if (src[i] === '"') { i++; break; }
        raw += src[i++];
      }
      tokens.push({ kind: 'str', value: unescapeCppString(raw), line: litLine });
      continue;
    }
    if (/[A-Za-z_]/.test(c)) {
      const start = i;
      while (i < src.length && /[A-Za-z0-9_]/.test(src[i])) i++;
      tokens.push({ kind: 'id', value: src.slice(start, i), line });
      continue;
    }
    tokens.push({ kind: 'punct', value: c, line });
    i++;
  }

  return { tokens, ignoredLines };
}

function isInsideI18nWrapper(wrapperStack) {
  return wrapperStack.some((w) => I18N_WRAPPERS.has(w));
}

/**
 * Scans a C++ source string for bare string literals passed to player-visible UI/messaging sinks.
 * Returns an array of `{ file, line, sink, text }`.
 */
export function auditCppSource(sourceText, relPath = '') {
  const { tokens, ignoredLines } = tokenizeCpp(sourceText);
  const findings = [];
  const parenStack = []; // each entry: { fn: string|null, isSink: boolean }
  const braceStack = []; // each entry: { kind: string|null, isSink: boolean }
  let pendingAssignSink = null;
  let pendingAssignLine = -1;

  for (let i = 0; i < tokens.length; i++) {
    const tok = tokens[i];
    const prev = i > 0 ? tokens[i - 1] : null;
    const prev2 = i > 1 ? tokens[i - 2] : null;

    if (tok.kind === 'punct' && tok.value === ';') {
      pendingAssignSink = null;
      pendingAssignLine = -1;
      continue;
    }

    if (tok.kind === 'punct' && tok.value === '(') {
      let fn = null;
      if (prev && prev.kind === 'id') {
        fn = prev.value;
      }
      // Ignore function declarations/definitions (`void drawScaledDebugText(`)
      const isDecl = prev2 && prev2.kind === 'id' && ['void', 'bool', 'int', 'float', 'double'].includes(prev2.value);
      const isSink = !isDecl && fn !== null && VISIBLE_CALL_SINKS.has(fn);
      parenStack.push({ fn: isDecl ? null : fn, isSink });
      continue;
    }
    if (tok.kind === 'punct' && tok.value === ')') {
      parenStack.pop();
      continue;
    }

    if (tok.kind === 'punct' && tok.value === '{') {
      const structName = prev && prev.kind === 'id' && VISIBLE_STRUCT_SINKS.has(prev.value) ? prev.value : null;
      braceStack.push({ kind: structName, isSink: structName !== null });
      continue;
    }
    if (tok.kind === 'punct' && tok.value === '}') {
      braceStack.pop();
      continue;
    }

    if (tok.kind === 'punct' && tok.value === '=' && prev && prev.kind === 'id' && VISIBLE_ASSIGN_SINKS.has(prev.value)) {
      const next = tokens[i + 1];
      if (!next || next.value !== '=') {
        pendingAssignSink = prev.value;
        pendingAssignLine = prev.line;
      }
      continue;
    }

    if (tok.kind === 'str') {
      if (ignoredLines.has(tok.line)) continue;
      if (shouldIgnoreLiteral(tok.value)) continue;

      const wrapperNames = parenStack.map((p) => p.fn).filter(Boolean);
      if (isInsideI18nWrapper(wrapperNames)) continue;

      // Skip std::string comparison literals like `row.kind == "INFO"`
      if (prev && prev.kind === 'punct' && (prev.value === '=' && prev2 && prev2.value === '=')) continue;

      let sink = null;
      for (let p = parenStack.length - 1; p >= 0; p--) {
        if (parenStack[p].isSink) { sink = parenStack[p].fn; break; }
      }
      if (!sink) {
        for (let b = braceStack.length - 1; b >= 0; b--) {
          if (braceStack[b].isSink) { sink = braceStack[b].kind; break; }
        }
      }
      if (!sink && pendingAssignSink && tok.line === pendingAssignLine) {
        sink = `${pendingAssignSink} =`;
      }

      if (sink) {
        // Avoid double-reporting ToastEntry nested inside pushToast(...)
        findings.push({ file: relPath, line: tok.line, sink, text: tok.value });
      }
    }
  }

  return findings;
}

/**
 * Returns sorted `tr`/`trf`/`trc`/`trn`/`N_` keys present in `sourceText` but missing from `templateObj`.
 */
export function findMissingTemplateKeys(sourceText, templateObj) {
  if (!templateObj || typeof templateObj !== 'object') return [];
  const tplStrings = templateObj.strings && typeof templateObj.strings === 'object' ? templateObj.strings : {};
  const tplContexts = templateObj.contexts && typeof templateObj.contexts === 'object' ? templateObj.contexts : {};
  const acc = extractCppStringsFromSource(sourceText);
  const missing = [];

  for (const key of acc.strings.keys()) {
    if (!Object.prototype.hasOwnProperty.call(tplStrings, key)) {
      missing.push(key);
    }
  }
  for (const [ctx, inner] of acc.contexts.entries()) {
    const existingCtx = tplContexts[ctx] && typeof tplContexts[ctx] === 'object' ? tplContexts[ctx] : {};
    for (const key of inner.keys()) {
      if (!Object.prototype.hasOwnProperty.call(existingCtx, key)) {
        missing.push(`[${ctx}] ${key}`);
      }
    }
  }
  return missing.sort((a, b) => a.localeCompare(b));
}

function walkCppFiles(dir, out = []) {
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) walkCppFiles(full, out);
    else if (/\.(?:cpp|hpp|h)$/.test(entry.name)) out.push(full);
  }
  return out;
}

/** Audits all client UI source files and compares extracted keys against `client-cpp/assets/lang/template.json`. */
export function auditClientLocalization(repoRoot) {
  const srcRoot = path.join(repoRoot, 'client-cpp', 'src');
  const tplPath = path.join(repoRoot, 'client-cpp', 'assets', 'lang', 'template.json');
  const template = fs.existsSync(tplPath) ? JSON.parse(fs.readFileSync(tplPath, 'utf8')) : null;

  const findings = [];
  for (const full of walkCppFiles(srcRoot).sort()) {
    const rel = path.relative(repoRoot, full).replace(/\\/g, '/');
    if (!isClientUiPath(rel)) continue;
    const text = fs.readFileSync(full, 'utf8');
    findings.push(...auditCppSource(text, rel));
  }

  const missingTemplateKeys = [];
  const staleTemplateKeys = [];
  if (template) {
    const extracted = extractCppStrings(srcRoot);
    const tplStrings = template.strings ?? {};
    const extStrings = extracted.strings ?? {};
    for (const k of Object.keys(extStrings).sort()) {
      if (!Object.prototype.hasOwnProperty.call(tplStrings, k)) missingTemplateKeys.push(k);
    }
    for (const k of Object.keys(tplStrings).sort()) {
      if (!Object.prototype.hasOwnProperty.call(extStrings, k)) staleTemplateKeys.push(k);
    }
    const tplCtx = template.contexts ?? {};
    const extCtx = extracted.contexts ?? {};
    for (const ctx of Object.keys(extCtx).sort()) {
      for (const k of Object.keys(extCtx[ctx]).sort()) {
        if (!Object.prototype.hasOwnProperty.call(tplCtx[ctx] ?? {}, k)) missingTemplateKeys.push(`[${ctx}] ${k}`);
      }
    }
    for (const ctx of Object.keys(tplCtx).sort()) {
      for (const k of Object.keys(tplCtx[ctx]).sort()) {
        if (!Object.prototype.hasOwnProperty.call(extCtx[ctx] ?? {}, k)) staleTemplateKeys.push(`[${ctx}] ${k}`);
      }
    }
  }

  return { findings, missingTemplateKeys, staleTemplateKeys };
}
