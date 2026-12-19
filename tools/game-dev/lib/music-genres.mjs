// Multi-genre music presets, ambient soundscapes, and deterministic A-A'-B-A' musical arranger.
// Powers both offline DSP synthesis (music-gen.mjs) and multi-track Format-1 MIDI export.

import { mulberry32 } from './dsp.mjs';

export const MUSIC_GENRES = [
  'cozy_farming',
  'fantasy_rpg',
  'dark_roguelike',
  'scifi_cyberpunk',
  'retro_chiptune',
  'horror_mystery',
  'social_roleplay',
];

export const MUSIC_PRESETS = {
  // ===== COZY / FARMING / LIFE SIM =====
  spring: {
    genre: 'cozy_farming', mood: 'bright', key: 'C', bpm: 92, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.78, damping: 0.35, preDelayMs: 14, wet: 0.28 },
    eq: { lowShelfDb: 1.0, highShelfDb: 1.5, width: 1.1 },
    instruments: { bass: 'bass', arp: 'guitar', pad: 'strings', lead: 'flute', counter: 'harp' },
    drumPattern: null,
    chords: [
      [53, 57, 60, 64], [55, 59, 62, 67], [52, 55, 59, 62], [57, 60, 64, 67],
      [53, 57, 60, 64], [50, 53, 57, 60], [55, 59, 62, 65], [48, 52, 55, 60],
    ],
    bridgeChords: [
      [57, 60, 64, 67], [53, 57, 60, 64], [50, 53, 57, 62], [55, 59, 62, 67],
    ],
    scale: [60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 79],
    melodyRhythm: [0, 1.5, 2, 3, 0, 1, 2.5, 3.5],
    seed: 101,
    lyriaPrompt: 'Gentle cozy acoustic guitar fingerpicking with soft felt piano, warm strings, and light wooden flute melody, sunny spring village meadow, seamless instrumental game loop, no vocals.',
  },
  summer: {
    genre: 'cozy_farming', mood: 'sunny', key: 'G', bpm: 104, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.72, damping: 0.4, wet: 0.22 },
    eq: { highShelfDb: 2.0, width: 1.12 },
    instruments: { bass: 'bass', arp: 'guitar', lead: 'guitar', counter: 'marimba' },
    drumPattern: [{ beat: 1, drum: 'shaker', vel: 0.3 }, { beat: 2.5, drum: 'shaker', vel: 0.22 }, { beat: 3, drum: 'tambourine', vel: 0.22 }],
    chords: [
      [55, 59, 62, 67], [50, 54, 57, 62], [52, 55, 59, 64], [48, 52, 55, 60],
      [55, 59, 62, 67], [48, 52, 55, 64], [50, 54, 57, 60], [55, 59, 62, 67],
    ],
    bridgeChords: [
      [52, 55, 59, 62], [48, 52, 55, 60], [50, 54, 57, 62], [55, 59, 62, 67],
    ],
    scale: [67, 69, 71, 72, 74, 76, 78, 79, 81, 83],
    melodyRhythm: [0, 0.5, 1.5, 2.5, 3, 0, 1, 2, 3.5],
    seed: 202,
    lyriaPrompt: 'Warm bright acoustic guitar strumming, light marimba accents, soft shaker groove, breezy golden summer countryside, cheerful relaxed instrumental game loop, no vocals.',
  },
  fall: {
    genre: 'cozy_farming', mood: 'nostalgic', key: 'Dm', bpm: 80, beatsPerBar: 3, defaultBars: 8,
    reverb: { roomSize: 0.82, damping: 0.3, wet: 0.34 },
    eq: { lowShelfDb: 1.5, midPeakDb: 0.5, width: 1.08 },
    instruments: { bass: 'bass', arp: 'guitar', pad: 'strings', lead: 'piano' },
    drumPattern: null,
    chords: [
      [50, 53, 57, 60], [55, 58, 62, 65], [48, 52, 55, 58], [53, 57, 60, 64],
      [46, 50, 53, 57], [50, 53, 57, 62], [45, 49, 52, 55], [50, 53, 57, 60],
    ],
    bridgeChords: [
      [46, 50, 53, 57], [53, 57, 60, 64], [55, 58, 62, 65], [45, 49, 52, 55],
    ],
    scale: [62, 64, 65, 67, 69, 70, 72, 74, 76, 77],
    melodyRhythm: [0, 1.5, 2, 0, 1, 2.5],
    seed: 303,
    lyriaPrompt: 'Wistful waltz in 3/4 time on soft felt piano, warm nylon guitar, and gentle strings, autumn harvest twilight, cozy nostalgic instrumental game loop, no vocals.',
  },
  winter: {
    genre: 'cozy_farming', mood: 'serene', key: 'Am', bpm: 72, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.88, damping: 0.24, preDelayMs: 24, wet: 0.42 },
    eq: { highShelfDb: 2.0, width: 1.2 },
    instruments: { bass: 'bass', arp: 'piano', pad: 'pad', lead: 'chime', counter: 'harp' },
    drumPattern: null,
    chords: [
      [57, 60, 64, 69], [53, 57, 60, 64], [48, 52, 55, 60], [55, 59, 62, 67],
      [50, 53, 57, 60], [57, 60, 64, 67], [52, 55, 59, 62], [57, 60, 64, 69],
    ],
    bridgeChords: [
      [53, 57, 60, 64], [50, 53, 57, 62], [52, 55, 59, 64], [57, 60, 64, 69],
    ],
    scale: [69, 71, 72, 74, 76, 77, 79, 81, 84],
    melodyRhythm: [0, 2, 3, 0, 1.5, 2.5],
    seed: 404,
    lyriaPrompt: 'Soft delicate felt piano arpeggios, shimmering celesta chimes, and airy winter pads, quiet snowy evening by a cottage window, peaceful instrumental game loop, no vocals.',
  },
  indoors: {
    genre: 'cozy_farming', mood: 'warm', key: 'F', bpm: 84, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.72, damping: 0.42, wet: 0.25 },
    eq: { lowShelfDb: 1.5, highShelfDb: -1.0 },
    instruments: { bass: 'bass', arp: 'piano', lead: 'piano', counter: 'guitar' },
    drumPattern: null,
    chords: [
      [53, 57, 60, 64], [50, 53, 57, 60], [55, 58, 62, 65], [48, 52, 55, 60],
      [53, 57, 60, 62], [46, 50, 53, 57], [48, 52, 55, 58], [53, 57, 60, 64],
    ],
    scale: [65, 67, 69, 70, 72, 74, 76, 77, 79],
    melodyRhythm: [0, 1, 2.5, 3, 0, 2, 3],
    seed: 505,
    lyriaPrompt: 'Intimate warm felt piano and soft acoustic backing inside a sunlit wooden farmhouse, gentle cozy instrumental game loop, no vocals.',
  },
  mine: {
    genre: 'cozy_farming', mood: 'mysterious', key: 'Am', bpm: 64, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.92, damping: 0.18, preDelayMs: 36, wet: 0.5 },
    eq: { lowShelfDb: 2.0, width: 1.25 },
    instruments: { bass: 'bass', arp: 'piano', pad: 'pad', lead: 'chime' },
    drumPattern: null,
    chords: [
      [45, 48, 52, 57], [41, 45, 48, 52], [43, 47, 50, 55], [40, 43, 47, 52],
      [45, 48, 52, 55], [38, 41, 45, 50], [40, 44, 47, 52], [45, 48, 52, 57],
    ],
    scale: [64, 67, 69, 71, 72, 76, 79],
    melodyRhythm: [0, 2.5, 1, 3],
    seed: 606,
    lyriaPrompt: 'Sparse atmospheric echoing celesta chimes and low resonant piano chords inside a calm subterranean crystal cavern, gentle instrumental game loop, no vocals.',
  },
  cozy_cafe: {
    genre: 'cozy_farming', mood: 'relaxed', key: 'F', bpm: 88, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.68, damping: 0.45, wet: 0.22 },
    instruments: { bass: 'bass', arp: 'guitar', lead: 'flute', counter: 'piano' },
    drumPattern: [{ beat: 0, drum: 'shaker', vel: 0.2 }, { beat: 1, drum: 'rimshot', vel: 0.22 }, { beat: 2, drum: 'shaker', vel: 0.18 }, { beat: 3, drum: 'rimshot', vel: 0.2 }],
    chords: [[53, 57, 60, 64], [50, 53, 57, 60], [55, 58, 62, 65], [48, 52, 55, 58]],
    scale: [65, 67, 69, 70, 72, 74, 76, 77, 79],
    melodyRhythm: [0, 1.5, 2.5, 3.5],
    seed: 607,
    lyriaPrompt: 'Warm cozy acoustic bossa-nova cafe loop with nylon guitar, brushed rimshot, upright bass, and soft wooden flute, instrumental game music, no vocals.',
  },
  festival_fair: {
    genre: 'cozy_farming', mood: 'joyful', key: 'D', bpm: 118, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.74, damping: 0.36, wet: 0.22 },
    instruments: { bass: 'bass', arp: 'lute', lead: 'flute', counter: 'marimba' },
    drumPattern: [{ beat: 0, drum: 'hand_drum', vel: 0.45 }, { beat: 1, drum: 'tambourine', vel: 0.32 }, { beat: 2, drum: 'hand_drum', vel: 0.4 }, { beat: 3, drum: 'tambourine', vel: 0.35 }],
    chords: [[50, 54, 57, 62], [55, 59, 62, 67], [57, 61, 64, 69], [50, 54, 57, 62]],
    scale: [62, 64, 66, 67, 69, 71, 73, 74, 76, 78],
    melodyRhythm: [0, 0.5, 1, 2, 2.5, 3],
    seed: 608,
    lyriaPrompt: 'Lively cheerful village harvest festival music with lute, flute, marimba, and tambourine, upbeat folk dance instrumental game loop, no vocals.',
  },

  // ===== FANTASY RPG / MMORPG =====
  fantasy_town: {
    genre: 'fantasy_rpg', mood: 'welcoming', key: 'G', bpm: 98, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.8, damping: 0.34, wet: 0.28 },
    instruments: { bass: 'bass', arp: 'harp', pad: 'strings', lead: 'flute', counter: 'lute' },
    drumPattern: [{ beat: 0, drum: 'hand_drum', vel: 0.28 }, { beat: 2, drum: 'tambourine', vel: 0.2 }],
    chords: [
      [55, 59, 62, 67], [52, 55, 59, 62], [48, 52, 55, 60], [50, 54, 57, 62],
      [55, 59, 62, 67], [57, 60, 64, 67], [48, 52, 55, 60], [50, 54, 57, 62],
    ],
    bridgeChords: [[52, 55, 59, 62], [48, 52, 55, 60], [57, 60, 64, 69], [50, 54, 57, 62]],
    scale: [67, 69, 71, 72, 74, 76, 78, 79, 81, 83],
    melodyRhythm: [0, 1, 2, 2.5, 3, 0, 1.5, 3],
    seed: 2101,
    lyriaPrompt: 'Charming medieval fantasy RPG town theme with harp arpeggios, lute accompaniment, warm strings, and soaring flute melody, seamless instrumental loop, no vocals.',
  },
  fantasy_overworld: {
    genre: 'fantasy_rpg', mood: 'adventurous', key: 'C', bpm: 112, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.84, damping: 0.3, wet: 0.3 },
    instruments: { bass: 'bass', arp: 'harp', pad: 'strings', lead: 'brass', counter: 'flute' },
    drumPattern: [{ beat: 0, drum: 'timpani', vel: 0.42 }, { beat: 2, drum: 'hand_drum', vel: 0.32 }, { beat: 3.5, drum: 'timpani', vel: 0.28 }],
    chords: [
      [48, 52, 55, 60], [55, 59, 62, 67], [57, 60, 64, 69], [53, 57, 60, 64],
      [48, 52, 55, 60], [50, 53, 57, 62], [55, 59, 62, 65], [48, 52, 55, 60],
    ],
    bridgeChords: [[57, 60, 64, 69], [53, 57, 60, 64], [55, 59, 62, 67], [52, 55, 59, 64]],
    scale: [60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 79],
    melodyRhythm: [0, 1.5, 2, 3, 0, 1, 2, 3.5],
    seed: 2102,
    lyriaPrompt: 'Sweeping heroic JRPG overworld adventure theme with orchestral strings, French horns, harp, and light timpani, seamless instrumental game loop, no vocals.',
  },
  fantasy_tavern: {
    genre: 'fantasy_rpg', mood: 'festive', key: 'Dm', bpm: 122, beatsPerBar: 3, defaultBars: 8,
    reverb: { roomSize: 0.72, damping: 0.42, wet: 0.24 },
    instruments: { bass: 'bass', arp: 'lute', lead: 'flute', counter: 'harp' },
    drumPattern: [{ beat: 0, drum: 'hand_drum', vel: 0.46 }, { beat: 1, drum: 'tambourine', vel: 0.26 }, { beat: 2, drum: 'tambourine', vel: 0.3 }],
    chords: [[50, 53, 57, 62], [48, 52, 55, 60], [46, 50, 53, 58], [45, 49, 52, 57]],
    scale: [62, 64, 65, 67, 69, 70, 72, 74, 76],
    melodyRhythm: [0, 0.5, 1, 2, 2.5],
    seed: 2103,
    lyriaPrompt: 'Cozy medieval fantasy tavern jig in 3/4 waltz time featuring lively lute, wooden flute, hand drum, and tambourine, seamless instrumental game loop, no vocals.',
  },
  fantasy_castle: {
    genre: 'fantasy_rpg', mood: 'regal', key: 'D', bpm: 90, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.88, damping: 0.26, preDelayMs: 26, wet: 0.36 },
    instruments: { bass: 'organ', arp: 'harp', pad: 'strings', lead: 'brass' },
    drumPattern: [{ beat: 0, drum: 'timpani', vel: 0.36 }, { beat: 2, drum: 'timpani', vel: 0.24 }],
    chords: [[50, 54, 57, 62], [57, 61, 64, 69], [59, 62, 66, 71], [55, 59, 62, 67]],
    scale: [62, 64, 66, 67, 69, 71, 73, 74, 76, 78],
    melodyRhythm: [0, 1, 2, 3, 0, 2, 3],
    seed: 2104,
    lyriaPrompt: 'Noble regal fantasy castle throne room music with brass fanfare, sweeping strings, cathedral organ bass, and harp, seamless instrumental loop, no vocals.',
  },
  fantasy_forest: {
    genre: 'fantasy_rpg', mood: 'enchanted', key: 'Em', bpm: 86, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.86, damping: 0.26, wet: 0.38 },
    delay: { delayMsL: 240, delayMsR: 360, feedback: 0.28, wet: 0.14 },
    instruments: { bass: 'bass', arp: 'harp', pad: 'pad', lead: 'flute', counter: 'chime' },
    drumPattern: null,
    chords: [[52, 55, 59, 64], [48, 52, 55, 60], [50, 54, 57, 62], [47, 50, 54, 59]],
    scale: [64, 66, 67, 69, 71, 72, 74, 76, 78, 79],
    melodyRhythm: [0, 1.5, 2.5, 3.5],
    seed: 2105,
    lyriaPrompt: 'Mystical enchanted elven forest theme with delicate harp, wooden flute, sparkling chimes, and warm ambient strings, seamless instrumental loop, no vocals.',
  },
  fantasy_battle: {
    genre: 'fantasy_rpg', mood: 'heroic', key: 'Am', bpm: 138, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.78, damping: 0.32, wet: 0.24 },
    eq: { lowShelfDb: 2.0, highShelfDb: 1.5 },
    instruments: { bass: 'synth_bass', arp: 'strings', pad: 'strings', lead: 'brass' },
    drumPattern: [
      { beat: 0, drum: 'taiko', vel: 0.65 }, { beat: 0.5, drum: 'hihat_closed', vel: 0.28 },
      { beat: 1, drum: 'snare', vel: 0.5 }, { beat: 1.5, drum: 'hihat_closed', vel: 0.28 },
      { beat: 2, drum: 'taiko', vel: 0.55 }, { beat: 2.5, drum: 'taiko', vel: 0.35 },
      { beat: 3, drum: 'snare', vel: 0.55 }, { beat: 3.5, drum: 'hihat_open', vel: 0.32 },
    ],
    chords: [[45, 48, 52, 57], [41, 45, 48, 53], [43, 47, 50, 55], [40, 44, 47, 52]],
    bridgeChords: [[43, 47, 50, 55], [41, 45, 48, 53], [38, 41, 45, 50], [40, 44, 47, 52]],
    scale: [69, 71, 72, 74, 76, 77, 79, 80, 81, 83],
    melodyRhythm: [0, 0.5, 1.5, 2, 2.5, 3, 3.5],
    seed: 2106,
    lyriaPrompt: 'Energetic fantasy RPG battle music with driving taiko drums, fast staccato strings, bold brass melody, and rhythmic pulse, seamless instrumental loop, no vocals.',
  },
  fantasy_boss: {
    genre: 'fantasy_rpg', mood: 'epic', key: 'Dm', bpm: 148, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.86, damping: 0.24, wet: 0.32 },
    eq: { lowShelfDb: 2.5, midPeakDb: 1.0, highShelfDb: 1.5, width: 1.15 },
    instruments: { bass: 'organ', arp: 'strings', pad: 'organ', lead: 'brass', counter: 'strings' },
    drumPattern: [
      { beat: 0, drum: 'taiko', vel: 0.78 }, { beat: 0.5, drum: 'timpani', vel: 0.45 },
      { beat: 1, drum: 'snare', vel: 0.6 }, { beat: 1.5, drum: 'taiko', vel: 0.4 },
      { beat: 2, drum: 'taiko', vel: 0.72 }, { beat: 2.5, drum: 'snare', vel: 0.42 },
      { beat: 3, drum: 'timpani', vel: 0.62 }, { beat: 3.5, drum: 'snare', vel: 0.58 },
    ],
    chords: [[38, 41, 45, 50], [34, 38, 41, 46], [36, 40, 43, 48], [33, 37, 40, 45]],
    scale: [62, 64, 65, 67, 69, 70, 73, 74, 76, 77],
    melodyRhythm: [0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5],
    seed: 2107,
    lyriaPrompt: 'Epic orchestral dark-fantasy boss battle theme with thundering timpani and taiko drums, pipe organ, dramatic brass fanfares, and urgent strings, seamless instrumental loop, no vocals.',
  },

  // ===== DARK ACTION ROGUELIKE =====
  dungeon_crypt: {
    genre: 'dark_roguelike', mood: 'ominous', key: 'Cm', bpm: 70, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.92, damping: 0.18, preDelayMs: 36, wet: 0.48 },
    instruments: { bass: 'organ', arp: 'harp', pad: 'pad', lead: 'chime' },
    drumPattern: [{ beat: 0, drum: 'timpani', vel: 0.3 }],
    chords: [[48, 51, 55, 60], [44, 48, 51, 56], [46, 50, 53, 58], [43, 47, 50, 55]],
    scale: [60, 62, 63, 65, 67, 68, 71, 72],
    melodyRhythm: [0, 2, 3.5],
    seed: 3101,
    lyriaPrompt: 'Dark atmospheric dungeon crypt ambience with low cathedral organ drones, sparse echoing harp and chimes, distant timpani, seamless instrumental loop, no vocals.',
  },
  dungeon_depths: {
    genre: 'dark_roguelike', mood: 'tense', key: 'F#m', bpm: 86, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.9, damping: 0.2, wet: 0.44 },
    delay: { delayMsL: 280, delayMsR: 420, feedback: 0.36, wet: 0.16 },
    instruments: { bass: 'synth_bass', arp: 'chime', pad: 'strings', lead: 'flute' },
    drumPattern: [{ beat: 0, drum: 'taiko', vel: 0.42 }, { beat: 2.5, drum: 'timpani', vel: 0.32 }],
    chords: [[42, 45, 49, 54], [38, 42, 45, 50], [40, 44, 47, 52], [37, 41, 44, 49]],
    scale: [66, 68, 69, 71, 73, 74, 77, 78],
    melodyRhythm: [0, 1.5, 3],
    seed: 3102,
    lyriaPrompt: 'Deep subterranean dark-fantasy cavern score with pulsing sub-bass, ghostly strings, echoing metallic chimes, and sparse taiko hits, seamless instrumental loop, no vocals.',
  },
  roguelike_combat: {
    genre: 'dark_roguelike', mood: 'intense', key: 'Em', bpm: 132, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.8, damping: 0.28, wet: 0.28 },
    eq: { lowShelfDb: 2.5, highShelfDb: 1.5 },
    instruments: { bass: 'synth_bass', arp: 'lute', pad: 'strings', lead: 'synth_lead' },
    drumPattern: [
      { beat: 0, drum: 'taiko', vel: 0.68 }, { beat: 0.5, drum: 'hihat_closed', vel: 0.32 },
      { beat: 1, drum: 'snare', vel: 0.52 }, { beat: 1.5, drum: 'hihat_closed', vel: 0.3 },
      { beat: 2, drum: 'kick', vel: 0.64 }, { beat: 2.5, drum: 'hihat_closed', vel: 0.3 },
      { beat: 3, drum: 'snare', vel: 0.56 }, { beat: 3.5, drum: 'taiko', vel: 0.42 },
    ],
    chords: [[40, 43, 47, 52], [36, 40, 43, 48], [38, 42, 45, 50], [35, 39, 42, 47]],
    scale: [64, 66, 67, 69, 71, 72, 74, 75, 76],
    melodyRhythm: [0, 0.5, 1.5, 2, 3, 3.5],
    seed: 3103,
    lyriaPrompt: 'Dark action roguelike dungeon combat theme with punchy taiko and snare drums, driving bass, gothic strings, and fierce lead melody, seamless instrumental loop, no vocals.',
  },
  roguelike_boss: {
    genre: 'dark_roguelike', mood: 'apocalyptic', key: 'Bm', bpm: 150, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.88, damping: 0.22, wet: 0.34 },
    eq: { lowShelfDb: 3.0, highShelfDb: 1.5 },
    instruments: { bass: 'organ', arp: 'strings', pad: 'organ', lead: 'brass' },
    drumPattern: [
      { beat: 0, drum: 'taiko', vel: 0.82 }, { beat: 0.5, drum: 'kick', vel: 0.55 },
      { beat: 1, drum: 'snare', vel: 0.64 }, { beat: 1.5, drum: 'taiko', vel: 0.45 },
      { beat: 2, drum: 'taiko', vel: 0.78 }, { beat: 2.5, drum: 'timpani', vel: 0.5 },
      { beat: 3, drum: 'snare', vel: 0.66 }, { beat: 3.5, drum: 'hihat_open', vel: 0.38 },
    ],
    chords: [[35, 38, 42, 47], [31, 35, 38, 43], [33, 37, 40, 45], [30, 34, 37, 42]],
    scale: [59, 61, 62, 64, 66, 67, 70, 71, 74],
    melodyRhythm: [0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5],
    seed: 3104,
    lyriaPrompt: 'Brutal gothic action-RPG boss battle soundtrack with massive cathedral pipe organ, relentless percussion, dark brass chords, and intense strings, seamless instrumental loop, no vocals.',
  },
  sanctuary_hub: {
    genre: 'dark_roguelike', mood: 'melancholic', key: 'Am', bpm: 78, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.86, damping: 0.28, wet: 0.38 },
    instruments: { bass: 'bass', arp: 'guitar', pad: 'strings', lead: 'flute', counter: 'harp' },
    drumPattern: null,
    chords: [[45, 48, 52, 57], [41, 45, 48, 52], [43, 47, 50, 55], [40, 43, 47, 52]],
    scale: [69, 71, 72, 74, 76, 77, 79, 81],
    melodyRhythm: [0, 1.5, 2.5, 3.5],
    seed: 3105,
    lyriaPrompt: 'Quiet bittersweet lantern-lit sanctuary camp theme with nylon acoustic guitar, soft strings, and gentle flute, safe haven after a dungeon run, seamless instrumental loop, no vocals.',
  },

  // ===== SCI-FI / CYBERPUNK / TERMINAL =====
  scifi_station: {
    genre: 'scifi_cyberpunk', mood: 'futuristic', key: 'Dm', bpm: 96, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.84, damping: 0.26, wet: 0.32 },
    chorus: { rateHz: 0.45, depthMs: 4.0, wet: 0.24 },
    delay: { delayMsL: 250, delayMsR: 375, feedback: 0.34, wet: 0.16 },
    instruments: { bass: 'synth_bass', arp: 'arp_synth', pad: 'pad', lead: 'chime' },
    drumPattern: [{ beat: 0, drum: 'cyber_kick', vel: 0.38 }, { beat: 2, drum: 'cyber_snare', vel: 0.26 }, { beat: 1, drum: 'hihat_closed', vel: 0.18 }, { beat: 3, drum: 'hihat_closed', vel: 0.18 }],
    chords: [[50, 53, 57, 62], [46, 50, 53, 58], [48, 52, 55, 60], [45, 48, 52, 57]],
    scale: [62, 64, 65, 67, 69, 70, 72, 74, 76],
    melodyRhythm: [0, 1.5, 2.5, 3],
    seed: 4101,
    lyriaPrompt: 'Sleek atmospheric sci-fi orbital station music with shimmering synth pads, pulsing analog arpeggios, crisp minimal electronic drums, seamless instrumental loop, no vocals.',
  },
  cyberpunk_neon: {
    genre: 'scifi_cyberpunk', mood: 'driving', key: 'Am', bpm: 118, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.78, damping: 0.32, wet: 0.26 },
    chorus: { rateHz: 0.65, depthMs: 3.5, wet: 0.22 },
    delay: { delayMsL: 254, delayMsR: 381, feedback: 0.36, wet: 0.18 },
    eq: { lowShelfDb: 2.5, highShelfDb: 1.5, width: 1.18 },
    instruments: { bass: 'synth_bass', arp: 'arp_synth', pad: 'pad', lead: 'synth_lead' },
    drumPattern: [
      { beat: 0, drum: 'cyber_kick', vel: 0.72 }, { beat: 0.5, drum: 'hihat_closed', vel: 0.26 },
      { beat: 1, drum: 'cyber_snare', vel: 0.56 }, { beat: 1.5, drum: 'hihat_closed', vel: 0.26 },
      { beat: 2, drum: 'cyber_kick', vel: 0.68 }, { beat: 2.5, drum: 'hihat_closed', vel: 0.26 },
      { beat: 3, drum: 'cyber_snare', vel: 0.58 }, { beat: 3.5, drum: 'hihat_open', vel: 0.32 },
    ],
    chords: [[45, 48, 52, 57], [41, 45, 48, 53], [48, 52, 55, 60], [43, 47, 50, 55]],
    bridgeChords: [[41, 45, 48, 53], [43, 47, 50, 55], [40, 44, 47, 52], [45, 48, 52, 57]],
    scale: [69, 71, 72, 74, 76, 77, 79, 81, 84],
    melodyRhythm: [0, 0.5, 1.5, 2.5, 3, 3.5],
    seed: 4102,
    lyriaPrompt: 'Nostalgic neon-noir cyberpunk synthwave loop at 118 BPM with punchy gated drums, driving analog saw bass, wide chorus pads, and glowing synth lead, instrumental only, no vocals.',
  },
  terminal_hack: {
    genre: 'scifi_cyberpunk', mood: 'focused', key: 'Em', bpm: 126, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.66, damping: 0.4, wet: 0.2 },
    delay: { delayMsL: 238, delayMsR: 357, feedback: 0.38, wet: 0.16 },
    instruments: { bass: 'synth_bass', arp: 'arp_synth', lead: 'synth_lead' },
    drumPattern: [
      { beat: 0, drum: 'cyber_kick', vel: 0.6 }, { beat: 0.5, drum: 'hihat_closed', vel: 0.26 },
      { beat: 1, drum: 'hihat_closed', vel: 0.24 }, { beat: 1.5, drum: 'rimshot', vel: 0.3 },
      { beat: 2, drum: 'cyber_kick', vel: 0.58 }, { beat: 2.5, drum: 'hihat_closed', vel: 0.26 },
      { beat: 3, drum: 'cyber_snare', vel: 0.46 }, { beat: 3.5, drum: 'hihat_closed', vel: 0.28 },
    ],
    chords: [[40, 43, 47, 52], [40, 43, 47, 55], [38, 42, 45, 50], [36, 40, 43, 48]],
    scale: [64, 67, 69, 71, 74, 76, 79],
    melodyRhythm: [0, 0.5, 1, 2, 2.5, 3.5],
    seed: 4103,
    lyriaPrompt: 'Crisp minimalist hacker terminal electronic loop with tight arpeggios, sub-bass pulse, digital clicks, and cool nocturnal synth chords, seamless instrumental loop, no vocals.',
  },
  space_drift: {
    genre: 'scifi_cyberpunk', mood: 'ethereal', key: 'F', bpm: 62, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.94, damping: 0.16, preDelayMs: 42, wet: 0.55 },
    chorus: { rateHz: 0.28, depthMs: 5.5, wet: 0.38 },
    eq: { lowShelfDb: 1.5, highShelfDb: 2.0, width: 1.3 },
    instruments: { bass: 'synth_bass', arp: 'chime', pad: 'pad', lead: 'chime' },
    drumPattern: null,
    chords: [[53, 57, 60, 64], [48, 52, 55, 60], [50, 53, 57, 62], [46, 50, 53, 57]],
    scale: [65, 69, 72, 74, 76, 77, 81, 84],
    melodyRhythm: [0, 2.5],
    seed: 4104,
    lyriaPrompt: 'Vast awe-inspiring deep-space ambient soundtrack with lush drifting analog pads, glassy chimes, and warm sub-bass horizon, seamless instrumental loop, no vocals.',
  },
  mecha_battle: {
    genre: 'scifi_cyberpunk', mood: 'adrenaline', key: 'Cm', bpm: 142, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.72, damping: 0.34, wet: 0.22 },
    eq: { lowShelfDb: 3.0, highShelfDb: 2.0 },
    instruments: { bass: 'synth_bass', arp: 'arp_synth', pad: 'brass', lead: 'synth_lead' },
    drumPattern: [
      { beat: 0, drum: 'cyber_kick', vel: 0.8 }, { beat: 0.5, drum: 'hihat_closed', vel: 0.32 },
      { beat: 1, drum: 'cyber_snare', vel: 0.66 }, { beat: 1.5, drum: 'cyber_kick', vel: 0.45 },
      { beat: 2, drum: 'cyber_kick', vel: 0.75 }, { beat: 2.5, drum: 'hihat_open', vel: 0.34 },
      { beat: 3, drum: 'cyber_snare', vel: 0.7 }, { beat: 3.5, drum: 'cyber_snare', vel: 0.42 },
    ],
    chords: [[36, 39, 43, 48], [32, 36, 39, 44], [34, 38, 41, 46], [31, 35, 38, 43]],
    scale: [60, 62, 63, 65, 67, 68, 70, 72, 75],
    melodyRhythm: [0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5],
    seed: 4105,
    lyriaPrompt: 'High-energy cyberpunk sci-fi boss combat theme with aggressive synth bass, blazing lead synths, punchy industrial electronic drums, seamless instrumental loop, no vocals.',
  },

  // ===== RETRO 8/16-BIT CHIPTUNE =====
  chiptune_overworld: {
    genre: 'retro_chiptune', mood: 'heroic', key: 'C', bpm: 136, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.45, damping: 0.5, wet: 0.08 },
    instruments: { bass: 'chip_tri', arp: 'chip_pulse', lead: 'chip_square' },
    drumPattern: [
      { beat: 0, drum: 'chip_kick', vel: 0.65 }, { beat: 0.5, drum: 'chip_hat', vel: 0.3 },
      { beat: 1, drum: 'chip_snare', vel: 0.5 }, { beat: 1.5, drum: 'chip_hat', vel: 0.3 },
      { beat: 2, drum: 'chip_kick', vel: 0.6 }, { beat: 2.5, drum: 'chip_hat', vel: 0.3 },
      { beat: 3, drum: 'chip_snare', vel: 0.55 }, { beat: 3.5, drum: 'chip_hat', vel: 0.32 },
    ],
    chords: [[48, 52, 55, 60], [55, 59, 62, 67], [57, 60, 64, 69], [53, 57, 60, 65]],
    bridgeChords: [[53, 57, 60, 65], [55, 59, 62, 67], [52, 55, 59, 64], [57, 60, 64, 69]],
    scale: [60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 79],
    melodyRhythm: [0, 0.5, 1, 2, 2.5, 3, 3.5],
    seed: 5101,
    lyriaPrompt: 'Upbeat classic 8-bit NES chiptune overworld adventure melody with pulse waves, triangle bass, and crispy noise drums, seamless retro game loop, no vocals.',
  },
  chiptune_town: {
    genre: 'retro_chiptune', mood: 'cheerful', key: 'G', bpm: 112, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.45, damping: 0.5, wet: 0.1 },
    instruments: { bass: 'chip_tri', arp: 'chip_pulse', lead: 'chip_square' },
    drumPattern: [{ beat: 0, drum: 'chip_kick', vel: 0.48 }, { beat: 1, drum: 'chip_hat', vel: 0.28 }, { beat: 2, drum: 'chip_snare', vel: 0.38 }, { beat: 3, drum: 'chip_hat', vel: 0.28 }],
    chords: [[55, 59, 62, 67], [48, 52, 55, 60], [50, 54, 57, 62], [55, 59, 62, 67]],
    scale: [67, 69, 71, 72, 74, 76, 78, 79, 81],
    melodyRhythm: [0, 1, 1.5, 2, 3, 3.5],
    seed: 5102,
    lyriaPrompt: 'Charming sunny 16-bit retro RPG village town chiptune loop with warm square lead, bouncy triangle bass, and playful arpeggios, seamless instrumental loop, no vocals.',
  },
  chiptune_dungeon: {
    genre: 'retro_chiptune', mood: 'mysterious', key: 'Am', bpm: 108, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.55, damping: 0.42, wet: 0.14 },
    instruments: { bass: 'chip_tri', arp: 'chip_pulse', lead: 'chip_square' },
    drumPattern: [{ beat: 0, drum: 'chip_kick', vel: 0.52 }, { beat: 1.5, drum: 'chip_hat', vel: 0.26 }, { beat: 2, drum: 'chip_snare', vel: 0.36 }, { beat: 3, drum: 'chip_hat', vel: 0.28 }],
    chords: [[45, 48, 52, 57], [41, 45, 48, 53], [40, 44, 47, 52], [45, 48, 52, 57]],
    scale: [69, 71, 72, 74, 76, 77, 80, 81],
    melodyRhythm: [0, 1, 2, 2.5, 3.5],
    seed: 5103,
    lyriaPrompt: 'Classic 8-bit dungeon castle chiptune theme with fast minor pulse arpeggios, eerie square melody, and triangle bass, seamless retro game loop, no vocals.',
  },
  chiptune_boss: {
    genre: 'retro_chiptune', mood: 'frantic', key: 'Em', bpm: 158, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.4, damping: 0.5, wet: 0.08 },
    instruments: { bass: 'chip_tri', arp: 'chip_pulse', lead: 'chip_square' },
    drumPattern: [
      { beat: 0, drum: 'chip_kick', vel: 0.72 }, { beat: 0.5, drum: 'chip_hat', vel: 0.35 },
      { beat: 1, drum: 'chip_snare', vel: 0.62 }, { beat: 1.5, drum: 'chip_kick', vel: 0.48 },
      { beat: 2, drum: 'chip_kick', vel: 0.68 }, { beat: 2.5, drum: 'chip_hat', vel: 0.35 },
      { beat: 3, drum: 'chip_snare', vel: 0.65 }, { beat: 3.5, drum: 'chip_snare', vel: 0.42 },
    ],
    chords: [[40, 43, 47, 52], [36, 40, 43, 48], [38, 42, 45, 50], [35, 39, 42, 47]],
    scale: [64, 66, 67, 69, 71, 72, 75, 76, 79],
    melodyRhythm: [0, 0.5, 1, 1.5, 2, 2.5, 3, 3.5],
    seed: 5104,
    lyriaPrompt: 'Intense high-speed 8-bit final boss chiptune battle track with shredding pulse arpeggios, driving noise drums, and heroic square lead, seamless loop, no vocals.',
  },

  // ===== HORROR / MYSTERY =====
  horror_ambient: {
    genre: 'horror_mystery', mood: 'dread', key: 'Cm', bpm: 58, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.94, damping: 0.14, preDelayMs: 44, wet: 0.56 },
    eq: { lowShelfDb: 2.5, width: 1.3 },
    instruments: { bass: 'organ', arp: 'chime', pad: 'pad', lead: 'chime' },
    drumPattern: null,
    chords: [[36, 39, 42, 48], [35, 39, 41, 47], [36, 39, 43, 48], [34, 38, 41, 46]],
    scale: [60, 61, 63, 66, 67, 71, 72],
    melodyRhythm: [0, 3],
    seed: 6101,
    lyriaPrompt: 'Unsettling minimalist horror ambient drone with distant dissonant chimes, low trembling pipe organ, and cavern reverb, seamless instrumental loop, no vocals.',
  },
  mystery_manor: {
    genre: 'horror_mystery', mood: 'curious', key: 'Dm', bpm: 74, beatsPerBar: 3, defaultBars: 8,
    reverb: { roomSize: 0.86, damping: 0.24, wet: 0.4 },
    instruments: { bass: 'bass', arp: 'harp', pad: 'strings', lead: 'piano', counter: 'chime' },
    drumPattern: null,
    chords: [[50, 53, 57, 62], [49, 52, 57, 61], [50, 53, 58, 62], [45, 49, 52, 55]],
    scale: [62, 64, 65, 67, 69, 70, 73, 74],
    melodyRhythm: [0, 1.5, 2.5],
    seed: 6102,
    lyriaPrompt: 'Gothic Victorian mystery manor waltz in 3/4 with delicate music-box piano, plucked harp, and eerie soft strings, seamless instrumental loop, no vocals.',
  },
  tension_chase: {
    genre: 'horror_mystery', mood: 'panicked', key: 'F#m', bpm: 146, beatsPerBar: 4, defaultBars: 8,
    reverb: { roomSize: 0.82, damping: 0.26, wet: 0.3 },
    eq: { lowShelfDb: 2.5, highShelfDb: 1.5 },
    instruments: { bass: 'synth_bass', arp: 'strings', pad: 'organ', lead: 'brass' },
    drumPattern: [
      { beat: 0, drum: 'taiko', vel: 0.72 }, { beat: 0.5, drum: 'timpani', vel: 0.42 },
      { beat: 1, drum: 'hihat_closed', vel: 0.35 }, { beat: 1.5, drum: 'taiko', vel: 0.48 },
      { beat: 2, drum: 'taiko', vel: 0.68 }, { beat: 2.5, drum: 'hihat_closed', vel: 0.35 },
      { beat: 3, drum: 'snare', vel: 0.58 }, { beat: 3.5, drum: 'taiko', vel: 0.52 },
    ],
    chords: [[42, 45, 49, 54], [43, 46, 50, 55], [41, 45, 48, 53], [37, 41, 44, 49]],
    scale: [66, 67, 69, 70, 73, 74, 77, 78],
    melodyRhythm: [0, 0.5, 1.5, 2, 2.5, 3, 3.5],
    seed: 6103,
    lyriaPrompt: 'Heart-pounding horror chase music with frantic staccato strings, booming heartbeat taiko percussion, and dissonant brass stabs, seamless instrumental loop, no vocals.',
  },
};

