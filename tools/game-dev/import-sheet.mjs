import fs from 'node:fs';
import path from 'node:path';
import { decodePngRgba } from './atlas-pack.mjs';
import { encodeRgbaPng } from './illustrate.mjs';

function blitCell(dst, dstW, dstCol, dstRow, src, sx, sy, cellW, cellH) {
  const dx0 = dstCol * cellW;
  const dy0 = dstRow * cellH;
  for (let y = 0; y < cellH; y++) {
    const srcY = sy + y;
    const dstY = dy0 + y;
    if (srcY < 0 || srcY >= src.height || dstY < 0) continue;
    for (let x = 0; x < cellW; x++) {
      const srcX = sx + x;
      const dstX = dx0 + x;
      if (srcX < 0 || srcX >= src.width || dstX >= dstW) continue;
      const si = (srcY * src.width + srcX) * 4;
      const di = (dstY * dstW + dstX) * 4;
      dst[di] = src.rgba[si];
      dst[di + 1] = src.rgba[si + 1];
      dst[di + 2] = src.rgba[si + 2];
      dst[di + 3] = src.rgba[si + 3];
    }
  }
}

function computeUiHeight(rgba, width, height, cellW, cellH) {
  let maxSpan = 0;
  const rows = Math.floor(height / cellH);
  const cols = Math.floor(width / cellW);
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      let minY = cellH;
      let maxY = -1;
      for (let y = 0; y < cellH; y++) {
        for (let x = 0; x < cellW; x++) {
          const i = ((r * cellH + y) * width + (c * cellW + x)) * 4;
          if (rgba[i + 3] > 16) {
            if (y < minY) minY = y;
            if (y > maxY) maxY = y;
          }
        }
      }
      if (maxY >= minY) maxSpan = Math.max(maxSpan, maxY - minY + 1);
    }
  }
  return maxSpan;
}

/**
 * Converts a 3rd-party sprite/tileset sheet into Morgana's 23x4 hero layout or grid-aligned tileset.
 * Formats: `rpgmaker-char` (3x4 -> 23x4), `lpc` (64x64 Universal LPC -> 23x4), `tileset` (validate/crop).
 */
