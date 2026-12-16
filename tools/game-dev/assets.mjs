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
    fs.writeFileSync(sheetPath, buildContactSheetHtml(absDir, gameJson?.name || path.basename(absDir), entries, warnings), 'utf8');
  }

  return { gameDir: absDir, tileSize, cellWidth: cellW, cellHeight: cellH, count: entries.length, entries, uiHeights, warnings, wroteUiHeights, sheetPath };
}

function escapeHtml(s) {
  return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

function buildContactSheetHtml(gameDir, title, entries, warnings) {
  const cards = entries.map((e) => {
    const full = path.join(gameDir, e.relPath);
    let imgTag = '<div class="missing">unreadable</div>';
    if (e.width > 0 && fs.existsSync(full)) {
      const b64 = fs.readFileSync(full).toString('base64');
      imgTag = `<img src="data:image/png;base64,${b64}" alt="${escapeHtml(e.relPath)}">`;
    }
    const warnHtml = e.warnings.length ? `<div class="warn">${escapeHtml(e.warnings.join('; '))}</div>` : '';
    const uiTxt = e.uiHeight !== null ? ` · uiH=${e.uiHeight}` : '';
    return `<div class="card">${imgTag}<div class="meta"><strong>${escapeHtml(e.relPath)}</strong><span>${e.width}x${e.height}${uiTxt}</span></div>${warnHtml}</div>`;
  }).join('\n');

  return `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>${escapeHtml(title)} — Asset Contact Sheet</title>
<style>
  body { font-family: system-ui, sans-serif; background: #0f141e; color: #e6edf7; margin: 20px; }
  h1 { margin: 0 0 6px; font-size: 20px; }
  .summary { color: #9aa8bf; margin-bottom: 16px; font-size: 13px; }
  .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(220px, 1fr)); gap: 12px; }
  .card { background: #182030; border: 1px solid #283349; border-radius: 8px; padding: 10px; display: flex; flex-direction: column; gap: 6px; }
  .card img { max-width: 100%; max-height: 140px; object-fit: contain; image-rendering: pixelated; background: repeating-conic-gradient(#1f293b 0% 25%, #161d2b 0% 50%) 50% / 16px 16px; border-radius: 4px; }
  .meta { font-size: 12px; display: flex; flex-direction: column; gap: 2px; word-break: break-all; }
  .meta span { color: #9aa8bf; }
  .warn { font-size: 11px; color: #fbbf24; }
</style>
</head>
<body>
  <h1>${escapeHtml(title)} — Asset Contact Sheet</h1>
  <div class="summary">${entries.length} PNG asset(s), ${warnings.length} warning(s)</div>
  <div class="grid">${cards}</div>
</body>
</html>
`;
}
