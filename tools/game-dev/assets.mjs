import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

function paeth(a, b, c) {
  const p = a + b - c;
  const pa = Math.abs(p - a);
  const pb = Math.abs(p - b);
  const pc = Math.abs(p - c);
  if (pa <= pb && pa <= pc) return a;
  if (pb <= pc) return b;
  return c;
}

/**
 * Pure-Node PNG decoder (IHDR + IDAT + optional PLTE/tRNS) for 8-bit PNGs.
 * Returns { width, height, colorType, bitDepth, alphaRows } where alphaRows[y] is true
 * if any pixel in row y has alpha > 0.
 */
export function inspectPngBuffer(buf) {
  const sig = [137, 80, 78, 71, 13, 10, 26, 10];
  if (buf.length < 33 || sig.some((b, i) => buf[i] !== b)) {
    throw new Error('Not a valid PNG file');
  }
  let offset = 8;
  let width = 0;
  let height = 0;
  let bitDepth = 0;
  let colorType = 0;
  let trnsAlpha = null;
  const idats = [];

  while (offset + 12 <= buf.length) {
    const len = buf.readUInt32BE(offset);
    const type = buf.subarray(offset + 4, offset + 8).toString('ascii');
    const dataStart = offset + 8;
    const dataEnd = dataStart + len;
    if (dataEnd + 4 > buf.length) break;
    const data = buf.subarray(dataStart, dataEnd);

    if (type === 'IHDR') {
      width = data.readUInt32BE(0);
      height = data.readUInt32BE(4);
      bitDepth = data[8];
      colorType = data[9];
    } else if (type === 'tRNS') {
      trnsAlpha = data;
    } else if (type === 'IDAT') {
      idats.push(data);
    } else if (type === 'IEND') {
      break;
    }
    offset = dataEnd + 4;
  }

  if (width <= 0 || height <= 0) throw new Error('Missing or invalid PNG IHDR');

  const channels = colorType === 6 ? 4 : colorType === 4 ? 2 : colorType === 2 ? 3 : 1;
  const alphaRows = new Array(height).fill(false);

  if (bitDepth !== 8 || idats.length === 0) {
    return { width, height, colorType, bitDepth, alphaRows: new Array(height).fill(true) };
  }

  const raw = zlib.inflateSync(Buffer.concat(idats));
  const bpp = channels;
  const stride = width * bpp;
  const prev = new Uint8Array(stride);
  const curr = new Uint8Array(stride);
  let pos = 0;

  for (let y = 0; y < height; y++) {
    const filter = raw[pos++];
    for (let x = 0; x < stride; x++) {
      const xVal = raw[pos++] || 0;
      const a = x >= bpp ? curr[x - bpp] : 0;
      const b = prev[x];
      const c = x >= bpp ? prev[x - bpp] : 0;
      let val = xVal;
      if (filter === 1) val = (xVal + a) & 0xff;
      else if (filter === 2) val = (xVal + b) & 0xff;
      else if (filter === 3) val = (xVal + ((a + b) >> 1)) & 0xff;
      else if (filter === 4) val = (xVal + paeth(a, b, c)) & 0xff;
      curr[x] = val;
    }

    let rowVisible = false;
    if (colorType === 6) {
      for (let px = 3; px < stride; px += 4) {
        if (curr[px] > 0) { rowVisible = true; break; }
      }
    } else if (colorType === 4) {
      for (let px = 1; px < stride; px += 2) {
        if (curr[px] > 0) { rowVisible = true; break; }
      }
    } else if (colorType === 3 && trnsAlpha) {
      for (let px = 0; px < stride; px++) {
        const idx = curr[px];
        const a = idx < trnsAlpha.length ? trnsAlpha[idx] : 255;
        if (a > 0) { rowVisible = true; break; }
      }
    } else {
      rowVisible = true;
    }
    alphaRows[y] = rowVisible;
    prev.set(curr);
  }

  return { width, height, colorType, bitDepth, alphaRows };
}

/**
 * Computes tight visible height within the top cell row (capped to [1, cellHeight]).
 */