export function importSheet(inputPath, outPath, { format = 'rpgmaker-char', force = false, tileSize = 32 } = {}) {
  const absIn = path.resolve(inputPath);
  const absOut = path.resolve(outPath);
  if (fs.existsSync(absOut) && !force) {
    return { skipped: true, outPath: absOut, reason: 'already exists (pass --force to overwrite)' };
  }
  const src = decodePngRgba(fs.readFileSync(absIn));
  const fmt = String(format).toLowerCase();

  let outW = 0;
  let outH = 0;
  let outRgba = null;
  let cellW = tileSize;
  let cellH = tileSize;

  if (fmt === 'rpgmaker-char') {
    if (src.width % 3 !== 0 || src.height % 4 !== 0) {
      throw new Error(`rpgmaker-char expects dimensions divisible by 3x4, got ${src.width}x${src.height}`);
    }
    cellW = src.width / 3;
    cellH = src.height / 4;
    outW = cellW * 23;
    outH = cellH * 4;
    outRgba = new Uint8Array(outW * outH * 4);
    // Idle(2)=[1,1], Walk(4)=[0,1,2,1], Attack(4)/Cast(4)/Harvest(4)=[0,2,2,1], Jump(3)=[0,1,2], Hurt(2)=[1,0]
    const colMap = [1, 1, 0, 1, 2, 1, 0, 2, 2, 1, 0, 2, 2, 1, 0, 2, 2, 1, 0, 1, 2, 1, 0];
    for (let r = 0; r < 4; r++) {
      for (let c = 0; c < 23; c++) {
        blitCell(outRgba, outW, c, r, src, colMap[c] * cellW, r * cellH, cellW, cellH);
      }
    }
  } else if (fmt === 'lpc') {
    cellW = 64;
    cellH = 64;
    if (src.width < cellW * 4 || src.height < cellH * 4) {
      throw new Error(`lpc sheet too small (${src.width}x${src.height}); expected at least 256x256 (64x64 cells)`);
    }
    outW = cellW * 23;
    outH = cellH * 4;
    outRgba = new Uint8Array(outW * outH * 4);
    // Universal LPC rows: walk=8(N),9(W),10(S),11(E); slash=12..15; thrust=4..7; spell=0..3; hurt=20.
    // Morgana rows: 0=down(S), 1=left(W), 2=right(E), 3=up(N).
    const walkRows = [10, 9, 11, 8];
    const castRows = [2, 1, 3, 0];
    const slashRows = [14, 13, 15, 12];
    const hasRow = (r) => (r + 1) * cellH <= src.height;
    const hasCol = (c) => (c + 1) * cellW <= src.width;

    for (let dir = 0; dir < 4; dir++) {
      const wr = hasRow(walkRows[dir]) ? walkRows[dir] : Math.min(dir, Math.floor(src.height / cellH) - 1);
      const sr = hasRow(slashRows[dir]) ? slashRows[dir] : wr;
      const cr = hasRow(castRows[dir]) ? castRows[dir] : wr;
      // idle (0..1)
      blitCell(outRgba, outW, 0, dir, src, 0, wr * cellH, cellW, cellH);
      blitCell(outRgba, outW, 1, dir, src, hasCol(1) ? cellW : 0, wr * cellH, cellW, cellH);
      // walk (2..5)
      for (let i = 0; i < 4; i++) {
        const sc = hasCol(1 + i * 2) ? 1 + i * 2 : (i % Math.max(1, Math.floor(src.width / cellW)));
        blitCell(outRgba, outW, 2 + i, dir, src, sc * cellW, wr * cellH, cellW, cellH);
      }
      // attack (6..9)
      for (let i = 0; i < 4; i++) {
        const sc = hasCol(i + 1) ? i + 1 : 0;
        blitCell(outRgba, outW, 6 + i, dir, src, sc * cellW, sr * cellH, cellW, cellH);
      }
      // cast (10..13)
      for (let i = 0; i < 4; i++) {
        const sc = hasCol(i) ? i : 0;
        blitCell(outRgba, outW, 10 + i, dir, src, sc * cellW, cr * cellH, cellW, cellH);
      }
      // harvest (14..17) -> reuse cast/walk
      for (let i = 0; i < 4; i++) {
        const sc = hasCol(i) ? i : 0;
        blitCell(outRgba, outW, 14 + i, dir, src, sc * cellW, cr * cellH, cellW, cellH);
      }
      // jump (18..20)
      for (let i = 0; i < 3; i++) {
        const sc = hasCol(i) ? i : 0;
        blitCell(outRgba, outW, 18 + i, dir, src, sc * cellW, wr * cellH, cellW, cellH);
      }
      // hurt (21..22)
      const hr = hasRow(20) ? 20 : wr;
      blitCell(outRgba, outW, 21, dir, src, 0, hr * cellH, cellW, cellH);
      blitCell(outRgba, outW, 22, dir, src, hasCol(1) ? cellW : 0, hr * cellH, cellW, cellH);
    }
  } else if (fmt === 'tileset') {
    const ts = Math.max(8, Math.round(tileSize));
    outW = Math.floor(src.width / ts) * ts;
    outH = Math.floor(src.height / ts) * ts;
    if (outW <= 0 || outH <= 0) {
      throw new Error(`tileset ${src.width}x${src.height} is smaller than tile size ${ts}`);
    }
    outRgba = new Uint8Array(outW * outH * 4);
    for (let y = 0; y < outH; y++) {
      for (let x = 0; x < outW; x++) {
        const si = (y * src.width + x) * 4;
        const di = (y * outW + x) * 4;
        outRgba[di] = src.rgba[si];
        outRgba[di + 1] = src.rgba[si + 1];
        outRgba[di + 2] = src.rgba[si + 2];
        outRgba[di + 3] = src.rgba[si + 3];
      }
    }
  } else {
    throw new Error(`Unknown import format '${format}'. Expected: rpgmaker-char, lpc, tileset`);
  }

  const png = encodeRgbaPng(outW, outH, outRgba);
  fs.mkdirSync(path.dirname(absOut), { recursive: true });
  fs.writeFileSync(absOut, png);
  const uiHeight = fmt === 'tileset' ? 0 : computeUiHeight(outRgba, outW, outH, cellW, cellH);
  return { skipped: false, outPath: absOut, format: fmt, width: outW, height: outH, cellW, cellH, uiHeight };
}
