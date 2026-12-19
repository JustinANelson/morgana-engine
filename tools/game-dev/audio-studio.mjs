// High-level Morgana Audio Studio: genre audio packs, ref discovery, audio-bible.json management,
// provenance tracking, seamless loopification for any recording, and interactive HTML5 audition gallery.

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { analyzeStereoPcm, decodeWavBuffer, loopifyStereoPcm, masterStereoPcm } from './lib/dsp.mjs';
import { encodePcmToWav, hasFfmpeg, probeFfmpeg, writeAudioFile } from './lib/ogg-encode.mjs';
import { AMBIENT_PRESETS, MUSIC_PRESETS, generateMusic, synthesizeAmbient, synthesizeMusic } from './music-gen.mjs';
import { SFX_PRESETS, synthesizeSfxVariations, synthesizeWav } from './sfx-gen.mjs';

export const GENRE_AUDIO_PACKS = {
  fantasy_rpg: {
    title: 'Fantasy RPG / MMORPG',
    musicStylePrompt: 'Orchestral medieval fantasy RPG soundtrack, warm acoustic instruments, seamless instrumental loop, no vocals.',
    sfxStylePrompt: 'Crisp organic medieval fantasy foley and harmonic magic chimes.',
    tracks: {
      town_theme: 'fantasy_town',
      field_theme: 'fantasy_overworld',
      tavern_theme: 'fantasy_tavern',
      castle_theme: 'fantasy_castle',
      forest_theme: 'fantasy_forest',
      battle_theme: 'fantasy_battle',
      boss_theme: 'fantasy_boss',
    },
    ambients: { birdsong: 'birdsong', rain: 'rain', storm: 'storm', forest_night: 'forest_night', tavern_murmur: 'tavern_murmur' },
    sfx: [
      'ui_click', 'ui_hover', 'ui_confirm', 'ui_cancel', 'ui_open', 'ui_close', 'ui_error', 'chat_ping',
      'footstep', 'footstep_grass', 'footstep_wood', 'footstep_stone', 'footstep_water', 'footstep_snow', 'footstep_soil', 'footstep_sand',
      'swing', 'sword_swing', 'hit', 'sword_hit', 'sword_clash', 'sword_blocked', 'crit',
      'bow_attack', 'bow_hit', 'bow_blocked', 'shield_block', 'armor_clank',
      'spell', 'spell_cast', 'spell_fire', 'spell_ice', 'spell_lightning', 'spell_heal', 'spell_dark', 'spell_earth', 'spell_water',
      'potion_drink', 'chest_open', 'door_open', 'door_close', 'pickup', 'equip', 'coin', 'gold_coins',
      'quest_accept', 'quest_complete', 'level_up', 'death', 'warp_portal', 'anvil_clang', 'craft_success', 'cook_sizzle',
    ],
    variationSfx: ['footstep', 'footstep_grass', 'footstep_wood', 'footstep_stone', 'swing', 'sword_swing', 'hit', 'sword_hit'],
  },
  cozy_farming: {
    title: 'Cozy Farming / Life Sim',
    musicStylePrompt: 'Warm cozy pastoral acoustic soundtrack with felt piano, nylon guitar, light woodwind, seamless instrumental loop, no vocals.',
    sfxStylePrompt: 'Gentle warm earthy foley, soft wood clicks, delicate chimes.',
    tracks: {
      spring: 'spring',
      summer: 'summer',
      fall: 'fall',
      winter: 'winter',
      indoors: 'indoors',
      mine: 'mine',
      cafe: 'cozy_cafe',
      festival: 'festival_fair',
    },
    ambients: { birdsong: 'birdsong', rain: 'rain', hearth: 'hearth', creek: 'creek', ocean_waves: 'ocean_waves' },
    sfx: [
      'ui_click', 'ui_hover', 'ui_confirm', 'ui_cancel', 'ui_open', 'ui_close', 'chat_ping',
      'footstep', 'footstep_grass', 'footstep_wood', 'footstep_stone', 'footstep_water', 'footstep_snow', 'footstep_soil', 'footstep_sand',
      'hoe', 'water', 'seed_plant', 'harvest', 'crop_rustle', 'wood_chop', 'rock_mine', 'wood_creak', 'water_splash',
      'fish_cast', 'fish_bite', 'fish_reel', 'fish_catch', 'animal_cluck', 'animal_moo', 'animal_bark',
      'bell_shop', 'mail_arrive', 'door_open', 'door_close', 'coin', 'pickup', 'level_up', 'cook_sizzle', 'craft_success',
    ],
    variationSfx: ['footstep_grass', 'footstep_wood', 'footstep_soil', 'hoe', 'harvest', 'wood_chop'],
  },
  dark_roguelike: {
    title: 'Dark Action Roguelike',
    musicStylePrompt: 'Atmospheric gothic dark-fantasy action-RPG soundtrack with pipe organ, taiko drums, deep strings, seamless instrumental loop, no vocals.',
    sfxStylePrompt: 'Heavy gritty dungeon combat impacts, echoing stone and metallic rings.',
    tracks: {
      town_theme: 'sanctuary_hub',
      dungeon_theme: 'dungeon_crypt',
      depths_theme: 'dungeon_depths',
      combat_theme: 'roguelike_combat',
      boss_theme: 'roguelike_boss',
    },
    ambients: { dungeon_drip: 'dungeon_drip', crypt_drone: 'crypt_drone', wind_howl: 'wind_howl', storm: 'storm', hearth: 'hearth' },
    sfx: [
      'ui_click', 'ui_confirm', 'ui_cancel', 'ui_open', 'ui_close',
      'footstep_stone', 'footstep_wood', 'footstep_water', 'footstep_metal',
      'swing', 'sword_swing', 'hit', 'sword_hit', 'sword_clash', 'crit', 'shield_block',
      'dash_whoosh', 'parry_ring', 'boss_roar', 'trap_trigger', 'bone_rattle', 'soul_absorb',
      'shrine_chime', 'relic_unlock', 'floor_descend', 'explosion_heavy',
      'spell_fire', 'spell_ice', 'spell_dark', 'spell_lightning', 'potion_drink', 'chest_open', 'coin', 'death', 'level_up', 'warp_portal',
    ],
    variationSfx: ['footstep_stone', 'swing', 'sword_hit', 'hit', 'bone_rattle'],
  },
  scifi_cyberpunk: {
    title: 'Sci-Fi / Cyberpunk / Terminal',
    musicStylePrompt: 'Atmospheric cyberpunk synthwave soundtrack with analog bass, wide chorus pads, crisp electronic drums, seamless instrumental loop, no vocals.',
    sfxStylePrompt: 'Clean futuristic synth blips, laser impacts, pneumatic hydraulics.',
    tracks: {
      station_theme: 'scifi_station',
      town_theme: 'cyberpunk_neon',
      terminal_theme: 'terminal_hack',
      space_theme: 'space_drift',
      boss_theme: 'mecha_battle',
    },
    ambients: { scifi_hum: 'scifi_hum', cyber_rain: 'cyber_rain', wind_howl: 'wind_howl' },
    sfx: [
      'terminal_key', 'terminal_alert', 'terminal_boot', 'ui_click', 'ui_confirm', 'ui_cancel', 'ui_error', 'data_upload', 'glitch_static',
      'footstep_metal', 'footstep_stone', 'mech_step',
      'laser_shot', 'plasma_burst', 'railgun_charge', 'shield_recharge', 'airlock_hiss', 'hologram_hum',
      'explosion_heavy', 'hit', 'crit', 'pickup', 'equip', 'level_up', 'death', 'warp_portal',
    ],
    variationSfx: ['footstep_metal', 'laser_shot', 'mech_step', 'terminal_key'],
  },
  retro_chiptune: {
    title: 'Retro 8/16-Bit Chiptune',
    musicStylePrompt: 'Authentic energetic 8-bit and 16-bit retro video game chiptune soundtrack with pulse waves and triangle bass, seamless loop, no vocals.',
    sfxStylePrompt: 'Punchy authentic 8-bit arcade pulse and LFSR noise sound effects.',
    tracks: {
      town_theme: 'chiptune_town',
      field_theme: 'chiptune_overworld',
      dungeon_theme: 'chiptune_dungeon',
      boss_theme: 'chiptune_boss',
    },
    ambients: { birdsong: 'birdsong', rain: 'rain' },
    sfx: [
      'retro_select', 'retro_confirm', 'retro_jump', 'retro_coin', 'retro_laser',
      'retro_explosion', 'retro_powerup', 'retro_hurt', 'ui_cancel', 'ui_error',
    ],
    variationSfx: ['retro_jump', 'retro_laser'],
  },
  horror_mystery: {
    title: 'Horror / Mystery',
    musicStylePrompt: 'Minimalist eerie gothic horror and mystery soundtrack with distant chimes, pipe organ drones, trembling strings, seamless instrumental loop, no vocals.',
    sfxStylePrompt: 'Tense atmospheric creaks, scrapes, heartbeats, and unsettling stingers.',
    tracks: {
      town_theme: 'mystery_manor',
      field_theme: 'horror_ambient',
      dungeon_theme: 'horror_ambient',
      chase_theme: 'tension_chase',
    },
    ambients: { wind_howl: 'wind_howl', dungeon_drip: 'dungeon_drip', rain: 'rain', storm: 'storm', crypt_drone: 'crypt_drone' },
    sfx: [
      'ui_click', 'ui_confirm', 'ui_cancel', 'footstep_wood', 'footstep_stone', 'footstep_carpet',
      'heartbeat_thump', 'whisper_eerie', 'floorboard_creak', 'metal_scrape', 'jump_stinger',
      'clock_tick', 'match_strike', 'ghost_wail', 'door_open', 'door_close', 'pickup', 'death',
    ],
    variationSfx: ['footstep_wood', 'footstep_stone', 'clock_tick'],
  },
  social_roleplay: {
    title: 'Social / Roleplay World',
    musicStylePrompt: 'Warm welcoming acoustic tavern and town square soundtrack, gentle melodies, seamless instrumental loop, no vocals.',
    sfxStylePrompt: 'Gentle everyday wooden clicks, soft chimes, welcoming bells.',
    tracks: {
      town_theme: 'fantasy_town',
      tavern_theme: 'fantasy_tavern',
      cafe_theme: 'cozy_cafe',
      indoors: 'indoors',
      festival: 'festival_fair',
    },
    ambients: { market_day: 'market_day', tavern_murmur: 'tavern_murmur', birdsong: 'birdsong', rain: 'rain', hearth: 'hearth', forest_night: 'forest_night' },
    sfx: [
      'ui_click', 'ui_hover', 'ui_confirm', 'ui_cancel', 'ui_open', 'ui_close', 'chat_ping', 'mail_arrive', 'bell_shop',
      'footstep', 'footstep_grass', 'footstep_wood', 'footstep_stone', 'footstep_carpet', 'footstep_water',
      'door_open', 'door_close', 'coin', 'pickup', 'equip',
    ],
    variationSfx: ['footstep_grass', 'footstep_wood', 'footstep_stone'],
  },
};

