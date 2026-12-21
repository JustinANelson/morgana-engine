import { fm, modal, n, ns, pluck } from './sfx-recipe-helpers.mjs';

export const SFX_PRESETS_B = {
  // ===== COZY / FARMING / LIFE SIM =====
  hoe: {
    genre: 'cozy_farming', category: 'farming', description: 'Earthy garden hoe thud & soil scrape',
    duration: 0.24, seed: 1301,
    layers: [
      n(165, 0, 0.12, { freqEnd: 58, wave: 'triangle', gain: 0.46 }),
      ns('brown', 0, 0.18, { filterType: 'bandpass', filterStartHz: 680, filterEndHz: 240, filterQ: 1.0, attack: 0.006, decay: 0.07, sustain: 0.15, release: 0.08, gain: 0.5 }),
      ns('pink', 0.02, 0.16, { filterType: 'bandpass', filterStartHz: 1400, filterEndHz: 620, filterQ: 1.2, gain: 0.22 }),
    ],
  },
  water: {
    genre: 'cozy_farming', category: 'farming', description: 'Gentle watering can pour & droplets',
    duration: 0.42, seed: 1302,
    layers: [
      ns('pink', 0, 0.38, { filterType: 'bandpass', filterStartHz: 1200, filterEndHz: 2200, filterQ: 1.2, modFreq: 14, modDepth: 0.22, attack: 0.03, decay: 0.1, sustain: 0.45, release: 0.14, gain: 0.42 }),
      n(480, 0.06, 0.09, { freqEnd: 920, wave: 'sine', gain: 0.12, pan: -0.25 }),
      n(620, 0.18, 0.09, { freqEnd: 1180, wave: 'sine', gain: 0.11, pan: 0.25 }),
    ],
  },
  seed_plant: {
    genre: 'cozy_farming', category: 'farming', description: 'Soft seed patter & wooden pop',
    duration: 0.22, seed: 1303,
    layers: [
      ns('pink', 0, 0.14, { filterType: 'bandpass', filterStartHz: 1600, filterEndHz: 800, filterQ: 1.5, gain: 0.28 }),
      n(440, 0.03, 0.08, { freqEnd: 680, wave: 'sine', attack: 0.004, decay: 0.03, sustain: 0.05, release: 0.04, gain: 0.24 }),
    ],
  },
  harvest: {
    genre: 'cozy_farming', category: 'farming', description: 'Crisp leaf snap & cheerful pop chime',
    duration: 0.32, seed: 1304,
    layers: [
      ns('pink', 0, 0.14, { filterType: 'bandpass', filterStartHz: 2200, filterEndHz: 950, filterQ: 1.3, gain: 0.32 }),
      fm(587.33, 0.02, 0.16, { modRatio: 2, modIndexStart: 1.0, decayRate: 9, gain: 0.28 }),
      fm(880.0, 0.085, 0.22, { modRatio: 2, modIndexStart: 0.8, decayRate: 7, gain: 0.32 }),
    ],
  },
  crop_rustle: {
    genre: 'cozy_farming', category: 'farming', description: 'Soft breezy leaves rustling',
    duration: 0.32, seed: 1305,
    layers: [
      ns('pink', 0, 0.28, { filterType: 'bandpass', filterStartHz: 2400, filterEndHz: 1300, filterQ: 0.9, modFreq: 16, modDepth: 0.28, attack: 0.04, release: 0.12, gain: 0.3 }),
    ],
  },
  wood_chop: {
    genre: 'cozy_farming', category: 'gathering', description: 'Crisp axe chop into timber',
    duration: 0.26, seed: 1306,
    layers: [
      modal([{ freq: 135, amp: 1, decay: 22 }, { freq: 310, amp: 0.65, decay: 30 }, { freq: 720, amp: 0.35, decay: 44 }], 0, 0.22, { strikeMs: 3, strikeNoise: 0.45, gain: 0.56 }),
      n(180, 0, 0.09, { freqEnd: 62, wave: 'sine', gain: 0.36 }),
    ],
  },
  rock_mine: {
    genre: 'cozy_farming', category: 'gathering', description: 'Pickaxe ring striking stone',
    duration: 0.38, seed: 1307,
    layers: [
      modal([{ freq: 920, amp: 0.7, decay: 18 }, { freq: 2140, amp: 0.6, decay: 22 }, { freq: 3580, amp: 0.35, decay: 32 }], 0, 0.34, { strikeMs: 2.5, strikeNoise: 0.55, gain: 0.46 }),
      n(150, 0, 0.11, { freqEnd: 52, wave: 'sine', gain: 0.38 }),
    ],
    fx: { reverb: 'cavern' },
  },
  wood_creak: {
    genre: 'cozy_farming', category: 'world', description: 'Old farmhouse floorboard/gate creak',
    duration: 0.44, seed: 1308,
    layers: [
      n(138, 0, 0.4, { freqEnd: 94, wave: 'saw', vibratoFreq: 26, vibratoDepth: 0.09, filterType: 'bandpass', filterStartHz: 460, filterEndHz: 320, filterQ: 3.0, attack: 0.04, release: 0.16, gain: 0.28 }),
    ],
  },
  water_splash: {
    genre: 'cozy_farming', category: 'world', description: 'Full pond/pier water splash',
    duration: 0.54, seed: 1309,
    layers: [
      ns('pink', 0, 0.48, { filterType: 'bandpass', filterStartHz: 750, filterEndHz: 2100, filterQ: 1.1, modFreq: 11, modDepth: 0.32, attack: 0.008, decay: 0.16, sustain: 0.22, release: 0.2, gain: 0.52 }),
      ns('white', 0.01, 0.3, { filterType: 'highpass', filterStartHz: 2600, gain: 0.2 }),
      n(280, 0.04, 0.12, { freqEnd: 620, wave: 'sine', gain: 0.16 }),
    ],
  },
  fish_cast: {
    genre: 'cozy_farming', category: 'fishing', description: 'Fishing rod whip whoosh',
    duration: 0.34, seed: 1310,
    layers: [
      ns('pink', 0, 0.28, { filterType: 'bandpass', filterStartHz: 480, filterEndHz: 2900, filterQ: 2.8, attack: 0.03, decay: 0.08, sustain: 0.2, release: 0.12, gain: 0.44 }),
      n(380, 0.04, 0.18, { freqEnd: 940, wave: 'sine', gain: 0.1 }),
    ],
  },
  fish_bite: {
    genre: 'cozy_farming', category: 'fishing', description: 'Exciting bobber plop & alert ping',
    duration: 0.34, seed: 1311,
    layers: [
      n(320, 0, 0.11, { freqEnd: 820, wave: 'sine', gain: 0.36 }),
      ns('pink', 0, 0.18, { filterType: 'bandpass', filterStartHz: 1100, filterEndHz: 2400, gain: 0.28 }),
      fm(1174.66, 0.06, 0.24, { modRatio: 2, modIndexStart: 1.0, decayRate: 8, gain: 0.26 }),
    ],
  },
  fish_reel: {
    genre: 'cozy_farming', category: 'fishing', description: 'Mechanical fishing reel clicking ticks',
    duration: 0.4, seed: 1312,
    layers: [
      modal([{ freq: 1480, amp: 0.7, decay: 75 }], 0.0, 0.04, { strikeNoise: 0.3, gain: 0.34 }),
      modal([{ freq: 1540, amp: 0.7, decay: 75 }], 0.09, 0.04, { strikeNoise: 0.3, gain: 0.34 }),
      modal([{ freq: 1620, amp: 0.7, decay: 75 }], 0.18, 0.04, { strikeNoise: 0.3, gain: 0.34 }),
      modal([{ freq: 1710, amp: 0.7, decay: 75 }], 0.27, 0.04, { strikeNoise: 0.3, gain: 0.34 }),
    ],
  },
  fish_catch: {
    genre: 'cozy_farming', category: 'fishing', description: 'Splash + happy catch triad chime',
    duration: 0.65, seed: 1313,
    layers: [
      ns('pink', 0, 0.28, { filterType: 'bandpass', filterStartHz: 1000, filterEndHz: 2400, gain: 0.28 }),
      fm(659.25, 0.05, 0.28, { modRatio: 2, modIndexStart: 1.0, decayRate: 6, gain: 0.24, pan: -0.2 }),
      fm(880.0, 0.13, 0.32, { modRatio: 2, modIndexStart: 0.9, decayRate: 5, gain: 0.26, pan: 0.0 }),
      fm(1046.5, 0.22, 0.38, { modRatio: 2, modIndexStart: 0.8, decayRate: 4.5, gain: 0.3, pan: 0.2 }),
    ],
    fx: { reverb: 'room' },
  },
  animal_cluck: {
    genre: 'cozy_farming', category: 'animal', description: 'Playful cozy chicken double cluck',
    duration: 0.24, seed: 1314,
    layers: [
      n(640, 0.0, 0.075, { freqEnd: 460, wave: 'triangle', filterType: 'bandpass', filterStartHz: 1100, filterQ: 2.2, gain: 0.4 }),
      n(710, 0.1, 0.09, { freqEnd: 510, wave: 'triangle', filterType: 'bandpass', filterStartHz: 1200, filterQ: 2.2, gain: 0.4 }),
    ],
  },
  animal_moo: {
    genre: 'cozy_farming', category: 'animal', description: 'Warm gentle cow moo',
    duration: 0.72, seed: 1315,
    layers: [
      n(138, 0, 0.68, { freqEnd: 106, wave: 'saw', vibratoFreq: 5.0, vibratoDepth: 0.03, filterType: 'bandpass', filterStartHz: 380, filterEndHz: 260, filterQ: 2.4, attack: 0.09, decay: 0.2, sustain: 0.55, release: 0.22, gain: 0.44 }),
      n(276, 0, 0.64, { freqEnd: 212, wave: 'triangle', filterType: 'lowpass', filterStartHz: 600, attack: 0.1, release: 0.24, gain: 0.18 }),
    ],
    fx: { reverb: 'room' },
  },
  animal_bark: {
    genre: 'cozy_farming', category: 'animal', description: 'Friendly golden farm dog bark',
    duration: 0.24, seed: 1316,
    layers: [
      n(310, 0, 0.15, { freqEnd: 165, wave: 'saw', filterType: 'bandpass', filterStartHz: 780, filterEndHz: 420, filterQ: 2.6, attack: 0.012, decay: 0.06, sustain: 0.15, release: 0.06, drive: 1.5, gain: 0.42 }),
      ns('pink', 0, 0.08, { filterType: 'bandpass', filterStartHz: 1200, filterQ: 1.8, gain: 0.22 }),
    ],
  },
  bell_shop: {
    genre: 'cozy_farming', category: 'world', description: 'Cheerful brass shop door bell',
    duration: 0.75, seed: 1317,
    layers: [
      fm(1568, 0, 0.62, { modRatio: 2.756, modIndexStart: 1.6, decayRate: 4.0, gain: 0.28, pan: -0.15 }),
      fm(1975.5, 0.11, 0.62, { modRatio: 2.756, modIndexStart: 1.4, decayRate: 3.6, gain: 0.28, pan: 0.15 }),
    ],
    fx: { reverb: 'room' },
  },
  mail_arrive: {
    genre: 'cozy_farming', category: 'ui', description: 'Gentle mailbox ding + paper rustle',
    duration: 0.46, seed: 1318,
    layers: [
      ns('pink', 0, 0.12, { filterType: 'bandpass', filterStartHz: 2200, filterQ: 1.4, gain: 0.24 }),
      fm(880, 0.04, 0.36, { modRatio: 2, modIndexStart: 0.9, decayRate: 5.5, gain: 0.28 }),
      fm(1318.5, 0.12, 0.32, { modRatio: 2, modIndexStart: 0.7, decayRate: 5.0, gain: 0.26 }),
    ],
    fx: { reverb: 'room' },
  },

  // ===== DARK ACTION ROGUELIKE =====
  dash_whoosh: {
    genre: 'dark_roguelike', category: 'combat', description: 'Crisp evasive dash air burst',
    duration: 0.28, seed: 1401,
    layers: [
      ns('pink', 0, 0.24, { filterType: 'bandpass', filterStartHz: 2400, filterEndHz: 420, filterQ: 1.9, attack: 0.015, decay: 0.08, sustain: 0.2, release: 0.1, gain: 0.56 }),
      n(220, 0, 0.14, { freqEnd: 85, wave: 'sine', gain: 0.24 }),
    ],
  },
  parry_ring: {
    genre: 'dark_roguelike', category: 'combat', description: 'Crisp resonant perfect-parry bell clash',
    duration: 0.68, seed: 1402,
    layers: [
      modal([{ freq: 1380, amp: 0.9, decay: 5.5 }, { freq: 2790, amp: 0.75, decay: 7.2 }, { freq: 4410, amp: 0.5, decay: 9.5 }], 0, 0.65, { strikeMs: 2.5, strikeNoise: 0.5, gain: 0.52 }),
      fm(880, 0, 0.48, { modRatio: 3.14, modIndexStart: 3.5, decayRate: 6, gain: 0.22 }),
    ],
    fx: { reverb: 'cavern' },
  },
  boss_roar: {
    genre: 'dark_roguelike', category: 'stinger', description: 'Deep terrifying subterranean boss roar',
    duration: 1.35, seed: 1403,
    layers: [
      n(96, 0, 1.25, { freqEnd: 46, wave: 'saw', unison: 4, detuneCents: 30, filterType: 'lowpass', filterStartHz: 1100, filterEndHz: 220, filterQ: 2.6, drive: 2.5, attack: 0.08, decay: 0.35, sustain: 0.52, release: 0.4, gain: 0.46 }),
      ns('brown', 0, 1.2, { filterType: 'bandpass', filterStartHz: 520, filterEndHz: 180, filterQ: 1.6, modFreq: 18, modDepth: 0.3, attack: 0.08, release: 0.35, drive: 1.8, gain: 0.5 }),
      fm(74, 0.02, 1.15, { carrierEndHz: 38, modRatio: 1.5, modIndexStart: 4.5, decayRate: 1.9, gain: 0.3 }),
    ],
    fx: { reverb: 'cavern' },
  },
  trap_trigger: {
    genre: 'dark_roguelike', category: 'world', description: 'Stone pressure-plate snap & spike thrust',
    duration: 0.38, seed: 1404,
    layers: [
      modal([{ freq: 420, amp: 0.8, decay: 38 }, { freq: 1120, amp: 0.5, decay: 46 }], 0, 0.14, { strikeNoise: 0.45, gain: 0.42 }),
      ns('white', 0.06, 0.18, { filterType: 'bandpass', filterStartHz: 2600, filterEndHz: 900, filterQ: 1.4, gain: 0.44 }),
      modal([{ freq: 1620, amp: 0.65, decay: 18 }, { freq: 3280, amp: 0.4, decay: 24 }], 0.07, 0.28, { strikeNoise: 0.35, gain: 0.36 }),
    ],
  },
  bone_rattle: {
    genre: 'dark_roguelike', category: 'combat', description: 'Dry clattering skeleton bones',
    duration: 0.38, seed: 1405,
    layers: [
      modal([{ freq: 920, amp: 0.7, decay: 55 }, { freq: 1860, amp: 0.5, decay: 70 }], 0.0, 0.09, { strikeNoise: 0.35, gain: 0.38, pan: -0.25 }),
      modal([{ freq: 1080, amp: 0.7, decay: 52 }, { freq: 2140, amp: 0.45, decay: 68 }], 0.06, 0.09, { strikeNoise: 0.35, gain: 0.34, pan: 0.2 }),
      modal([{ freq: 840, amp: 0.65, decay: 50 }, { freq: 1720, amp: 0.4, decay: 65 }], 0.14, 0.11, { strikeNoise: 0.3, gain: 0.32, pan: -0.05 }),
    ],
  },
  soul_absorb: {
    genre: 'dark_roguelike', category: 'magic', description: 'Ghostly rising soul siphon',
    duration: 0.72, seed: 1406,
    layers: [
      n(280, 0, 0.66, { freqEnd: 880, wave: 'sine', unison: 3, detuneCents: 24, vibratoFreq: 6.5, vibratoDepth: 0.025, attack: 0.08, release: 0.24, gain: 0.28 }),
      ns('pink', 0, 0.58, { filterType: 'bandpass', filterStartHz: 900, filterEndHz: 2600, filterQ: 3.0, attack: 0.08, release: 0.24, gain: 0.22 }),
    ],
    fx: { reverb: 'cavern' },
  },
  shrine_chime: {
    genre: 'dark_roguelike', category: 'magic', description: 'Sacred resonant bronze temple bowl chime',
    duration: 1.25, seed: 1407,
    layers: [
      fm(293.66, 0, 1.2, { modRatio: 2.756, modIndexStart: 1.8, modIndexEnd: 0.1, modDecay: 2.4, decayRate: 1.8, gain: 0.36 }),
      n(587.33, 0.02, 1.15, { wave: 'sine', attack: 0.04, release: 0.45, gain: 0.2 }),
      n(880.0, 0.06, 1.08, { wave: 'sine', attack: 0.06, release: 0.45, gain: 0.12 }),
    ],
    fx: { reverb: 'cathedral' },
  },
  relic_unlock: {
    genre: 'dark_roguelike', category: 'stinger', description: 'Dramatic dark-fantasy relic chord',
    duration: 1.1, seed: 1408,
    layers: [
      n(220, 0, 1.0, { wave: 'saw', unison: 3, detuneCents: 16, filterType: 'lowpass', filterStartHz: 1400, filterEndHz: 420, attack: 0.06, release: 0.42, gain: 0.26 }),
      fm(440, 0.08, 0.92, { modRatio: 2.0, modIndexStart: 1.6, decayRate: 2.6, gain: 0.26, pan: -0.2 }),
      fm(659.25, 0.18, 0.85, { modRatio: 2.0, modIndexStart: 1.4, decayRate: 2.4, gain: 0.26, pan: 0.2 }),
    ],
    fx: { reverb: 'cathedral' },
  },
  floor_descend: {
    genre: 'dark_roguelike', category: 'world', description: 'Deep stone stair descent boom',
    duration: 0.9, seed: 1409,
    layers: [
      n(110, 0, 0.78, { freqEnd: 38, wave: 'sine', drive: 1.8, gain: 0.56 }),
      ns('brown', 0, 0.85, { filterType: 'lowpass', filterStartHz: 520, filterEndHz: 95, attack: 0.04, decay: 0.28, sustain: 0.3, release: 0.35, gain: 0.52 }),
      fm(164.8, 0.04, 0.76, { carrierEndHz: 110, modRatio: 2.0, modIndexStart: 1.8, decayRate: 2.8, gain: 0.2 }),
    ],
    fx: { reverb: 'cavern' },
  },
  explosion_heavy: {
    genre: 'dark_roguelike', category: 'combat', description: 'Massive cinematic sub-boom explosion',
    duration: 1.15, seed: 1410,
    layers: [
      n(135, 0, 0.65, { freqEnd: 28, wave: 'sine', drive: 2.8, attack: 0.003, decay: 0.22, sustain: 0.18, release: 0.34, gain: 0.68 }),
      ns('brown', 0, 1.08, { filterType: 'lowpass', filterStartHz: 1600, filterEndHz: 110, filterQ: 1.1, attack: 0.004, decay: 0.32, sustain: 0.32, release: 0.48, drive: 2.0, gain: 0.66 }),
      ns('white', 0, 0.26, { filterType: 'bandpass', filterStartHz: 2200, filterEndHz: 500, gain: 0.42 }),
    ],
    fx: { reverb: 'cavern' },
  },

  // ===== SCI-FI / CYBERPUNK / TERMINAL =====
  laser_shot: {
    genre: 'scifi_cyberpunk', category: 'combat', description: 'Punchy energy blaster pew with sub kick',
    duration: 0.28, seed: 1501,
    layers: [
      fm(1420, 0, 0.22, { carrierEndHz: 140, pitchCurve: 0.5, modRatio: 2.0, modIndexStart: 3.2, modDecay: 14, decayRate: 10, gain: 0.4 }),
      n(1180, 0, 0.2, { freqEnd: 92, pitchCurve: 0.55, wave: 'saw', filterType: 'lowpass', filterStartHz: 4200, filterEndHz: 320, filterQ: 2.4, drive: 1.5, gain: 0.34 }),
    ],
    fx: { delay: { delayMsL: 70, delayMsR: 110, feedback: 0.22, wet: 0.12 } },
  },
  plasma_burst: {
    genre: 'scifi_cyberpunk', category: 'combat', description: 'Heavy crackling plasma cannon blast',
    duration: 0.52, seed: 1502,
    layers: [
      n(280, 0, 0.42, { freqEnd: 46, wave: 'saw', unison: 3, detuneCents: 22, filterType: 'lowpass', filterStartHz: 3200, filterEndHz: 190, filterQ: 3.5, drive: 2.2, gain: 0.46 }),
      ns('white', 0, 0.34, { filterType: 'bandpass', filterStartHz: 2400, filterEndHz: 480, bitcrushBits: 7, gain: 0.32 }),
    ],
    fx: { reverb: 'chamber' },
  },
  railgun_charge: {
    genre: 'scifi_cyberpunk', category: 'combat', description: 'Rising electromagnetic capacitor whine',
    duration: 0.85, seed: 1503,
    layers: [
      n(140, 0, 0.82, { freqEnd: 1680, pitchCurve: 1.4, wave: 'saw', unison: 2, detuneCents: 14, filterType: 'bandpass', filterStartHz: 260, filterEndHz: 3800, filterQ: 4.0, attack: 0.08, sustain: 0.7, release: 0.08, gain: 0.38 }),
      fm(220, 0, 0.82, { carrierEndHz: 1120, pitchCurve: 1.3, modRatio: 3.0, modIndexStart: 0.8, modIndexEnd: 0.5, modDecay: 0.8, decayRate: 0.6, gain: 0.2 }),
    ],
  },
  shield_recharge: {
    genre: 'scifi_cyberpunk', category: 'magic', description: 'Clean sci-fi deflector shield power-up sweep',
    duration: 0.68, seed: 1504,
    layers: [
      n(220, 0, 0.64, { freqEnd: 880, wave: 'triangle', unison: 3, detuneCents: 16, filterType: 'lowpass', filterStartHz: 500, filterEndHz: 3600, attack: 0.06, release: 0.22, gain: 0.32 }),
      fm(440, 0.05, 0.58, { carrierEndHz: 1320, modRatio: 2.0, modIndexStart: 1.2, decayRate: 3.0, gain: 0.22 }),
    ],
    fx: { chorus: { wet: 0.35 }, reverb: 'room' },
  },
  terminal_key: {
    genre: 'scifi_cyberpunk', category: 'ui', description: 'Crisp mechanical terminal keypress blip',
    duration: 0.06, seed: 1505,
    layers: [
      n(1420, 0, 0.038, { freqEnd: 980, wave: 'pulse', duty: 0.25, filterType: 'bandpass', filterStartHz: 1800, filterQ: 2.0, gain: 0.3 }),
      modal([{ freq: 2400, amp: 0.5, decay: 95 }], 0, 0.04, { strikeNoise: 0.3, gain: 0.25 }),
    ],
  },
  terminal_alert: {
    genre: 'scifi_cyberpunk', category: 'ui', description: 'Dual-tone amber terminal warning alert',
    duration: 0.36, seed: 1506,
    layers: [
      n(880, 0.0, 0.14, { wave: 'pulse', duty: 0.3, filterType: 'lowpass', filterStartHz: 2600, gain: 0.3 }),
      n(660, 0.16, 0.18, { wave: 'pulse', duty: 0.3, filterType: 'lowpass', filterStartHz: 2200, gain: 0.3 }),
    ],
  },
  terminal_boot: {
    genre: 'scifi_cyberpunk', category: 'stinger', description: 'Warm analog synth workstation boot chime',
    duration: 0.85, seed: 1507,
    layers: [
      n(261.63, 0.0, 0.78, { wave: 'saw', unison: 3, detuneCents: 14, filterType: 'lowpass', filterStartHz: 600, filterEndHz: 2200, attack: 0.12, release: 0.32, gain: 0.24 }),
      n(392.0, 0.08, 0.72, { wave: 'saw', unison: 2, detuneCents: 12, filterType: 'lowpass', filterStartHz: 700, filterEndHz: 2400, attack: 0.1, release: 0.3, gain: 0.2 }),
      fm(1046.5, 0.22, 0.55, { modRatio: 2, modIndexStart: 1.0, decayRate: 4.5, gain: 0.22 }),
    ],
    fx: { chorus: { wet: 0.3 }, reverb: 'chamber' },
  },
  airlock_hiss: {
    genre: 'scifi_cyberpunk', category: 'world', description: 'Pressurized sci-fi pneumatic door hiss',
    duration: 0.72, seed: 1508,
    layers: [
      ns('white', 0, 0.65, { filterType: 'bandpass', filterStartHz: 4200, filterEndHz: 1100, filterQ: 1.6, attack: 0.015, decay: 0.22, sustain: 0.32, release: 0.28, gain: 0.4 }),
      n(110, 0.02, 0.3, { freqEnd: 52, wave: 'triangle', gain: 0.3 }),
    ],
    fx: { reverb: 'chamber' },
  },
  mech_step: {
    genre: 'scifi_cyberpunk', category: 'footstep', description: 'Heavy hydraulic robot footstep',
    duration: 0.28, seed: 1509,
    layers: [
      n(120, 0, 0.16, { freqEnd: 38, wave: 'sine', drive: 2.0, gain: 0.58 }),
      modal([{ freq: 260, amp: 0.6, decay: 22 }, { freq: 640, amp: 0.4, decay: 28 }], 0, 0.22, { strikeNoise: 0.35, gain: 0.34 }),
      ns('white', 0.02, 0.14, { filterType: 'highpass', filterStartHz: 3200, gain: 0.18 }),
    ],
  },
  glitch_static: {
    genre: 'scifi_cyberpunk', category: 'ui', description: 'Bitcrushed digital data glitch burst',
    duration: 0.26, seed: 1510,
    layers: [
      ns('lfsr', 0, 0.12, { lfsrDiv: 3, bitcrushBits: 5, filterType: 'bandpass', filterStartHz: 1800, gain: 0.36 }),
      n(640, 0.03, 0.08, { freqEnd: 210, wave: 'square', bitcrushBits: 4, sampleRateDiv: 6, gain: 0.32 }),
      ns('white', 0.12, 0.1, { bitcrushBits: 4, filterType: 'highpass', filterStartHz: 1200, gain: 0.28 }),
    ],
  },
  hologram_hum: {
    genre: 'scifi_cyberpunk', category: 'world', description: 'Shimmering holographic emitter pulse',
    duration: 0.64, seed: 1511,
    layers: [
      n(196, 0, 0.6, { wave: 'triangle', unison: 3, detuneCents: 20, tremoloFreq: 9, tremoloDepth: 0.3, attack: 0.06, release: 0.22, gain: 0.3 }),
      fm(392, 0, 0.58, { modRatio: 3.0, modIndexStart: 1.5, decayRate: 3.0, gain: 0.18 }),
    ],
    fx: { chorus: { wet: 0.4 } },
  },
  data_upload: {
    genre: 'scifi_cyberpunk', category: 'ui', description: 'Fast ascending packet-stream chirp sequence',
    duration: 0.42, seed: 1512,
    layers: [
      n(640, 0.0, 0.07, { freqEnd: 960, wave: 'pulse', duty: 0.25, gain: 0.26 }),
      n(880, 0.08, 0.07, { freqEnd: 1320, wave: 'pulse', duty: 0.25, gain: 0.26 }),
      n(1174, 0.16, 0.07, { freqEnd: 1760, wave: 'pulse', duty: 0.25, gain: 0.26 }),
      fm(1568, 0.24, 0.16, { modRatio: 2, modIndexStart: 0.8, decayRate: 8, gain: 0.24 }),
    ],
  },

  // ===== HORROR / MYSTERY =====
  heartbeat_thump: {
    genre: 'horror_mystery', category: 'tension', description: 'Low resonant lub-dub heartbeat',
    duration: 0.72, seed: 1601,
    layers: [
      n(74, 0.0, 0.22, { freqEnd: 38, wave: 'sine', drive: 1.6, attack: 0.015, decay: 0.08, sustain: 0.12, release: 0.1, gain: 0.68 }),
      n(68, 0.24, 0.26, { freqEnd: 34, wave: 'sine', drive: 1.4, attack: 0.015, decay: 0.09, sustain: 0.12, release: 0.12, gain: 0.56 }),
    ],
  },
  whisper_eerie: {
    genre: 'horror_mystery', category: 'tension', description: 'Breathy phantom whisper swell',
    duration: 0.92, seed: 1602,
    layers: [
      ns('pink', 0, 0.88, { filterType: 'bandpass', filterStartHz: 1400, filterEndHz: 2600, filterQ: 4.5, modFreq: 7, modDepth: 0.35, attack: 0.22, release: 0.32, gain: 0.36, pan: -0.35 }),
      ns('white', 0.08, 0.78, { filterType: 'bandpass', filterStartHz: 2200, filterEndHz: 1200, filterQ: 4.0, attack: 0.2, release: 0.32, gain: 0.24, pan: 0.35 }),
    ],
    fx: { reverb: 'cathedral' },
  },
  floorboard_creak: {
    genre: 'horror_mystery', category: 'world', description: 'Long eerie haunted wooden creak',
    duration: 0.75, seed: 1603,
    layers: [
      n(168, 0, 0.68, { freqEnd: 112, wave: 'saw', vibratoFreq: 19, vibratoDepth: 0.12, filterType: 'bandpass', filterStartHz: 620, filterEndHz: 340, filterQ: 4.2, attack: 0.08, release: 0.24, gain: 0.32 }),
    ],
    fx: { reverb: 'hall' },
  },
  metal_scrape: {
    genre: 'horror_mystery', category: 'tension', description: 'Chilling dissonant bowed-metal scrape',
    duration: 0.82, seed: 1604,
    layers: [
      fm(740, 0, 0.78, { carrierEndHz: 685, modRatio: 2.71, modIndexStart: 3.4, decayRate: 2.0, attack: 0.08, gain: 0.24 }),
      ns('white', 0, 0.74, { filterType: 'bandpass', filterStartHz: 3400, filterEndHz: 1900, filterQ: 6.5, attack: 0.08, release: 0.28, gain: 0.26 }),
    ],
    fx: { reverb: 'cavern' },
  },
  jump_stinger: {
    genre: 'horror_mystery', category: 'stinger', description: 'Sharp dissonant horror string scare chord',
    duration: 0.95, seed: 1605,
    layers: [
      n(466.16, 0, 0.88, { wave: 'saw', unison: 3, detuneCents: 24, filterType: 'bandpass', filterStartHz: 1800, filterEndHz: 900, filterQ: 1.8, attack: 0.008, release: 0.42, gain: 0.28 }),
      n(493.88, 0, 0.88, { wave: 'saw', unison: 3, detuneCents: 26, filterType: 'bandpass', filterStartHz: 2100, filterEndHz: 1100, filterQ: 1.8, attack: 0.008, release: 0.42, gain: 0.26 }),
      n(92, 0, 0.55, { freqEnd: 40, wave: 'saw', drive: 2.4, filterType: 'lowpass', filterStartHz: 600, filterEndHz: 120, gain: 0.48 }),
    ],
    fx: { reverb: 'cathedral' },
  },
  clock_tick: {
    genre: 'horror_mystery', category: 'world', description: 'Crisp antique grandfather clock tick',
    duration: 0.14, seed: 1606,
    layers: [
      modal([{ freq: 1420, amp: 0.8, decay: 62 }, { freq: 2890, amp: 0.45, decay: 85 }], 0, 0.08, { strikeNoise: 0.35, gain: 0.46 }),
    ],
    fx: { reverb: 'chamber' },
  },
  match_strike: {
    genre: 'horror_mystery', category: 'world', description: 'Dry phosphorus scrape & soft flame puff',
    duration: 0.42, seed: 1607,
    layers: [
      ns('white', 0, 0.16, { filterType: 'bandpass', filterStartHz: 3200, filterEndHz: 5200, filterQ: 2.2, attack: 0.008, release: 0.06, gain: 0.38 }),
      ns('pink', 0.12, 0.26, { filterType: 'lowpass', filterStartHz: 950, filterEndHz: 380, attack: 0.02, release: 0.14, gain: 0.3 }),
    ],
  },
  ghost_wail: {
    genre: 'horror_mystery', category: 'tension', description: 'Mournful hollow spectral wail',
    duration: 1.1, seed: 1608,
    layers: [
      n(523.25, 0, 1.04, { freqEnd: 392.0, wave: 'sine', unison: 2, detuneCents: 22, vibratoFreq: 5.2, vibratoDepth: 0.035, attack: 0.22, release: 0.42, gain: 0.28 }),
      ns('pink', 0, 0.96, { filterType: 'bandpass', filterStartHz: 1100, filterEndHz: 680, filterQ: 5.0, attack: 0.2, release: 0.4, gain: 0.2 }),
    ],
    fx: { reverb: 'cathedral' },
  },

  // ===== RETRO 8/16-BIT CHIPTUNE =====
  retro_jump: {
    genre: 'retro_chiptune', category: 'action', description: 'Classic 8-bit rising pulse jump',
    duration: 0.22, seed: 1701,
    layers: [
      n(240, 0, 0.2, { freqEnd: 740, pitchCurve: 0.75, wave: 'pulse', duty: 0.25, attack: 0.002, decay: 0.04, sustain: 0.7, release: 0.04, gain: 0.38 }),
    ],
  },
  retro_coin: {
    genre: 'retro_chiptune', category: 'item', description: 'Classic 8-bit B5->E6 coin blip',
    duration: 0.3, seed: 1702,
    layers: [
      n(987.77, 0.0, 0.075, { wave: 'square', attack: 0.002, decay: 0.01, sustain: 0.9, release: 0.01, gain: 0.34 }),
      n(1318.51, 0.07, 0.21, { wave: 'square', attack: 0.002, decay: 0.08, sustain: 0.4, release: 0.08, gain: 0.34 }),
    ],
  },
  retro_laser: {
    genre: 'retro_chiptune', category: 'combat', description: 'Arcade descending square pew',
    duration: 0.2, seed: 1703,
    layers: [
      n(1240, 0, 0.18, { freqEnd: 150, pitchCurve: 0.65, wave: 'square', attack: 0.002, decay: 0.05, sustain: 0.45, release: 0.04, gain: 0.36 }),
    ],
  },
  retro_explosion: {
    genre: 'retro_chiptune', category: 'combat', description: 'Authentic NES LFSR crunch explosion',
    duration: 0.46, seed: 1704,
    layers: [
      ns('lfsr', 0, 0.44, { lfsrDiv: 6, shortMode: false, filterType: 'lowpass', filterStartHz: 2600, filterEndHz: 320, attack: 0.002, decay: 0.16, sustain: 0.35, release: 0.18, bitcrushBits: 5, gain: 0.46 }),
    ],
  },
  retro_powerup: {
    genre: 'retro_chiptune', category: 'stinger', description: 'Fast 8-bit ascending arpeggio power-up',
    duration: 0.56, seed: 1705,
    layers: [
      n(392.0, 0.0, 0.08, { wave: 'pulse', duty: 0.25, sustain: 0.85, gain: 0.3 }),
      n(493.88, 0.07, 0.08, { wave: 'pulse', duty: 0.25, sustain: 0.85, gain: 0.3 }),
      n(587.33, 0.14, 0.08, { wave: 'pulse', duty: 0.25, sustain: 0.85, gain: 0.3 }),
      n(783.99, 0.21, 0.08, { wave: 'pulse', duty: 0.25, sustain: 0.85, gain: 0.3 }),
      n(987.77, 0.28, 0.08, { wave: 'pulse', duty: 0.25, sustain: 0.85, gain: 0.3 }),
      n(1174.66, 0.35, 0.19, { wave: 'square', sustain: 0.65, release: 0.08, gain: 0.34 }),
    ],
  },
  retro_hurt: {
    genre: 'retro_chiptune', category: 'combat', description: 'Punchy retro damage blip',
    duration: 0.22, seed: 1706,
    layers: [
      n(360, 0, 0.16, { freqEnd: 88, wave: 'saw', bitcrushBits: 5, sampleRateDiv: 4, gain: 0.4 }),
      ns('lfsr', 0, 0.12, { lfsrDiv: 4, gain: 0.24 }),
    ],
  },
  retro_select: {
    genre: 'retro_chiptune', category: 'ui', description: 'Short crisp chiptune cursor blip',
    duration: 0.07, seed: 1707,
    layers: [
      n(880, 0, 0.055, { wave: 'pulse', duty: 0.25, attack: 0.001, decay: 0.02, sustain: 0.5, release: 0.02, gain: 0.3 }),
    ],
  },
  retro_confirm: {
    genre: 'retro_chiptune', category: 'ui', description: 'Classic 8-bit menu confirm chime',
    duration: 0.22, seed: 1708,
    layers: [
      n(523.25, 0.0, 0.07, { wave: 'pulse', duty: 0.25, sustain: 0.8, gain: 0.3 }),
      n(783.99, 0.065, 0.14, { wave: 'pulse', duty: 0.25, sustain: 0.55, release: 0.05, gain: 0.32 }),
    ],
  },
};