export function computeSpriteUiHeight(pngInfo, cellHeight = 64) {
  const rowLimit = Math.min(pngInfo.height, Math.max(1, cellHeight));
  let minY = -1;
  let maxY = -1;
  for (let y = 0; y < rowLimit; y++) {
    if (pngInfo.alphaRows[y]) {
      if (minY === -1) minY = y;
      maxY = y;
    }
  }
  if (minY === -1) return cellHeight;
  const h = (pngInfo.height <= cellHeight) ? (maxY - minY + 1) : (rowLimit - minY);
  return Math.max(1, Math.min(cellHeight, h));
}

function readJsonSafe(filePath) {
  try {
    return JSON.parse(fs.readFileSync(filePath, 'utf8'));
  } catch {
    return null;
  }
}

export function inspectGameAssets(gameDir, opts = {}) {
  const absDir = path.resolve(gameDir);
  const gameJsonPath = path.join(absDir, 'game.json');
  const gameJson = fs.existsSync(gameJsonPath) ? readJsonSafe(gameJsonPath) : null;
  const tileSize = gameJson?.tileSize || 32;
  const cellW = gameJson?.sprites?.cellWidth || 64;
  const cellH = gameJson?.sprites?.cellHeight || 64;

  const categories = ['sprites', 'tilesets', 'icons', 'objects', 'portraits'];
  const entries = [];
  const warnings = [];
  const uiHeights = {};

  for (const cat of categories) {
    const dir = path.join(absDir, 'assets', cat);
    if (!fs.existsSync(dir)) continue;
    const files = fs.readdirSync(dir).filter((f) => f.toLowerCase().endsWith('.png')).sort();
    for (const file of files) {
      const fullPath = path.join(dir, file);
      const relPath = path.relative(absDir, fullPath).replace(/\\/g, '/');
      try {
        const info = inspectPngBuffer(fs.readFileSync(fullPath));
        const itemWarnings = [];
        if (cat === 'tilesets') {
          if (info.width % tileSize !== 0 || info.height % tileSize !== 0) {
            itemWarnings.push(`${relPath}: ${info.width}x${info.height} is not divisible by tileSize ${tileSize}`);
          }
        }
        if (cat === 'sprites') {
          if (info.width % cellW !== 0 || info.height % cellH !== 0) {
            itemWarnings.push(`${relPath}: ${info.width}x${info.height} is not a multiple of sprite cell ${cellW}x${cellH}`);
          }
          const m = file.match(/(\d+)/);
          if (m) {
            const id = parseInt(m[1], 10);
            if (id > 0) uiHeights[id] = computeSpriteUiHeight(info, cellH);
          }
        }
        warnings.push(...itemWarnings);
        entries.push({
          category: cat,
          file,
          relPath,
          width: info.width,
          height: info.height,
          uiHeight: cat === 'sprites' ? computeSpriteUiHeight(info, cellH) : null,
          warnings: itemWarnings,
        });
      } catch (e) {
        const msg = `${relPath}: ${e.message}`;
        warnings.push(msg);
        entries.push({ category: cat, file, relPath, width: 0, height: 0, uiHeight: null, warnings: [msg] });
      }
    }
  }

  let wroteUiHeights = false;
  if (opts.writeUiHeights && gameJson && Object.keys(uiHeights).length > 0) {
    const next = { ...gameJson };
    next.sprites = { ...(next.sprites || {}), uiHeights: { ...(next.sprites?.uiHeights || {}), ...uiHeights } };
    fs.writeFileSync(gameJsonPath, JSON.stringify(next, null, 2) + '\n', 'utf8');
    wroteUiHeights = true;
  }

  let sheetPath = null;
  if (opts.sheet) {
    sheetPath = path.resolve(opts.sheet);
    fs.mkdirSync(path.dirname(sheetPath), { recursive: true });
    fs.writeFileSync(sheetPath, buildContactSheetHtml(absDir, gameJson?.name || path.basename(absDir), entries, warnings, { cellWidth: cellW, cellHeight: cellH }), 'utf8');
  }

  return { gameDir: absDir, tileSize, cellWidth: cellW, cellHeight: cellH, count: entries.length, entries, uiHeights, warnings, wroteUiHeights, sheetPath };
}