export function detectGameGenre(gameDir) {
  const gjPath = path.join(path.resolve(gameDir), 'game.json');
  if (!fs.existsSync(gjPath)) return 'fantasy_rpg';
  try {
    const gj = JSON.parse(fs.readFileSync(gjPath, 'utf8'));
    const tags = Array.isArray(gj.tags) ? gj.tags.map((t) => String(t).toLowerCase()) : [];
    const skin = String(gj.ui?.skin || '').toLowerCase();
    if (tags.some((t) => ['cyberpunk', 'scifi', 'sci-fi', 'space', 'terminal'].includes(t)) || skin === 'terminal') return 'scifi_cyberpunk';
    if (tags.some((t) => ['horror', 'mystery', 'thriller'].includes(t))) return 'horror_mystery';
    if (tags.some((t) => ['chiptune', 'retro', '8bit', 'arcade'].includes(t))) return 'retro_chiptune';
    if (tags.some((t) => ['roguelike', 'roguelite', 'dungeon', 'dark'].includes(t))) return 'dark_roguelike';
    if (tags.some((t) => ['farming', 'cozy', 'life-sim', 'farm'].includes(t)) || Boolean(gj.farming)) return 'cozy_farming';
    if (tags.some((t) => ['roleplay', 'rp', 'social'].includes(t))) return 'social_roleplay';
  } catch { /* default below */ }
  return 'fantasy_rpg';
}

