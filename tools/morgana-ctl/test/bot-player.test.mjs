import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { AgentPlayer, findPath } from '../bot-player.mjs';
import { analyzeGameReachability } from '../fuzz-playtest.mjs';

test('findPath finds shortest deterministic path around obstacles and rejects blocked goals', () => {
  const grid = [
    [false, false, false, false],
    [false, true, true, false],
    [false, false, false, false],
  ];
  const pathOk = findPath(grid, { x: 0, y: 0 }, { x: 3, y: 2 });
  assert.ok(Array.isArray(pathOk));
  assert.equal(pathOk.length, 5);
  assert.equal(findPath(grid, { x: 0, y: 0 }, { x: 1, y: 1 }), null);
  assert.deepEqual(findPath(grid, { x: 0, y: 0 }, { x: 0, y: 0 }), []);
});

test('AgentPlayer.observe returns compact state with ASCII walkability grid', () => {
  const bot = new AgentPlayer({ wsUrl: 'ws://127.0.0.1:1/', name: 'Scout' });
  bot.self = { ...bot.self, mapId: 1, x: 1, y: 1, level: 2 };
  bot.mapInfo = {
    id: 1, width: 3, height: 3, name: 'Room',
    blocked: [
      [true, true, true],
      [true, false, false],
      [true, true, true],
    ],
  };
  bot.npcs.set('n1', { instanceId: 'n1', npcId: 5, name: 'Baker', tileX: 2, tileY: 1 });
  const obs = bot.observe({ radius: 1 });
  assert.deepEqual(obs.view, ['###', '#@.', '###']);
  assert.equal(obs.nearbyNpcs.length, 1);
  assert.equal(obs.nearbyNpcs[0].name, 'Baker');
});

test('analyzeGameReachability flags blocked warps, unreachable maps, unobtainable items, and missing labels', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-fuzz-'));
  try {
    for (const sub of ['maps', 'classes', 'items', 'quests', 'events', 'shops', 'recipes', 'npcs']) {
      fs.mkdirSync(path.join(dir, 'data', sub), { recursive: true });
    }
    fs.writeFileSync(path.join(dir, 'data', 'classes', 'class_001.json'), JSON.stringify({ id: 1, name: 'Hero', startMapId: 1 }));
    fs.writeFileSync(path.join(dir, 'data', 'maps', 'map_001.json'), JSON.stringify({
      id: 1, name: 'Start', width: 2, height: 2,
      tiles: { attributes: [{ _type: 'warp', targetMapId: 2, targetX: 0, targetY: 0 }], attributeRows: ['1,0', '0,0'] },
    }));
    fs.writeFileSync(path.join(dir, 'data', 'maps', 'map_002.json'), JSON.stringify({
      id: 2, name: 'BlockedTarget', width: 2, height: 2,
      tiles: { attributes: [{ _type: 'blocked' }], attributeRows: ['1,0', '0,0'] },
    }));
    fs.writeFileSync(path.join(dir, 'data', 'maps', 'map_003.json'), JSON.stringify({ id: 3, name: 'Island', width: 2, height: 2 }));
    fs.writeFileSync(path.join(dir, 'data', 'items', 'item_010.json'), JSON.stringify({ id: 10, name: 'Mythic Orb' }));
    fs.writeFileSync(path.join(dir, 'data', 'quests', 'quest_001.json'), JSON.stringify({ id: 1, name: 'Find Orb', objectives: [{ type: 'COLLECT', targetId: 10 }] }));
    fs.writeFileSync(path.join(dir, 'data', 'events', 'event_001.json'), JSON.stringify({ id: 1, pages: [{ commands: [{ _type: 'jump', label: 'missing' }] }] }));

    const res = analyzeGameReachability(dir);
    assert.equal(res.ok, false);
    assert.ok(res.errors.some((e) => e.code === 'WARP_INTO_BLOCKED'));
    assert.ok(res.errors.some((e) => e.code === 'EVENT_BROKEN_LABEL'));
    assert.ok(res.warnings.some((w) => w.code === 'MAP_UNREACHABLE' && w.mapId === 3));
    assert.ok(res.warnings.some((w) => w.code === 'QUEST_ITEM_UNOBTAINABLE' && w.itemId === 10));
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
