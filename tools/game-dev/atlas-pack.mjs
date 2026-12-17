import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { optimizePngBuffer } from './png-optimize.mjs';

const PNG_SIG = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function makeChunk(type, data) {
  const t = Buffer.from(type, 'ascii');
  const len = Buffer.allocUnsafe(4);
  len.writeUInt32BE(data.length, 0);
  const body = Buffer.concat([t, data]);
  const crc = Buffer.allocUnsafe(4);
  crc.writeUInt32BE(crc32(body), 0);
  return Buffer.concat([len, body, crc]);
}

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
 * Decodes an 8-bit non-interlaced PNG buffer (colorType 0, 2, 3, 4, or 6) into RGBA8888.
 */
export function decodePngRgba(buf) {
  if (buf.length < 33 || !buf.subarray(0, 8).equals(PNG_SIG)) {
    throw new Error('Not a valid PNG file');
  }
  let offset = 8;
  let ihdr = null;
  let plte = null;
  let trns = null;
  const idats = [];

  while (offset + 12 <= buf.length) {
    const len = buf.readUInt32BE(offset);
    const type = buf.subarray(offset + 4, offset + 8).toString('ascii');
    const dataStart = offset + 8;
    const dataEnd = dataStart + len;
    if (dataEnd + 4 > buf.length) break;
    const data = buf.subarray(dataStart, dataEnd);
    if (type === 'IHDR') ihdr = data;
    else if (type === 'PLTE') plte = data;
    else if (type === 'tRNS') trns = data;
    else if (type === 'IDAT') idats.push(data);
    else if (type === 'IEND') break;
    offset = dataEnd + 4;
  }

  if (!ihdr || ihdr.length < 13) throw new Error('Missing IHDR');
  const width = ihdr.readUInt32BE(0);
  const height = ihdr.readUInt32BE(4);
  const bitDepth = ihdr[8];
  const colorType = ihdr[9];
  const interlace = ihdr[12];

  if (bitDepth !== 8 || interlace !== 0) {
    throw new Error(`Unsupported PNG format (bitDepth=${bitDepth}, interlace=${interlace})`);
  }

  const bpp = colorType === 6 ? 4 : colorType === 4 ? 2 : colorType === 2 ? 3 : 1;
  const stride = width * bpp;
  const inflated = zlib.inflateSync(Buffer.concat(idats));
  const raw = Buffer.allocUnsafe(height * stride);

  let pos = 0;
  for (let y = 0; y < height; y++) {
    const filter = inflated[pos++];
    const rowOut = y * stride;
    const prevRow = (y - 1) * stride;
    for (let x = 0; x < stride; x++) {
      const xVal = inflated[pos++];
      const a = x >= bpp ? raw[rowOut + x - bpp] : 0;
      const b = y > 0 ? raw[prevRow + x] : 0;
      const c = (y > 0 && x >= bpp) ? raw[prevRow + x - bpp] : 0;
      let val = xVal;
      if (filter === 1) val = (xVal + a) & 0xff;
      else if (filter === 2) val = (xVal + b) & 0xff;
      else if (filter === 3) val = (xVal + ((a + b) >> 1)) & 0xff;
      else if (filter === 4) val = (xVal + paeth(a, b, c)) & 0xff;
      raw[rowOut + x] = val;
    }
  }

  const rgba = Buffer.allocUnsafe(width * height * 4);
  const pxCount = width * height;
  if (colorType === 6) {
    raw.copy(rgba);
  } else if (colorType === 2) {
    for (let i = 0; i < pxCount; i++) {
      rgba[i * 4] = raw[i * 3];
      rgba[i * 4 + 1] = raw[i * 3 + 1];
      rgba[i * 4 + 2] = raw[i * 3 + 2];
      rgba[i * 4 + 3] = 255;
    }
  } else if (colorType === 4) {
    for (let i = 0; i < pxCount; i++) {
      const g = raw[i * 2];
      rgba[i * 4] = g;
      rgba[i * 4 + 1] = g;
      rgba[i * 4 + 2] = g;
      rgba[i * 4 + 3] = raw[i * 2 + 1];
    }
  } else if (colorType === 0) {
    for (let i = 0; i < pxCount; i++) {
      const g = raw[i];
      rgba[i * 4] = g;
      rgba[i * 4 + 1] = g;
      rgba[i * 4 + 2] = g;
      rgba[i * 4 + 3] = 255;
    }
  } else if (colorType === 3) {
    if (!plte) throw new Error('Indexed PNG missing PLTE chunk');
    for (let i = 0; i < pxCount; i++) {
      const idx = raw[i];
      rgba[i * 4] = idx * 3 < plte.length ? plte[idx * 3] : 0;
      rgba[i * 4 + 1] = idx * 3 + 1 < plte.length ? plte[idx * 3 + 1] : 0;
      rgba[i * 4 + 2] = idx * 3 + 2 < plte.length ? plte[idx * 3 + 2] : 0;
      rgba[i * 4 + 3] = (trns && idx < trns.length) ? trns[idx] : 255;
    }
  } else {
    throw new Error(`Unsupported PNG colorType ${colorType}`);
  }

  return { width, height, rgba };
}