function collectEventAudioRefs(commands, out) {
  if (!Array.isArray(commands)) return;
  for (const cmd of commands) {
    if (!cmd || typeof cmd !== 'object') continue;
    const t = cmd.type || cmd.kind;
    if (t === 'play_sound' && cmd.soundId) out.sounds.add(String(cmd.soundId));
    if (t === 'play_music' && cmd.trackId) out.music.add(String(cmd.trackId));
    if (t === 'play_ambient' && cmd.trackId) out.ambients.add(String(cmd.trackId));
    if (Array.isArray(cmd.commands)) collectEventAudioRefs(cmd.commands, out);
    if (Array.isArray(cmd.thenCommands)) collectEventAudioRefs(cmd.thenCommands, out);
    if (Array.isArray(cmd.elseCommands)) collectEventAudioRefs(cmd.elseCommands, out);
  }
}

/** Scans a game's `data/` JSON files for referenced music, ambient, surface footstep, and SFX ids. */
export function discoverGameAudioRefs(gameDir) {
  const absGame = path.resolve(gameDir);
  const refs = { music: new Set(), ambients: new Set(), sounds: new Set(), surfaces: new Set() };
  const readJsonDir = (sub) => {
    const dir = path.join(absGame, 'data', sub);
    if (!fs.existsSync(dir)) return [];
    const docs = [];
    for (const f of fs.readdirSync(dir).sort()) {
      if (!f.endsWith('.json')) continue;
      try { docs.push(JSON.parse(fs.readFileSync(path.join(dir, f), 'utf8'))); } catch { /* ignore */ }
    }
    return docs;
  };

  for (const map of readJsonDir('maps')) {
    if (map.bgmTrackId) refs.music.add(String(map.bgmTrackId));
    if (map.ambientTrackId) refs.ambients.add(String(map.ambientTrackId));
    if (Array.isArray(map.regions)) {
      for (const r of map.regions) {
        if (r?.bgmTrackId) refs.music.add(String(r.bgmTrackId));
        if (r?.ambientTrackId) refs.ambients.add(String(r.ambientTrackId));
      }
    }
  }
  for (const ev of readJsonDir('events')) {
    if (Array.isArray(ev.pages)) {
      for (const p of ev.pages) collectEventAudioRefs(p?.commands, refs);
    }
    collectEventAudioRefs(ev.commands, refs);
  }
  const knownSurfaces = new Set(['grass', 'wood', 'stone', 'water', 'snow', 'soil', 'sand', 'metal', 'carpet', 'dirt']);
  for (const ts of readJsonDir('tilesets')) {
    if (!Array.isArray(ts.tiles)) continue;
    for (const t of ts.tiles) {
      if (!Array.isArray(t.tags)) continue;
      for (const tag of t.tags) {
        const s = String(tag).toLowerCase();
        if (knownSurfaces.has(s)) {
          refs.surfaces.add(s);
          refs.sounds.add(s === 'dirt' ? 'footstep' : `footstep_${s}`);
        }
      }
    }
  }
  for (const sp of readJsonDir('spells')) {
    if (sp.soundId) refs.sounds.add(String(sp.soundId));
  }
  for (const an of readJsonDir('animations')) {
    if (an.soundId) refs.sounds.add(String(an.soundId));
  }

  return {
    music: [...refs.music].sort(),
    ambients: [...refs.ambients].sort(),
    sounds: [...refs.sounds].sort(),
    surfaces: [...refs.surfaces].sort(),
  };
}

