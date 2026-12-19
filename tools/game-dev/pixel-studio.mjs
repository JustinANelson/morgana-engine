// Bridge from Node (game-dev CLI and the unified MCP server) to the Python pixel studio in tools/pixel-studio.
// The studio runs RD Flow 64 locally; see tools/pixel-studio/README.md. Every call shells out to
// `python -m pixelstudio <command>` with the RD Flow venv's Python and parses its JSON.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
export const STUDIO_DIR = path.resolve(HERE, '..', 'pixel-studio');
const REPO_DIR = path.resolve(HERE, '..', '..');

export function studioPython() {
  const rd = process.env.MORGANA_RDFLOW_DIR || path.join(REPO_DIR, 'artgen', 'rd', 'rd-flow-64');
  for (const p of [path.join(rd, '.venv', 'Scripts', 'python.exe'), path.join(rd, '.venv', 'bin', 'python')]) {
    if (fs.existsSync(p)) return p;
  }
  return null;
}

/** Runs one pixelstudio command and returns its parsed JSON (throws with the studio's message on failure). */
export function runStudio(args, { timeoutMs = 20 * 60 * 1000 } = {}) {
  const py = studioPython();
  if (!py) throw new Error('RD Flow 64 is not set up: run tools/pixel-studio/setup.ps1 (or set MORGANA_RDFLOW_DIR).');
  const env = { ...process.env, PYTHONPATH: [STUDIO_DIR, process.env.PYTHONPATH].filter(Boolean).join(path.delimiter), PYTHONIOENCODING: 'utf-8' };
  const res = spawnSync(py, ['-m', 'pixelstudio', ...args.map(String)], { cwd: REPO_DIR, env, encoding: 'utf8', timeout: timeoutMs, maxBuffer: 32 * 1024 * 1024 });
  if (res.error) throw res.error;
  const out = (res.stdout || '').trim();
  if (res.status !== 0) throw new Error((res.stderr || out || `pixelstudio exited ${res.status}`).trim().split(/\r?\n/).slice(-6).join('\n'));
  try { return JSON.parse(out); } catch { return { output: out }; }
}

function captionFile(caption) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'pixelstudio-'));
  const f = path.join(dir, 'caption.txt');
  fs.writeFileSync(f, String(caption), 'utf8');
  return f;
}

function genArgs(a) {
  const args = ['--name', a.name, '--caption-file', captionFile(a.caption)];
  if (a.n) args.push('--n', a.n);
  if (a.seed !== undefined && a.seed !== null) args.push('--seed', a.seed);
  if (a.palette) args.push('--palette', a.palette);
  if (a.game) args.push('--game', a.game);
  if (a.target) args.push('--target', a.target);
  if (a.opaque) args.push('--opaque');
  if (a.guidance) args.push('--guidance', a.guidance);
  return args;
}

/** MCP result with the contact sheet attached as an image, so the agent sees the candidates it just made. */
function withSheet(meta) {
  const summary = {
    ref: meta.ref, dir: meta.dir, sheet: meta.sheet, best: meta.best, timings: meta.timings,
    candidates: meta.candidates.map((c) => ({ ref: `${meta.ref}#${c.index}`, seed: c.seed, score: c.metrics.score, colours: c.metrics.colours, subject: c.metrics.subject, flags: c.metrics.flags })),
    aseprite: meta.aseprite,
  };
  const content = [{ type: 'text', text: JSON.stringify(summary, null, 2) }];
  if (meta.sheet && fs.existsSync(meta.sheet)) {
    content.push({ type: 'image', mimeType: 'image/png', data: fs.readFileSync(meta.sheet).toString('base64') });
  }
  return { mcpContent: content };
}

const s = (type, description) => ({ type, description });
const GEN_PROPS = {
  name: s('string', 'Run name: lowercase letters, digits, _ and - (e.g. "potion_red"). Attempts are numbered name/001, name/002...'),
  caption: s('string', 'The full caption, 120-200 words, written by following pixel_caption_guide. Never a tag list.'),
  n: s('number', 'Candidates to draw (1-16, default 8).'),
  seed: s('number', 'First seed (candidate i uses seed + i). Omit for random.'),
  palette: s('string', 'Lock every pixel to a palette: preset (pico8, sweetie16, endesga32), a .gpl/.hex file, a comma list of hex, "game" for the game\'s art-bible.json, or "ref:<candidate ref or png>:K" for the K colours that best stand for that image (a clean-colour redraw: refine from the same ref at strength 0.3 with this palette).'),
  game: s('string', 'Game folder, for palette "game".'),
  target: s('string', 'WxH the trimmed subject must fit (e.g. 32x32); candidates that do not are flagged.'),
  opaque: s('boolean', 'A full-frame scene instead of a transparent sprite.'),
};

