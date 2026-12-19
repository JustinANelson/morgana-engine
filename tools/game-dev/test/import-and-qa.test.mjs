import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { decodePngRgba } from '../atlas-pack.mjs';
import { encodeRgbaPng } from '../illustrate.mjs';
import { importSheet } from '../import-sheet.mjs';
import { buildQaGallery } from '../qa-gallery.mjs';

test('importSheet converts 3x4 RPG Maker and 64x64 LPC sheets to 23x4 hero layout', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-import-test-'));
  try {
    // 3x4 character sheet (32x48 cells -> 96x192)
    const rmRgba = new Uint8Array(96 * 192 * 4);
    rmRgba.fill(200);
    const rmIn = path.join(tmp, 'rm.png');
    fs.writeFileSync(rmIn, encodeRgbaPng(96, 192, rmRgba));
    const rmOut = path.join(tmp, 'hero_rm.png');
    const r1 = importSheet(rmIn, rmOut, { format: 'rpgmaker-char' });
    assert.equal(r1.skipped, false);
    assert.equal(r1.width, 32 * 23);
    assert.equal(r1.height, 48 * 4);
    assert.equal(r1.uiHeight, 48);
    assert.equal(decodePngRgba(fs.readFileSync(rmOut)).width, 32 * 23);

    // LPC sheet (64x64 cells -> 256x256 minimum)
    const lpcRgba = new Uint8Array(256 * 256 * 4);
    lpcRgba.fill(180);
    const lpcIn = path.join(tmp, 'lpc.png');
    fs.writeFileSync(lpcIn, encodeRgbaPng(256, 256, lpcRgba));
    const lpcOut = path.join(tmp, 'hero_lpc.png');
    const r2 = importSheet(lpcIn, lpcOut, { format: 'lpc' });
    assert.equal(r2.width, 64 * 23);
    assert.equal(r2.height, 64 * 4);

    // No-overwrite guard
    const skip = importSheet(rmIn, rmOut, { format: 'rpgmaker-char' });
    assert.equal(skip.skipped, true);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('qa-gallery builds interactive HTML for a game folder', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-qa-test-'));
  try {
    const outHtml = path.join(tmp, 'qa.html');
    const res = buildQaGallery('games/white-river', outHtml);
    const html = fs.readFileSync(res.outPath, 'utf8');
    assert.ok(html.includes('Paperdoll v2 Combinator'));
    assert.ok(html.includes('QA Gallery'));
    assert.ok(res.counts.maps > 0);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