export function resolvePresetForTrackId(trackId, genre = 'fantasy_rpg') {
  const id = String(trackId || '').toLowerCase();
  if (MUSIC_PRESETS[id]) return id;
  const pack = GENRE_AUDIO_PACKS[genre] || GENRE_AUDIO_PACKS.fantasy_rpg;
  if (pack.tracks[id]) return pack.tracks[id];
  if (id.includes('boss')) return genre === 'scifi_cyberpunk' ? 'mecha_battle' : genre === 'retro_chiptune' ? 'chiptune_boss' : genre === 'dark_roguelike' ? 'roguelike_boss' : 'fantasy_boss';
  if (id.includes('battle') || id.includes('combat') || id.includes('fight')) return genre === 'dark_roguelike' ? 'roguelike_combat' : genre === 'scifi_cyberpunk' ? 'mecha_battle' : 'fantasy_battle';
  if (id.includes('dungeon') || id.includes('crypt') || id.includes('cave')) return genre === 'retro_chiptune' ? 'chiptune_dungeon' : 'dungeon_crypt';
  if (id.includes('mine')) return 'mine';
  if (id.includes('tavern') || id.includes('inn') || id.includes('pub')) return 'fantasy_tavern';
  if (id.includes('castle') || id.includes('throne') || id.includes('palace')) return 'fantasy_castle';
  if (id.includes('forest') || id.includes('marsh') || id.includes('woods')) return 'fantasy_forest';
  if (id.includes('indoor') || id.includes('home') || id.includes('house')) return 'indoors';
  if (id.includes('field') || id.includes('overworld') || id.includes('world')) return genre === 'retro_chiptune' ? 'chiptune_overworld' : 'fantasy_overworld';
  if (id.includes('space') || id.includes('orbit')) return 'space_drift';
  if (id.includes('hack') || id.includes('cyber') || id.includes('terminal')) return 'terminal_hack';
  if (id.includes('horror') || id.includes('ghost')) return 'horror_ambient';
  if (id.includes('manor') || id.includes('mystery')) return 'mystery_manor';
  return Object.values(pack.tracks)[0] || 'fantasy_town';
}

