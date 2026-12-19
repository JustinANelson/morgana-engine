import fs from 'node:fs';
import path from 'node:path';
import { writeAudioFile } from './lib/ogg-encode.mjs';

export const SFX_PRESETS = {
  ui_click: {
    wave: 'triangle',
    duration: 0.06,
    attack: 0.002,
    decay: 0.025,
    sustain: 0.1,
    release: 0.02,
    freqStart: 880,
    freqEnd: 520,
    gain: 0.45,
  },
  ui_confirm: {
    duration: 0.18,
    attack: 0.004,
    decay: 0.04,
    sustain: 0.4,
    release: 0.06,
    gain: 0.45,
    notes: [
      { freq: 523.25, start: 0, duration: 0.07, wave: 'triangle' },
      { freq: 783.99, start: 0.06, duration: 0.12, wave: 'triangle' },
    ],
  },
  coin: {
    duration: 0.24,
    attack: 0.003,
    decay: 0.05,
    sustain: 0.3,
    release: 0.08,
    gain: 0.45,
    notes: [
      { freq: 987.77, start: 0, duration: 0.07, wave: 'square' },
      { freq: 1318.51, start: 0.06, duration: 0.18, wave: 'sine' },
    ],
  },
  hoe: {
    wave: 'noise',
    duration: 0.14,
    attack: 0.003,
    decay: 0.06,
    sustain: 0.15,
    release: 0.05,
    freqStart: 220,
    freqEnd: 90,
    lowpass: 0.25,
    gain: 0.55,
  },
  water: {
    wave: 'noise',
    duration: 0.26,
    attack: 0.02,
    decay: 0.08,
    sustain: 0.5,
    release: 0.12,
    lowpass: 0.35,
    vibratoFreq: 14,
    vibratoDepth: 0.2,
    gain: 0.4,
  },
  harvest: {
    duration: 0.22,
    attack: 0.004,
    decay: 0.05,
    sustain: 0.35,
    release: 0.07,
    gain: 0.45,
    notes: [
      { freq: 587.33, start: 0, duration: 0.07, wave: 'triangle' },
      { freq: 880.0, start: 0.06, duration: 0.14, wave: 'sine' },
    ],
  },
  level_up: {
    duration: 0.52,
    attack: 0.005,
    decay: 0.06,
    sustain: 0.5,
    release: 0.15,
    gain: 0.45,
    notes: [
      { freq: 523.25, start: 0.0, duration: 0.11, wave: 'triangle' },
      { freq: 659.25, start: 0.1, duration: 0.11, wave: 'triangle' },
      { freq: 783.99, start: 0.2, duration: 0.11, wave: 'triangle' },
      { freq: 1046.5, start: 0.3, duration: 0.22, wave: 'sine' },
    ],
  },
  door: {
    wave: 'triangle',
    duration: 0.18,
    attack: 0.005,
    decay: 0.07,
    sustain: 0.25,
    release: 0.06,
    freqStart: 220,
    freqEnd: 130,
    lowpass: 0.4,
    gain: 0.5,
  },
  footstep: {
    wave: 'noise',
    duration: 0.08,
    attack: 0.002,
    decay: 0.035,
    sustain: 0.1,
    release: 0.03,
    lowpass: 0.2,
    gain: 0.4,
  },
  hit: {
    wave: 'saw',
    duration: 0.15,
    attack: 0.002,
    decay: 0.06,
    sustain: 0.15,
    release: 0.05,
    freqStart: 320,
    freqEnd: 75,
    lowpass: 0.45,
    gain: 0.5,
  },
  // Surface-aware footsteps
  footstep_grass: {
    wave: 'noise', duration: 0.09, attack: 0.008, decay: 0.04, sustain: 0.15, release: 0.04,
    lowpass: 0.42, gain: 0.34,
  },
  footstep_wood: {
    wave: 'triangle', duration: 0.075, attack: 0.002, decay: 0.03, sustain: 0.1, release: 0.03,
    freqStart: 195, freqEnd: 88, lowpass: 0.38, gain: 0.44,
  },
  footstep_stone: {
    wave: 'noise', duration: 0.065, attack: 0.001, decay: 0.025, sustain: 0.08, release: 0.025,
    lowpass: 0.65, gain: 0.4,
  },
  footstep_water: {
    wave: 'noise', duration: 0.15, attack: 0.005, decay: 0.06, sustain: 0.2, release: 0.06,
    lowpass: 0.36, vibratoFreq: 18, vibratoDepth: 0.25, gain: 0.42,
  },
  footstep_snow: {
    wave: 'noise', duration: 0.11, attack: 0.012, decay: 0.05, sustain: 0.12, release: 0.04,
    lowpass: 0.28, gain: 0.35,
  },
  footstep_soil: {
    wave: 'noise', duration: 0.09, attack: 0.004, decay: 0.04, sustain: 0.1, release: 0.03,
    lowpass: 0.22, gain: 0.38,
  },
  // Cozy farming, crafting, fishing & spell foley
  wood_creak: {
    wave: 'saw', duration: 0.34, attack: 0.03, decay: 0.1, sustain: 0.35, release: 0.12,
    freqStart: 135, freqEnd: 92, vibratoFreq: 24, vibratoDepth: 0.09, lowpass: 0.25, gain: 0.32,
  },
  water_splash: {
    wave: 'noise', duration: 0.38, attack: 0.004, decay: 0.14, sustain: 0.25, release: 0.16,
    lowpass: 0.48, vibratoFreq: 12, vibratoDepth: 0.3, gain: 0.48,
  },
  crop_rustle: {
    wave: 'noise', duration: 0.22, attack: 0.02, decay: 0.08, sustain: 0.25, release: 0.09,
    lowpass: 0.55, vibratoFreq: 15, vibratoDepth: 0.18, gain: 0.32,
  },
  anvil_clang: {
    duration: 0.45, attack: 0.002, decay: 0.12, sustain: 0.22, release: 0.26, gain: 0.48,
    notes: [
      { freq: 1180, start: 0, duration: 0.42, wave: 'sine' },
      { freq: 2460, start: 0, duration: 0.28, wave: 'triangle' },
      { freq: 3690, start: 0, duration: 0.16, wave: 'sine' },
    ],
  },
  fish_cast: {
    wave: 'noise', duration: 0.28, attack: 0.02, decay: 0.09, sustain: 0.2, release: 0.12,
    freqStart: 420, freqEnd: 1100, lowpass: 0.62, gain: 0.38,
  },
  fish_reel: {
    duration: 0.34, attack: 0.004, decay: 0.03, sustain: 0.2, release: 0.03, gain: 0.35,
    notes: [
      { freq: 420, start: 0.0, duration: 0.04, wave: 'square' },
      { freq: 440, start: 0.08, duration: 0.04, wave: 'square' },
      { freq: 460, start: 0.16, duration: 0.04, wave: 'square' },
      { freq: 490, start: 0.24, duration: 0.04, wave: 'square' },
    ],
  },
  animal_cluck: {
    duration: 0.18, attack: 0.006, decay: 0.04, sustain: 0.2, release: 0.04, gain: 0.38,
    notes: [
      { freq: 620, freqEnd: 460, start: 0.0, duration: 0.07, wave: 'triangle' },
      { freq: 680, freqEnd: 510, start: 0.09, duration: 0.08, wave: 'triangle' },
    ],
  },
  animal_moo: {
    wave: 'saw', duration: 0.65, attack: 0.08, decay: 0.18, sustain: 0.55, release: 0.22,
    freqStart: 138, freqEnd: 108, vibratoFreq: 5, vibratoDepth: 0.03, lowpass: 0.18, gain: 0.42,
  },
  spell_fire: {
    wave: 'noise', duration: 0.48, attack: 0.03, decay: 0.16, sustain: 0.35, release: 0.2,
    lowpass: 0.32, vibratoFreq: 9, vibratoDepth: 0.28, gain: 0.46,
  },
  spell_ice: {
    duration: 0.42, attack: 0.005, decay: 0.09, sustain: 0.3, release: 0.18, gain: 0.42,
    notes: [
      { freq: 1318.5, start: 0.0, duration: 0.18, wave: 'sine' },
      { freq: 1760.0, start: 0.06, duration: 0.22, wave: 'triangle' },
      { freq: 2093.0, start: 0.12, duration: 0.28, wave: 'sine' },
    ],
  },
  spell_heal: {
    duration: 0.56, attack: 0.015, decay: 0.12, sustain: 0.45, release: 0.24, gain: 0.4,
    notes: [
      { freq: 523.25, start: 0.0, duration: 0.24, wave: 'sine' },
      { freq: 659.25, start: 0.08, duration: 0.26, wave: 'sine' },
      { freq: 783.99, start: 0.16, duration: 0.3, wave: 'sine' },
      { freq: 1046.5, start: 0.24, duration: 0.32, wave: 'sine' },
    ],
  },
};