export const AMBIENT_PRESETS = {
  birdsong: { genre: 'cozy_farming', defaultDuration: 16, description: 'Sunny meadow breeze with melodic birdsong chirps', seed: 701 },
  rain: { genre: 'cozy_farming', defaultDuration: 16, description: 'Gentle steady rain patter with soft droplet impacts', seed: 702 },
  hearth: { genre: 'cozy_farming', defaultDuration: 16, description: 'Warm crackling fireplace rumble with wood pops', seed: 703 },
  creek: { genre: 'cozy_farming', defaultDuration: 16, description: 'Babbling brook with resonant water streams & bubbles', seed: 704 },
  storm: { genre: 'fantasy_rpg', defaultDuration: 18, description: 'Heavy rainstorm with wind gusts and distant rolling thunder', seed: 705 },
  wind_howl: { genre: 'horror_mystery', defaultDuration: 16, description: 'Eerie howling mountain or moorland wind gusts', seed: 706 },
  forest_night: { genre: 'fantasy_rpg', defaultDuration: 16, description: 'Peaceful night forest with rhythmic crickets and soft breeze', seed: 707 },
  dungeon_drip: { genre: 'dark_roguelike', defaultDuration: 16, description: 'Cavernous subterranean rumble with echoing water drips', seed: 708 },
  tavern_murmur: { genre: 'fantasy_rpg', defaultDuration: 16, description: 'Warm cozy tavern chatter wash with gentle clinks & hearth', seed: 709 },
  ocean_waves: { genre: 'cozy_farming', defaultDuration: 18, description: 'Rolling coastal surf washing gently onto shore', seed: 710 },
  scifi_hum: { genre: 'scifi_cyberpunk', defaultDuration: 16, description: 'Starship engine room low harmonic hum & soft vent air', seed: 711 },
  cyber_rain: { genre: 'scifi_cyberpunk', defaultDuration: 16, description: 'Neon alleyway rain with distant low city synth drone', seed: 712 },
  crypt_drone: { genre: 'dark_roguelike', defaultDuration: 18, description: 'Deep haunting subterranean crypt resonance drone', seed: 713 },
  market_day: { genre: 'social_roleplay', defaultDuration: 16, description: 'Airy daytime town square murmur with distant bell shimmer', seed: 714 },
};

