import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { TOOLS, makeApi, resolveConfig, runTool, inputSchema } from '../tools.mjs';
import { handle } from '../mcp.mjs';
import { parseArgs } from '../cli.mjs';
import { resolveGameDir, runPlaytestScenario } from '../playtest.mjs';
import { resolveServerBin } from '../server-bin.mjs';

/** A fake admin API that records requests and answers from a table. */
function fakeApi(state = {}) {
  const calls = [];
  return {
    calls,
    get: async (r) => { calls.push(['GET', r]); if (r === '/api/accounts') return state.accounts || []; if (r.startsWith('/api/characters')) return state.characters || []; return {}; },
    post: async (r, b) => { calls.push(['POST', r, b]); if (r === '/api/tickets') return { ticket: 'dev_abc', username: b.username, expiresInSeconds: b.ttlSeconds }; return { ok: true, message: 'done ' + r }; },
    put: async (r, b) => { calls.push(['PUT', r, b]); return { ok: true, message: 'saved' }; },
  };
}

test('config comes from arguments, then the environment, then the data folder', () => {
  assert.equal(resolveConfig({ url: 'http://h:1/', token: 't' }, {}).url, 'http://h:1');
  assert.equal(resolveConfig({}, { MORGANA_ADMIN_TOKEN: 'envtok', MORGANA_ADMIN_URL: 'http://x:2' }).token, 'envtok');
  assert.equal(resolveConfig({}, {}).url, 'http://127.0.0.1:7003');
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ctl-'));
  fs.writeFileSync(path.join(dir, 'admin-token.txt'), 'filetoken\n');
  assert.equal(resolveConfig({ dataDir: dir }, {}).token, 'filetoken');
});

test('the api client sends the token, parses errors and explains a missing token or server', async () => {
  const seen = [];
  const ok = makeApi({ url: 'http://s', token: 'T' }, async (u, o) => { seen.push([u, o]); return { ok: true, text: async () => '{"a":1}' }; });
  assert.deepEqual(await ok.post('/api/x', { b: 2 }), { a: 1 });
  assert.equal(seen[0][1].headers.Authorization, 'Bearer T');
  assert.equal(seen[0][1].body, '{"b":2}');
  const refused = makeApi({ url: 'http://s', token: 'T' }, async () => ({ ok: false, status: 400, text: async () => '{"error":"nope"}' }));
  await assert.rejects(refused.get('/api/x'), /nope/);
  await assert.rejects(makeApi({ url: 'http://s' }, async () => ({})).get('/x'), /No admin token/);
  const down = makeApi({ url: 'http://s', token: 'T' }, async () => { throw Object.assign(new Error('x'), { cause: { code: 'ECONNREFUSED' } }); });
  await assert.rejects(down.get('/x'), /Cannot reach the admin API.*--agent/);
});

test('every tool has a description and a valid schema, and names are unique', () => {
  const names = new Set();
  for (const t of TOOLS) {
    assert.ok(t.description.length > 10, t.name);
    assert.ok(!names.has(t.name));
    names.add(t.name);
    assert.equal(inputSchema(t).type, 'object');
    for (const r of t.required) assert.ok(r in t.props, `${t.name} requires unknown ${r}`);
  }
});

test('arguments are validated before any request', async () => {
  const api = fakeApi();
  await assert.rejects(runTool('give_item', { name: 'A' }, api), /Missing required argument: itemId/);
  await assert.rejects(runTool('give_item', { name: 'A', itemId: '3' }, api), /must be an integer/);
  await assert.rejects(runTool('give_item', { name: 'A', itemId: 3, bogus: 1 }, api), /Unknown argument: bogus/);
  await assert.rejects(runTool('nope', {}, api), /Unknown tool/);
  assert.equal(api.calls.length, 0);
});

test('tools call the documented routes', async () => {
  const api = fakeApi();
  await runTool('create_account', { username: 'Bot' }, api);
  await runTool('create_character', { account: 'Bot', name: 'Hero', classId: 2 }, api);
  await runTool('warp_player', { name: 'Hero', mapId: 1, x: 2, y: 3 }, api);
  await runTool('put_content', { collection: 'items', id: 3, document: { id: 3, name: 'X' } }, api);
  await runTool('list_characters', { account: 'a b' }, api);
  assert.deepEqual(api.calls.map((c) => c[0] + ' ' + c[1]), [
    'POST /api/accounts', 'POST /api/characters', 'POST /api/players/warp', 'PUT /api/content/items/3', 'GET /api/characters?account=a%20b',
  ]);
  assert.equal(api.calls[3][2], '{"id":3,"name":"X"}');
});

