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
        colours: s('number', 'Reduce to at most this many colours (merges near-duplicate shades; 12-16 suits a 32px icon, 4-6 a ground texture).'),
        cells: s('number', 'For a pixel_tile texture: cut it into N x N grid tiles written as one strip (32 gives the 2 x 2 tiles of a 64 px texture).'),
      },
      required: ['ref', 'to'],
    },
    run: async (a) => runStudio(['pick', a.ref, '--to', a.to, ...['size', 'anchor', 'palette', 'game', 'outline', 'downscale', 'colours', 'cells'].flatMap((k) => (a[k] !== undefined && a[k] !== null && a[k] !== '' ? [`--${k}`, a[k]] : []))]),
  },
  {
    name: 'pixel_turnaround',
    description: 'Turn one character into a full direction sheet with walk cycles. The anchor (a candidate whose left half is the front view, e.g. from a pixel_draw caption asking for "a front view and a side view of the same ... side by side, each about two thirds of the frame height") is kept; back and right-facing views are drawn beside it by inpainting, walk strides redraw only the legs, left is mirrored. Candidates are ranked by checks plus colour identity, height and feet against the anchor. Writes an engine-layout sheet (rows down, left, right, up; columns from the game\'s sprites.stateFrames, undrawn states filled with idle) and a walk.gif; returns the preview image. Pick the sheet with pixel_pick ref "<name>/NNN#0".',
    inputSchema: {
      type: 'object',
      properties: {
        name: GEN_PROPS.name, anchor: s('string', 'Candidate ref or 64 x 64 PNG with the front view in its left half.'),
        subject: s('string', 'Short noun phrase used in every caption, e.g. "young adventurer".'),
        look: s('string', 'Two to four sentences on hair, face, clothes, colours and gear, repeated in every caption so every view matches.'),
        style: s('string', 'Closing style sentence: outline, shading, light, palette.'),
        anchorRight: s('boolean', 'The anchor\'s right half already shows the right-facing side view (skips drawing it).'),
        walk: s('boolean', 'Draw walk cycles (default true).'),
        rightFaces: s('string', '"left" or "right": which way the side view faces, when the automatic check (brightest head pixels = face) is wrong, e.g. for light hair or helmets. The result reports facing.'),
        actions: s('string', 'Comma list of attack, cast, harvest, hurt, pickup, ride (the seated rider; the mount is drawn separately), jump, or "none" (default: every state the game\'s stateFrames uses).'),
        n: GEN_PROPS.n, seed: GEN_PROPS.seed, palette: GEN_PROPS.palette,
        game: s('string', 'Game folder: cell size and stateFrames come from its sprites profile.'),
        cell: s('string', 'Cell WxH (default the game\'s, else 32x64).'),
      },
      required: ['name', 'anchor', 'subject', 'look'],
    },
    run: async (a) => {
      const args = ['turnaround', '--name', a.name, '--anchor', a.anchor, '--subject', a.subject, '--look-file', captionFile(a.look)];
      if (a.style) args.push('--style', a.style);
      if (a.anchorRight) args.push('--anchor-right');
      if (a.rightFaces) args.push('--right-faces', a.rightFaces);
      if (a.walk === false) args.push('--no-walk');
      for (const k of ['n', 'seed', 'palette', 'game', 'cell', 'actions']) if (a[k] !== undefined && a[k] !== null && a[k] !== '') args.push(`--${k}`, a[k]);
      const meta = runStudio(args);
      const summary = { ref: meta.ref, sheet: `${meta.ref}#0`, engineSheet: meta.engine_sheet, dir: meta.dir, placeholderStates: meta.placeholder_states, facing: meta.facing, steps: Object.fromEntries(Object.entries(meta.steps).map(([k, v]) => [k, { chosen: v.chosen, best: v.candidates[0] }])) };
      const content = [{ type: 'text', text: JSON.stringify(summary, null, 2) }];
      const img = meta.dir && path.join(meta.dir, 'sheet_engine_x4.png');
      if (img && fs.existsSync(img)) content.push({ type: 'image', mimeType: 'image/png', data: fs.readFileSync(img).toString('base64') });
      return { mcpContent: content };
    },
  },
  {
    name: 'pixel_tile',
    description: 'Seamless 64 x 64 ground or wall textures for map tiles: draws candidates, then a seam pass (roll by half, inpaint the joins, roll back) so each repeats without a visible join; seam_after is a z-score of the join against the texture\'s own lines (below 2.5 = invisible). The returned sheet shows each candidate tiled 2 x 2. Finish with pixel_pick colours 4-6 and cells 32 for a strip of grid tiles. Caption: material, pattern, colours, "filling the whole frame edge to edge with no border, seen from directly above, the same density everywhere".',
    inputSchema: { type: 'object', properties: { name: GEN_PROPS.name, caption: GEN_PROPS.caption, n: s('number', 'Candidates (default 4).'), seed: GEN_PROPS.seed, palette: GEN_PROPS.palette, game: GEN_PROPS.game, band: s('number', 'Half-width of the redrawn join band (default 6).') }, required: ['name', 'caption'] },
    run: async (a) => withSheet(runStudio(['tile', '--name', a.name, '--caption-file', captionFile(a.caption), ...['n', 'seed', 'palette', 'game', 'band'].flatMap((k) => (a[k] !== undefined && a[k] !== null && a[k] !== '' ? [`--${k}`, a[k]] : []))])),
  },
  {
    name: 'pixel_extend',
    description: 'A scene wider than 64 px at full quality (backgrounds, parallax layers, banners): starts from a drawn or given 64 x 64 scene, draws 32 new columns at a time beside the last 32, then redraws a band across every join; wrap also joins the two ends for a repeating layer. joins and wrap_error are z-scores (below 2.5 = invisible). Caption: the scene as a wide landscape "continuing past both sides of the frame", horizon at the same height throughout, no single centred subject.',
    inputSchema: { type: 'object', properties: { name: GEN_PROPS.name, caption: GEN_PROPS.caption, width: s('number', 'Width in px, a multiple of 32 from 96 to 2048 (default 256).'), from: s('string', 'Optional candidate ref or 64 x 64 PNG to start from.'), wrap: s('boolean', 'Make the right end continue into the left end.'), transparent: s('boolean', 'Keep see-through sky (a foreground parallax layer).'), n: s('number', 'Candidates per step (default 4); the smoothest join wins.'), seed: GEN_PROPS.seed, palette: GEN_PROPS.palette, game: GEN_PROPS.game }, required: ['name', 'caption'] },
    run: async (a) => withSheet(runStudio(['extend', '--name', a.name, '--caption-file', captionFile(a.caption), ...(a.wrap ? ['--wrap'] : []), ...(a.transparent ? ['--transparent'] : []), ...['width', 'from', 'n', 'seed', 'palette', 'game'].flatMap((k) => (a[k] !== undefined && a[k] !== null && a[k] !== '' ? [`--${k}`, a[k]] : []))])),
  },
  {
    name: 'pixel_paperdoll',
    description: 'A worn-gear paperdoll layer for a character: a sheet in the same layout as its body (rows down, left, right, up; the game\'s stateFrames columns), transparent except the gear, for games/<id>/assets/paperdolls/<id>.png and an item\'s paperdollSpriteId. The gear is drawn on the body\'s idle frame facing front, then beside it for the side and back (so it is the same piece all round), and carried to every other frame by the slot\'s method: shape (moved with that part of the body, for headgear) or material (follows the body colours it covered through every pose, for clothing); frames neither places get it drawn directly. Slots are data: head, torso, legs (checked on the model), feet, back (experimental), the engine\'s names (HELMET, ARMOR, BOOTS, CLOAK, HEAD, TORSO, ...), or a slot of your own given band [top, bottom] (shares of the figure\'s height) and method; band, method and pad also override a built-in (a long coat: torso, band [0.3, 0.85]); any override is flagged experimental. item_id with game reads the slot and, without item, the gear\'s words from that item, and returns target, the file to pick it to. Weapons, shields and gloves are not drawn yet. Returns the body wearing it; pick the layer with pixel_pick ref "<name>/NNN#0".',
    inputSchema: { type: 'object', properties: { name: GEN_PROPS.name, body: s('string', 'A pixel_turnaround run (name/NNN) or a body sheet PNG in the engine layout.'), slot: s('string', 'head, torso, legs, feet, back, an engine slot (HELMET, ARMOR, BOOTS, CLOAK, TORSO, ...), or a name of your own with band and method. Default with item_id: the item\'s.'), item: s('string', 'The gear as a phrase, e.g. "a round steel helmet with a riveted brim and a short nose guard". Default with item_id: its name and description.'), item_id: s('number', 'An item of game (data/items): its slot, its words and the target file.'), band: { type: 'array', items: { type: 'number' }, minItems: 2, maxItems: 2, description: '[top, bottom] of the slot as shares of the figure\'s height (-0.25..1), e.g. [0.55, 0.62] for a belt.' }, method: { type: 'string', enum: ['shape', 'material'], description: 'shape: moved with that part of the body (headgear); material: follows the body colours it covers (clothing).' }, pad: s('number', 'Px past the body\'s outline the gear may reach (0-8).'), subject: s('string', 'Default: the turnaround\'s.'), look: s('string', 'The body\'s look (default: the turnaround\'s).'), game: GEN_PROPS.game, n: s('number', 'Candidates per view (default 6).'), seed: GEN_PROPS.seed, palette: GEN_PROPS.palette }, required: ['name', 'body'] },
    run: async (a) => withSheet(runStudio(['paperdoll', '--name', a.name, '--body', a.body, ...(Array.isArray(a.band) ? ['--band', a.band.join(',')] : []), ...[['slot', 'slot'], ['item', 'item'], ['item_id', 'item-id'], ['method', 'method'], ['pad', 'pad'], ['subject', 'subject'], ['look', 'look'], ['game', 'game'], ['n', 'n'], ['seed', 'seed'], ['palette', 'palette']].flatMap(([k, f]) => (a[k] !== undefined && a[k] !== null && a[k] !== '' ? [`--${f}`, String(a[k])] : []))])),
  },
  {
    name: 'pixel_tall',
    description: 'A figure taller than 64 px (bosses, giants, tall props) at full quality. First pixel_draw the upper half: a caption for "the upper half of ..., its body continuing below the bottom of the frame", and pick a candidate. Then this grows it downward 32 rows at a time (redrawing 8 rows of overlap so the join is seamless) with a caption for "the lower half of the same ..., its body continuing above the top of the frame ... its feet near the bottom". Returns n different continuations as candidates of 64 x height; finish with pixel_pick.',
    inputSchema: { type: 'object', properties: { name: GEN_PROPS.name, from: s('string', 'Candidate ref of the upper half (cut off by the bottom edge).'), caption: s('string', 'The lower half, as continuing above the top of the frame, feet near the bottom; same style sentence as the top caption.'), captions: { type: 'array', items: { type: 'string' }, description: 'Instead of caption, for figures over 96 px: one caption per 32-row step describing what that 64-row window shows (e.g. the waist and thighs, then the legs and feet); the last is reused. One caption over several steps draws the same part twice.' }, height: s('number', '96 (default), 128, ... up to 256.'), n: s('number', 'Different continuations (default 4).'), seed: GEN_PROPS.seed, palette: GEN_PROPS.palette, game: GEN_PROPS.game }, required: ['name', 'from'] },
    run: async (a) => withSheet(runStudio(['tall', '--name', a.name, '--from', a.from, ...(a.captions && a.captions.length ? a.captions : [a.caption]).flatMap((c) => ['--caption-file', captionFile(c)]), ...['height', 'n', 'seed', 'palette', 'game'].flatMap((k) => (a[k] !== undefined && a[k] !== null && a[k] !== '' ? [`--${k}`, a[k]] : []))])),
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
