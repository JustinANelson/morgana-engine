import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import zlib from 'node:zlib';

import { extractEngineLuaApi, generateLuaTypes, lintLuaScript } from '../lua-tools.mjs';
import { optimizePngBuffer } from '../png-optimize.mjs';
import { inspectPngBuffer } from '../assets.mjs';
import { SFX_PRESETS, generateSfxFromSpec, synthesizeWav } from '../sfx-gen.mjs';

function makeTempDir(prefix) {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}

function makeTestPng(width, height, rgbaPixels, extraChunks = []) {
  const sig = Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]);
  const crcTable = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    crcTable[n] = c >>> 0;
  }
  const crc32 = (buf) => {
    let c = 0xffffffff;
    for (let i = 0; i < buf.length; i++) c = crcTable[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
  };
  const chunk = (type, data) => {
    const t = Buffer.from(type, 'ascii');
    const len = Buffer.allocUnsafe(4);
    len.writeUInt32BE(data.length, 0);
    const body = Buffer.concat([t, data]);
    const crc = Buffer.allocUnsafe(4);
    crc.writeUInt32BE(crc32(body), 0);
    return Buffer.concat([len, body, crc]);
  };

  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(width, 0);
  ihdr.writeUInt32BE(height, 4);
  ihdr[8] = 8; // bit depth
  ihdr[9] = 6; // RGBA

  const stride = width * 4;
  const raw = Buffer.alloc(height * (1 + stride));
  for (let y = 0; y < height; y++) {
    raw[y * (1 + stride)] = 0; // filter None
    rgbaPixels.copy(raw, y * (1 + stride) + 1, y * stride, (y + 1) * stride);
  }
  // Use level 0 (uncompressed deflate) so optimization can shrink it
  const idat = zlib.deflateSync(raw, { level: 0 });
  const parts = [sig, chunk('IHDR', ihdr), ...extraChunks.map((c) => chunk(c.type, c.data)), chunk('IDAT', idat), chunk('IEND', Buffer.alloc(0))];
  return Buffer.concat(parts);
}

test('lua-tools: extracts engine Lua API, generates LuaLS stubs, and lints scripts', () => {
  const api = extractEngineLuaApi();
  assert.equal(api.source, 'engine-sources');
  assert.ok(api.registerHooks.includes('command'));
  assert.ok(api.registerHooks.includes('tick'));
  assert.ok(api.registerHooks.includes('npc_talk'));
  assert.ok(api.worldMembers.includes('get_player'));
  assert.ok(api.worldMembers.includes('broadcast'));
  assert.ok(api.worldMembers.includes('water_soil'));

  const tmp = makeTempDir('morgana-lua-');
  try {
    const gen = generateLuaTypes(tmp, { write: true, api });
    assert.ok(fs.existsSync(gen.typesPath));
    assert.ok(fs.existsSync(gen.luarcPath));
    const meta = fs.readFileSync(gen.typesPath, 'utf8');
    assert.match(meta, /---@meta/);
    assert.match(meta, /---@class MorganaWorld/);
    assert.match(meta, /---@field water_soil fun/);

    const badScript = `
      -- comment with os.execute("ignored") and world.nope()
      local s = "require('ignored')"
      os.execute("rm -rf /")
      local r = math.random(1, 10)
      world.nope()
      register.fake_hook(function() end)
    `;
    const lint = lintLuaScript('bad.lua', badScript, api);
    assert.equal(lint.errors.length, 2);
    assert.ok(lint.errors.some((e) => e.includes('"os"')));
    assert.ok(lint.errors.some((e) => e.includes('math.random')));
    assert.equal(lint.warnings.length, 2);
    assert.ok(lint.warnings.some((w) => w.includes('world.nope')));
    assert.ok(lint.warnings.some((w) => w.includes('register.fake_hook')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('png-optimize: shrinks PNG with tEXt + uncompressed IDAT while preserving exact pixels', () => {
  const w = 16;
  const h = 16;
  const pixels = Buffer.alloc(w * h * 4);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const idx = (y * w + x) * 4;
      pixels[idx] = x * 16;
      pixels[idx + 1] = y * 16;
      pixels[idx + 2] = 128;
      pixels[idx + 3] = y < 8 ? 255 : 0;
    }
  }
  const bloated = makeTestPng(w, h, pixels, [
    { type: 'tEXt', data: Buffer.from('Software\0TestBloat' + 'x'.repeat(200), 'ascii') },
  ]);

  const res = optimizePngBuffer(bloated);
  assert.equal(res.changed, true);
  assert.ok(res.optimizedBytes < res.originalBytes);

  const infoBefore = inspectPngBuffer(bloated);
  const infoAfter = inspectPngBuffer(res.buffer);
  assert.equal(infoAfter.width, infoBefore.width);
  assert.equal(infoAfter.height, infoBefore.height);
  assert.deepEqual(infoAfter.alphaRows, infoBefore.alphaRows);
});

test('sfx-gen: deterministic WAV synthesis and no-overwrite spec generation', () => {
  assert.ok(SFX_PRESETS.hoe);
  assert.ok(SFX_PRESETS.coin);

  const wav1 = synthesizeWav({ preset: 'hoe', seed: 42 });
  const wav2 = synthesizeWav({ preset: 'hoe', seed: 42 });
  assert.equal(wav1.subarray(0, 4).toString('ascii'), 'RIFF');
  assert.equal(wav1.subarray(8, 12).toString('ascii'), 'WAVE');
  assert.equal(Buffer.compare(wav1, wav2), 0);

  const tmp = makeTempDir('morgana-sfx-');
  try {
    const specPath = path.join(tmp, 'sfx.json');
    const outDir = path.join(tmp, 'out');
    fs.writeFileSync(specPath, JSON.stringify({
      sounds: {
        click: { preset: 'ui_click' },
      },
    }), 'utf8');

    const first = generateSfxFromSpec(specPath, outDir);
    assert.equal(first.generated.length, 1);
    assert.equal(first.skipped.length, 0);

    // Hand-edit sentinel should be preserved unless force=true
    const clickPath = path.join(outDir, 'click.wav');
    fs.writeFileSync(clickPath, Buffer.from('CUSTOM'));
    const second = generateSfxFromSpec(specPath, outDir);
    assert.equal(second.generated.length, 0);
    assert.equal(second.skipped.length, 1);
    assert.equal(fs.readFileSync(clickPath, 'utf8'), 'CUSTOM');

    const forced = generateSfxFromSpec(specPath, outDir, { force: true });
    assert.equal(forced.generated.length, 1);
    assert.equal(fs.readFileSync(clickPath).subarray(0, 4).toString('ascii'), 'RIFF');
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
