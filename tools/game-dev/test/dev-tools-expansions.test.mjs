import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import zlib from 'node:zlib';

import { runWatchPass } from '../watch.mjs';
import { diffPngFiles } from '../img-diff.mjs';
import { auditEconomy } from '../economy.mjs';
import { inspectGameAssets } from '../assets.mjs';
import { startNetSim } from '../net-sim.mjs';
import { analyzeDependencies, buildWorldMapHtml, formatMermaidGraph } from '../dep-graph.mjs';
import { applyAutotileRules } from '../autotile.mjs';
import { importLdtkWorld } from '../ldtk-import.mjs';
import { checkI18nLocale, extractI18nStrings, writeI18nOutput } from '../i18n.mjs';
import { planAsepriteExports } from '../aseprite-sync.mjs';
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

function makeRgbaPng(width, height, rgba) {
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
  ihdr[8] = 8;
  ihdr[9] = 6;
  const stride = width * 4;
  const raw = Buffer.alloc(height * (1 + stride));
  for (let y = 0; y < height; y++) {
    raw[y * (1 + stride)] = 0;
    rgba.copy(raw, y * (1 + stride) + 1, y * stride, (y + 1) * stride);
  }
  const idat = zlib.deflateSync(raw);
  return Buffer.concat([sig, chunk('IHDR', ihdr), chunk('IDAT', idat), chunk('IEND', Buffer.alloc(0))]);
}

test('img-diff: detects identical and differing pixels and writes diff PNG', () => {
  const tmp = makeTempDir('morgana-diff-');
  try {
    const a = Buffer.alloc(4 * 4 * 4, 100);
    const b = Buffer.from(a);
    b[0] = 250; // 1 pixel differs
    const pA = path.join(tmp, 'a.png');
    const pB = path.join(tmp, 'b.png');
    const pOut = path.join(tmp, 'diff.png');
    fs.writeFileSync(pA, makeRgbaPng(4, 4, a));
    fs.writeFileSync(pB, makeRgbaPng(4, 4, b));

    const same = diffPngFiles(pA, pA);
    assert.equal(same.diffPixels, 0);
    assert.equal(same.mismatchPercent, 0);

    const diff = diffPngFiles(pA, pB, { out: pOut });
    assert.equal(diff.diffPixels, 1);
    assert.equal(diff.totalPixels, 16);
    assert.ok(fs.existsSync(pOut));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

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

test('i18n, aseprite-sync & save-inspect: extract/check strings, plan exports, and diff saves', () => {
  const tmp = makeTempDir('morgana-misc-');
  try {
    const { gameDir } = createGame({ name: 'I18n Test', genre: 'rpg', targetDir: path.join(tmp, 'g'), flat: true, agents: false });
    const strings = extractI18nStrings(gameDir);
    assert.equal(strings['game.name'], 'I18n Test');
    const outJson = path.join(tmp, 'en.json');
    writeI18nOutput(strings, outJson);
    const chkOk = checkI18nLocale(gameDir, outJson);
    assert.equal(chkOk.ok, true);

    const aseDir = path.join(tmp, 'ase');
    fs.mkdirSync(aseDir, { recursive: true });
    fs.writeFileSync(path.join(aseDir, '10.aseprite'), '');
    const jobs = planAsepriteExports(aseDir, gameDir, { sub: 'sprites' });
    assert.equal(jobs.length, 1);
    assert.ok(jobs[0].target.endsWith(path.join('assets', 'sprites', '10.png')));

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