/**
 * Deterministic A-A'-B-A' musical arranger returning structured note & drum events.
 * Shared identically by offline DSP rendering and Format-1 MIDI export.
 */
export function composeArrangement({ preset = 'spring', bars, bpm, seed } = {}) {
  const cfg = MUSIC_PRESETS[preset];
  if (!cfg) {
    throw new Error(`Unknown music preset '${preset}'. Available: ${Object.keys(MUSIC_PRESETS).join(', ')}`);
  }
  const useBpm = bpm ? Math.max(40, Math.min(180, Number(bpm))) : cfg.bpm;
  const useBars = Math.max(4, Math.round(bars ?? cfg.defaultBars));
  const beatSec = 60 / useBpm;
  const barSec = beatSec * cfg.beatsPerBar;
  const rng = mulberry32(seed ?? cfg.seed);

  const tracks = { bass: [], pad: [], arp: [], counter: [], lead: [], drums: [] };
  const inst = cfg.instruments || {};
  const bridge = Array.isArray(cfg.bridgeChords) && cfg.bridgeChords.length > 0 ? cfg.bridgeChords : cfg.chords;

  let melodyIdx = Math.floor(cfg.scale.length / 2);
  // Pre-generate a catchy 2-bar A motif to reuse for musical coherence
  const motif = [];
  for (let i = 0; i < 6; i++) {
    motif.push(Math.floor(rng() * 5) - 2);
  }

  for (let b = 0; b < useBars; b++) {
    const phase = b / useBars;
    const isBSection = phase >= 0.5 && phase < 0.75 && bridge !== cfg.chords;
    const isAPrime = phase >= 0.25 && phase < 0.5 || phase >= 0.75;
    const chord = isBSection ? bridge[b % bridge.length] : cfg.chords[b % cfg.chords.length];
    const barBeat = b * cfg.beatsPerBar;

    // 1. Bass foundation
    if (inst.bass) {
      const bassRoot = chord[0] - 12;
      tracks.bass.push({ voice: inst.bass, startBeat: barBeat, durBeat: cfg.beatsPerBar * 0.92, midi: bassRoot, vel: 0.36, pan: 0 });
      if (cfg.beatsPerBar === 4 && (useBpm >= 110 || isAPrime)) {
        tracks.bass.push({ voice: inst.bass, startBeat: barBeat + 2, durBeat: 1.75, midi: chord[2] - 12, vel: 0.24, pan: 0 });
      }
      if (useBpm >= 125 && cfg.beatsPerBar === 4) {
        tracks.bass.push({ voice: inst.bass, startBeat: barBeat + 1, durBeat: 0.85, midi: bassRoot, vel: 0.2, pan: 0 });
        tracks.bass.push({ voice: inst.bass, startBeat: barBeat + 3, durBeat: 0.85, midi: bassRoot + 7, vel: 0.22, pan: 0 });
      }
    }

    // 2. Sustained harmonic pad / strings (swells cleanly in A' and B sections)
    if (inst.pad) {
      const padVel = isBSection ? 0.22 : (isAPrime ? 0.17 : 0.13);
      for (let c = 0; c < Math.min(3, chord.length); c++) {
        tracks.pad.push({
          voice: inst.pad,
          startBeat: barBeat,
          durBeat: cfg.beatsPerBar * 1.02,
          midi: chord[c],
          vel: padVel,
          pan: (c - 1) * 0.38,
        });
      }
    }

    // 3. Arpeggiated accompaniment
    if (inst.arp) {
      const step = useBpm >= 130 ? 0.5 : 0.5;
      const stepsPerBar = Math.round(cfg.beatsPerBar / step);
      for (let s = 0; s < stepsPerBar; s++) {
        const patternIdx = isBSection ? ((stepsPerBar - 1 - s) % chord.length) : (s % chord.length);
        const note = chord[patternIdx] + (s >= chord.length ? 12 : 0);
        const humanBeat = s * step + (rng() - 0.5) * 0.015;
        const vel = (s === 0 ? 0.32 : 0.21) * (0.9 + rng() * 0.18);
        tracks.arp.push({
          voice: inst.arp,
          startBeat: Math.max(0, barBeat + humanBeat),
          durBeat: step * 2.2,
          midi: note,
          vel,
          pan: s % 2 === 0 ? -0.34 : 0.34,
        });
      }
    }

    // 4. Optional counter-melody sparkle in second half / B section
    if (inst.counter && (isBSection || (isAPrime && b % 2 === 1))) {
      tracks.counter.push({
        voice: inst.counter,
        startBeat: barBeat + (cfg.beatsPerBar === 3 ? 1.5 : 2.0),
        durBeat: 1.8,
        midi: chord[chord.length - 1] + 12,
        vel: 0.2,
        pan: b % 2 === 0 ? 0.42 : -0.42,
      });
    }

    // 5. Lead melody (lands on chord tones at beat 0 and follows motif shape)
    if (inst.lead) {
      const rhythm = cfg.melodyRhythm || [0, 1.5, 2, 3];
      const hits = cfg.beatsPerBar === 3 ? Math.min(3, rhythm.length) : Math.min(4, rhythm.length);
      for (let m = 0; m < hits; m++) {
        if (m > 0 && rng() < 0.16 && !isBSection) continue;
        const beatOff = rhythm[(b * 2 + m) % rhythm.length];
        if (beatOff >= cfg.beatsPerBar) continue;

        if (m === 0) {
          // Anchor beat 0 on nearest chord tone in scale for strong harmonic resolution
          const chordClasses = new Set(chord.map((n) => n % 12));
          let bestIdx = melodyIdx;
          let bestDist = 999;
          for (let si = 0; si < cfg.scale.length; si++) {
            if (chordClasses.has(cfg.scale[si] % 12)) {
              const d = Math.abs(si - melodyIdx);
              if (d < bestDist) { bestDist = d; bestIdx = si; }
            }
          }
          melodyIdx = bestIdx;
        } else {
          const delta = isBSection ? (Math.floor(rng() * 5) - 1) : motif[(b + m) % motif.length];
          melodyIdx = Math.max(0, Math.min(cfg.scale.length - 1, melodyIdx + delta));
        }

        const durBeat = rng() < 0.38 ? 1.85 : 1.05;
        const vel = (m === 0 ? 0.38 : 0.29) * (isBSection ? 1.12 : 1.0) * (0.9 + rng() * 0.16);
        tracks.lead.push({
          voice: inst.lead,
          startBeat: barBeat + beatOff,
          durBeat,
          midi: cfg.scale[melodyIdx],
          vel,
          pan: (rng() - 0.5) * 0.28,
        });
      }
    }

    // 6. Drums / percussion groove
    if (Array.isArray(cfg.drumPattern) && cfg.drumPattern.length > 0) {
      for (const hit of cfg.drumPattern) {
        if (hit.beat >= cfg.beatsPerBar) continue;
        tracks.drums.push({
          drum: hit.drum,
          startBeat: barBeat + hit.beat,
          vel: hit.vel * (0.92 + rng() * 0.14),
          pan: hit.pan ?? (hit.drum.includes('hihat') || hit.drum === 'shaker' ? 0.22 : 0),
        });
      }
    }
  }

  return {
    preset,
    cfg,
    bpm: useBpm,
    beatsPerBar: cfg.beatsPerBar,
    bars: useBars,
    beatSec,
    barSec,
    loopSec: useBars * barSec,
    tracks,
  };
}
