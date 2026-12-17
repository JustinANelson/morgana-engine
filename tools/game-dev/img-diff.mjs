import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';
import { decodePngRgba } from './atlas-pack.mjs';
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

function encodePngRgba(width, height, rgba) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8;
  ihdr[9] = 6;
  const stride = width * 4;
  const raw = Buffer.allocUnsafe(height * (1 + stride));
  for (let y = 0; y < height; y++) {
    raw[y * (1 + stride)] = 0;
    rgba.copy(raw, y * (1 + stride) + 1, y * stride, (y + 1) * stride);
  }
  const idat = zlib.deflateSync(raw, { level: 9 });
  return Buffer.concat([PNG_SIG, makeChunk('IHDR', ihdr), makeChunk('IDAT', idat), makeChunk('IEND', Buffer.alloc(0))]);
}

/**
 * Compares two PNG images pixel-by-pixel and optionally writes a visual diff PNG.
 */
export function diffPngFiles(pathA, pathB, opts = {}) {
  const threshold = Math.max(0, Math.min(255, Number(opts.threshold ?? 0)));
  const a = decodePngRgba(fs.readFileSync(path.resolve(pathA)));
  const b = decodePngRgba(fs.readFileSync(path.resolve(pathB)));

  if (a.width !== b.width || a.height !== b.height) {
    return {
      widthA: a.width,
      heightA: a.height,
      widthB: b.width,
      heightB: b.height,
      dimensionMismatch: true,
      totalPixels: Math.max(a.width * a.height, b.width * b.height),
      diffPixels: Math.max(a.width * a.height, b.width * b.height),
      mismatchPercent: 100,
      outPath: null,
    };
  }

  const totalPixels = a.width * a.height;
  let diffPixels = 0;
  const diffRgba = opts.out ? Buffer.allocUnsafe(totalPixels * 4) : null;

  for (let i = 0; i < totalPixels; i++) {
    const off = i * 4;
    const dr = Math.abs(a.rgba[off] - b.rgba[off]);
    const dg = Math.abs(a.rgba[off + 1] - b.rgba[off + 1]);
    const db = Math.abs(a.rgba[off + 2] - b.rgba[off + 2]);
    const da = Math.abs(a.rgba[off + 3] - b.rgba[off + 3]);
    const isDiff = dr > threshold || dg > threshold || db > threshold || da > threshold;

    if (isDiff) {
      diffPixels++;
      if (diffRgba) {
        diffRgba[off] = 255;
        diffRgba[off + 1] = 48;
        diffRgba[off + 2] = 160;
        diffRgba[off + 3] = 255;
      }
    } else if (diffRgba) {
      const luma = Math.round((a.rgba[off] * 0.299 + a.rgba[off + 1] * 0.587 + a.rgba[off + 2] * 0.114) * 0.35);
      diffRgba[off] = luma;
      diffRgba[off + 1] = luma;
      diffRgba[off + 2] = luma;
      diffRgba[off + 3] = Math.max(64, Math.round(a.rgba[off + 3] * 0.5));
    }
  }

  let outPath = null;
  if (opts.out && diffRgba) {
    outPath = path.resolve(opts.out);
    fs.mkdirSync(path.dirname(outPath), { recursive: true });
    const rawPng = encodePngRgba(a.width, a.height, diffRgba);
    fs.writeFileSync(outPath, optimizePngBuffer(rawPng).buffer);
  }

  const mismatchPercent = totalPixels === 0 ? 0 : Number(((diffPixels / totalPixels) * 100).toFixed(4));
  return {
    widthA: a.width,
    heightA: a.height,
    widthB: b.width,
    heightB: b.height,
    dimensionMismatch: false,
    totalPixels,
    diffPixels,
    mismatchPercent,
    outPath,
  };
}
