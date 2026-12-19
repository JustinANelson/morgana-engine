#!/usr/bin/env node
// Opt-in bounded AI Game Master sidecar for Morgana ORPG.
// Operates strictly through the admin REST API (morgana-ctl tools) inside policy whitelists, cooldowns, and action budgets.
import fs from 'node:fs';
import path from 'node:path';
import { makeApi, resolveConfig, runTool } from './tools.mjs';

export const DEFAULT_POLICY = {
  allowedActions: ['broadcast', 'set_weather', 'set_world_flag', 'set_world_text'],
  allowedWeathers: ['NONE', 'RAIN', 'SNOW', 'FOG'],
  allowedFlags: [],
  maxActionsPerHour: 6,
  cooldownSeconds: 60,
  weatherMapIds: [1],
  broadcastMaxChars: 240,
};

/** Validates and clamps a proposed GM action against policy limits. */
export function validateGmAction(proposal, policy = DEFAULT_POLICY) {
  if (!proposal || !policy.allowedActions.includes(proposal.action)) {
    return { allowed: false, reason: `Action '${proposal?.action}' not permitted by policy.` };
  }
  const a = proposal.args || {};
  if (proposal.action === 'broadcast') {
    const msg = String(a.message || '').trim();
    if (!msg) return { allowed: false, reason: 'Empty broadcast message.' };
    return { allowed: true, action: 'broadcast', args: { message: msg.slice(0, policy.broadcastMaxChars || 240) } };
  }
  if (proposal.action === 'set_weather') {
    const mapId = Number(a.mapId);
    const weather = String(a.weather || '').toUpperCase();
    if (Array.isArray(policy.weatherMapIds) && policy.weatherMapIds.length > 0 && !policy.weatherMapIds.includes(mapId)) {
      return { allowed: false, reason: `Map ${mapId} not in weatherMapIds policy.` };
    }
    if (Array.isArray(policy.allowedWeathers) && !policy.allowedWeathers.includes(weather)) {
      return { allowed: false, reason: `Weather '${weather}' not allowed by policy.` };
    }
    return { allowed: true, action: 'set_weather', args: { mapId, weather } };
  }
  if (proposal.action === 'set_world_flag') {
    const id = String(a.id || '');
    if (!Array.isArray(policy.allowedFlags) || !policy.allowedFlags.includes(id)) {
      return { allowed: false, reason: `Flag '${id}' not in allowedFlags policy.` };
    }
    return { allowed: true, action: 'set_world_flag', args: { id, value: Boolean(a.value) } };
  }
  if (proposal.action === 'set_world_text') {
    const key = String(a.key || '');
    if (!key.startsWith('gm.')) return { allowed: false, reason: 'GM world_text keys must start with "gm.".' };
    return { allowed: true, action: 'set_world_text', args: { key, value: String(a.value || '').slice(0, 200) } };
  }
  return { allowed: false, reason: 'Unsupported action.' };
}

/** Deterministic offline GM rule selector when no LLM API key is configured. */
export function planDeterministicGmAction(worldState, players, policy = DEFAULT_POLICY) {
  const season = String(worldState?.season || 'Spring');
  const phase = String(worldState?.phase || 'day');
  const count = Array.isArray(players) ? players.length : 0;
  if (phase === 'dusk' && count > 0) {
    return { action: 'broadcast', args: { message: `[GM] Dusk settles over the realm (${season}, Day ${worldState.dayOfSeason || 1}).` } };
  }
  if (season.toLowerCase() === 'winter' && policy.weatherMapIds?.length > 0 && policy.allowedWeathers?.includes('SNOW')) {
    return { action: 'set_weather', args: { mapId: policy.weatherMapIds[0], weather: 'SNOW' } };
  }
  return { action: 'set_world_text', args: { key: 'gm.status', value: `${season} ${phase}, ${count} player(s) online.` } };
}

export async function runGmCycle(api, { policy = DEFAULT_POLICY, dryRun = false, history = [], nowMs = Date.now() } = {}) {
  const oneHourAgo = nowMs - 3_600_000;
  const recent = history.filter((t) => t >= oneHourAgo);
  if (recent.length >= (policy.maxActionsPerHour ?? 6)) {
    return { executed: false, reason: 'Hourly action budget reached.' };
  }
  const last = recent[recent.length - 1] || 0;
  if (nowMs - last < (policy.cooldownSeconds ?? 60) * 1000) {
    return { executed: false, reason: 'Cooldown active.' };
  }

  const worldState = await runTool('world_state', {}, api);
  const players = await runTool('list_players', {}, api);
  const proposal = planDeterministicGmAction(worldState, players, policy);
  const checked = validateGmAction(proposal, policy);
  if (!checked.allowed) return { executed: false, reason: checked.reason, proposal };

  if (dryRun) {
    return { executed: false, dryRun: true, action: checked.action, args: checked.args };
  }
  const out = await runTool(checked.action, checked.args, api);
  history.push(nowMs);
  return { executed: true, action: checked.action, args: checked.args, out };
}

if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1'))) {
  const args = process.argv.slice(2);
  if (args.includes('--help')) {
    console.log('Usage: node tools/morgana-ctl/ai-gm.mjs [--policy <file.json>] [--dry-run] [--once]');
    process.exit(0);
  }
  const pIdx = args.indexOf('--policy');
  const policy = pIdx >= 0 && args[pIdx + 1]
    ? { ...DEFAULT_POLICY, ...JSON.parse(fs.readFileSync(path.resolve(args[pIdx + 1]), 'utf8')) }
    : DEFAULT_POLICY;
  const api = makeApi(resolveConfig());
  const res = await runGmCycle(api, { policy, dryRun: args.includes('--dry-run') });
  console.log(JSON.stringify(res, null, 2));
}
