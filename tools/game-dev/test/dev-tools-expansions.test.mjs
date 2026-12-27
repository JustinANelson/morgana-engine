import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';

import { runWatchPass } from '../watch.mjs';
import { auditEconomy } from '../economy.mjs';
import { inspectGameAssets } from '../assets.mjs';
import { startNetSim } from '../net-sim.mjs';
import { analyzeDependencies, buildWorldMapHtml, formatMermaidGraph } from '../dep-graph.mjs';
import { applyAutotileRules } from '../autotile.mjs';
import { importLdtkWorld } from '../ldtk-import.mjs';
import { checkI18nLocale, extractI18nStrings, writeI18nOutput } from '../i18n.mjs';
import { inspectSaveData } from '../save-inspect.mjs';
import { planMultiClientLaunches } from '../multi-client.mjs';
import { findOrphanAssets, findReferences } from '../refs.mjs';
import { simulateBalanceCurves } from '../balance-sim.mjs';
import { decompileDialogue, parseDialogue } from '../dlg-compile.mjs';
import { buildPatchManifest, diffPatchManifests } from '../patch-manifest.mjs';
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

test('net-sim: proxies TCP traffic with synthetic latency', async () => {
  const echoServer = net.createServer((sock) => sock.pipe(sock));
  await new Promise((res) => echoServer.listen(0, '127.0.0.1', res));
  const echoPort = echoServer.address().port;
  const proxy = await startNetSim({ listenPort: 0, targetPort: echoPort, latencyMs: 10, jitterMs: 0 });
  try {
    const echoed = await new Promise((resolve, reject) => {
      const client = net.connect({ host: '127.0.0.1', port: proxy.port }, () => {
        client.write('ping-morgana');
      });
      client.on('data', (chunk) => {
        client.destroy();
        resolve(chunk.toString('utf8'));
      });
      client.on('error', reject);
    });
    assert.equal(echoed, 'ping-morgana');
    assert.equal(proxy.stats.connections, 1);
    assert.ok(proxy.stats.bytesUp > 0);
  } finally {
    await proxy.close();
    await new Promise((res) => echoServer.close(res));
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

test('autotile: computes 4-bit neighbor bitmask and updates map tiles', () => {
  const tmp = makeTempDir('morgana-auto-');
  try {
    const mapPath = path.join(tmp, 'map.json');
    const rulesPath = path.join(tmp, 'rules.json');
    fs.writeFileSync(mapPath, JSON.stringify({
      id: 1, name: 'Test', width: 3, height: 3,
      tiles: {
        layers: [{
          tiles: [
            0, 1, 0,
            1, 1, 1,
            0, 1, 0,
          ],
        }],
      },
    }));
    fs.writeFileSync(rulesPath, JSON.stringify({
      rules: [{ name: 'path', matchTiles: [1], maskMap: { '15': 99 } }],
    }));
    const res = applyAutotileRules(mapPath, rulesPath, { write: true });
    assert.equal(res.changedTiles, 1);
    assert.equal(res.mapDoc.tiles.layers[0].tiles[4], 99);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('ldtk-import: converts LDtk levels to Morgana maps without overwriting', () => {
  const tmp = makeTempDir('morgana-ldtk-');
  try {
    const ldtkPath = path.join(tmp, 'world.ldtk');
    const outDir = path.join(tmp, 'maps');
    fs.writeFileSync(ldtkPath, JSON.stringify({
      defaultGridSize: 32,
      levels: [{
        identifier: 'Meadow',
        pxWid: 64,
        pxHei: 64,
        layerInstances: [{
          __identifier: 'Collisions',
          __gridSize: 32,
          intGridCsv: [1, 0, 0, 0],
          gridTiles: [{ px: [0, 0], t: 4 }],
          entityInstances: [{ __identifier: 'Npc', px: [32, 32], fieldInstances: [{ __identifier: 'npcId', __value: 2 }] }],
        }],
      }],
    }));
    const first = importLdtkWorld(ldtkPath, outDir, { firstId: 5 });
    assert.equal(first.imported.length, 1);
    const map5 = JSON.parse(fs.readFileSync(path.join(outDir, 'map_005.json'), 'utf8'));
    assert.equal(map5.id, 5);
    assert.equal(map5.width, 2);
    assert.equal(map5.npcSpawns[0].npcId, 2);
    assert.equal(map5.tiles.attributes[0]._type, 'blocked');

    const second = importLdtkWorld(ldtkPath, outDir, { firstId: 5 });
    assert.equal(second.skipped.length, 1);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('i18n & save-inspect: extract/check strings and diff saves', () => {
  const tmp = makeTempDir('morgana-misc-');
  try {
    const { gameDir } = createGame({ name: 'I18n Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    const strings = extractI18nStrings(gameDir);
    assert.equal(strings['game.name'], 'I18n Test');
    const outJson = path.join(tmp, 'en.json');
    writeI18nOutput(strings, outJson);
    const chkOk = checkI18nLocale(gameDir, outJson);
    assert.equal(chkOk.ok, true);

    const saveA = path.join(tmp, 'saveA');
    const saveB = path.join(tmp, 'saveB');
    fs.mkdirSync(path.join(saveA, 'accounts'), { recursive: true });
    fs.mkdirSync(path.join(saveB, 'accounts'), { recursive: true });
    fs.writeFileSync(path.join(saveA, 'accounts/a.json'), '{"v":1}');
    fs.writeFileSync(path.join(saveB, 'accounts/a.json'), '{"v":2}');
    const info = inspectSaveData(saveA, { diffDir: saveB });
    assert.equal(info.accounts, 1);
    assert.deepEqual(info.diff.changed, ['accounts/a.json']);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('multi-client, refs, balance-sim, dialogue-decompile & patch-manifest', () => {
  const plans = planMultiClientLaunches(2, { connect: '127.0.0.1:7102' });
  assert.equal(plans.length, 2);
  assert.equal(plans[1].username, 'CoopTester2');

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

    const dirA = path.join(tmp, 'a');
    const dirB = path.join(tmp, 'b');
    fs.mkdirSync(dirA, { recursive: true });
    fs.mkdirSync(dirB, { recursive: true });
    fs.writeFileSync(path.join(dirA, 'f1.txt'), 'one');
    fs.writeFileSync(path.join(dirB, 'f1.txt'), 'two');
    fs.writeFileSync(path.join(dirB, 'f2.txt'), 'added');
    const mA = buildPatchManifest(dirA);
    const mB = buildPatchManifest(dirB);
    const diff = diffPatchManifests(mA, mB);
    assert.deepEqual(diff.changed, ['f1.txt']);
    assert.deepEqual(diff.added, ['f2.txt']);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