export function resolvePresetForAmbientId(ambientId, genre = 'fantasy_rpg') {
  const id = String(ambientId || '').toLowerCase();
  if (AMBIENT_PRESETS[id]) return id;
  if (id.includes('storm') || id.includes('thunder')) return 'storm';
  if (id.includes('rain')) return genre === 'scifi_cyberpunk' ? 'cyber_rain' : 'rain';
  if (id.includes('fire') || id.includes('hearth') || id.includes('camp')) return 'hearth';
  if (id.includes('creek') || id.includes('river') || id.includes('brook')) return 'creek';
  if (id.includes('ocean') || id.includes('beach') || id.includes('sea')) return 'ocean_waves';
  if (id.includes('wind') || id.includes('snow')) return 'wind_howl';
  if (id.includes('drip') || id.includes('cave')) return 'dungeon_drip';
  if (id.includes('crypt') || id.includes('drone')) return 'crypt_drone';
  if (id.includes('tavern') || id.includes('inn')) return 'tavern_murmur';
  if (id.includes('market') || id.includes('town')) return 'market_day';
  if (id.includes('night') || id.includes('cricket')) return 'forest_night';
  if (id.includes('scifi') || id.includes('ship') || id.includes('hum')) return 'scifi_hum';
  return 'birdsong';
}

export function resolvePresetForSoundId(soundId, genre = 'fantasy_rpg') {
  const id = String(soundId || '').toLowerCase();
  if (SFX_PRESETS[id]) return id;
  if (id === 'click') return genre === 'retro_chiptune' ? 'retro_select' : genre === 'scifi_cyberpunk' ? 'terminal_key' : 'ui_click';
  if (id === 'confirm') return genre === 'retro_chiptune' ? 'retro_confirm' : 'ui_confirm';
  if (id === 'combat_hit') return 'sword_hit';
  if (id === 'heal') return 'spell_heal';
  if (id === 'fireball') return 'spell_fire';
  if (id === 'ice_cast') return 'spell_ice';
  if (id === 'water_cast') return 'spell_water';
  if (id === 'rock_cast') return 'spell_earth';
  if (id.includes('sword')) return id.includes('block') ? 'sword_blocked' : 'sword_swing';
  if (id.includes('bow')) return id.includes('block') ? 'bow_blocked' : 'bow_attack';
  if (id.includes('coin') || id.includes('gold')) return genre === 'retro_chiptune' ? 'retro_coin' : 'coin';
  if (id.includes('laser')) return genre === 'retro_chiptune' ? 'retro_laser' : 'laser_shot';
  if (id.includes('footstep')) return 'footstep';
  if (id.includes('door')) return 'door_open';
  if (id.includes('chest')) return 'chest_open';
  if (id.includes('spell')) return 'spell_cast';
  if (id.includes('hit')) return 'hit';
  if (id.includes('pickup')) return 'pickup';
  return null;
}

/**
 * Generates a cohesive genre-matched audio pack (music, ambients, SFX + variations),
 * creates `audio-bible.json` if missing, and logs provenance in `audio-provenance.json`.
 * Never overwrites existing audio files unless `opts.force === true` (Mandate #9).
 */