function encodePngRgba(width, height, rgba) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8;
  ihdr[9] = 6; // RGBA

  const stride = width * 4;
  const raw = Buffer.allocUnsafe(height * (1 + stride));
  for (let y = 0; y < height; y++) {
    raw[y * (1 + stride)] = 0;
    rgba.copy(raw, y * (1 + stride) + 1, y * stride, (y + 1) * stride);
  }
  const idat = zlib.deflateSync(raw, { level: 9 });
  return Buffer.concat([
    PNG_SIG,
    makeChunk('IHDR', ihdr),
    makeChunk('IDAT', idat),
    makeChunk('IEND', Buffer.alloc(0)),
  ]);
}

function nextPow2(n) {
  let p = 1;
  while (p < n) p *= 2;
  return p;
}

function collectPngFiles(rootDir, currentDir = rootDir, out = []) {
  if (!fs.existsSync(currentDir)) return out;
  for (const entry of fs.readdirSync(currentDir, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
    const full = path.join(currentDir, entry.name);
    if (entry.isDirectory()) {
      collectPngFiles(rootDir, full, out);
    } else if (entry.isFile() && entry.name.toLowerCase().endsWith('.png')) {
      const key = path.relative(rootDir, full).replace(/\\/g, '/').replace(/\.png$/i, '');
      out.push({ key, full });
    }
  }
  return out;
}

/**
 * Packs all PNGs under `inputDir` into `<outBasePath>.png` and `<outBasePath>.json`
 * using a deterministic shelf bin-packer.
 */
export function packAtlas(inputDir, outBasePath, opts = {}) {
  const absIn = path.resolve(inputDir);
  const absBase = path.resolve(outBasePath).replace(/\.(png|json)$/i, '');
  const padding = Math.max(0, Number(opts.padding ?? 1));
  const maxWidth = Math.max(64, Number(opts.maxWidth ?? 2048));
  const powerOfTwo = Boolean(opts.powerOfTwo);

  const files = collectPngFiles(absIn);
  if (files.length === 0) {
    throw new Error(`No PNG files found in ${absIn}`);
  }

  const sprites = files.map((f) => {
    const decoded = decodePngRgba(fs.readFileSync(f.full));
    return { key: f.key, ...decoded };
  });

  sprites.sort((a, b) => (b.height - a.height) || (b.width - a.width) || a.key.localeCompare(b.key));

  let cursorX = padding;
  let cursorY = padding;
  let shelfH = 0;
  let usedW = 0;
  let usedH = 0;
  const placements = [];

  for (const sp of sprites) {
    if (sp.width + padding * 2 > maxWidth) {
      throw new Error(`Sprite "${sp.key}" (${sp.width}x${sp.height}) exceeds maxWidth ${maxWidth}`);
    }
    if (cursorX + sp.width + padding > maxWidth) {
      cursorX = padding;
      cursorY += shelfH + padding;
      shelfH = 0;
    }
    placements.push({ sp, x: cursorX, y: cursorY });
    cursorX += sp.width + padding;
    if (sp.height > shelfH) shelfH = sp.height;
    if (cursorX > usedW) usedW = cursorX;
    if (cursorY + sp.height + padding > usedH) usedH = cursorY + sp.height + padding;
  }

  const width = powerOfTwo ? nextPow2(Math.max(1, usedW)) : Math.max(1, usedW);
  const height = powerOfTwo ? nextPow2(Math.max(1, usedH)) : Math.max(1, usedH);

  const atlasRgba = Buffer.alloc(width * height * 4, 0);
  const frames = {};

  for (const p of placements) {
    const { sp, x, y } = p;
    for (let row = 0; row < sp.height; row++) {
      const srcStart = row * sp.width * 4;
      const dstStart = ((y + row) * width + x) * 4;
      sp.rgba.copy(atlasRgba, dstStart, srcStart, srcStart + sp.width * 4);
    }
    frames[sp.key] = {
      frame: { x, y, w: sp.width, h: sp.height },
      sourceSize: { w: sp.width, h: sp.height },
    };
  }

  const rawPng = encodePngRgba(width, height, atlasRgba);
  const opt = optimizePngBuffer(rawPng);
  const pngBuf = opt.buffer;

  const pngPath = `${absBase}.png`;
  const jsonPath = `${absBase}.json`;
  fs.mkdirSync(path.dirname(pngPath), { recursive: true });
  fs.writeFileSync(pngPath, pngBuf);

  const manifest = {
    meta: {
      image: path.basename(pngPath),
      size: { w: width, h: height },
      padding,
      format: 'RGBA8888',
    },
    frames,
  };
  fs.writeFileSync(jsonPath, JSON.stringify(manifest, null, 2) + '\n', 'utf8');

  return {
    pngPath,
    jsonPath,
    width,
    height,
    frameCount: sprites.length,
    bytes: pngBuf.length,
  };
}
