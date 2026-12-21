import { fm, modal, n, ns, pluck } from './sfx-recipe-helpers.mjs';

export const SFX_PRESETS_A = {
  // ===== CORE UI =====
  ui_click: {
    genre: 'core_ui', category: 'ui', description: 'Crisp tactile wooden/glass UI click',
    duration: 0.08, seed: 1001,
    layers: [
      modal([{ freq: 1180, amp: 0.8, decay: 65 }, { freq: 2140, amp: 0.4, decay: 90 }], 0, 0.06, { strikeMs: 1.5, strikeNoise: 0.35, gain: 0.45 }),
      n(520, 0, 0.045, { freqEnd: 240, wave: 'sine', attack: 0.001, decay: 0.02, sustain: 0.05, release: 0.02, gain: 0.35 }),
    ],
  },
  ui_hover: {
    genre: 'core_ui', category: 'ui', description: 'Subtle airy hover tick',
    duration: 0.05, seed: 1002,
    layers: [
      n(1680, 0, 0.035, { freqEnd: 1420, wave: 'sine', attack: 0.002, decay: 0.015, sustain: 0.05, release: 0.015, gain: 0.24 }),
      ns('pink', 0, 0.025, { filterType: 'highpass', filterStartHz: 2400, gain: 0.14 }),
    ],
  },
  ui_confirm: {
    genre: 'core_ui', category: 'ui', description: 'Warm ascending two-note confirmation chime',
    duration: 0.32, seed: 1003,
    layers: [
      fm(523.25, 0, 0.16, { modRatio: 2, modIndexStart: 1.4, decayRate: 7.5, gain: 0.32, pan: -0.15 }),
      fm(783.99, 0.065, 0.24, { modRatio: 2, modIndexStart: 1.1, decayRate: 5.5, gain: 0.36, pan: 0.15 }),
      n(1046.5, 0.07, 0.22, { wave: 'sine', attack: 0.008, decay: 0.08, sustain: 0.12, release: 0.1, gain: 0.14 }),
    ],
    fx: { reverb: { roomSize: 0.65, wet: 0.16 } },
  },
  ui_cancel: {
    genre: 'core_ui', category: 'ui', description: 'Soft descending cancel tone',
    duration: 0.2, seed: 1004,
    layers: [
      n(493.88, 0, 0.09, { freqEnd: 415, wave: 'triangle', filterType: 'lowpass', filterStartHz: 1800, gain: 0.34 }),
      n(349.23, 0.06, 0.12, { freqEnd: 290, wave: 'sine', gain: 0.3 }),
    ],
  },
  ui_open: {
    genre: 'core_ui', category: 'ui', description: 'Quick parchment/panel open swoosh + chime',
    duration: 0.22, seed: 1005,
    layers: [
      ns('pink', 0, 0.14, { filterType: 'bandpass', filterStartHz: 600, filterEndHz: 2600, filterQ: 1.5, attack: 0.02, decay: 0.06, sustain: 0.15, release: 0.05, gain: 0.28 }),
      n(440, 0.04, 0.16, { freqEnd: 660, wave: 'sine', attack: 0.01, decay: 0.06, sustain: 0.1, release: 0.07, gain: 0.22 }),
    ],
  },
  ui_close: {
    genre: 'core_ui', category: 'ui', description: 'Quick panel close swoosh',
    duration: 0.18, seed: 1006,
    layers: [
      ns('pink', 0, 0.13, { filterType: 'bandpass', filterStartHz: 2200, filterEndHz: 520, filterQ: 1.5, attack: 0.01, decay: 0.05, sustain: 0.12, release: 0.06, gain: 0.26 }),
      n(520, 0, 0.12, { freqEnd: 280, wave: 'sine', attack: 0.004, decay: 0.05, sustain: 0.05, release: 0.05, gain: 0.18 }),
    ],
  },
  ui_error: {
    genre: 'core_ui', category: 'ui', description: 'Muted dissonant buzz for invalid action',
    duration: 0.24, seed: 1007,
    layers: [
      n(185, 0, 0.11, { wave: 'saw', filterType: 'lowpass', filterStartHz: 950, filterEndHz: 500, gain: 0.28 }),
      n(174, 0.09, 0.13, { wave: 'saw', filterType: 'lowpass', filterStartHz: 850, filterEndHz: 420, gain: 0.3 }),
    ],
  },
  chat_ping: {
    genre: 'core_ui', category: 'ui', description: 'Gentle glass bell notification ping',
    duration: 0.36, seed: 1008,
    layers: [
      fm(1046.5, 0, 0.32, { modRatio: 3.0, modIndexStart: 1.2, modIndexEnd: 0.05, modDecay: 10, decayRate: 6, gain: 0.28 }),
      n(1567.98, 0.04, 0.28, { wave: 'sine', attack: 0.005, decay: 0.08, sustain: 0.08, release: 0.16, gain: 0.16 }),
    ],
    fx: { reverb: { roomSize: 0.72, wet: 0.22 } },
  },

  // ===== SURFACE FOOTSTEPS =====
  footstep: {
    genre: 'footsteps', category: 'footstep', description: 'Neutral soft dirt footstep',
    duration: 0.14, seed: 1101,
    layers: [
      n(120, 0, 0.075, { freqEnd: 52, wave: 'sine', attack: 0.003, decay: 0.03, sustain: 0.05, release: 0.03, gain: 0.38 }),
      ns('pink', 0.005, 0.1, { filterType: 'bandpass', filterStartHz: 750, filterEndHz: 380, filterQ: 1.1, attack: 0.006, decay: 0.045, sustain: 0.1, release: 0.04, gain: 0.36 }),
    ],
  },
  footstep_grass: {
    genre: 'footsteps', category: 'footstep', description: 'Soft leafy grass rustle step',
    duration: 0.16, seed: 1102,
    layers: [
      ns('pink', 0, 0.12, { filterType: 'bandpass', filterStartHz: 1900, filterEndHz: 1100, filterQ: 0.9, attack: 0.015, decay: 0.05, sustain: 0.18, release: 0.05, gain: 0.34 }),
      ns('white', 0.01, 0.11, { filterType: 'highpass', filterStartHz: 3400, attack: 0.012, decay: 0.04, sustain: 0.1, release: 0.04, gain: 0.14 }),
      n(105, 0, 0.06, { freqEnd: 55, wave: 'sine', gain: 0.2 }),
    ],
  },
  footstep_wood: {
    genre: 'footsteps', category: 'footstep', description: 'Hollow wooden plank boot thud',
    duration: 0.14, seed: 1103,
    layers: [
      modal([{ freq: 145, amp: 1, decay: 26 }, { freq: 295, amp: 0.55, decay: 38 }, { freq: 620, amp: 0.25, decay: 55 }], 0, 0.12, { strikeMs: 2.5, strikeNoise: 0.22, gain: 0.52 }),
      ns('brown', 0, 0.05, { filterType: 'bandpass', filterStartHz: 420, filterQ: 2.0, gain: 0.22 }),
    ],
    fx: { reverb: { roomSize: 0.52, wet: 0.12 } },
  },
  footstep_stone: {
    genre: 'footsteps', category: 'footstep', description: 'Crisp cobblestone/flagstone boot click',
    duration: 0.12, seed: 1104,
    layers: [
      modal([{ freq: 480, amp: 0.65, decay: 52 }, { freq: 1180, amp: 0.55, decay: 72 }, { freq: 2450, amp: 0.35, decay: 95 }], 0, 0.09, { strikeMs: 1.8, strikeNoise: 0.45, gain: 0.48 }),
      n(180, 0, 0.05, { freqEnd: 65, wave: 'sine', gain: 0.25 }),
    ],
    fx: { reverb: { roomSize: 0.62, wet: 0.14 } },
  },
  footstep_water: {
    genre: 'footsteps', category: 'footstep', description: 'Shallow puddle splash step',
    duration: 0.24, seed: 1105,
    layers: [
      ns('pink', 0, 0.2, { filterType: 'bandpass', filterStartHz: 900, filterEndHz: 2600, filterQ: 1.4, modFreq: 19, modDepth: 0.35, attack: 0.006, decay: 0.08, sustain: 0.2, release: 0.09, gain: 0.46 }),
      n(380, 0.01, 0.09, { freqEnd: 820, wave: 'sine', gain: 0.16 }),
      n(540, 0.045, 0.08, { freqEnd: 1120, wave: 'sine', gain: 0.12 }),
    ],
  },
  footstep_snow: {
    genre: 'footsteps', category: 'footstep', description: 'Crisp packed snow crunch',
    duration: 0.19, seed: 1106,
    layers: [
      ns('white', 0, 0.15, { filterType: 'bandpass', filterStartHz: 2600, filterEndHz: 1400, filterQ: 1.1, modFreq: 42, modDepth: 0.35, attack: 0.018, decay: 0.06, sustain: 0.2, release: 0.06, gain: 0.3 }),
      ns('pink', 0.005, 0.14, { filterType: 'lowpass', filterStartHz: 900, attack: 0.015, decay: 0.05, sustain: 0.15, release: 0.06, gain: 0.25 }),
    ],
  },
  footstep_soil: {
    genre: 'footsteps', category: 'footstep', description: 'Soft tilled garden soil step',
    duration: 0.15, seed: 1107,
    layers: [
      n(95, 0, 0.07, { freqEnd: 46, wave: 'sine', gain: 0.3 }),
      ns('brown', 0, 0.12, { filterType: 'bandpass', filterStartHz: 520, filterEndHz: 260, filterQ: 0.9, attack: 0.008, decay: 0.05, sustain: 0.12, release: 0.05, gain: 0.42 }),
    ],
  },
  footstep_sand: {
    genre: 'footsteps', category: 'footstep', description: 'Dry shifting beach/desert sand step',
    duration: 0.19, seed: 1108,
    layers: [
      ns('white', 0, 0.16, { filterType: 'bandpass', filterStartHz: 3200, filterEndHz: 1800, filterQ: 0.85, attack: 0.025, decay: 0.06, sustain: 0.22, release: 0.07, gain: 0.26 }),
      ns('pink', 0, 0.12, { filterType: 'lowpass', filterStartHz: 650, gain: 0.2 }),
    ],
  },
  footstep_metal: {
    genre: 'footsteps', category: 'footstep', description: 'Hollow industrial grate/steel step',
    duration: 0.19, seed: 1109,
    layers: [
      modal([{ freq: 290, amp: 0.7, decay: 22 }, { freq: 740, amp: 0.55, decay: 28 }, { freq: 1620, amp: 0.35, decay: 42 }, { freq: 2890, amp: 0.2, decay: 58 }], 0, 0.17, { strikeMs: 2, strikeNoise: 0.35, gain: 0.46 }),
    ],
    fx: { reverb: { roomSize: 0.74, wet: 0.18 } },
  },
  footstep_carpet: {
    genre: 'footsteps', category: 'footstep', description: 'Muffled plush rug/carpet footstep',
    duration: 0.12, seed: 1110,
    layers: [
      n(82, 0, 0.06, { freqEnd: 42, wave: 'sine', gain: 0.28 }),
      ns('brown', 0, 0.09, { filterType: 'lowpass', filterStartHz: 420, filterQ: 0.7, gain: 0.28 }),
    ],
  },

  // ===== FANTASY RPG / MMORPG =====
  swing: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Fast blade/weapon air whoosh',
    duration: 0.24, seed: 1201,
    layers: [
      ns('pink', 0, 0.18, { filterType: 'bandpass', filterStartHz: 420, filterEndHz: 2400, filterQ: 2.2, attack: 0.025, decay: 0.06, sustain: 0.25, release: 0.08, gain: 0.55 }),
      ns('white', 0.02, 0.14, { filterType: 'highpass', filterStartHz: 2800, attack: 0.02, decay: 0.05, sustain: 0.1, release: 0.06, gain: 0.18 }),
      n(240, 0, 0.12, { freqEnd: 110, wave: 'triangle', gain: 0.14 }),
    ],
  },
  sword_swing: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Steel sword arc whoosh with subtle ring',
    duration: 0.26, seed: 1202,
    layers: [
      ns('pink', 0, 0.2, { filterType: 'bandpass', filterStartHz: 360, filterEndHz: 2800, filterQ: 2.6, attack: 0.022, decay: 0.07, sustain: 0.25, release: 0.09, gain: 0.56 }),
      fm(1860, 0.02, 0.18, { carrierEndHz: 1420, modRatio: 2.71, modIndexStart: 1.6, decayRate: 14, gain: 0.11 }),
    ],
  },
  hit: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Punchy meaty combat impact',
    duration: 0.24, seed: 1203,
    layers: [
      n(180, 0, 0.14, { freqEnd: 46, wave: 'sine', pitchCurve: 0.55, drive: 1.8, attack: 0.002, decay: 0.06, sustain: 0.1, release: 0.06, gain: 0.65 }),
      ns('pink', 0, 0.11, { filterType: 'bandpass', filterStartHz: 1500, filterEndHz: 420, filterQ: 1.0, attack: 0.002, decay: 0.04, sustain: 0.08, release: 0.05, gain: 0.45 }),
    ],
  },
  sword_hit: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Blade slash impact with crisp metallic bite',
    duration: 0.28, seed: 1204,
    layers: [
      n(210, 0, 0.13, { freqEnd: 52, wave: 'triangle', drive: 1.6, gain: 0.55 }),
      modal([{ freq: 1420, amp: 0.5, decay: 26 }, { freq: 2980, amp: 0.35, decay: 36 }], 0, 0.18, { strikeMs: 2, strikeNoise: 0.4, gain: 0.3 }),
      ns('white', 0, 0.1, { filterType: 'bandpass', filterStartHz: 2200, filterEndHz: 700, filterQ: 1.1, gain: 0.36 }),
    ],
  },
  sword_clash: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Ringing steel-on-steel parry clash',
    duration: 0.55, seed: 1205,
    layers: [
      modal([
        { freq: 1120, amp: 0.8, decay: 8 }, { freq: 2370, amp: 0.7, decay: 10 },
        { freq: 3810, amp: 0.5, decay: 14 }, { freq: 5240, amp: 0.32, decay: 18 },
      ], 0, 0.52, { strikeMs: 3, strikeNoise: 0.55, pitchJitter: 0.02, gain: 0.54 }),
      fm(1480, 0, 0.38, { modRatio: 3.41, modIndexStart: 4.2, modDecay: 12, decayRate: 7, gain: 0.22 }),
    ],
    fx: { reverb: { roomSize: 0.72, wet: 0.2 } },
  },
  sword_blocked: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Deflected blade thud + metallic ping',
    duration: 0.34, seed: 1206,
    layers: [
      modal([{ freq: 780, amp: 0.85, decay: 14 }, { freq: 1690, amp: 0.55, decay: 18 }, { freq: 2940, amp: 0.3, decay: 26 }], 0, 0.3, { strikeMs: 2.5, strikeNoise: 0.45, gain: 0.5 }),
      n(160, 0, 0.1, { freqEnd: 62, wave: 'sine', gain: 0.38 }),
    ],
  },
  crit: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Explosive critical hit with harmonic zing',
    duration: 0.46, seed: 1207,
    layers: [
      n(240, 0, 0.22, { freqEnd: 38, wave: 'saw', filterType: 'lowpass', filterStartHz: 1800, filterEndHz: 180, drive: 2.4, gain: 0.56 }),
      modal([{ freq: 1320, amp: 0.7, decay: 10 }, { freq: 2640, amp: 0.6, decay: 12 }, { freq: 4180, amp: 0.45, decay: 16 }], 0, 0.4, { strikeMs: 3, strikeNoise: 0.6, gain: 0.36 }),
      ns('white', 0, 0.18, { filterType: 'bandpass', filterStartHz: 2800, filterEndHz: 500, gain: 0.42 }),
    ],
    fx: { reverb: { roomSize: 0.75, wet: 0.2 } },
  },
  bow_attack: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Bowstring twang + arrow whistle',
    duration: 0.32, seed: 1208,
    layers: [
      pluck(195, 0, 0.24, { brightness: 0.7, pickPos: 0.18, gain: 0.52 }),
      ns('white', 0.025, 0.24, { filterType: 'bandpass', filterStartHz: 3200, filterEndHz: 1100, filterQ: 3.4, attack: 0.015, decay: 0.08, sustain: 0.18, release: 0.12, gain: 0.3 }),
    ],
  },
  bow_hit: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Arrow thunk impact',
    duration: 0.18, seed: 1209,
    layers: [
      n(290, 0, 0.08, { freqEnd: 78, wave: 'triangle', gain: 0.5 }),
      modal([{ freq: 340, amp: 0.8, decay: 38 }, { freq: 880, amp: 0.35, decay: 60 }], 0, 0.12, { strikeMs: 2, strikeNoise: 0.35, gain: 0.35 }),
    ],
  },
  bow_blocked: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Arrow glancing off shield/wood',
    duration: 0.22, seed: 1210,
    layers: [
      modal([{ freq: 420, amp: 0.75, decay: 26 }, { freq: 1180, amp: 0.45, decay: 35 }], 0, 0.18, { strikeMs: 2, strikeNoise: 0.4, gain: 0.44 }),
      pluck(320, 0.01, 0.16, { brightness: 0.8, gain: 0.24 }),
    ],
  },
  shield_block: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Heavy oak-and-iron shield thud',
    duration: 0.32, seed: 1211,
    layers: [
      modal([{ freq: 175, amp: 1, decay: 18 }, { freq: 410, amp: 0.6, decay: 24 }, { freq: 980, amp: 0.4, decay: 28 }], 0, 0.28, { strikeMs: 3, strikeNoise: 0.4, gain: 0.56 }),
      n(130, 0, 0.12, { freqEnd: 48, wave: 'sine', gain: 0.42 }),
    ],
    fx: { reverb: { roomSize: 0.65, wet: 0.16 } },
  },
  armor_clank: {
    genre: 'fantasy_rpg', category: 'combat', description: 'Layered plate-armor clink',
    duration: 0.34, seed: 1212,
    layers: [
      modal([{ freq: 640, amp: 0.7, decay: 18 }, { freq: 1420, amp: 0.5, decay: 22 }, { freq: 2710, amp: 0.3, decay: 30 }], 0, 0.22, { strikeNoise: 0.35, gain: 0.36, pan: -0.2 }),
      modal([{ freq: 720, amp: 0.6, decay: 20 }, { freq: 1680, amp: 0.45, decay: 26 }], 0.055, 0.24, { strikeNoise: 0.3, gain: 0.32, pan: 0.2 }),
    ],
  },
  spell: {
    genre: 'fantasy_rpg', category: 'magic', description: 'General arcane shimmer cast',
    duration: 0.58, seed: 1213,
    layers: [
      fm(587.33, 0, 0.48, { carrierEndHz: 880, modRatio: 2.0, modIndexStart: 2.2, modIndexEnd: 0.15, modDecay: 4.5, decayRate: 3.4, gain: 0.28 }),
      n(440, 0, 0.52, { freqEnd: 659.25, wave: 'saw', unison: 3, detuneCents: 16, filterType: 'bandpass', filterStartHz: 700, filterEndHz: 2600, filterQ: 2.0, attack: 0.06, decay: 0.15, sustain: 0.3, release: 0.22, gain: 0.2 }),
      ns('pink', 0, 0.42, { filterType: 'bandpass', filterStartHz: 1400, filterEndHz: 3400, filterQ: 2.4, attack: 0.05, gain: 0.18 }),
    ],
    fx: { reverb: 'hall' },
  },
  spell_cast: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Rising arcane glyph invocation',
    duration: 0.62, seed: 1214,
    layers: [
      fm(392, 0, 0.54, { carrierEndHz: 784, modRatio: 3.0, modIndexStart: 1.8, decayRate: 3.2, gain: 0.26 }),
      n(523.25, 0.05, 0.5, { wave: 'triangle', unison: 3, detuneCents: 14, filterType: 'lowpass', filterStartHz: 600, filterEndHz: 2900, attack: 0.08, release: 0.2, gain: 0.22 }),
    ],
    fx: { chorus: { wet: 0.28 }, reverb: 'hall' },
  },
  spell_fire: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Roaring fireball ignition + ember crackle',
    duration: 0.72, seed: 1215,
    layers: [
      ns('brown', 0, 0.68, { filterType: 'lowpass', filterStartHz: 1800, filterEndHz: 280, filterQ: 1.3, modFreq: 11, modDepth: 0.35, attack: 0.025, decay: 0.18, sustain: 0.32, release: 0.28, drive: 1.7, gain: 0.62 }),
      ns('white', 0.02, 0.5, { filterType: 'bandpass', filterStartHz: 2400, filterEndHz: 900, filterQ: 1.5, attack: 0.03, gain: 0.22 }),
      n(120, 0, 0.24, { freqEnd: 42, wave: 'sine', gain: 0.42 }),
      ns('crackle', 0.05, 0.6, { density: 0.012, filterType: 'highpass', filterStartHz: 1800, gain: 0.28 }),
    ],
    fx: { reverb: 'chamber' },
  },
  spell_ice: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Crystalline frost shatter & shimmer',
    duration: 0.68, seed: 1216,
    layers: [
      fm(1318.5, 0, 0.48, { modRatio: 3.14, modIndexStart: 2.2, decayRate: 5.2, gain: 0.26, pan: -0.35 }),
      fm(1760.0, 0.05, 0.48, { modRatio: 2.71, modIndexStart: 2.0, decayRate: 4.8, gain: 0.26, pan: 0.35 }),
      fm(2349.3, 0.11, 0.48, { modRatio: 4.01, modIndexStart: 1.6, decayRate: 4.4, gain: 0.22, pan: 0.0 }),
      ns('white', 0, 0.28, { filterType: 'highpass', filterStartHz: 4200, filterEndHz: 2200, attack: 0.008, decay: 0.1, sustain: 0.15, release: 0.14, gain: 0.2 }),
    ],
    fx: { delay: { delayMsL: 110, delayMsR: 165, feedback: 0.32, wet: 0.22 }, reverb: 'hall' },
  },
  spell_lightning: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Sharp electrical crack + rolling thunder tail',
    duration: 0.85, seed: 1217,
    layers: [
      ns('white', 0, 0.12, { filterType: 'highpass', filterStartHz: 1800, drive: 2.6, attack: 0.001, decay: 0.04, sustain: 0.2, release: 0.05, gain: 0.56 }),
      fm(420, 0, 0.18, { carrierEndHz: 85, modRatio: 7.3, modIndexStart: 6.5, modDecay: 16, decayRate: 12, gain: 0.36 }),
      ns('brown', 0.04, 0.78, { filterType: 'lowpass', filterStartHz: 950, filterEndHz: 140, filterQ: 1.2, modFreq: 7, modDepth: 0.32, attack: 0.02, decay: 0.25, sustain: 0.32, release: 0.38, drive: 1.5, gain: 0.58 }),
    ],
    fx: { reverb: 'cavern' },
  },
  spell_heal: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Radiant ascending angelic chord arpeggio',
    duration: 0.88, seed: 1218,
    layers: [
      fm(523.25, 0.0, 0.55, { modRatio: 2.0, modIndexStart: 0.9, decayRate: 3.6, gain: 0.24, pan: -0.3 }),
      fm(659.25, 0.075, 0.55, { modRatio: 2.0, modIndexStart: 0.9, decayRate: 3.4, gain: 0.24, pan: -0.1 }),
      fm(783.99, 0.15, 0.55, { modRatio: 2.0, modIndexStart: 0.9, decayRate: 3.2, gain: 0.24, pan: 0.1 }),
      fm(1046.5, 0.225, 0.62, { modRatio: 2.0, modIndexStart: 0.7, decayRate: 2.9, gain: 0.28, pan: 0.3 }),
      n(1318.5, 0.3, 0.55, { wave: 'sine', attack: 0.06, decay: 0.15, sustain: 0.2, release: 0.28, gain: 0.14 }),
    ],
    fx: { chorus: { wet: 0.32 }, reverb: 'hall' },
  },
  spell_dark: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Ominous shadow void pulse & scrape',
    duration: 0.82, seed: 1219,
    layers: [
      n(110, 0, 0.78, { freqEnd: 55, wave: 'saw', unison: 3, detuneCents: 26, filterType: 'lowpass', filterStartHz: 950, filterEndHz: 180, filterQ: 3.2, attack: 0.05, release: 0.3, gain: 0.34 }),
      fm(164.8, 0.03, 0.72, { carrierEndHz: 98, modRatio: 1.414, modIndexStart: 4.5, modDecay: 3.2, decayRate: 2.6, gain: 0.26 }),
      ns('brown', 0, 0.65, { filterType: 'bandpass', filterStartHz: 320, filterEndHz: 140, filterQ: 2.8, gain: 0.3 }),
    ],
    fx: { reverb: 'cavern' },
  },
  spell_earth: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Heavy boulder rumble & stone crack',
    duration: 0.74, seed: 1220,
    layers: [
      n(92, 0, 0.52, { freqEnd: 34, wave: 'sine', drive: 2.1, gain: 0.58 }),
      ns('brown', 0, 0.7, { filterType: 'lowpass', filterStartHz: 620, filterEndHz: 110, filterQ: 1.4, attack: 0.015, decay: 0.22, sustain: 0.3, release: 0.28, gain: 0.6 }),
      modal([{ freq: 240, amp: 0.7, decay: 22 }, { freq: 520, amp: 0.4, decay: 30 }], 0.01, 0.24, { strikeMs: 3, strikeNoise: 0.5, gain: 0.3 }),
    ],
    fx: { reverb: 'chamber' },
  },
  spell_water: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Surging hydro wave splash',
    duration: 0.68, seed: 1221,
    layers: [
      ns('pink', 0, 0.64, { filterType: 'bandpass', filterStartHz: 480, filterEndHz: 2200, filterQ: 1.5, modFreq: 10, modDepth: 0.32, attack: 0.04, decay: 0.2, sustain: 0.32, release: 0.24, gain: 0.54 }),
      n(320, 0.06, 0.14, { freqEnd: 740, wave: 'sine', gain: 0.14, pan: -0.3 }),
      n(460, 0.18, 0.16, { freqEnd: 980, wave: 'sine', gain: 0.12, pan: 0.3 }),
    ],
    fx: { reverb: 'chamber' },
  },
  potion_drink: {
    genre: 'fantasy_rpg', category: 'item', description: 'Three warm liquid gulps + sparkle',
    duration: 0.58, seed: 1222,
    layers: [
      n(240, 0.0, 0.11, { freqEnd: 480, wave: 'sine', attack: 0.015, decay: 0.04, sustain: 0.2, release: 0.04, gain: 0.34 }),
      n(270, 0.15, 0.11, { freqEnd: 520, wave: 'sine', attack: 0.015, decay: 0.04, sustain: 0.2, release: 0.04, gain: 0.34 }),
      n(300, 0.3, 0.12, { freqEnd: 580, wave: 'sine', attack: 0.015, decay: 0.04, sustain: 0.2, release: 0.04, gain: 0.32 }),
      fm(1046.5, 0.36, 0.2, { modRatio: 2, modIndexStart: 0.8, decayRate: 8, gain: 0.18 }),
    ],
  },
  chest_open: {
    genre: 'fantasy_rpg', category: 'world', description: 'Iron latch click, wooden lid creak, treasure shimmer',
    duration: 0.78, seed: 1223,
    layers: [
      modal([{ freq: 820, amp: 0.7, decay: 38 }, { freq: 1840, amp: 0.4, decay: 48 }], 0, 0.12, { strikeNoise: 0.4, gain: 0.38 }),
      n(135, 0.06, 0.32, { freqEnd: 92, wave: 'saw', vibratoFreq: 24, vibratoDepth: 0.08, filterType: 'bandpass', filterStartHz: 420, filterQ: 2.5, gain: 0.24 }),
      fm(783.99, 0.28, 0.42, { modRatio: 2, modIndexStart: 1.2, decayRate: 4.5, gain: 0.2, pan: -0.2 }),
      fm(1174.66, 0.35, 0.42, { modRatio: 2, modIndexStart: 1.0, decayRate: 4.2, gain: 0.22, pan: 0.2 }),
    ],
    fx: { reverb: 'chamber' },
  },
  door: {
    genre: 'fantasy_rpg', category: 'world', description: 'Sturdy wooden door latch & thud',
    duration: 0.28, seed: 1224,
    layers: [
      modal([{ freq: 118, amp: 1, decay: 18 }, { freq: 268, amp: 0.5, decay: 26 }, { freq: 540, amp: 0.25, decay: 36 }], 0, 0.25, { strikeMs: 4, strikeNoise: 0.3, gain: 0.54 }),
      modal([{ freq: 920, amp: 0.5, decay: 46 }], 0.02, 0.08, { strikeNoise: 0.3, gain: 0.24 }),
    ],
  },
  door_open: {
    genre: 'fantasy_rpg', category: 'world', description: 'Door unlatching with gentle hinge creak',
    duration: 0.44, seed: 1225,
    layers: [
      modal([{ freq: 880, amp: 0.65, decay: 40 }, { freq: 1920, amp: 0.3, decay: 52 }], 0, 0.1, { strikeNoise: 0.3, gain: 0.34 }),
      n(148, 0.08, 0.32, { freqEnd: 108, wave: 'saw', vibratoFreq: 21, vibratoDepth: 0.09, filterType: 'bandpass', filterStartHz: 460, filterQ: 2.8, gain: 0.2 }),
    ],
    fx: { reverb: 'room' },
  },
  door_close: {
    genre: 'fantasy_rpg', category: 'world', description: 'Heavy wooden door latching shut',
    duration: 0.28, seed: 1226,
    layers: [
      n(135, 0, 0.12, { freqEnd: 48, wave: 'sine', gain: 0.48 }),
      modal([{ freq: 145, amp: 0.9, decay: 22 }, { freq: 340, amp: 0.45, decay: 30 }], 0, 0.22, { strikeMs: 3, strikeNoise: 0.35, gain: 0.46 }),
    ],
    fx: { reverb: 'room' },
  },
  pickup: {
    genre: 'fantasy_rpg', category: 'item', description: 'Bright friendly item pickup chime',
    duration: 0.28, seed: 1227,
    layers: [
      fm(659.25, 0, 0.14, { modRatio: 2, modIndexStart: 1.4, decayRate: 10, gain: 0.3 }),
      fm(987.77, 0.06, 0.2, { modRatio: 2, modIndexStart: 1.1, decayRate: 7, gain: 0.34 }),
    ],
  },
  equip: {
    genre: 'fantasy_rpg', category: 'item', description: 'Crisp leather strap & buckle equip sound',
    duration: 0.24, seed: 1228,
    layers: [
      ns('brown', 0, 0.1, { filterType: 'bandpass', filterStartHz: 650, filterEndHz: 320, filterQ: 1.4, gain: 0.4 }),
      modal([{ freq: 1120, amp: 0.65, decay: 34 }, { freq: 2420, amp: 0.4, decay: 46 }], 0.07, 0.15, { strikeNoise: 0.3, gain: 0.34 }),
    ],
  },
  coin: {
    genre: 'fantasy_rpg', category: 'item', description: 'Crisp gold coin ring',
    duration: 0.38, seed: 1229,
    layers: [
      fm(1318.5, 0, 0.26, { modRatio: 2.0, modIndexStart: 1.2, decayRate: 7.5, gain: 0.32 }),
      fm(1975.5, 0.065, 0.3, { modRatio: 2.0, modIndexStart: 0.9, decayRate: 6.2, gain: 0.36 }),
      modal([{ freq: 3951, amp: 0.25, decay: 18 }], 0.065, 0.28, { strikeNoise: 0.1, gain: 0.2 }),
    ],
    fx: { reverb: 'room' },
  },
  gold_coins: {
    genre: 'fantasy_rpg', category: 'item', description: 'Handful of clinking gold coins',
    duration: 0.52, seed: 1230,
    layers: [
      modal([{ freq: 2640, amp: 0.6, decay: 18 }, { freq: 4180, amp: 0.4, decay: 24 }], 0.0, 0.28, { strikeNoise: 0.15, gain: 0.26, pan: -0.3 }),
      modal([{ freq: 3120, amp: 0.6, decay: 16 }, { freq: 4680, amp: 0.35, decay: 22 }], 0.06, 0.32, { strikeNoise: 0.15, gain: 0.26, pan: 0.25 }),
      modal([{ freq: 2880, amp: 0.65, decay: 15 }, { freq: 4320, amp: 0.4, decay: 20 }], 0.14, 0.34, { strikeNoise: 0.15, gain: 0.28, pan: -0.05 }),
      modal([{ freq: 3520, amp: 0.55, decay: 14 }, { freq: 5280, amp: 0.3, decay: 19 }], 0.21, 0.3, { strikeNoise: 0.1, gain: 0.24, pan: 0.15 }),
    ],
    fx: { reverb: 'room' },
  },
  quest_accept: {
    genre: 'fantasy_rpg', category: 'stinger', description: 'Warm heroic two-chord quest start horn & chime',
    duration: 0.72, seed: 1231,
    layers: [
      n(392.0, 0, 0.32, { wave: 'saw', unison: 2, detuneCents: 10, filterType: 'lowpass', filterStartHz: 1100, filterEndHz: 750, attack: 0.04, release: 0.12, gain: 0.22 }),
      n(523.25, 0.16, 0.52, { wave: 'saw', unison: 2, detuneCents: 10, filterType: 'lowpass', filterStartHz: 1500, filterEndHz: 950, attack: 0.05, release: 0.24, gain: 0.24 }),
      fm(1046.5, 0.18, 0.5, { modRatio: 2, modIndexStart: 0.9, decayRate: 4.0, gain: 0.18 }),
    ],
    fx: { reverb: 'hall' },
  },
  quest_complete: {
    genre: 'fantasy_rpg', category: 'stinger', description: 'Triumphant ascending quest completion fanfare',
    duration: 1.15, seed: 1232,
    layers: [
      fm(523.25, 0.0, 0.45, { modRatio: 2, modIndexStart: 1.4, decayRate: 4.2, gain: 0.24, pan: -0.25 }),
      fm(659.25, 0.12, 0.45, { modRatio: 2, modIndexStart: 1.3, decayRate: 4.0, gain: 0.24, pan: -0.08 }),
      fm(783.99, 0.24, 0.48, { modRatio: 2, modIndexStart: 1.2, decayRate: 3.6, gain: 0.26, pan: 0.1 }),
      fm(1046.5, 0.38, 0.72, { modRatio: 2, modIndexStart: 1.0, decayRate: 2.8, gain: 0.32, pan: 0.0 }),
      n(523.25, 0.38, 0.72, { wave: 'saw', unison: 3, detuneCents: 12, filterType: 'lowpass', filterStartHz: 1800, filterEndHz: 900, attack: 0.06, release: 0.32, gain: 0.18 }),
      n(659.25, 0.38, 0.72, { wave: 'saw', unison: 3, detuneCents: 12, filterType: 'lowpass', filterStartHz: 1800, filterEndHz: 900, attack: 0.06, release: 0.32, gain: 0.15 }),
    ],
    fx: { reverb: 'hall' },
  },
  level_up: {
    genre: 'fantasy_rpg', category: 'stinger', description: 'Celebratory radiant level-up fanfare',
    duration: 1.2, seed: 1233,
    layers: [
      fm(523.25, 0.0, 0.35, { modRatio: 2, modIndexStart: 1.5, decayRate: 5, gain: 0.26, pan: -0.3 }),
      fm(659.25, 0.09, 0.35, { modRatio: 2, modIndexStart: 1.5, decayRate: 5, gain: 0.26, pan: -0.1 }),
      fm(783.99, 0.18, 0.35, { modRatio: 2, modIndexStart: 1.5, decayRate: 4.5, gain: 0.28, pan: 0.1 }),
      fm(1046.5, 0.28, 0.85, { modRatio: 2, modIndexStart: 1.2, decayRate: 2.6, gain: 0.34, pan: 0.0 }),
      n(1318.5, 0.32, 0.78, { wave: 'sine', attack: 0.05, release: 0.35, gain: 0.16, pan: 0.25 }),
      n(1568.0, 0.38, 0.72, { wave: 'sine', attack: 0.05, release: 0.35, gain: 0.14, pan: -0.25 }),
      n(261.63, 0.28, 0.82, { wave: 'triangle', attack: 0.03, release: 0.32, gain: 0.26 }),
    ],
    fx: { chorus: { wet: 0.24 }, reverb: 'hall' },
  },
  death: {
    genre: 'fantasy_rpg', category: 'stinger', description: 'Somber descending low toll & fade',
    duration: 1.25, seed: 1234,
    layers: [
      n(220, 0, 0.45, { freqEnd: 164.8, wave: 'saw', unison: 2, detuneCents: 18, filterType: 'lowpass', filterStartHz: 750, filterEndHz: 240, attack: 0.04, release: 0.22, gain: 0.3 }),
      n(146.83, 0.32, 0.88, { freqEnd: 82.4, wave: 'saw', unison: 3, detuneCents: 22, filterType: 'lowpass', filterStartHz: 620, filterEndHz: 140, attack: 0.08, release: 0.48, gain: 0.34 }),
      fm(110, 0.0, 1.1, { modRatio: 1.5, modIndexStart: 2.4, decayRate: 2.1, gain: 0.24 }),
    ],
    fx: { reverb: 'cathedral' },
  },
  warp_portal: {
    genre: 'fantasy_rpg', category: 'magic', description: 'Swirling ethereal teleportation shimmer',
    duration: 0.92, seed: 1235,
    layers: [
      n(261.63, 0, 0.86, { freqEnd: 1046.5, wave: 'saw', unison: 3, detuneCents: 20, filterType: 'bandpass', filterStartHz: 400, filterEndHz: 3200, filterQ: 2.8, attack: 0.08, release: 0.32, gain: 0.24 }),
      fm(392, 0, 0.82, { carrierEndHz: 1568, modRatio: 2.5, modIndexStart: 3.0, modIndexEnd: 0.3, decayRate: 2.4, gain: 0.22 }),
      ns('pink', 0, 0.8, { filterType: 'bandpass', filterStartHz: 500, filterEndHz: 3600, filterQ: 2.2, modFreq: 13, modDepth: 0.3, attack: 0.08, gain: 0.22 }),
    ],
    fx: { delay: { delayMsL: 120, delayMsR: 185, feedback: 0.38, wet: 0.24 }, reverb: 'hall' },
  },
  anvil_clang: {
    genre: 'fantasy_rpg', category: 'crafting', description: 'Authentic ringing blacksmith anvil strike',
    duration: 0.82, seed: 1236,
    layers: [
      modal([
        { freq: 1180, amp: 0.9, decay: 4.5 }, { freq: 2460, amp: 0.72, decay: 6.2 },
        { freq: 3690, amp: 0.48, decay: 8.5 }, { freq: 4920, amp: 0.28, decay: 12 },
      ], 0, 0.78, { strikeMs: 3, strikeNoise: 0.55, gain: 0.56 }),
      n(165, 0, 0.11, { freqEnd: 58, wave: 'sine', gain: 0.36 }),
    ],
    fx: { reverb: 'chamber' },
  },
  craft_success: {
    genre: 'fantasy_rpg', category: 'crafting', description: 'Hammer tap followed by bright crafted chime',
    duration: 0.72, seed: 1237,
    layers: [
      modal([{ freq: 1140, amp: 0.7, decay: 10 }, { freq: 2380, amp: 0.45, decay: 14 }], 0, 0.28, { strikeNoise: 0.4, gain: 0.34 }),
      fm(659.25, 0.16, 0.45, { modRatio: 2, modIndexStart: 1.0, decayRate: 4.5, gain: 0.24, pan: -0.2 }),
      fm(987.77, 0.24, 0.45, { modRatio: 2, modIndexStart: 0.9, decayRate: 4.0, gain: 0.26, pan: 0.2 }),
    ],
    fx: { reverb: 'room' },
  },
  cook_sizzle: {
    genre: 'fantasy_rpg', category: 'crafting', description: 'Hot skillet frying sizzle',
    duration: 0.85, seed: 1238,
    layers: [
      ns('white', 0, 0.8, { filterType: 'bandpass', filterStartHz: 4800, filterEndHz: 3200, filterQ: 0.8, modFreq: 18, modDepth: 0.22, attack: 0.04, decay: 0.25, sustain: 0.45, release: 0.32, gain: 0.34 }),
      ns('crackle', 0, 0.8, { density: 0.02, filterType: 'highpass', filterStartHz: 2600, gain: 0.3 }),
    ],
  },
};
