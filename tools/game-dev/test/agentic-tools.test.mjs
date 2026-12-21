import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { patchMapFile } from '../patch-map.mjs';
import { applyContentBundle } from '../apply-bundle.mjs';
import { auditArt } from '../art-audit.mjs';
import { prepareSandbox } from '../sandbox.mjs';
import { handleUnifiedMcp } from '../mcp.mjs';

test('patchMapFile applies paint_region, carve_path, place_prop, place_npc, and bidirectional link_warp_pair', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-patch-'));
  try {
    const mkMap = (id) => ({
      id, name: `Map ${id}`, width: 6, height: 6,
      tiles: {
        palette: [{ tilesetId: 1, srcTileX: 0, srcTileY: 0 }],
        layers: { GROUND: Array.from({ length: 6 }, () => '1,1,1,1,1,1') },
        attributes: [{ _type: 'blocked' }],
        attributeRows: Array.from({ length: 6 }, () => '0,0,0,0,0,0'),
      },
      npcSpawns: [],
    });
    const m1 = path.join(tmp, 'map_001.json');
    const m2 = path.join(tmp, 'map_002.json');
    fs.writeFileSync(m1, JSON.stringify(mkMap(1)));
    fs.writeFileSync(m2, JSON.stringify(mkMap(2)));

    const res = patchMapFile(m1, [
      { op: 'paint_region', x: 1, y: 1, w: 2, h: 2, tilesetId: 1, srcX: 2, srcY: 0 },
      { op: 'carve_path', points: [[0, 3], [5, 3]], tilesetId: 1, srcX: 1, srcY: 0 },
      { op: 'place_prop', x: 3, y: 0, footprintW: 2, footprintH: 2, tilesetId: 2, srcX: 0, srcY: 0 },
      { op: 'place_npc', npcId: 7, x: 2, y: 2 },
      { op: 'link_warp_pair', targetMapPath: 'map_002.json', fromX: 5, fromY: 3, toX: 0, toY: 3 },
    ]);
    assert.equal(res.ok, true);
    assert.ok(res.modifiedTiles >= 10);
    assert.equal(res.targetMapsModified.length, 1);

    const out1 = JSON.parse(fs.readFileSync(m1, 'utf8'));
    const out2 = JSON.parse(fs.readFileSync(m2, 'utf8'));
    assert.equal(out1.npcSpawns.length, 1);
    assert.equal(out1.npcSpawns[0].npcId, 7);
    assert.ok(out1.tiles.attributes.some((a) => a._type === 'warp' && a.targetMapId === 2));
    assert.ok(out2.tiles.attributes.some((a) => a._type === 'warp' && a.targetMapId === 1));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('applyContentBundle allocates symbolic IDs, resolves refs, and rolls back on validation failure', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-bundle-'));
  try {
    fs.mkdirSync(path.join(tmp, 'data', 'items'), { recursive: true });
    fs.writeFileSync(path.join(tmp, 'game.json'), JSON.stringify({ id: 'test', name: 'Test' }));
    fs.writeFileSync(path.join(tmp, 'data', 'items', 'item_001.json'), JSON.stringify({ id: 1, name: 'Seed' }));

    const okRes = applyContentBundle(tmp, {
      items: { loaf: { name: 'Warm Loaf', type: 'CONSUMABLE' } },
      shops: { bakery: { name: 'Bakery', items: [{ itemId: '$item:loaf', price: 12 }] } },
    });
    assert.equal(okRes.ok, true);
    assert.equal(okRes.allocated['$item:loaf'], 2);
    const shopDoc = JSON.parse(fs.readFileSync(path.join(tmp, 'data', 'shops', 'shop_001.json'), 'utf8'));
    assert.equal(shopDoc.items[0].itemId, 2);

    // Trigger rollback via broken NPC reference
    const badRes = applyContentBundle(tmp, {
      npcs: { ghost: { name: 'Broken NPC', shopId: 9999 } },
    });
    assert.equal(badRes.ok, false);
    assert.equal(badRes.rolledBack, true);
    assert.equal(fs.existsSync(path.join(tmp, 'data', 'npcs', 'npc_001.json')), false);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('auditArt detects missing surface footstep audio and sandbox dry-run isolates copy', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-art-'));
  try {
    fs.mkdirSync(path.join(tmp, 'data', 'tilesets'), { recursive: true });
    fs.writeFileSync(path.join(tmp, 'game.json'), JSON.stringify({ id: 't', name: 'T' }));
    fs.writeFileSync(path.join(tmp, 'art-bible.json'), JSON.stringify({ tileSize: 32, palette: ['#4a7c59', '#f4ead5'] }));
    fs.writeFileSync(path.join(tmp, 'data', 'tilesets', 'tileset_001.json'), JSON.stringify({ properties: { '0,0': { tags: ['grass'] } } }));

    const audit = auditArt(tmp);
    assert.equal(audit.hasArtBible, true);
    assert.ok(audit.warnings.some((w) => w.code === 'MISSING_SURFACE_AUDIO' && w.tag === 'grass'));

    const sb = await prepareSandbox(tmp, { dryRun: true });
    assert.equal(sb.dryRun, true);
    assert.ok(sb.tcpPort > 0 && sb.wsPort > 0 && sb.adminPort > 0);
    assert.ok(fs.existsSync(sb.manifestPath));
    fs.rmSync(sb.tempRoot, { recursive: true, force: true });
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('unified morgana-dev MCP exposes both offline and live tools', async () => {
  const list = await handleUnifiedMcp({ id: 1, method: 'tools/list' });
  const names = new Set(list.result.tools.map((t) => t.name));
  assert.ok(names.has('patch_map'));
  assert.ok(names.has('apply_bundle'));
  assert.ok(names.has('art_audit'));
  assert.ok(names.has('fuzz_game'));
  assert.ok(names.has('create_snapshot'));
  assert.ok(names.has('bot_observe'));
});

test('bundles carry scenario tests, write an undo record, and roll back when a live test fails', async () => {
  const { undoContentBundle, applyBundleAndTest } = await import('../apply-bundle.mjs');
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-bundle-tests-'));
  try {
    fs.mkdirSync(path.join(tmp, 'data', 'items'), { recursive: true });
    fs.writeFileSync(path.join(tmp, 'game.json'), JSON.stringify({ id: 'test', name: 'Test' }));
    const bundle = {
      name: 'mill quest',
      items: { flour: { name: 'Flour' } },
      tests: { gets_flour: { given: { provision: { username: 'Bot', give: [{ itemId: '$item:flour' }] } }, steps: [] } },
    };
    const res = applyContentBundle(tmp, bundle);
    assert.equal(res.ok, true, JSON.stringify(res));
    assert.equal(res.tests.length, 1);
    const test = JSON.parse(fs.readFileSync(res.tests[0], 'utf8'));
    assert.equal(test.given.provision.give[0].itemId, res.allocated['$item:flour']);
    assert.ok(fs.existsSync(res.undoPath));
    assert.equal(undoContentBundle(res.undoPath).ok, true);
    assert.equal(fs.existsSync(path.join(tmp, 'data', 'items', 'item_001.json')), false);
    assert.equal(fs.existsSync(res.tests[0]), false);

    const reloads = [];
    const api = { post: async (r) => { reloads.push(r); return { ok: true }; } };
    const failing = await applyBundleAndTest(tmp, bundle, api, async (s) => ({ ok: false, name: s.name, failures: ['no flour'] }));
    assert.equal(failing.ok, false);
    assert.equal(failing.rolledBack, true);
    assert.deepEqual(reloads, ['/api/reload', '/api/reload']);
    assert.equal(fs.existsSync(path.join(tmp, 'data', 'items', 'item_001.json')), false);
    const passing = await applyBundleAndTest(tmp, bundle, api, async (s) => ({ ok: true, name: s.name, failures: [] }));
    assert.equal(passing.ok, true);
    assert.equal(passing.testResults.length, 1);
    assert.ok(fs.existsSync(path.join(tmp, 'data', 'items', 'item_001.json')));
    assert.equal(applyContentBundle(tmp, { widgets: {} }).ok, false);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
