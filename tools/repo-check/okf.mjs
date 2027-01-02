import fs from 'node:fs';
import path from 'node:path';

export const OKF_VERSION = '0.2';
export const RESERVED_FILES = new Set(['index.md', 'log.md']);

const GROUPS = [
  ['', 'Start Here'],
  ['architecture', 'Architecture'],
  ['domain', 'Domain Concepts'],
  ['systems', 'Simulation Systems'],
  ['server', 'Server'],
  ['client', 'Client'],
  ['protocol', 'Protocol'],
  ['content', 'Content & Data Pipeline'],
  ['decisions', 'Decisions'],
  ['playbooks', 'Playbooks'],
  ['reference', 'Reference'],
  ['issues', 'Known Issues'],
];

const INTRO =
  'Maintenance knowledge base for Morgana ORPG, written for human and AI contributors. ' +
  'Pages are OKF concepts; see [the wiki guide](../docs/WIKI_GUIDE.md) for conventions and workflows.';

function splitTopLevel(text, sep) {
  const parts = [];
  let cur = '';
  let quote = null;
  let escape = false;
  let depth = 0;
  for (let i = 0; i < text.length; i++) {
    const ch = text[i];
    if (escape) {
      cur += ch;
      escape = false;
      continue;
    }
    if (quote) {
      cur += ch;
      if (ch === '\\' && quote === '"') escape = true;
      else if (ch === quote) quote = null;
      continue;
    }
    if (ch === '"' || ch === "'") {
      quote = ch;
      cur += ch;
      continue;
    }
    if (ch === '[' || ch === '{') depth++;
    else if (ch === ']' || ch === '}') depth = Math.max(0, depth - 1);
    if (depth === 0 && ch === sep) {
      parts.push(cur);
      cur = '';
    } else {
      cur += ch;
    }
  }
  if (cur.length > 0) parts.push(cur);
  return parts;
}

function stripInlineComment(line) {
  let quote = null;
  let escape = false;
  for (let i = 0; i < line.length; i++) {
    const ch = line[i];
    if (escape) {
      escape = false;
      continue;
    }
    if (quote) {
      if (ch === '\\' && quote === '"') escape = true;
      else if (ch === quote) quote = null;
      continue;
    }
    if (ch === '"' || ch === "'") quote = ch;
    else if (ch === '#' && (i === 0 || /\s/.test(line[i - 1]))) {
      return line.slice(0, i).trimEnd();
    }
  }
  return line;
}

function unquote(raw) {
  const s = raw.trim();
  if (s.length >= 2 && s.startsWith('"') && s.endsWith('"')) {
    let out = '';
    for (let i = 1; i < s.length - 1; i++) {
      if (s[i] === '\\' && i + 1 < s.length - 1) {
        const next = s[++i];
        if (next === 'n') out += '\n';
        else if (next === 'r') out += '\r';
        else if (next === 't') out += '\t';
        else out += next;
      } else {
        out += s[i];
      }
    }
    return out;
  }
  if (s.length >= 2 && s.startsWith("'") && s.endsWith("'")) {
    return s.slice(1, -1).replace(/''/g, "'");
  }
  return s;
}

function findKeyColon(text) {
  let quote = null;
  let escape = false;
  for (let i = 0; i < text.length; i++) {
    const ch = text[i];
    if (escape) {
      escape = false;
      continue;
    }
    if (quote) {
      if (ch === '\\' && quote === '"') escape = true;
      else if (ch === quote) quote = null;
      continue;
    }
    if (ch === '"' || ch === "'") quote = ch;
    else if (ch === ':' && (i + 1 === text.length || /\s/.test(text[i + 1]))) return i;
  }
  return -1;
}

function parseScalarOrFlow(raw) {
  const s = raw.trim();
  if (s === '' || s === 'null' || s === '~') return null;
  if (s === 'true') return true;
  if (s === 'false') return false;
  if ((s.startsWith('"') && s.endsWith('"')) || (s.startsWith("'") && s.endsWith("'"))) {
    return unquote(s);
  }
  if (s.startsWith('[') && s.endsWith(']')) {
    const inner = s.slice(1, -1).trim();
    if (!inner) return [];
    return splitTopLevel(inner, ',').map((item) => parseScalarOrFlow(item)).filter((_, idx, arr) => !(idx === arr.length - 1 && inner.endsWith(',')));
  }
  if (s.startsWith('{') && s.endsWith('}')) {
    const inner = s.slice(1, -1).trim();
    if (!inner) return {};
    const obj = {};
    for (const part of splitTopLevel(inner, ',')) {
      const p = part.trim();
      if (!p) continue;
      const idx = findKeyColon(p);
      if (idx < 0) throw new Error(`invalid inline mapping entry '${p}'`);
      const k = unquote(p.slice(0, idx));
      obj[k] = parseScalarOrFlow(p.slice(idx + 1));
    }
    return obj;
  }
  if (/^-?(?:0|[1-9][0-9]*)$/.test(s)) return Number(s);
  // Keep ISO dates/timestamps as strings (matching Okf.kt StringTimestampConstructor).
  return s;
}

