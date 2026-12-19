import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import {
  ILLUSTRATE_PRESETS,
  encodeRgbaPng,
  generateIllustration,
  generateIllustrationsFromSpec,
  generatePortraitSet,
} from '../illustrate.mjs';
import { decodePngRgba } from '../atlas-pack.mjs';

function pngDims(buf) {
  assert.deepEqual(
    Array.from(buf.subarray(0, 8)),
    [137, 80, 78, 71, 13, 10, 26, 10],
    'valid PNG signature',
  );
  return { width: buf.readUInt32BE(16), height: buf.readUInt32BE(20) };
}

test('procedural backend renders valid PNGs for all presets with exact dimensions', async () => {
  for (const [preset, spec] of Object.entries(ILLUSTRATE_PRESETS)) {
    const w = Math.min(128, spec.width);
    const h = Math.min(96, spec.height);
    const res = await generateIllustration({ preset, width: w, height: h, backend: 'procedural', seed: 7 });
    assert.equal(res.backend, 'procedural');
    assert.deepEqual(pngDims(res.png), { width: w, height: h });
  }
});

test('dry-run returns structured payloads for gemini and comfyui backends', async () => {
  const g = await generateIllustration({ preset: 'banner', backend: 'gemini', dryRun: true, apiKey: 'test-key' });
  assert.equal(g.backend, 'gemini');
  assert.equal(g.dryRun, true);
  assert.ok(g.request.url.includes('generateContent'));
  assert.ok(Array.isArray(g.request.body.contents));

  const c = await generateIllustration({ preset: 'splash', width: 512, height: 288, backend: 'comfyui', dryRun: true });
  assert.equal(c.backend, 'comfyui');
  assert.equal(c.dryRun, true);
  assert.equal(c.workflow['4'].class_type, 'EmptyLatentImage');
  assert.equal(c.workflow['4'].inputs.width, 512);
});

test('batch spec respects no-overwrite guard', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-illustrate-test-'));
  try {
    const specPath = path.join(tmp, 'manifest.json');
    fs.writeFileSync(specPath, JSON.stringify({
      backend: 'procedural',
      items: [
        { out: 'banner.png', preset: 'banner', width: 160, height: 48 },
        { out: 'mascot.png', preset: 'mascot', width: 64, height: 64 },
      ],
    }));
    const outDir = path.join(tmp, 'pics');
    const first = await generateIllustrationsFromSpec(specPath, outDir);
    assert.equal(first.generated.length, 2);
    assert.equal(first.skipped.length, 0);
    assert.deepEqual(pngDims(fs.readFileSync(path.join(outDir, 'banner.png'))), { width: 160, height: 48 });

    const second = await generateIllustrationsFromSpec(specPath, outDir);
    assert.equal(second.generated.length, 0);
    assert.equal(second.skipped.length, 2);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('post-processing removes bg, pixelizes, quantizes palette, and outlines', async () => {
  const res = await generateIllustration({
    preset: 'mascot',
    width: 64,
    height: 64,
    backend: 'procedural',
    removeBg: true,
    pixelize: '32x32',
    palette: ['#5A3820', '#E0B866', '#74A852', '#D89848'],
    outline: '#201814',
  });
  assert.deepEqual(pngDims(res.png), { width: 32, height: 32 });
  const dec = decodePngRgba(res.png);
  assert.equal(dec.rgba[3], 0, 'top-left corner should remain transparent');
});

test('styleRef attaches extra image part in gemini dry-run and portrait set generates all moods', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-portrait-test-'));
  try {
    const refPath = path.join(tmp, 'ref.png');
    fs.writeFileSync(refPath, encodeRgbaPng(4, 4, new Uint8Array(4 * 4 * 4)));
    const dry = await generateIllustration({ preset: 'banner', backend: 'gemini', styleRef: refPath, dryRun: true, apiKey: 'test' });
    assert.equal(dry.request.body.contents[0].parts.length, 2, 'styleRef should add inlineData part');

    const pRes = await generatePortraitSet({
      name: 'baker',
      outDir: tmp,
      backend: 'procedural',
      width: 64,
      height: 64,
    });
    assert.equal(pRes.generated.length, 5);
    for (const mood of ['neutral', 'happy', 'sad', 'surprised', 'blush']) {
      assert.deepEqual(pngDims(fs.readFileSync(path.join(tmp, `baker_${mood}.png`))), { width: 64, height: 64 });
    }
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
