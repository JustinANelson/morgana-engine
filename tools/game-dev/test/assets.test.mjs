import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import zlib from 'node:zlib';
import { inspectGameAssets, inspectPngBuffer, computeSpriteUiHeight } from '../assets.mjs';

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) {
    c ^= buf[i];
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
  }
  return (c ^ 0xffffffff) >>> 0;
}

function pngChunk(type, data) {
  const len = Buffer.alloc(4);
  len.writeUInt32BE(data.length, 0);
  const t = Buffer.from(type, 'ascii');
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(Buffer.concat([t, data])), 0);
  return Buffer.concat([len, t, data, crc]);
}

function makeRgbaPng(width, height, pixelFn) {
  const raw = Buffer.alloc(height * (1 + width * 4));
  for (let y = 0; y < height; y++) {
    const rowOff = y * (1 + width * 4);
    raw[rowOff] = 0;
    for (let x = 0; x < width; x++) {
      const [r, g, b, a] = pixelFn(x, y);
      const p = rowOff + 1 + x * 4;
      raw[p] = r; raw[p + 1] = g; raw[p + 2] = b; raw[p + 3] = a;
    }
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA
  const idat = zlib.deflateSync(raw);
  return Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    pngChunk('IHDR', ihdr),
    pngChunk('IDAT', idat),
    pngChunk('IEND', Buffer.alloc(0)),
  ]);
}

test('inspectPngBuffer decodes RGBA alpha rows and computes uiHeight', () => {
  const png = makeRgbaPng(64, 64, (_x, y) => (y >= 16 && y < 60 ? [255, 255, 255, 255] : [0, 0, 0, 0]));
  const info = inspectPngBuffer(png);
  assert.equal(info.width, 64);
  assert.equal(info.height, 64);
  assert.equal(computeSpriteUiHeight(info, 64), 44);
});

test('inspectGameAssets validates dimensions, writes uiHeights, and builds contact sheet', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-assets-'));
  try {
    fs.mkdirSync(path.join(tmp, 'assets', 'sprites'), { recursive: true });
    fs.mkdirSync(path.join(tmp, 'assets', 'tilesets'), { recursive: true });
    fs.writeFileSync(path.join(tmp, 'game.json'), JSON.stringify({
      id: 'asset_test',
      name: 'Asset Test',
      tileSize: 32,
      sprites: { cellWidth: 64, cellHeight: 64 },
    }), 'utf8');

    // Sprite 1: visible rows 20..63 -> uiHeight 44
    fs.writeFileSync(
      path.join(tmp, 'assets', 'sprites', '1.png'),
      makeRgbaPng(64, 64, (_x, y) => (y >= 20 ? [200, 100, 50, 255] : [0, 0, 0, 0]))
    );
    // Bad tileset: 33x32 (not divisible by 32)
    fs.writeFileSync(
      path.join(tmp, 'assets', 'tilesets', '1.png'),
      makeRgbaPng(33, 32, () => [100, 200, 100, 255])
    );

    const sheetOut = path.join(tmp, 'sheet.html');
    const res = inspectGameAssets(tmp, { writeUiHeights: true, sheet: sheetOut });
    assert.equal(res.count, 2);
    assert.equal(res.uiHeights[1], 44);
    assert.equal(res.wroteUiHeights, true);
    assert.equal(res.warnings.length, 1);
    assert.match(res.warnings[0], /not divisible by tileSize 32/);

    const updatedGame = JSON.parse(fs.readFileSync(path.join(tmp, 'game.json'), 'utf8'));
    assert.equal(updatedGame.sprites.uiHeights['1'], 44);
    assert.ok(fs.existsSync(sheetOut));
    const html = fs.readFileSync(sheetOut, 'utf8');
    assert.match(html, /Asset Test/);
    assert.match(html, /data:image\/png;base64,/);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