export async function generateAudioPack(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const genre = opts.genre && GENRE_AUDIO_PACKS[opts.genre] ? opts.genre : detectGameGenre(absGame);
  const pack = GENRE_AUDIO_PACKS[genre];
  const format = String(opts.format || (hasFfmpeg() ? 'ogg' : 'wav')).toLowerCase().replace(/^\./, '');
  const quality = opts.quality ?? 5;
  const variations = Math.max(0, Math.min(6, Math.round(Number(opts.variations ?? 0))));
  const force = Boolean(opts.force);
  const backend = String(opts.backend || 'synth').toLowerCase();

  const musicDir = path.join(absGame, 'assets', 'music');
  const soundsDir = path.join(absGame, 'assets', 'sounds');
  fs.mkdirSync(musicDir, { recursive: true });
  fs.mkdirSync(soundsDir, { recursive: true });

  // Write audio-bible.json if missing (never overwrite hand-edited bible)
  const biblePath = path.join(absGame, 'audio-bible.json');
  if (!fs.existsSync(biblePath)) {
    fs.writeFileSync(biblePath, JSON.stringify({
      schemaVersion: 1,
      genre,
      targetMusicLufs: -16,
      targetSfxLufs: -14,
      maxSeamDelta: 0.14,
      musicStylePrompt: pack.musicStylePrompt,
      sfxStylePrompt: pack.sfxStylePrompt,
      tracks: pack.tracks,
      ambients: pack.ambients,
    }, null, 2) + '\n', 'utf8');
  }

  const refs = discoverGameAudioRefs(absGame);
  const trackPlan = { ...pack.tracks };
  for (const t of refs.music) {
    if (!trackPlan[t]) trackPlan[t] = resolvePresetForTrackId(t, genre);
  }
  const ambientPlan = { ...pack.ambients };
  for (const a of refs.ambients) {
    if (!ambientPlan[a]) ambientPlan[a] = resolvePresetForAmbientId(a, genre);
  }
  const sfxSet = new Set(pack.sfx);
  for (const s of refs.sounds) {
    const mapped = resolvePresetForSoundId(s, genre);
    if (mapped) sfxSet.add(s);
  }

  const generated = [];
  const skipped = [];
  const provenancePath = path.join(absGame, 'audio-provenance.json');
  let provenance = {};
  if (fs.existsSync(provenancePath)) {
    try { provenance = JSON.parse(fs.readFileSync(provenancePath, 'utf8')); } catch { provenance = {}; }
  }

  if (!opts.dryRun) {
    for (const [trackId, preset] of Object.entries(trackPlan)) {
      const outPath = path.join(musicDir, `${trackId}.${format}`);
      if (fs.existsSync(outPath) && !force) { skipped.push(`music/${trackId}.${format}`); continue; }
      const res = backend === 'synth'
        ? { backend: 'synth', wav: synthesizeMusic({ preset, bars: opts.bars }) }
        : await generateMusic({ preset, backend, soundfont: opts.soundfont, biblePath, apiKey: opts.apiKey });
      writeAudioFile(outPath, res.wav, { quality });
      generated.push(`music/${trackId}.${format}`);
      provenance[`music/${trackId}.${format}`] = { backend: res.backend, preset, genre, generatedAt: new Date().toISOString() };
    }

    for (const [ambId, preset] of Object.entries(ambientPlan)) {
      const outPath = path.join(soundsDir, `${ambId}.${format}`);
      if (fs.existsSync(outPath) && !force) { skipped.push(`sounds/${ambId}.${format}`); continue; }
      const wav = synthesizeAmbient({ preset, duration: opts.ambientDuration });
      writeAudioFile(outPath, wav, { quality });
      generated.push(`sounds/${ambId}.${format}`);
      provenance[`sounds/${ambId}.${format}`] = { backend: 'synth_ambient', preset, genre, generatedAt: new Date().toISOString() };
    }

    const varSet = new Set(pack.variationSfx || []);
    for (const soundId of [...sfxSet].sort()) {
      const preset = resolvePresetForSoundId(soundId, genre);
      if (!preset) continue;
      if (variations > 1 && varSet.has(soundId)) {
        const vars = synthesizeSfxVariations({ preset }, variations);
        for (const v of vars) {
          const outPath = path.join(soundsDir, `${soundId}_${v.index}.${format}`);
          if (fs.existsSync(outPath) && !force) { skipped.push(`sounds/${soundId}_${v.index}.${format}`); continue; }
          writeAudioFile(outPath, v.wav, { quality });
          generated.push(`sounds/${soundId}_${v.index}.${format}`);
          provenance[`sounds/${soundId}_${v.index}.${format}`] = { backend: 'synth_sfx', preset, seed: v.seed, variation: v.index, genre, generatedAt: new Date().toISOString() };
        }
      } else {
        const outPath = path.join(soundsDir, `${soundId}.${format}`);
        if (fs.existsSync(outPath) && !force) { skipped.push(`sounds/${soundId}.${format}`); continue; }
        const wav = synthesizeWav({ preset });
        writeAudioFile(outPath, wav, { quality });
        generated.push(`sounds/${soundId}.${format}`);
        provenance[`sounds/${soundId}.${format}`] = { backend: 'synth_sfx', preset, genre, generatedAt: new Date().toISOString() };
      }
    }

    fs.writeFileSync(provenancePath, JSON.stringify(provenance, null, 2) + '\n', 'utf8');
  }

  return {
    gameDir: absGame,
    genre,
    format,
    dryRun: Boolean(opts.dryRun),
    plannedMusic: trackPlan,
    plannedAmbients: ambientPlan,
    plannedSfxCount: sfxSet.size,
    generated,
    skipped,
    biblePath,
    provenancePath,
  };
}

