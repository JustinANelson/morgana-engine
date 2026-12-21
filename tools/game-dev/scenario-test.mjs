// Declarative event & quest scenario test runner (E8).
// Uses simulation snapshots for isolation, morgana-ctl/bot_* tools for steps, and event_trace + state assertions.
import { runTool } from '../morgana-ctl/tools.mjs';

const SNAPSHOT_NAME = '__scenario_base';

/**
 * Runs a declarative scenario JSON:
 *   { name, isolate?, given: { flags?, weather?, clock?, worldText?, provision? }, steps: [{ action, args } | { advanceTicks }], expect: { flags?, worldText?, player?, eventTraceContains? } }
 */
export async function runEventScenario(scenario, api, env = process.env) {
  const name = scenario?.name || 'scenario';
  const isolate = scenario?.isolate !== false;
  const failures = [];
  let snapCreated = false;

  try {
    if (isolate) {
      await runTool('create_snapshot', { name: SNAPSHOT_NAME }, api, env);
      snapCreated = true;
    }

    const given = scenario?.given || {};
    for (const [id, value] of Object.entries(given.flags || {})) {
      await runTool('set_world_flag', { id, value: Boolean(value) }, api, env);
    }
    for (const [key, value] of Object.entries(given.worldText || {})) {
      await runTool('set_world_text', { key, value: String(value) }, api, env);
    }
    if (given.weather && given.weather.mapId) {
      await runTool('set_weather', { mapId: Number(given.weather.mapId), weather: String(given.weather.weather || 'NONE') }, api, env);
    }
    if (given.clock) {
      await runTool('set_clock', given.clock, api, env);
    }
    if (given.provision) {
      const p = given.provision;
      await runTool('provision_tester', { username: p.username || 'ScenarioBot', characterName: p.characterName || p.username || 'ScenarioBot' }, api, env);
      if (p.warp) await runTool('warp_player', { name: p.characterName || p.username || 'ScenarioBot', ...p.warp }, api, env);
      for (const g of (p.give || [])) {
        await runTool('give_item', { name: p.characterName || p.username || 'ScenarioBot', itemId: g.itemId, amount: g.amount || 1 }, api, env);
      }
    }

    const stepResults = [];
    for (let i = 0; i < (scenario?.steps || []).length; i++) {
      const step = scenario.steps[i];
      if (step.advanceTicks) {
        const out = await runTool('advance_ticks', { ticks: Number(step.advanceTicks) }, api, env);
        stepResults.push({ step: i, advanceTicks: step.advanceTicks, ok: true, out });
      } else {
        const out = await runTool(step.action, step.args || {}, api, env);
        stepResults.push({ step: i, action: step.action, ok: true, out });
      }
    }

    const expect = scenario?.expect || {};
    if (expect.flags) {
      const ws = await runTool('world_state', {}, api, env);
      for (const [fid, wanted] of Object.entries(expect.flags)) {
        const actual = ws?.flags?.[fid];
        if (actual !== wanted) failures.push(`flag '${fid}': expected ${wanted}, got ${actual}`);
      }
    }
    if (expect.worldText) {
      const wt = await runTool('world_text', {}, api, env);
      for (const [k, wanted] of Object.entries(expect.worldText)) {
        if (wt?.[k] !== wanted) failures.push(`worldText '${k}': expected ${JSON.stringify(wanted)}, got ${JSON.stringify(wt?.[k])}`);
      }
    }
    if (expect.player?.name) {
      const pl = await runTool('inspect_player', { name: expect.player.name }, api, env);
      if (expect.player.mapId !== undefined && pl?.mapId !== expect.player.mapId) {
        failures.push(`player.mapId: expected ${expect.player.mapId}, got ${pl?.mapId}`);
      }
      if (expect.player.x !== undefined && pl?.x !== expect.player.x) {
        failures.push(`player.x: expected ${expect.player.x}, got ${pl?.x}`);
      }
      if (expect.player.y !== undefined && pl?.y !== expect.player.y) {
        failures.push(`player.y: expected ${expect.player.y}, got ${pl?.y}`);
      }
      for (const [vk, vv] of Object.entries(expect.player.variables || {})) {
        if (pl?.variables?.[vk] !== vv) failures.push(`player.variables.${vk}: expected ${vv}, got ${pl?.variables?.[vk]}`);
      }
      for (const [qk, qv] of Object.entries(expect.player.quests || {})) {
        if (pl?.quests?.[qk] !== qv) failures.push(`player.quests.${qk}: expected ${qv}, got ${pl?.quests?.[qk]}`);
      }
    }
    if (Array.isArray(expect.eventTraceContains) && expect.eventTraceContains.length > 0) {
      const trace = await runTool('event_trace', { limit: 128 }, api, env);
      for (const matcher of expect.eventTraceContains) {
        const hit = (Array.isArray(trace) ? trace : []).some((e) =>
          (matcher.eventId === undefined || e.eventId === matcher.eventId) &&
          (matcher.trigger === undefined || e.trigger === matcher.trigger) &&
          (matcher.pageChosen === undefined || e.pageChosen === matcher.pageChosen)
        );
        if (!hit) failures.push(`eventTrace missing entry matching ${JSON.stringify(matcher)}`);
      }
    }

    return { ok: failures.length === 0, name, stepsRun: stepResults.length, failures, restored: false };
  } finally {
    if (snapCreated) {
      try { await runTool('restore_snapshot', { name: SNAPSHOT_NAME }, api, env); } catch { /* ignore */ }
    }
  }
}

/**
 * Runs every scenario test kept in a game (`tests/scenarios/*.json`, the folder content bundles write their tests to)
 * against the live server, in file name order. `only` limits it to names containing that text.
 */
export async function runGameScenarios(gameDir, api, { only = '' } = {}, env = process.env) {
  const fs = await import('node:fs');
  const path = await import('node:path');
  const dir = path.join(path.resolve(gameDir), 'tests', 'scenarios');
  if (!fs.existsSync(dir)) return { ok: true, ran: 0, results: [] };
  const results = [];
  for (const file of fs.readdirSync(dir).filter((f) => f.endsWith('.json')).sort()) {
    if (only && !file.includes(only)) continue;
    const scenario = JSON.parse(fs.readFileSync(path.join(dir, file), 'utf8'));
    try {
      results.push({ file, ...(await runEventScenario(scenario, api, env)) });
    } catch (e) {
      results.push({ file, ok: false, name: scenario.name || file, failures: [String(e.message || e)] });
    }
  }
  return { ok: results.every((r) => r.ok), ran: results.length, results };
}