test('provision_tester creates what is missing, once, and returns a login url', async () => {
  const fresh = fakeApi();
  const out = await runTool('provision_tester', { username: 'Bot', clientUrl: 'http://c/', connect: 'h:7002', tls: true }, fresh, {});
  assert.deepEqual(fresh.calls.map((c) => c[0] + ' ' + c[1]), [
    'GET /api/accounts', 'POST /api/accounts', 'GET /api/characters?account=Bot', 'POST /api/characters', 'POST /api/tickets',
  ]);
  assert.equal(out.loginUrl, 'http://c/?connect=h:7002&tls=1&ticket=dev_abc');
  assert.equal(out.steps.length, 2);
  const again = fakeApi({ accounts: [{ username: 'bot' }], characters: [{ name: 'Bot' }] });
  const second = await runTool('provision_tester', { username: 'Bot' }, again, {});
  assert.deepEqual(again.calls.map((c) => c[0] + ' ' + c[1]), ['GET /api/accounts', 'GET /api/characters?account=Bot', 'POST /api/tickets']);
  assert.equal(second.steps.length, 0);
  assert.equal(second.loginUrl, 'http://127.0.0.1:7002/?connect=127.0.0.1:7002&tls=0&ticket=dev_abc');
});

test('the MCP server speaks the protocol and reports tool failures as results', async () => {
  const impl = { api: fakeApi(), tools: TOOLS };
  const init = await handle({ id: 1, method: 'initialize', params: { protocolVersion: '2025-03-26' } }, impl);
  assert.equal(init.result.protocolVersion, '2025-03-26');
  assert.ok(init.result.capabilities.tools);
  assert.equal((await handle({ id: 2, method: 'initialize', params: { protocolVersion: '1999' } }, impl)).result.protocolVersion, '2025-06-18');
  assert.equal(await handle({ method: 'notifications/initialized' }, impl), null);
  const list = await handle({ id: 3, method: 'tools/list' }, impl);
  assert.equal(list.result.tools.length, TOOLS.length);
  assert.ok(list.result.tools.every((t) => t.inputSchema.type === 'object'));
  const good = await handle({ id: 4, method: 'tools/call', params: { name: 'status', arguments: {} } }, impl);
  assert.equal(good.result.isError, false);
  const bad = await handle({ id: 5, method: 'tools/call', params: { name: 'give_item', arguments: { name: 'x' } } }, impl);
  assert.equal(bad.result.isError, true);
  assert.match(bad.result.content[0].text, /itemId/);
  assert.equal((await handle({ id: 6, method: 'nope' }, impl)).error.code, -32601);
});

test('the CLI turns flags into typed arguments', () => {
  const tool = TOOLS.find((t) => t.name === 'give_item');
  const { args, conn } = parseArgs(tool, ['--name', 'Bolt', '--itemId', '3', '--amount', '5', '--url', 'http://u', '--data', 'd']);
  assert.deepEqual(args, { name: 'Bolt', itemId: 3, amount: 5 });
  assert.deepEqual(conn, { url: 'http://u', dataDir: 'd' });
  assert.throws(() => parseArgs(tool, ['stray']), /Unexpected argument/);
  const prov = TOOLS.find((t) => t.name === 'provision_tester');
  assert.equal(parseArgs(prov, ['--tls']).args.tls, true);
});

test('inspection tools call the documented inspect and errors routes', async () => {
  const api = fakeApi();
  await runTool('inspect_player', { name: 'Bolt' }, api);
  await runTool('inspect_map', { mapId: 3 }, api);
  await runTool('recent_errors', { limit: 20 }, api);
  await runTool('get_game_json', {}, api);
  await runTool('put_game_json', { document: { id: 'test' } }, api);
  assert.deepEqual(api.calls.map((c) => c[0] + ' ' + c[1]), [
    'GET /api/inspect/player?name=Bolt',
    'GET /api/inspect/map?mapId=3',
    'GET /api/errors?limit=20',
    'GET /api/game-json',
    'PUT /api/game-json',
  ]);
});

test('playtest runner executes steps and evaluates assertions', async () => {
  const api = {
    async get(p) {
      if (p.startsWith('/api/inspect/map')) return { mapId: 1, name: 'Town', width: 64, npcs: [{ id: 1 }] };
      if (p.startsWith('/api/errors')) return [];
      return {};
    },
    async post() { return { ok: true }; },
    async put() { return { ok: true }; },
  };
  const out = await runPlaytestScenario({
    name: 'Town sanity',
    steps: [
      { action: 'inspect_map', args: { mapId: 1 }, assert: { equals: { name: 'Town', width: 64 }, exists: ['npcs'], contains: 'Town' } },
      { action: 'recent_errors', args: { limit: 10 }, assert: { maxCount: 0 } },
    ],
  }, api);
  assert.equal(out.passed, 2);

  await assert.rejects(() => runPlaytestScenario({
    name: 'Failing assertion',
    steps: [{ action: 'inspect_map', args: { mapId: 1 }, assert: { equals: { width: 99 } } }],
  }, api), /expected width == 99/);
});

