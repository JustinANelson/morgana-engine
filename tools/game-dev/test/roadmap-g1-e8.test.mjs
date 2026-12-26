import test from 'node:test';
import assert from 'node:assert/strict';
import { renderView } from '../render-view.mjs';
import { runEventScenario } from '../scenario-test.mjs';
import { handleUnifiedMcp } from '../mcp.mjs';

test('renderView dry-run builds exact headless client-cpp command', () => {
  const res = renderView({
    gameDir: 'games/morgana-scrimmage',
    mapId: 2,
    outPath: 'build/view.png',
    weather: 'rain',
    timePermille: 750,
    cameraX: 12,
    cameraY: 14,
    tilt: 0.4,
    frames: 4,
    dryRun: true,
  });
  assert.equal(res.dryRun, true);
  assert.ok(res.args.includes('--headless'));
  assert.ok(res.args.includes('--weather') && res.args.includes('RAIN'));
  assert.ok(res.args.includes('--time-permille') && res.args.includes('750'));
  assert.ok(res.args.includes('--tilt') && res.args.includes('0.4'));
});

test('runEventScenario wraps in snapshot/restore and asserts state and event_trace', async () => {
  const calls = [];
  const api = {
    get: async (r) => {
      calls.push(['GET', r]);
      if (r === '/api/world/state') return { flags: { bridge: true } };
      if (r.startsWith('/api/events/trace')) return [{ eventId: 10, trigger: 'REGION_ENTER', pageChosen: 0 }];
      if (r.startsWith('/api/inspect/player')) return { name: 'Hero', mapId: 1, x: 4, y: 4, variables: { score: 5 }, quests: {} };
      return {};
    },
    post: async (r, b) => { calls.push(['POST', r, b]); return { ok: true }; },
    put: async (r, b) => { calls.push(['PUT', r, b]); return { ok: true }; },
  };
  const ok = await runEventScenario({
    name: 'Bridge event',
    given: { flags: { bridge: true } },
    steps: [{ advanceTicks: 20 }],
    expect: {
      flags: { bridge: true },
      player: { name: 'Hero', mapId: 1, x: 4, y: 4, variables: { score: 5 } },
      eventTraceContains: [{ eventId: 10, trigger: 'REGION_ENTER', pageChosen: 0 }],
    },
  }, api);
  assert.equal(ok.ok, true);
  assert.equal(calls[0][1], '/api/sim/snapshot');
  assert.equal(calls.at(-1)[1], '/api/sim/restore');

  const fail = await runEventScenario({
    name: 'Failing flag',
    expect: { flags: { bridge: false } },
  }, api);
  assert.equal(fail.ok, false);
  assert.ok(fail.failures.some((f) => f.includes('bridge')));
});

test('unified MCP exposes render_view, run_scenario, and event_trace', async () => {
  const list = await handleUnifiedMcp({ id: 1, method: 'tools/list' });
  const names = new Set(list.result.tools.map((t) => t.name));
  assert.ok(names.has('render_view'));
  assert.ok(names.has('run_scenario'));
  assert.ok(names.has('event_trace'));
});
