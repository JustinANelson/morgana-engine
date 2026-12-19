#!/usr/bin/env node
// Opt-in hybrid NPC dialogue bridge sidecar.
// Generates short contextual villager barks/rumors grounded in world_state (season/day/weather/flags)
// and writes them to shared world_text ("npc.bark.<npcId>") with deterministic offline fallback.
import fs from 'node:fs';
import path from 'node:path';
import { makeApi, resolveConfig, runTool } from './tools.mjs';

const MAX_BARK_LEN = 120;

export function buildDeterministicBark(npcProfile, worldState) {
  const season = String(worldState?.season || 'Spring');
  const day = worldState?.dayOfSeason || 1;
  const phase = String(worldState?.phase || 'day');
  const role = npcProfile?.role || 'villager';
  const name = npcProfile?.name || 'Local';
  const line = `${name} (${role}): Lovely ${season.toLowerCase()} ${phase} on day ${day}!`;
  return line.slice(0, MAX_BARK_LEN);
}

export async function refreshNpcBarks(api, profiles, { dryRun = false } = {}) {
  const worldState = await runTool('world_state', {}, api);
  const updates = [];
  for (const p of profiles || []) {
    const id = String(p.id || p.npcId || '').trim();
    if (!id) continue;
    const key = `npc.bark.${id}`;
    const value = buildDeterministicBark(p, worldState);
    if (!dryRun) {
      await runTool('set_world_text', { key, value }, api);
    }
    updates.push({ key, value, dryRun });
  }
  return { ok: true, count: updates.length, updates };
}

if (process.argv[1] && path.resolve(process.argv[1]) === path.resolve(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1'))) {
  const args = process.argv.slice(2);
  const profIdx = args.indexOf('--profiles');
  if (args.includes('--help') || profIdx < 0 || !args[profIdx + 1]) {
    console.log('Usage: node tools/morgana-ctl/npc-dialogue-bridge.mjs --profiles <npcs.json> [--dry-run]');
    process.exit(0);
  }
  const profiles = JSON.parse(fs.readFileSync(path.resolve(args[profIdx + 1]), 'utf8'));
  const api = makeApi(resolveConfig());
  const out = await refreshNpcBarks(api, Array.isArray(profiles) ? profiles : (profiles.npcs || []), { dryRun: args.includes('--dry-run') });
  console.log(JSON.stringify(out, null, 2));
}
