import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { runWatchPass } from '../watch.mjs';
import { auditEconomy } from '../economy.mjs';
import { inspectGameAssets } from '../assets.mjs';
import { analyzeDependencies, buildWorldMapHtml, formatMermaidGraph } from '../dep-graph.mjs';
import { checkI18nLocale, extractI18nStrings, writeI18nOutput } from '../i18n.mjs';
import { findOrphanAssets, findReferences } from '../refs.mjs';
import { simulateBalanceCurves } from '../balance-sim.mjs';
import { decompileDialogue, parseDialogue } from '../dlg-compile.mjs';
import { createGame } from '../create.mjs';

function makeTempDir(prefix) {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}


test('economy: flags shop buy<=sell arbitrage and unobtainable items', () => {
  const tmp = makeTempDir('morgana-econ-');
  try {
    const { gameDir } = createGame({ name: 'Econ Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    fs.writeFileSync(path.join(gameDir, 'data/items/item_099.json'), JSON.stringify({
      id: 99, name: 'Gem', price: 100, sellPrice: 80, schemaVersion: 2,
    }));
    fs.mkdirSync(path.join(gameDir, 'data/shops'), { recursive: true });
    fs.writeFileSync(path.join(gameDir, 'data/shops/shop_099.json'), JSON.stringify({
      id: 99, name: 'Broken Shop', items: [{ itemId: 99, price: 50 }], schemaVersion: 2,
    }));
    const res = auditEconomy(gameDir);
    assert.equal(res.ok, false);
    assert.ok(res.stats.arbitrageCount >= 1);
    assert.ok(res.errors.some((e) => e.includes('arbitrage loop')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('economy: uses ShopDefinition buyRatePercent/sellRatePercent/priceOverride and counts event/crop items as obtainable', () => {
  const tmp = makeTempDir('morgana-econ-rates-');
  try {
    const { gameDir } = createGame({ name: 'Econ Rates', genre: 'farming', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    fs.writeFileSync(path.join(gameDir, 'data/items/item_050.json'), JSON.stringify({
      id: 50, name: 'Gold Bar', price: 100, schemaVersion: 2,
    }));
    fs.writeFileSync(path.join(gameDir, 'data/items/item_051.json'), JSON.stringify({
      id: 51, name: 'Gift Medal', price: 10, schemaVersion: 2,
    }));
    fs.mkdirSync(path.join(gameDir, 'data/shops'), { recursive: true });
    fs.writeFileSync(path.join(gameDir, 'data/shops/shop_001.json'), JSON.stringify({
      id: 1, name: 'Skewed Shop', buyRatePercent: 50, sellRatePercent: 80, entries: [{ itemId: 50, amount: 1 }], schemaVersion: 2,
    }));
    fs.mkdirSync(path.join(gameDir, 'data/events'), { recursive: true });
    fs.writeFileSync(path.join(gameDir, 'data/events/event_010.json'), JSON.stringify({
      id: 10, name: 'Reward', mapId: 1, tileX: 1, tileY: 1,
      pages: [{ pageIndex: 0, commands: [{ _type: 'give_item', itemId: 51, amount: 1 }] }],
      schemaVersion: 2,
    }));
    const res = auditEconomy(gameDir);
    assert.equal(res.ok, false);
    assert.ok(res.errors.some((e) => e.includes('Gold Bar') && e.includes('buy=50 <= sell=80')));
    assert.ok(!res.warnings.some((w) => w.includes('Gift Medal')));
    assert.ok(!res.warnings.some((w) => w.includes('Fresh Turnip')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('watch: runWatchPass compiles dialogue and runs check', async () => {
  const tmp = makeTempDir('morgana-watch-');
  try {
    const { gameDir } = createGame({ name: 'Watch Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    const dlgDir = path.join(tmp, 'dlgs');
    fs.mkdirSync(dlgDir, { recursive: true });
    fs.writeFileSync(path.join(dlgDir, 'hello.dlg'), '@id 10\n@name Hello\nGreetings!\n');
    const res = await runWatchPass(gameDir, { dialoguesDir: dlgDir });
    assert.equal(res.compiled.dialogues.length, 1);
    assert.equal(res.check.ok, true);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('assets: generates interactive sprite workbench HTML with animation controls', () => {
  const tmp = makeTempDir('morgana-wb-');
  try {
    const { gameDir } = createGame({ name: 'WB Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    const sheetOut = path.join(tmp, 'sheet.html');
    const res = inspectGameAssets(gameDir, { sheet: sheetOut });
    assert.ok(fs.existsSync(res.sheetPath));
    const html = fs.readFileSync(res.sheetPath, 'utf8');
    assert.match(html, /Sprite &amp; Asset Workbench/);
    assert.match(html, /anim-canvas/);
    assert.match(html, /uiHeights Overlay/);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('dep-graph & world-map: tracks writers/readers and builds SVG world map', () => {
  const tmp = makeTempDir('morgana-dep-');
  try {
    const { gameDir } = createGame({ name: 'Graph Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    fs.writeFileSync(path.join(gameDir, 'scripts/test.lua'), `
      world.set_world_text("bridge:open", "1")
      local x = world.get_world_text("bridge:open")
      local y = world.get_world_text("missing:key")
    `);
    const dep = analyzeDependencies(gameDir);
    assert.equal(dep.ok, true);
    assert.ok(dep.orphanedReaders.some((k) => k.key === 'missing:key'));
    const mmd = formatMermaidGraph(dep);
    assert.match(mmd, /flowchart LR/);

    const mapHtml = path.join(tmp, 'world.html');
    const wm = buildWorldMapHtml(gameDir, mapHtml);
    assert.ok(wm.mapCount >= 1);
    assert.match(fs.readFileSync(mapHtml, 'utf8'), /<svg/);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('i18n: extract/check strings', () => {
  const tmp = makeTempDir('morgana-misc-');
  try {
    const { gameDir } = createGame({ name: 'I18n Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    const strings = extractI18nStrings(gameDir);
    assert.equal(strings['game.name'], 'I18n Test');
    const outJson = path.join(tmp, 'en.json');
    writeI18nOutput(strings, outJson);
    const chkOk = checkI18nLocale(gameDir, outJson);
    assert.equal(chkOk.ok, true);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('refs, balance-sim & dialogue-decompile', () => {
  const tmp = makeTempDir('morgana-top5-');
  try {
    const { gameDir } = createGame({ name: 'Top5 Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    const sim = simulateBalanceCurves(gameDir, { maxLevel: 5 });
    assert.equal(sim.levels.length, 5);
    assert.ok(sim.levels[4].xpRequired > sim.levels[0].xpRequired);

    const refs = findReferences(gameDir, 'item', 1);
    assert.ok(Array.isArray(refs.refs));
    const orphans = findOrphanAssets(gameDir);
    assert.ok(Array.isArray(orphans.orphans));

    const origDlg = '@id 7\n@name Test\nHello there!\n* Ok\n  !give_xp 25\n';
    const ev = parseDialogue(origDlg, 'test.dlg');
    const dec = decompileDialogue(ev);
    assert.match(dec, /@id 7/);
    assert.match(dec, /!give_xp 25/);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