function escapeHtml(s) {
  return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

function buildContactSheetHtml(gameDir, title, entries, warnings, dims = { cellWidth: 64, cellHeight: 64 }) {
  const categories = [...new Set(entries.map((e) => e.category))];
  const cards = entries.map((e, idx) => {
    const full = path.join(gameDir, e.relPath);
    let dataUri = '';
    let imgTag = '<div class="missing">unreadable</div>';
    if (e.width > 0 && fs.existsSync(full)) {
      const b64 = fs.readFileSync(full).toString('base64');
      dataUri = `data:image/png;base64,${b64}`;
      imgTag = `<div class="thumb-wrap"><img src="${dataUri}" alt="${escapeHtml(e.relPath)}">${e.uiHeight !== null ? `<div class="ui-line" style="height:${e.uiHeight}px" title="uiHeight=${e.uiHeight}"></div>` : ''}</div>`;
    }
    const warnHtml = e.warnings.length ? `<div class="warn">${escapeHtml(e.warnings.join('; '))}</div>` : '';
    const uiTxt = e.uiHeight !== null ? ` · uiH=${e.uiHeight}` : '';
    return `<div class="card" data-idx="${idx}" data-cat="${escapeHtml(e.category)}" data-src="${dataUri}" data-w="${e.width}" data-h="${e.height}" data-name="${escapeHtml(e.relPath)}">${imgTag}<div class="meta"><strong>${escapeHtml(e.relPath)}</strong><span>${e.width}x${e.height}${uiTxt}</span></div>${warnHtml}</div>`;
  }).join('\n');

  const catButtons = ['all', ...categories]
    .map((c, i) => `<button class="btn${i === 0 ? ' active' : ''}" data-filter="${escapeHtml(c)}">${escapeHtml(c)}</button>`)
    .join('');

  return `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>${escapeHtml(title)} — Sprite &amp; Asset Workbench</title>
<style>
  body { font-family: system-ui, sans-serif; background: #0f141e; color: #e6edf7; margin: 20px; }
  h1 { margin: 0 0 6px; font-size: 20px; }
  .summary { color: #9aa8bf; margin-bottom: 12px; font-size: 13px; }
  .toolbar { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin-bottom: 14px; }
  .btn { background: #182030; color: #e6edf7; border: 1px solid #283349; border-radius: 6px; padding: 4px 10px; cursor: pointer; font-size: 12px; }
  .btn.active { background: #e0a458; color: #1a1208; border-color: #e0a458; font-weight: 600; }
  .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 12px; }
  .card { background: #182030; border: 1px solid #283349; border-radius: 8px; padding: 10px; display: flex; flex-direction: column; gap: 6px; cursor: pointer; }
  .card:hover { border-color: #e0a458; }
  .thumb-wrap { position: relative; display: flex; justify-content: center; align-items: center; border-radius: 4px; overflow: hidden; min-height: 80px; }
  body.bg-checker .thumb-wrap, body.bg-checker canvas { background: repeating-conic-gradient(#1f293b 0% 25%, #161d2b 0% 50%) 50% / 16px 16px; }
  body.bg-dark .thumb-wrap, body.bg-dark canvas { background: #090c12; }
  body.bg-light .thumb-wrap, body.bg-light canvas { background: #e5e7eb; }
  .thumb-wrap img { max-width: 100%; max-height: 140px; object-fit: contain; image-rendering: pixelated; }
  .ui-line { position: absolute; top: 0; left: 0; right: 0; border-bottom: 2px dashed #ef4444; pointer-events: none; display: none; }
  body.show-ui .ui-line { display: block; }
  .meta { font-size: 12px; display: flex; flex-direction: column; gap: 2px; word-break: break-all; }
  .meta span { color: #9aa8bf; }
  .warn { font-size: 11px; color: #fbbf24; }
  .preview { background: #182030; border: 1px solid #283349; border-radius: 8px; padding: 12px; margin-bottom: 16px; display: none; gap: 14px; align-items: center; flex-wrap: wrap; }
  .preview.open { display: flex; }
  .preview canvas { width: 128px; height: 128px; image-rendering: pixelated; border: 1px solid #283349; border-radius: 6px; }
  .preview-ctrl { display: flex; flex-wrap: wrap; gap: 8px; align-items: center; font-size: 12px; }
</style>
</head>
<body class="bg-checker">
  <h1>${escapeHtml(title)} — Sprite &amp; Asset Workbench</h1>
  <div class="summary">${entries.length} PNG asset(s), ${warnings.length} warning(s) · cell ${dims.cellWidth}x${dims.cellHeight}</div>
  <div class="toolbar">
    <span>Filter:</span>${catButtons}
    <span>BG:</span>
    <button class="btn active" data-bg="checker">Checker</button>
    <button class="btn" data-bg="dark">Dark</button>
    <button class="btn" data-bg="light">Light</button>
    <button class="btn" id="toggle-ui">uiHeights Overlay</button>
  </div>
  <div id="preview" class="preview">
    <canvas id="anim-canvas" width="${dims.cellWidth}" height="${dims.cellHeight}"></canvas>
    <div>
      <div id="anim-title" style="font-weight:600;margin-bottom:6px"></div>
      <div class="preview-ctrl">
        <button class="btn" id="anim-play">Pause</button>
        <label>Row <input type="number" id="anim-row" value="0" min="0" style="width:52px"></label>
        <label>FPS <input type="range" id="anim-fps" min="2" max="24" value="8"> <span id="anim-fps-val">8</span></label>
        <button class="btn" id="anim-close">Close</button>
      </div>
    </div>
  </div>
  <div class="grid">${cards}</div>
<script>
(() => {
  const cellW = ${dims.cellWidth}, cellH = ${dims.cellHeight};
  let playing = true, frame = 0, row = 0, fps = 8, activeImg = null, cols = 1, rows = 1, lastTs = 0;
  const canvas = document.getElementById('anim-canvas');
  const ctx = canvas.getContext('2d');
  ctx.imageSmoothingEnabled = false;
  const preview = document.getElementById('preview');

  document.querySelectorAll('[data-filter]').forEach((b) => b.addEventListener('click', () => {
    document.querySelectorAll('[data-filter]').forEach((x) => x.classList.remove('active'));
    b.classList.add('active');
    const f = b.dataset.filter;
    document.querySelectorAll('.card').forEach((c) => { c.style.display = (f === 'all' || c.dataset.cat === f) ? '' : 'none'; });
  }));

  document.querySelectorAll('[data-bg]').forEach((b) => b.addEventListener('click', () => {
    document.querySelectorAll('[data-bg]').forEach((x) => x.classList.remove('active'));
    b.classList.add('active');
    document.body.classList.remove('bg-checker', 'bg-dark', 'bg-light');
    document.body.classList.add('bg-' + b.dataset.bg);
  }));

  document.getElementById('toggle-ui').addEventListener('click', (e) => {
    document.body.classList.toggle('show-ui');
    e.target.classList.toggle('active');
  });

  document.querySelectorAll('.card').forEach((c) => c.addEventListener('click', () => {
    if (!c.dataset.src) return;
    const img = new Image();
    img.onload = () => {
      activeImg = img;
      const fw = img.width >= cellW ? cellW : img.width;
      const fh = img.height >= cellH ? cellH : img.height;
      cols = Math.max(1, Math.floor(img.width / fw));
      rows = Math.max(1, Math.floor(img.height / fh));
      canvas.width = fw; canvas.height = fh;
      frame = 0; row = 0;
      const rowInp = document.getElementById('anim-row');
      rowInp.max = String(rows - 1); rowInp.value = '0';
      document.getElementById('anim-title').textContent = c.dataset.name + ' (' + cols + 'x' + rows + ' frames)';
      preview.classList.add('open');
    };
    img.src = c.dataset.src;
  }));

  document.getElementById('anim-play').addEventListener('click', (e) => { playing = !playing; e.target.textContent = playing ? 'Pause' : 'Play'; });
  document.getElementById('anim-row').addEventListener('change', (e) => { row = Math.max(0, Math.min(rows - 1, Number(e.target.value) || 0)); });
  document.getElementById('anim-fps').addEventListener('input', (e) => { fps = Number(e.target.value) || 8; document.getElementById('anim-fps-val').textContent = String(fps); });
  document.getElementById('anim-close').addEventListener('click', () => { preview.classList.remove('open'); activeImg = null; });

  function tick(ts) {
    if (activeImg && preview.classList.contains('open')) {
      if (playing && ts - lastTs >= 1000 / fps) {
        lastTs = ts;
        frame = (frame + 1) % cols;
      }
      ctx.clearRect(0, 0, canvas.width, canvas.height);
      ctx.drawImage(activeImg, frame * canvas.width, row * canvas.height, canvas.width, canvas.height, 0, 0, canvas.width, canvas.height);
    }
    requestAnimationFrame(tick);
  }
  requestAnimationFrame(tick);
})();
</script>
</body>
</html>
`;
}
