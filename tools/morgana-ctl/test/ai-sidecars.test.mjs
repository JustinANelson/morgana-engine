import test from 'node:test';
import assert from 'node:assert/strict';
import { DEFAULT_POLICY, runGmCycle, validateGmAction } from '../ai-gm.mjs';
import { buildDeterministicBark, refreshNpcBarks } from '../npc-dialogue-bridge.mjs';

test('ai-gm validates policy whitelists, enforces cooldowns/budgets, and executes safe actions', async () => {
  assert.equal(validateGmAction({ action: 'kick_player', args: { name: 'A' } }, DEFAULT_POLICY).allowed, false);
  assert.equal(validateGmAction({ action: 'set_world_flag', args: { id: 'secret', value: true } }, DEFAULT_POLICY).allowed, false);
  assert.equal(validateGmAction({ action: 'set_world_text', args: { key: 'bad.key', value: 'x' } }, DEFAULT_POLICY).allowed, false);
  assert.equal(validateGmAction({ action: 'set_weather', args: { mapId: 1, weather: 'RAIN' } }, DEFAULT_POLICY).allowed, true);

  const calls = [];
  const api = {
    get: async (r) => {
      if (r === '/api/world/state') return { season: 'Fall', dayOfSeason: 3, phase: 'dusk' };
      if (r === '/api/players') return [{ name: 'Alex' }];
      return {};
    },
    post: async (r, b) => { calls.push(['POST', r, b]); return { ok: true }; },
    put: async (r, b) => { calls.push(['PUT', r, b]); return { ok: true }; },
  };
  const history = [];
  const dry = await runGmCycle(api, { dryRun: true, history, nowMs: 100000 });
  assert.equal(dry.dryRun, true);
  assert.equal(calls.length, 0);

  const live = await runGmCycle(api, { dryRun: false, history, nowMs: 100000 });
  assert.equal(live.executed, true);
  assert.equal(live.action, 'broadcast');
  assert.equal(calls.length, 1);

  const cooled = await runGmCycle(api, { dryRun: false, history, nowMs: 110000 });
  assert.equal(cooled.executed, false);
  assert.match(cooled.reason, /Cooldown/);
});

test('npc-dialogue-bridge generates grounded barks and writes world_text keys', async () => {
  const writes = [];
  const api = {
    get: async () => ({ season: 'Winter', dayOfSeason: 5, phase: 'morning' }),
    post: async () => ({ ok: true }),
    put: async (r, b) => { writes.push([r, b]); return { ok: true }; },
  };
  const bark = buildDeterministicBark({ id: 2, name: 'Mira', role: 'baker' }, { season: 'Winter', dayOfSeason: 5, phase: 'morning' });
  assert.ok(bark.includes('Mira') && bark.includes('winter'));
  const res = await refreshNpcBarks(api, [{ id: 2, name: 'Mira', role: 'baker' }]);
  assert.equal(res.count, 1);
  assert.equal(writes[0][0], '/api/world/text');
  assert.equal(writes[0][1].key, 'npc.bark.2');
});