test('time-travel, world, weather, clock, snapshot, and lua eval tools call documented routes', async () => {
  const api = fakeApi();
  await runTool('world_state', {}, api);
  await runTool('set_world_flag', { id: 'bridge', value: true }, api);
  await runTool('world_text', { prefix: 'npc.' }, api);
  await runTool('set_world_text', { key: 'npc.bark.1', value: 'Hi!' }, api);
  await runTool('advance_ticks', { ticks: 20 }, api);
  await runTool('set_weather', { mapId: 1, weather: 'RAIN' }, api);
  await runTool('set_clock', { season: 'Fall', timeOfDayPermille: 500 }, api);
  await runTool('create_snapshot', { name: 'before_boss' }, api);
  await runTool('list_snapshots', {}, api);
  await runTool('restore_snapshot', { name: 'before_boss' }, api);
  await runTool('eval_lua', { code: 'return 1' }, api);
  await runTool('event_trace', { eventId: 3, limit: 10 }, api);
  assert.deepEqual(api.calls.map((c) => c[0] + ' ' + c[1]), [
    'GET /api/world/state',
    'POST /api/world/flag',
    'GET /api/world/text?prefix=npc.',
    'PUT /api/world/text',
    'POST /api/world/advance-ticks',
    'POST /api/world/weather',
    'POST /api/world/clock',
    'POST /api/sim/snapshot',
    'GET /api/sim/snapshots',
    'POST /api/sim/restore',
    'POST /api/lua/eval',
    'GET /api/events/trace?eventId=3&limit=10',
  ]);
  assert.equal(api.calls[10][2].dryRun, true);
});

test('playtest runner finds a game from the current folder, then the engine folder, and refuses a missing one', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-gamedir-'));
  try {
    const [repo, engine] = ['repo', 'engine'].map((n) => path.join(dir, n));
    for (const g of [path.join(repo, 'game'), path.join(engine, 'games', 'blank')]) {
      fs.mkdirSync(g, { recursive: true });
      fs.writeFileSync(path.join(g, 'game.json'), '{}');
    }
    assert.equal(resolveGameDir('game', engine, repo), path.join(repo, 'game'));
    assert.equal(resolveGameDir('games/blank', engine, repo), path.join(engine, 'games', 'blank'));
    assert.throws(() => resolveGameDir('game', engine, engine), /no game\.json for "game"/);
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('resolveServerBin prefers native morgana_server_app, honors mode and env override, and supports POSIX', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-srvbin-'));
  try {
    const touch = (rel) => {
      const p = path.join(dir, rel);
      fs.mkdirSync(path.dirname(p), { recursive: true });
      fs.writeFileSync(p, 'bin');
      return p;
    };

    assert.throws(() => resolveServerBin({ root: dir, mode: 'auto', env: {}, platform: 'win32' }), /No server binary found/);
    assert.throws(() => resolveServerBin({ root: dir, mode: 'bogus', env: {}, platform: 'win32' }), /Unknown --server mode/);

    const jvmWin = touch('server-app/build/install/server-app/bin/server-app.bat');
    assert.deepEqual(resolveServerBin({ root: dir, mode: 'auto', env: {}, platform: 'win32' }), {
      path: jvmWin, kind: 'jvm', isBatch: true,
    });
    assert.throws(() => resolveServerBin({ root: dir, mode: 'native', env: {}, platform: 'win32' }), /Native morgana_server_app not found/);

    const nativeWin = touch('build/cpp/engine-server/morgana_server_app.exe');
    assert.deepEqual(resolveServerBin({ root: dir, mode: 'auto', env: {}, platform: 'win32' }), {
      path: nativeWin, kind: 'native', isBatch: false,
    });
    assert.deepEqual(resolveServerBin({ root: dir, mode: 'jvm', env: {}, platform: 'win32' }), {
      path: jvmWin, kind: 'jvm', isBatch: true,
    });

    const custom = touch('custom/my-server.exe');
    assert.deepEqual(resolveServerBin({ root: dir, mode: 'auto', env: { MORGANA_SERVER_BIN: 'custom/my-server.exe' }, platform: 'win32' }), {
      path: custom, kind: 'custom', isBatch: false,
    });
    assert.throws(() => resolveServerBin({ root: dir, env: { MORGANA_SERVER_BIN: 'missing.exe' }, platform: 'win32' }), /MORGANA_SERVER_BIN/);

    const nativePosix = touch('build/cpp/engine-server/morgana_server_app');
    assert.deepEqual(resolveServerBin({ root: dir, mode: 'auto', env: {}, platform: 'linux' }), {
      path: nativePosix, kind: 'native', isBatch: false,
    });
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});
