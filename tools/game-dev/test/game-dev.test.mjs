import { test, describe } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

import { generateGameIndex } from '../index.mjs';
import { checkGame } from '../check.mjs';
import { createGame } from '../create.mjs';
import { validateGameEdit } from '../lib/validate-edit.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const REPO_ROOT = path.resolve(__dirname, '..', '..', '..');
const BLANK_GAME = path.join(REPO_ROOT, 'games', 'blank');

function makeTempGame() {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-gamedev-test-'));
  fs.mkdirSync(path.join(dir, 'data', 'items'), { recursive: true });
  fs.mkdirSync(path.join(dir, 'data', 'maps'), { recursive: true });
  fs.mkdirSync(path.join(dir, 'data', 'npcs'), { recursive: true });
  fs.mkdirSync(path.join(dir, 'scripts'), { recursive: true });
  fs.writeFileSync(
    path.join(dir, 'game.json'),
    JSON.stringify({
      id: 'test-game',
      name: 'Test Game',
      capabilities: ['message'],
      vitals: [{ id: 'hp', name: 'Health', short: 'HP', color: '#dc2626', max: '100', role: 'life' }],
      progression: {},
      combat: {},
    }, null, 2),
    'utf8'
  );
  fs.writeFileSync(
    path.join(dir, 'data', 'items', 'item_001.json'),
    JSON.stringify({ id: 1, name: 'Herb', type: 'CONSUMABLE', price: 10 }, null, 2),
    'utf8'
  );
  fs.writeFileSync(
    path.join(dir, 'data', 'maps', 'map_001.json'),
    JSON.stringify({ id: 1, name: 'Town', width: 20, height: 20, moral: 'SAFE_ZONE', npcSpawns: [] }, null, 2),
    'utf8'
  );
  fs.writeFileSync(
    path.join(dir, 'scripts', 'main.lua'),
    'register.tick(function(world)\n  -- ok\nend)\n',
    'utf8'
  );
  return dir;
}

