import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

const PNG_SIG = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) {
      c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    }
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) {
    c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function makeChunk(type, data) {
  const typeBuf = Buffer.from(type, 'ascii');
  const lenBuf = Buffer.allocUnsafe(4);
  lenBuf.writeUInt32BE(data.length, 0);
  const crcInput = Buffer.concat([typeBuf, data]);
  const crcBuf = Buffer.allocUnsafe(4);
  crcBuf.writeUInt32BE(crc32(crcInput), 0);
  return Buffer.concat([lenBuf, crcInput, crcBuf]);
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

function parsePngChunks(buf) {
  if (buf.length < 33 || !buf.subarray(0, 8).equals(PNG_SIG)) {
    throw new Error('Not a valid PNG file');
  }
  const chunks = [];
  let offset = 8;
  while (offset + 12 <= buf.length) {
    const len = buf.readUInt32BE(offset);
    const type = buf.subarray(offset + 4, offset + 8).toString('ascii');
    const dataStart = offset + 8;
    const dataEnd = dataStart + len;
    if (dataEnd + 4 > buf.length) break;
    chunks.push({ type, data: buf.subarray(dataStart, dataEnd) });
    offset = dataEnd + 4;
    if (type === 'IEND') break;
  }
  return chunks;
}

function decodeRawPixels(chunks) {
  const ihdr = chunks.find((c) => c.type === 'IHDR')?.data;
  if (!ihdr || ihdr.length < 13) throw new Error('Missing IHDR');
  const width = ihdr.readUInt32BE(0);
  const height = ihdr.readUInt32BE(4);
  const bitDepth = ihdr[8];
  const colorType = ihdr[9];
  const compression = ihdr[10];
  const filterMethod = ihdr[11];
  const interlace = ihdr[12];

  const supportedColor = colorType === 0 || colorType === 2 || colorType === 3 || colorType === 4 || colorType === 6;
  if (width <= 0 || height <= 0 || bitDepth !== 8 || !supportedColor || compression !== 0 || filterMethod !== 0 || interlace !== 0) {
    return { supported: false, ihdr, width, height, bitDepth, colorType };
  }

  const bpp = colorType === 6 ? 4 : colorType === 4 ? 2 : colorType === 2 ? 3 : 1;
  const stride = width * bpp;
  const idats = chunks.filter((c) => c.type === 'IDAT').map((c) => c.data);
  if (idats.length === 0) throw new Error('Missing IDAT');

  const inflated = zlib.inflateSync(Buffer.concat(idats));
  const expectedLen = height * (1 + stride);
  if (inflated.length < expectedLen) {
    throw new Error(`Truncated IDAT data (${inflated.length} < ${expectedLen})`);
  }

  const pixels = Buffer.allocUnsafe(height * stride);
  let pos = 0;
  for (let y = 0; y < height; y++) {
    const filter = inflated[pos++];
    const rowOut = y * stride;
    const prevRow = (y - 1) * stride;
    for (let x = 0; x < stride; x++) {
      const xVal = inflated[pos++];
      const a = x >= bpp ? pixels[rowOut + x - bpp] : 0;
      const b = y > 0 ? pixels[prevRow + x] : 0;
      const c = (y > 0 && x >= bpp) ? pixels[prevRow + x - bpp] : 0;
      let val = xVal;
      if (filter === 1) val = (xVal + a) & 0xff;
      else if (filter === 2) val = (xVal + b) & 0xff;
      else if (filter === 3) val = (xVal + ((a + b) >> 1)) & 0xff;
      else if (filter === 4) val = (xVal + paeth(a, b, c)) & 0xff;
      else if (filter !== 0) throw new Error(`Unsupported PNG filter ${filter}`);
      pixels[rowOut + x] = val;
    }
  }

  return { supported: true, ihdr, width, height, bitDepth, colorType, bpp, stride, pixels };
}

function filterRow(pixels, y, stride, bpp, filterType, outRow) {
  const rowStart = y * stride;
  const prevStart = (y - 1) * stride;
  outRow[0] = filterType;
  for (let x = 0; x < stride; x++) {
    const raw = pixels[rowStart + x];
    const a = x >= bpp ? pixels[rowStart + x - bpp] : 0;
    const b = y > 0 ? pixels[prevStart + x] : 0;
    const c = (y > 0 && x >= bpp) ? pixels[prevStart + x - bpp] : 0;
    let pred = 0;
    if (filterType === 1) pred = a;
    else if (filterType === 2) pred = b;
    else if (filterType === 3) pred = (a + b) >> 1;
    else if (filterType === 4) pred = paeth(a, b, c);
    outRow[1 + x] = (raw - pred) & 0xff;
  }
}

function encodeFiltered(pixels, height, stride, bpp, mode) {
  const rowLen = 1 + stride;
  const out = Buffer.allocUnsafe(height * rowLen);
  const candidate = mode === 'adaptive' ? Buffer.allocUnsafe(rowLen) : null;

  for (let y = 0; y < height; y++) {
    const dest = out.subarray(y * rowLen, (y + 1) * rowLen);
    if (mode !== 'adaptive') {
      filterRow(pixels, y, stride, bpp, mode, dest);
    } else {
      let bestScore = Infinity;
      let bestFilter = 0;
      for (let f = 0; f <= 4; f++) {
        filterRow(pixels, y, stride, bpp, f, candidate);
        let score = 0;
        for (let i = 1; i < rowLen; i++) {
          const v = candidate[i];
          score += v < 128 ? v : 256 - v;
        }
        if (score < bestScore) {
          bestScore = score;
          bestFilter = f;
        }
      }
      filterRow(pixels, y, stride, bpp, bestFilter, dest);
    }
  }

  return zlib.deflateSync(out, { level: 9 });
}

/**
 * Losslessly optimizes an 8-bit non-interlaced PNG buffer by stripping non-essential
 * ancillary chunks and selecting the smallest zlib-9 filtered IDAT stream.
 * Re-decodes the output to guarantee bit-exact pixel equality before returning.
 */
export function optimizePngBuffer(buf) {
  const originalBytes = buf.length;
  const chunks = parsePngChunks(buf);
  const decoded = decodeRawPixels(chunks);

  if (!decoded.supported) {
    return { buffer: buf, changed: false, originalBytes, optimizedBytes: originalBytes };
  }

  const strategies = [0, 1, 2, 3, 4, 'adaptive'];
  let bestIdat = null;
  for (const mode of strategies) {
    const compressed = encodeFiltered(decoded.pixels, decoded.height, decoded.stride, decoded.bpp, mode);
    if (!bestIdat || compressed.length < bestIdat.length) {
      bestIdat = compressed;
    }
  }

  const outChunks = [PNG_SIG, makeChunk('IHDR', decoded.ihdr)];
  for (const c of chunks) {
    if (c.type === 'PLTE' || c.type === 'tRNS') {
      outChunks.push(makeChunk(c.type, c.data));
    }
  }
  outChunks.push(makeChunk('IDAT', bestIdat));
  outChunks.push(makeChunk('IEND', Buffer.alloc(0)));

  const candidate = Buffer.concat(outChunks);
  if (candidate.length >= originalBytes) {
    return { buffer: buf, changed: false, originalBytes, optimizedBytes: originalBytes };
  }

  // Lossless verification: re-decode and verify exact pixel equality
  const verified = decodeRawPixels(parsePngChunks(candidate));
  if (!verified.supported || Buffer.compare(decoded.pixels, verified.pixels) !== 0) {
    throw new Error('Lossless verification failed after PNG optimization');
  }

  return {
    buffer: candidate,
    changed: true,
    originalBytes,
    optimizedBytes: candidate.length,
  };
}

function collectPngFiles(dir, out = []) {
  if (!fs.existsSync(dir)) return out;
  for (const entry of fs.readdirSync(dir, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
    const full = path.join(dir, entry.name);
    if (entry.isDirectory()) {
      collectPngFiles(full, out);
    } else if (entry.isFile() && entry.name.toLowerCase().endsWith('.png')) {
      out.push(full);
    }
  }
  return out;
}

/**
 * Optimizes all PNG files under `<gameDir>/assets/`.
 * Unless `opts.dryRun` is true, writes back only files that strictly shrink.
 */
export function optimizeGameAssets(gameDir, opts = {}) {
  const absDir = path.resolve(gameDir);
  const assetsDir = path.join(absDir, 'assets');
  const files = collectPngFiles(assetsDir);

  let filesOptimized = 0;
  let originalBytes = 0;
  let optimizedBytes = 0;
  const details = [];

  for (const filePath of files) {
    const buf = fs.readFileSync(filePath);
    const res = optimizePngBuffer(buf);
    originalBytes += res.originalBytes;
    optimizedBytes += res.optimizedBytes;
    if (res.changed) {
      filesOptimized++;
      if (!opts.dryRun) {
        fs.writeFileSync(filePath, res.buffer);
      }
      details.push({
        file: path.relative(absDir, filePath).replace(/\\/g, '/'),
        originalBytes: res.originalBytes,
        optimizedBytes: res.optimizedBytes,
        bytesSaved: res.originalBytes - res.optimizedBytes,
      });
    }
  }

  return {
    gameDir: absDir,
    dryRun: Boolean(opts.dryRun),
    filesScanned: files.length,
    filesOptimized,
    originalBytes,
    optimizedBytes,
    bytesSaved: originalBytes - optimizedBytes,
    details,
  };
}