function parseBlock(lines, startIdx, minIndent) {
  let i = startIdx;
  while (i < lines.length && stripInlineComment(lines[i]).trim() === '') i++;
  if (i >= lines.length) return { value: null, nextIdx: i };
  const firstIndent = lines[i].length - lines[i].trimStart().length;
  if (firstIndent < minIndent) return { value: null, nextIdx: i };
  const firstTrim = stripInlineComment(lines[i]).trimStart();
  if (firstTrim.startsWith('- ') || firstTrim === '-') {
    const arr = [];
    while (i < lines.length) {
      const clean = stripInlineComment(lines[i]);
      if (clean.trim() === '') {
        i++;
        continue;
      }
      const indent = clean.length - clean.trimStart().length;
      if (indent < firstIndent) break;
      const trimmed = clean.trimStart();
      if (indent !== firstIndent || !(trimmed.startsWith('- ') || trimmed === '-')) break;
      const rest = trimmed.slice(1).trim();
      if (rest === '') {
        const sub = parseBlock(lines, i + 1, firstIndent + 1);
        arr.push(sub.value);
        i = sub.nextIdx;
      } else {
        const colon = findKeyColon(rest);
        if (colon > 0 && !rest.startsWith('"') && !rest.startsWith("'") && !rest.startsWith('{') && !rest.startsWith('[')) {
          const itemObj = {};
          const k = unquote(rest.slice(0, colon));
          const vRaw = rest.slice(colon + 1).trim();
          const itemIndent = firstIndent + 2;
          if (vRaw === '') {
            const sub = parseBlock(lines, i + 1, itemIndent + 1);
            itemObj[k] = sub.value;
            i = sub.nextIdx;
          } else {
            itemObj[k] = parseScalarOrFlow(vRaw);
            i++;
          }
          while (i < lines.length) {
            const nc = stripInlineComment(lines[i]);
            if (nc.trim() === '') {
              i++;
              continue;
            }
            const ni = nc.length - nc.trimStart().length;
            if (ni < itemIndent) break;
            const nt = nc.trimStart();
            const c2 = findKeyColon(nt);
            if (c2 < 0) throw new Error(`expected mapping key at '${nt}'`);
            const k2 = unquote(nt.slice(0, c2));
            const v2 = nt.slice(c2 + 1).trim();
            if (v2 === '') {
              const sub = parseBlock(lines, i + 1, ni + 1);
              itemObj[k2] = sub.value;
              i = sub.nextIdx;
            } else {
              itemObj[k2] = parseScalarOrFlow(v2);
              i++;
            }
          }
          arr.push(itemObj);
        } else {
          arr.push(parseScalarOrFlow(rest));
          i++;
        }
      }
    }
    return { value: arr, nextIdx: i };
  }

  const obj = {};
  while (i < lines.length) {
    const clean = stripInlineComment(lines[i]);
    if (clean.trim() === '') {
      i++;
      continue;
    }
    const indent = clean.length - clean.trimStart().length;
    if (indent < firstIndent) break;
    if (indent > firstIndent) throw new Error(`unexpected indentation at '${clean.trim()}'`);
    const trimmed = clean.trimStart();
    const colon = findKeyColon(trimmed);
    if (colon < 0) throw new Error(`expected mapping key at '${trimmed}'`);
    const key = unquote(trimmed.slice(0, colon));
    const valRaw = trimmed.slice(colon + 1).trim();
    if (valRaw === '') {
      const sub = parseBlock(lines, i + 1, firstIndent + 1);
      obj[key] = sub.value;
      i = sub.nextIdx;
    } else {
      obj[key] = parseScalarOrFlow(valRaw);
      i++;
    }
  }
  return { value: obj, nextIdx: i };
}