function decodeAnyToStereoPcm(inputPath) {
  const absIn = path.resolve(inputPath);
  if (absIn.toLowerCase().endsWith('.wav')) {
    return decodeWavBuffer(fs.readFileSync(absIn));
  }
  const ff = probeFfmpeg();
  if (!ff.available) throw new Error(`ffmpeg is required to decode '${inputPath}'.`);
  const tmpWav = path.join(os.tmpdir(), `morgana-loopify-${Date.now()}-${Math.floor(Math.random() * 1e6)}.wav`);
  try {
    const res = spawnSync('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-y', '-i', absIn, '-ar', '44100', '-ac', '2', '-c:a', 'pcm_s16le', tmpWav], { encoding: 'utf8' });
    if (res.error || res.status !== 0) throw new Error(`ffmpeg decode failed: ${res.stderr || res.error?.message}`);
    return decodeWavBuffer(fs.readFileSync(tmpWav));
  } finally {
    fs.rmSync(tmpWav, { force: true });
  }
}

/**
 * Turns any `.wav`, `.ogg`, or `.mp3` recording into a seamlessly looping mastered `.ogg` or `.wav`.
 */
export function loopifyAudioFile(inputPath, outPath, opts = {}) {
  const dec = decodeAnyToStereoPcm(inputPath);
  const before = analyzeStereoPcm(dec.left, dec.right, dec.sampleRate);
  const [l, r] = loopifyStereoPcm(dec.left, dec.right, dec.sampleRate, {
    targetSec: opts.targetSec,
    crossfadeSec: opts.crossfadeSec ?? 1.5,
  });
  const mastered = masterStereoPcm(l, r, dec.sampleRate, {
    targetPeak: opts.targetPeak ?? 0.84,
    compThresholdDb: -15,
    compRatio: 2.0,
    seamlessLoop: true,
    interleave: false,
  });
  const after = analyzeStereoPcm(mastered.left, mastered.right, dec.sampleRate);
  const interleaved = new Float32Array(mastered.left.length * 2);
  for (let i = 0; i < mastered.left.length; i++) {
    interleaved[i * 2] = mastered.left[i];
    interleaved[i * 2 + 1] = mastered.right[i];
  }
  const wav = encodePcmToWav(interleaved, { sampleRate: dec.sampleRate, channels: 2 });
  const absOut = writeAudioFile(outPath, wav, { quality: opts.quality ?? 5 });
  return { inputPath: path.resolve(inputPath), outPath: absOut, before, after };
}

/**
 * Builds an interactive HTML5 Audio Studio QA Gallery with dual-channel BGM+Ambient mixer,
 * "Jump to Seam (-2.5s)" loop tester, SFX pitch-jitter audition buttons, and missing-ref audit.
 */