describe('game-dev', () => {
  test('generateGameIndex produces Next Free IDs and entity tables for games/blank', () => {
    const md = generateGameIndex(BLANK_GAME);
    assert.ok(md.includes('# GAME_INDEX — Blank Game'));
    assert.ok(md.includes('## Next Free IDs'));
    assert.ok(md.includes('## Maps & Connectivity'));
    assert.ok(md.includes('## Lua Scripts'));
  });

  test('checkGame passes on games/blank with zero errors', () => {
    const res = checkGame(BLANK_GAME);
    assert.equal(res.ok, true, `Expected zero errors, got: ${JSON.stringify(res.errors)}`);
    assert.ok(res.stats.maps > 0);
    assert.ok(res.stats.items > 0);
  });

  test('checkGame catches mismatched ID, out-of-bounds spawn, and missing Lua capability', () => {
    const dir = makeTempGame();
    try {
      // Valid baseline
      assert.equal(checkGame(dir).ok, true);

      // Mismatched ID
      fs.writeFileSync(
        path.join(dir, 'data', 'items', 'item_002.json'),
        JSON.stringify({ id: 99, name: 'Broken' }),
        'utf8'
      );
      // Out-of-bounds NPC spawn + unknown npcId
      fs.writeFileSync(
        path.join(dir, 'data', 'maps', 'map_001.json'),
        JSON.stringify({
          id: 1,
          name: 'Town',
          width: 10,
          height: 10,
          npcSpawns: [{ npcId: 77, x: 25, y: 0 }],
        }),
        'utf8'
      );
      // Lua call needing "state" capability (not in game.json)
      fs.writeFileSync(
        path.join(dir, 'scripts', 'main.lua'),
        'world.place_object("soil", 1, 2, 2)\n',
        'utf8'
      );

      const res = checkGame(dir);
      assert.equal(res.ok, false);
      assert.ok(res.errors.some((e) => e.includes('does not match filename id')));
      assert.ok(res.errors.some((e) => e.includes('unknown npcId 77')));
      assert.ok(res.errors.some((e) => e.includes('out of bounds')));
      assert.ok(res.errors.some((e) => e.includes('requires capability "state"')));
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test('validateGameEdit gives instant feedback on JSON, ID mismatch, Lua capabilities, game.json, and .reload-status.json', () => {
    const dir = makeTempGame();
    try {
      // Valid item -> null
      assert.equal(validateGameEdit(path.join(dir, 'data', 'items', 'item_001.json')), null);

      // game.json -> restart notice
      const gjNotice = validateGameEdit(path.join(dir, 'game.json'));
      assert.ok(gjNotice?.includes('server restart'));

      // Mismatched item ID
      const badItem = path.join(dir, 'data', 'items', 'item_005.json');
      fs.writeFileSync(badItem, JSON.stringify({ id: 6, name: 'Bad' }), 'utf8');
      assert.ok(validateGameEdit(badItem)?.includes('does not match filename id (5)'));

      // Missing Lua capability
      const luaFile = path.join(dir, 'scripts', 'main.lua');
      fs.writeFileSync(luaFile, 'world.warp_player("p1", 1, 2, 3)\n', 'utf8');
      assert.ok(validateGameEdit(luaFile)?.includes('teleport'));

      // .reload-status.json rejected entry surfaced
      fs.writeFileSync(
        path.join(dir, '.reload-status.json'),
        JSON.stringify({ rejected: [{ file: 'data/items/item_001.json', errors: ['bad price'] }] }),
        'utf8'
      );
      assert.ok(validateGameEdit(path.join(dir, 'data', 'items', 'item_001.json'))?.includes('bad price'));
    } finally {
      fs.rmSync(dir, { recursive: true, force: true });
    }
  });

  test('createGame generates valid standalone and flat games for all presets and refuses overwrite', () => {
    const base = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-create-test-'));
    try {
      for (const genre of ['blank', 'rpg', 'roguelike', 'farming', 'roleplay']) {
        const target = path.join(base, `game-${genre}`);
        const res = createGame({
          name: `Test ${genre}`,
          genre,
          skin: genre === 'roguelike' ? 'terminal' : 'classic',
          targetDir: target,
        });
        assert.equal(res.check.ok, true, `${genre} check errors: ${JSON.stringify(res.check.errors)}`);
        assert.ok(fs.existsSync(path.join(target, 'game', 'game.json')));
        assert.ok(fs.existsSync(path.join(target, 'game', 'GAME_INDEX.md')));
        assert.ok(fs.existsSync(path.join(target, 'game', 'CHANGELOG.md')));
        assert.ok(fs.existsSync(path.join(target, 'play.ps1')));
        assert.ok(fs.existsSync(path.join(target, 'play.sh')));
        assert.ok(fs.existsSync(path.join(target, 'start-server-gui.bat')));
        assert.ok(fs.existsSync(path.join(target, 'start-server.bat')));
        const playPs1 = fs.readFileSync(path.join(target, 'play.ps1'), 'utf8');
        assert.ok(playPs1.includes('[switch]$Gui'));
        assert.ok(playPs1.includes('--gui'));
        assert.ok(playPs1.includes('morgana_server_app'));
        assert.ok(playPs1.includes('morgana_cli'));
        const playSh = fs.readFileSync(path.join(target, 'play.sh'), 'utf8');
        assert.ok(playSh.includes('morgana_server_app'));
        assert.ok(playSh.includes('morgana_cli'));
        const batGui = fs.readFileSync(path.join(target, 'start-server-gui.bat'), 'utf8');
        assert.ok(batGui.includes('-Action server -Gui'));
        const batHeadless = fs.readFileSync(path.join(target, 'start-server.bat'), 'utf8');
        assert.ok(batHeadless.includes('-Action server'));
        assert.ok(!batHeadless.includes('-Gui'));
        assert.ok(fs.existsSync(path.join(target, 'playtests', 'smoke.json')));
        assert.ok(fs.existsSync(path.join(target, 'docs', 'DESIGN.md')));
        assert.ok(fs.existsSync(path.join(target, 'AGENTS.md')));
        assert.ok(fs.existsSync(path.join(target, '.agents', 'hooks.json')));
        assert.ok(fs.existsSync(path.join(target, '.claude', 'settings.json')));
        assert.ok(fs.existsSync(path.join(target, '.mcp.json')));

        if (genre === 'roguelike') {
          const gj = JSON.parse(fs.readFileSync(path.join(target, 'game', 'game.json'), 'utf8'));
          assert.equal(gj.ui?.skin, 'terminal');
        }
        if (genre === 'farming') {
          const gj = JSON.parse(fs.readFileSync(path.join(target, 'game', 'game.json'), 'utf8'));
          assert.equal(gj.farming?.soilKind, 'soil');
          assert.equal(gj.farming?.crops?.[0]?.produceItemId, 5);
        }
      }

      // Mandate #9: refuse to overwrite existing game
      assert.throws(() => createGame({
        name: 'Test blank',
        genre: 'blank',
        targetDir: path.join(base, 'game-blank'),
      }), /Refusing to overwrite/);

      // Flat layout inside a games/ folder
      const flatTarget = path.join(base, 'flat-game');
      const flatRes = createGame({
        name: 'Flat Game',
        genre: 'blank',
        targetDir: flatTarget,
        flat: true,
        agents: false,
      });
      assert.equal(flatRes.check.ok, true);
      assert.ok(fs.existsSync(path.join(flatTarget, 'game.json')));
      assert.equal(fs.existsSync(path.join(flatTarget, 'AGENTS.md')), false);
    } finally {
      fs.rmSync(base, { recursive: true, force: true });
    }
  });
});