function mulberry32(seed) {
  let a = (seed >>> 0) || 1;
  return function next() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function sampleWave(wave, phase, rng) {
  const p = phase - Math.floor(phase);
  switch (wave) {
    case 'square':
      return p < 0.5 ? 1 : -1;
    case 'triangle':
      return 1 - 4 * Math.abs(Math.round(p - 0.25) - (p - 0.25));
    case 'saw':
      return 2 * p - 1;
    case 'noise':
      return rng() * 2 - 1;
    case 'sine':
    default:
      return Math.sin(2 * Math.PI * p);
  }
}

function adsrEnvelope(t, duration, attack, decay, sustain, release) {
  const a = Math.max(0.0001, attack);
  const d = Math.max(0.0001, decay);
  const r = Math.max(0.0001, release);
  const relStart = Math.max(a + d, duration - r);

  if (t < a) return t / a;
  if (t < a + d) return 1 - ((t - a) / d) * (1 - sustain);
  if (t < relStart) return sustain;
  if (t < duration) return sustain * Math.max(0, 1 - (t - relStart) / r);
  return 0;
}

function encodeWavMono16(samples, sampleRate) {
  const dataBytes = samples.length * 2;
  const buf = Buffer.allocUnsafe(44 + dataBytes);
  buf.write('RIFF', 0, 'ascii');
  buf.writeUInt32LE(36 + dataBytes, 4);
  buf.write('WAVE', 8, 'ascii');
  buf.write('fmt ', 12, 'ascii');
  buf.writeUInt32LE(16, 16); // PCM chunk size
  buf.writeUInt16LE(1, 20); // PCM format
  buf.writeUInt16LE(1, 22); // mono
  buf.writeUInt32LE(sampleRate, 24);
  buf.writeUInt32LE(sampleRate * 2, 28); // byte rate
  buf.writeUInt16LE(2, 32); // block align
  buf.writeUInt16LE(16, 34); // bits per sample
  buf.write('data', 36, 'ascii');
  buf.writeUInt32LE(dataBytes, 40);

  for (let i = 0; i < samples.length; i++) {
    const clamped = Math.max(-1, Math.min(1, samples[i]));
    buf.writeInt16LE(Math.round(clamped * 32767), 44 + i * 2);
  }
  return buf;
}

/**
 * Deterministically synthesizes a 16-bit mono PCM `.wav` buffer from a recipe or preset.
 */
export function synthesizeWav(recipe = {}) {
  const base = recipe.preset ? SFX_PRESETS[recipe.preset] : null;
  if (recipe.preset && !base) {
    throw new Error(`Unknown SFX preset "${recipe.preset}"`);
  }
  const cfg = {
    wave: 'sine',
    duration: 0.2,
    attack: 0.005,
    decay: 0.05,
    sustain: 0.4,
    release: 0.05,
    freqStart: 440,
    freqEnd: 440,
    vibratoFreq: 0,
    vibratoDepth: 0,
    lowpass: 1,
    gain: 0.5,
    sampleRate: 22050,
    seed: 1337,
    ...(base || {}),
    ...recipe,
  };

  const sampleRate = Math.max(8000, Number(cfg.sampleRate) || 22050);
  const duration = Math.max(0.01, Number(cfg.duration) || 0.2);
  const totalSamples = Math.max(1, Math.round(duration * sampleRate));
  const samples = new Float32Array(totalSamples);
  const rng = mulberry32(cfg.seed);

  const notes = Array.isArray(cfg.notes) && cfg.notes.length > 0
    ? cfg.notes
    : [{
      freq: cfg.freqStart,
      freqEnd: cfg.freqEnd,
      start: 0,
      duration,
      wave: cfg.wave,
    }];

  for (const note of notes) {
    const nStart = Math.max(0, Number(note.start) || 0);
    const nDur = Math.max(0.005, Number(note.duration) || duration);
    const startIdx = Math.floor(nStart * sampleRate);
    const endIdx = Math.min(totalSamples, Math.ceil((nStart + nDur) * sampleRate));
    const f0 = Math.max(20, Number(note.freq ?? cfg.freqStart) || 440);
    const f1 = Math.max(20, Number(note.freqEnd ?? note.freq ?? cfg.freqEnd ?? f0) || f0);
    const wave = note.wave || cfg.wave || 'sine';

    let phase = 0;
    for (let i = startIdx; i < endIdx; i++) {
      const localT = (i - startIdx) / sampleRate;
      const u = Math.min(1, localT / nDur);
      let freq = f0 * Math.pow(f1 / f0, u);
      if (cfg.vibratoFreq > 0 && cfg.vibratoDepth > 0) {
        freq *= 1 + Math.sin(2 * Math.PI * cfg.vibratoFreq * localT) * cfg.vibratoDepth;
      }
      phase += freq / sampleRate;
      const env = adsrEnvelope(
        localT,
        nDur,
        Number(cfg.attack),
        Number(cfg.decay),
        Number(cfg.sustain),
        Number(cfg.release),
      );
      samples[i] += sampleWave(wave, phase, rng) * env * Number(cfg.gain);
    }
  }

  const alpha = Math.max(0.01, Math.min(1, Number(cfg.lowpass ?? 1)));
  if (alpha < 1) {
    let prev = 0;
    for (let i = 0; i < totalSamples; i++) {
      prev = prev + alpha * (samples[i] - prev);
      samples[i] = prev;
    }
  }

  return encodeWavMono16(samples, sampleRate);
}

/**
 * Generates `.wav` or `.ogg` files from a JSON SFX spec (`{ defaults?, format?, quality?, sounds: { name: recipe } }`).
 * Existing files are preserved unless `opts.force` is true.
 */
export function generateSfxFromSpec(specPath, outDir, opts = {}) {
  const absSpec = path.resolve(specPath);
  const absOut = path.resolve(outDir);
  const raw = JSON.parse(fs.readFileSync(absSpec, 'utf8'));
  const defaults = raw.defaults || {};
  const sounds = raw.sounds || {};
  const format = String(opts.format || raw.format || 'wav').toLowerCase().replace(/^\./, '');
  const quality = opts.quality ?? raw.quality ?? 5;

  fs.mkdirSync(absOut, { recursive: true });
  const generated = [];
  const skipped = [];

  for (const [name, recipe] of Object.entries(sounds)) {
    const ext = format === 'ogg' ? 'ogg' : 'wav';
    const outFile = path.join(absOut, `${name}.${ext}`);
    if (fs.existsSync(outFile) && !opts.force) {
      skipped.push(outFile);
      continue;
    }
    const wav = synthesizeWav({ ...defaults, ...recipe });
    writeAudioFile(outFile, wav, { quality });
    generated.push(outFile);
  }

  return { outDir: absOut, generated, skipped };
}