export function parseFrontmatterYaml(yamlText) {
  const lines = yamlText.replace(/\r\n/g, '\n').replace(/\r/g, '\n').split('\n');
  if (lines.every((l) => stripInlineComment(l).trim() === '')) return {};
  const { value, nextIdx } = parseBlock(lines, 0, 0);
  for (let i = nextIdx; i < lines.length; i++) {
    if (stripInlineComment(lines[i]).trim() !== '') {
      throw new Error(`unexpected trailing YAML content at '${lines[i].trim()}'`);
    }
  }
  if (value !== null && (typeof value !== 'object' || Array.isArray(value))) {
    throw new Error('frontmatter is not a YAML mapping');
  }
  return value ?? {};
}

export function stringList(meta, key) {
  const val = meta?.[key];
  if (!Array.isArray(val)) return [];
  return val.filter((v) => v !== null && v !== undefined).map((v) => String(v));
}

export function parseConcept(filePath, relPath, rawText) {
  const normalized = rawText.replace(/\r\n/g, '\n').replace(/^\uFEFF/, '');
  const rel = relPath.replace(/\\/g, '/');
  const makeConcept = (meta, body, parseError) => {
    const titleRaw = typeof meta?.title === 'string' && meta.title.trim() ? meta.title : null;
    const baseName = rel.split('/').pop().replace(/\.md$/, '');
    return {
      path: filePath,
      relPath: rel,
      id: '/' + rel.replace(/\.md$/, ''),
      title: titleRaw ?? baseName,
      description: typeof meta?.description === 'string' ? meta.description.trim() : '',
      type: typeof meta?.type === 'string' ? meta.type.trim() : '',
      meta: meta ?? {},
      body,
      parseError: parseError ?? null,
    };
  };
  if (!normalized.startsWith('---\n')) {
    return makeConcept({}, normalized, 'missing YAML frontmatter (file must start with ---)');
  }
  const end = normalized.indexOf('\n---', 4);
  if (end < 0) {
    return makeConcept({}, normalized, 'unterminated YAML frontmatter');
  }
  const yamlText = normalized.slice(4, end);
  let body = normalized.slice(end + 4);
  if (body.startsWith('\n')) body = body.slice(1);
  try {
    const parsed = parseFrontmatterYaml(yamlText);
    return makeConcept(parsed, body, null);
  } catch (err) {
    const first = String(err?.message ?? err).split('\n')[0];
    return makeConcept({}, body, first === 'frontmatter is not a YAML mapping' ? first : `invalid YAML: ${first}`);
  }
}

export function listConcepts(wikiDir) {
  if (!fs.existsSync(wikiDir) || !fs.statSync(wikiDir).isDirectory()) return [];
  const files = [];
  const walk = (dir) => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) walk(full);
      else if (entry.isFile() && entry.name.endsWith('.md') && !RESERVED_FILES.has(entry.name)) {
        files.push(full);
      }
    }
  };
  walk(wikiDir);
  files.sort((a, b) => a.localeCompare(b, 'en'));
  return files.map((file) => {
    const rel = path.relative(wikiDir, file).replace(/\\/g, '/');
    return parseConcept(file, rel, fs.readFileSync(file, 'utf8'));
  });
}

export function generateWikiIndex(concepts) {
  const byDir = new Map();
  for (const c of concepts) {
    const slash = c.relPath.lastIndexOf('/');
    const dir = slash >= 0 ? c.relPath.slice(0, slash) : '';
    if (!byDir.has(dir)) byDir.set(dir, []);
    byDir.get(dir).push(c);
  }
  const known = new Set(GROUPS.map(([k]) => k));
  const extra = [...byDir.keys()].filter((k) => !known.has(k)).sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
  const order = [...GROUPS.map(([k]) => k), ...extra];
  const headings = new Map(GROUPS);

  const parts = [`---\nokf_version: "${OKF_VERSION}"\n---\n`, `# Morgana ORPG Wiki\n\n${INTRO}\n`];
  for (const dir of order) {
    const list = byDir.get(dir);
    if (!list) continue;
    list.sort((a, b) => (a.relPath < b.relPath ? -1 : a.relPath > b.relPath ? 1 : 0));
    const fallbackHeading = dir.replace(/\//g, ' ');
    const heading = headings.get(dir) ?? (fallbackHeading ? fallbackHeading[0].toUpperCase() + fallbackHeading.slice(1) : '');
    parts.push(`\n## ${heading}\n\n`);
    for (const c of list) {
      const desc = c.description.length > 0 ? c.description : c.type;
      parts.push(`* [${c.title}](${c.id}.md) - ${desc}\n`);
    }
  }
  return parts.join('');
}