export function buildAudioGallery(gameDir, outPath = 'build/audio-gallery.html') {
  const absGame = path.resolve(gameDir);
  const absOut = path.resolve(outPath);
  fs.mkdirSync(path.dirname(absOut), { recursive: true });
  const relTo = (full) => path.relative(path.dirname(absOut), full).replace(/\\/g, '/');

  const scanDir = (sub) => {
    const dir = path.join(absGame, 'assets', sub);
    if (!fs.existsSync(dir)) return [];
    return fs.readdirSync(dir).sort()
      .filter((f) => /\.(ogg|wav)$/i.test(f))
      .map((f) => {
        const full = path.join(dir, f);
        return { name: f, id: f.replace(/\.(ogg|wav)$/i, ''), sizeKb: (fs.statSync(full).size / 1024).toFixed(1), src: relTo(full) };
      });
  };

  const music = scanDir('music');
  const sounds = scanDir('sounds');
  const refs = discoverGameAudioRefs(absGame);
  const musicIds = new Set(music.map((m) => m.id));
  const soundIds = new Set(sounds.map((s) => s.id.replace(/_\d+$/, '')));
  const missingMusic = refs.music.filter((id) => !musicIds.has(id));
  const missingSounds = [...refs.ambients, ...refs.sounds].filter((id) => !soundIds.has(id));
  const genre = detectGameGenre(absGame);

  const html = `<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<title>Morgana Audio Studio QA Gallery</title>
<style>
  body { background: #10141c; color: #e6ecf5; font-family: system-ui, -apple-system, sans-serif; margin: 0; padding: 24px; }
  h1, h2 { margin: 0 0 12px; font-weight: 650; }
  .meta { color: #8ea0b8; margin-bottom: 20px; font-size: 14px; }
  .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(280px, 1fr)); gap: 12px; margin-bottom: 28px; }
  .card { background: #181f2c; border: 1px solid #283347; border-radius: 10px; padding: 12px; }
  .card-title { font-weight: 600; font-size: 14px; display: flex; justify-content: space-between; margin-bottom: 8px; }
  .badge { font-size: 11px; background: #223047; color: #9bc4ff; padding: 2px 6px; border-radius: 6px; }
  .warn { background: #3b2316; border-color: #8f4722; padding: 12px; border-radius: 8px; margin-bottom: 20px; }
  button { background: #2563eb; color: #fff; border: 0; border-radius: 6px; padding: 5px 10px; cursor: pointer; font-size: 12px; margin-right: 6px; margin-top: 6px; }
  button.sec { background: #334155; }
  audio { width: 100%; height: 32px; }
  .mixer { background: #141b27; border: 1px solid #2c3c57; border-radius: 10px; padding: 14px; margin-bottom: 24px; display: flex; gap: 20px; align-items: center; flex-wrap: wrap; }
</style>
</head>
<body>
  <h1>Morgana Audio Studio QA Gallery</h1>
  <div class="meta">Game: <strong>${path.basename(absGame)}</strong> &middot; Detected Genre: <strong>${genre}</strong> &middot; Music: <strong>${music.length}</strong> &middot; Sounds/Ambients: <strong>${sounds.length}</strong></div>
  ${(missingMusic.length || missingSounds.length) ? `<div class="warn"><strong>Missing Referenced Audio:</strong> Music: ${missingMusic.join(', ') || 'none'} &middot; Sounds/Ambients: ${missingSounds.join(', ') || 'none'}</div>` : ''}
  <div class="mixer">
    <div><strong>BGM Vol</strong> <input id="bgmVol" type="range" min="0" max="1" step="0.05" value="0.5"></div>
    <div><strong>Amb Vol</strong> <input id="ambVol" type="range" min="0" max="1" step="0.05" value="0.45"></div>
    <button class="sec" onclick="document.querySelectorAll('audio').forEach(a=>a.pause())">Stop All</button>
  </div>
  <h2>Music Loops</h2>
  <div class="grid">
    ${music.map((m) => `<div class="card">
      <div class="card-title"><span>${m.name}</span><span class="badge">${m.sizeKb} KB</span></div>
      <audio class="bgm" controls loop src="${m.src}"></audio>
      <button class="sec" onclick="const a=this.parentElement.querySelector('audio');if(a.duration>3){a.currentTime=a.duration-2.5;a.play();}">Test Loop Seam (-2.5s)</button>
    </div>`).join('\n')}
  </div>
  <h2>Sounds &amp; Ambient Loops</h2>
  <div class="grid">
    ${sounds.map((s) => `<div class="card">
      <div class="card-title"><span>${s.name}</span><span class="badge">${s.sizeKb} KB</span></div>
      <audio class="sfx" controls src="${s.src}"></audio>
      <button onclick="playJitter('${s.src}')">Audition (Pitch Jitter)</button>
    </div>`).join('\n')}
  </div>
  <script>
    document.getElementById('bgmVol').oninput = e => document.querySelectorAll('audio.bgm').forEach(a => a.volume = Number(e.target.value));
    document.getElementById('ambVol').oninput = e => document.querySelectorAll('audio.sfx').forEach(a => a.volume = Number(e.target.value));
    function playJitter(src) {
      const a = new Audio(src);
      a.preservesPitch = false;
      a.playbackRate = 0.93 + Math.random() * 0.14;
      a.volume = Number(document.getElementById('ambVol').value);
      a.play();
    }
  </script>
</body>
</html>\n`;

  fs.writeFileSync(absOut, html, 'utf8');
  return { outPath: absOut, genre, musicCount: music.length, soundCount: sounds.length, missingMusic, missingSounds };
}