export const PIXEL_TOOLS = [
  {
    name: 'pixel_status',
    description: 'Is the local RD Flow 64 pixel studio daemon running and loaded? Start it with `tools/pixel-studio/studio.ps1 serve` (keeps the model in memory; without it each call loads the model, about a minute).',
    inputSchema: { type: 'object', properties: {} },
    run: async () => runStudio(['status']),
  },
  {
    name: 'pixel_caption_guide',
    description: 'Step 1 of making pixel art: returns the caption-writing rules (system prompt with two examples) for an idea. Write the 120-200 word caption yourself by following them, then call pixel_draw.',
    inputSchema: { type: 'object', properties: { idea: s('string', 'What to draw, in a few words.'), opaque: GEN_PROPS.opaque, palette: GEN_PROPS.palette, game: GEN_PROPS.game }, required: ['idea'] },
    run: async (a) => runStudio(['caption-guide', a.idea, ...(a.opaque ? ['--opaque'] : []), ...(a.palette ? ['--palette', a.palette] : []), ...(a.game ? ['--game', a.game] : [])]),
  },
  {
    name: 'pixel_draw',
    description: 'Draw 64x64 pixel art candidates locally with RD Flow 64 from a caption. Returns scored candidates (refs like name/001#3) and the numbered contact sheet image. Look at the sheet, then pixel_refine or pixel_pick.',
    inputSchema: { type: 'object', properties: GEN_PROPS, required: ['name', 'caption'] },
    run: async (a) => withSheet(runStudio(['draw', ...genArgs(a)])),
  },
  {
    name: 'pixel_refine',
    description: 'Redraw from a source: a candidate ref (name/001#3), a PNG, or an .aseprite sketch (its "sketch" layers are the source, its "mask" layer what to redraw; results come back as "rd ..." layers in <file>.rd.aseprite). strength 0.3 keeps layout and colours, 0.6 restyles, 0.85 mostly redraws. With mask (white = redraw) only those pixels change: fix a face, add a hat.',
    inputSchema: {
      type: 'object',
      properties: { ...GEN_PROPS, from: s('string', 'Candidate ref, PNG path or .aseprite path.'), strength: s('number', '0..1, default 0.6.'), mask: s('string', '64x64 PNG, white = redraw.') },
      required: ['name', 'caption', 'from'],
    },
    run: async (a) => withSheet(runStudio(['refine', ...genArgs(a), '--from', a.from, ...(a.strength !== undefined ? ['--strength', a.strength] : []), ...(a.mask ? ['--mask', a.mask] : [])])),
  },
  {
    name: 'pixel_pick',
    description: 'Finish a chosen candidate into a game asset: hard alpha, optional palette remap and outline, orphan-pixel clean-up, trimmed and placed on a size x size canvas (no scaling unless downscale). Records provenance in <game>/art-provenance.json when the destination is inside the game.',
    inputSchema: {
      type: 'object',
      properties: {
        ref: s('string', 'Candidate ref, e.g. potion_red/002#5.'), to: s('string', 'Destination PNG path.'),
        size: s('string', 'Canvas WxH, e.g. 32x32 or 32x48.'), anchor: s('string', 'bottom (default, feet on the floor), center or top.'),
        palette: GEN_PROPS.palette, game: GEN_PROPS.game, outline: s('string', '"auto" for a darkened selective outline, or a hex colour.'),
        downscale: s('number', 'Integer shrink (2 halves it) keeping exact colours.'),
        colours: s('number', 'Reduce to at most this many colours (merges near-duplicate shades; 12-16 suits a 32px icon).'),
      },
      required: ['ref', 'to'],
    },
    run: async (a) => runStudio(['pick', a.ref, '--to', a.to, ...['size', 'anchor', 'palette', 'game', 'outline', 'downscale', 'colours'].flatMap((k) => (a[k] !== undefined && a[k] !== null && a[k] !== '' ? [`--${k}`, a[k]] : []))]),
  },
  {
    name: 'pixel_score',
    description: 'Objective checks on PNGs: colours, cut-off edges, centring, fragments, orphan pixels, outline strength, semi-transparency, fit to a target size and palette drift.',
    inputSchema: { type: 'object', properties: { files: { type: 'array', items: { type: 'string' } }, target: GEN_PROPS.target, palette: GEN_PROPS.palette, game: GEN_PROPS.game }, required: ['files'] },
    run: async (a) => runStudio(['score', ...a.files, ...(a.target ? ['--target', a.target] : []), ...(a.palette ? ['--palette', a.palette] : []), ...(a.game ? ['--game', a.game] : [])]),
  },
  {
    name: 'pixel_aseprite',
    description: 'Aseprite hand-off. action "review": put a run\'s candidates in one .aseprite (a frame and tag each) for a person to compare and paint over. action "sketch": a blank .aseprite with "sketch" and "mask" layers (and the palette) to block out a shape for pixel_refine.',
    inputSchema: { type: 'object', properties: { action: s('string', 'review or sketch'), run: s('string', 'For review: name/NNN.'), out: s('string', 'Output .aseprite path (sketch: required).'), palette: GEN_PROPS.palette, game: GEN_PROPS.game, w: s('number', 'Sketch width (default 64).'), h: s('number', 'Sketch height (default 64).') }, required: ['action'] },
    run: async (a) => runStudio(['aseprite', a.action, ...(a.run ? [a.run] : []), ...['out', 'palette', 'game', 'w', 'h'].flatMap((k) => (a[k] ? [`--${k}`, a[k]] : []))]),
  },
];
