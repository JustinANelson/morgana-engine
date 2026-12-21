// Studio-grade, deterministic, multi-genre SoundFX synthesizer for Morgana Engine.
// Supports layered stereo recipes (osc, fm, modal, noise, pluck) + FX bus (chorus, delay, reverb, mastering EQ)
// while keeping full backwards compatibility with legacy single-layer recipes.

import fs from 'node:fs';
import path from 'node:path';
import {
  DEFAULT_SAMPLE_RATE,
  adsrEnvelope,
  applyChorus,
  applyStereoDelay,
  applyStereoReverb,
  clamp,
  masterStereoPcm,
  mulberry32,
  renderFmLayer,
  renderModalLayer,
  renderNoiseLayer,
  renderOscLayer,
  renderPluckLayer,
  sampleOsc,
} from './lib/dsp.mjs';
import { encodePcmToWav, writeAudioFile } from './lib/ogg-encode.mjs';

export const SFX_GENRES = [
  'core_ui',
  'footsteps',
  'fantasy_rpg',
  'cozy_farming',
  'dark_roguelike',
  'scifi_cyberpunk',
  'horror_mystery',
  'retro_chiptune',
];

import { SFX_PRESETS_A } from './lib/sfx-presets-a.mjs';
import { SFX_PRESETS_B } from './lib/sfx-presets-b.mjs';

export const SFX_PRESETS = { ...SFX_PRESETS_A, ...SFX_PRESETS_B };

export function listSfxPresetsByGenre(genre) {
  const entries = Object.entries(SFX_PRESETS);
  if (!genre || genre === 'all') return entries.map(([id, cfg]) => ({ id, genre: cfg.genre, category: cfg.category, description: cfg.description }));
  return entries
    .filter(([, cfg]) => cfg.genre === genre)
    .map(([id, cfg]) => ({ id, genre: cfg.genre, category: cfg.category, description: cfg.description }));
}

function renderLegacyMonoRecipe(cfg, sr, rng) {
  const duration = Math.max(0.01, Number(cfg.duration) || 0.2);
  const totalSamples = Math.max(1, Math.round(duration * sr));
  const samples = new Float32Array(totalSamples);
  const notes = Array.isArray(cfg.notes) && cfg.notes.length > 0
    ? cfg.notes
    : [{ freq: cfg.freqStart ?? 440, freqEnd: cfg.freqEnd ?? cfg.freqStart ?? 440, start: 0, duration, wave: cfg.wave || 'sine' }];

  for (const note of notes) {
    const nStart = Math.max(0, Number(note.start) || 0);
    const nDur = Math.max(0.005, Number(note.duration) || duration);
    const startIdx = Math.floor(nStart * sr);
    const endIdx = Math.min(totalSamples, Math.ceil((nStart + nDur) * sr));
    const f0 = Math.max(20, Number(note.freq ?? cfg.freqStart) || 440);
    const f1 = Math.max(20, Number(note.freqEnd ?? note.freq ?? cfg.freqEnd ?? f0) || f0);
    const wave = note.wave || cfg.wave || 'sine';

    let phase = 0;
    for (let i = startIdx; i < endIdx; i++) {
      const localT = (i - startIdx) / sr;
      const u = Math.min(1, localT / nDur);
      let freq = f0 * Math.pow(f1 / f0, u);
      if (cfg.vibratoFreq > 0 && cfg.vibratoDepth > 0) {
        freq *= 1 + Math.sin(2 * Math.PI * cfg.vibratoFreq * localT) * cfg.vibratoDepth;
      }
      const dt = freq / sr;
      phase += dt;
      const env = adsrEnvelope(localT, nDur, Number(cfg.attack ?? 0.005), Number(cfg.decay ?? 0.05), Number(cfg.sustain ?? 0.4), Number(cfg.release ?? 0.05));
      samples[i] += sampleOsc(wave, phase, dt, 0.5, rng) * env * Number(cfg.gain ?? 0.5);
    }
  }
  const alpha = clamp(Number(cfg.lowpass ?? 1), 0.01, 1);
  if (alpha < 1) {
    let prev = 0;
    for (let i = 0; i < totalSamples; i++) {
      prev = prev + alpha * (samples[i] - prev);
      samples[i] = prev;
    }
  }
  return encodePcmToWav(samples, { sampleRate: sr, channels: 1 });
}

function jitterLayer(layer, pitchMult, filterMult, decayMult) {
  const out = { ...layer };
  if (out.freq) out.freq = out.freq * pitchMult;
  if (out.freqStart) out.freqStart = out.freqStart * pitchMult;
  if (out.freqEnd) out.freqEnd = out.freqEnd * pitchMult;
  if (out.carrierHz) out.carrierHz = out.carrierHz * pitchMult;
  if (out.carrierEndHz) out.carrierEndHz = out.carrierEndHz * pitchMult;
  if (out.filterStartHz) out.filterStartHz = out.filterStartHz * filterMult;
  if (out.filterEndHz) out.filterEndHz = out.filterEndHz * filterMult;
  if (out.decay) out.decay = out.decay * decayMult;
  if (out.release) out.release = out.release * decayMult;
  if (Array.isArray(out.modes)) {
    out.modes = out.modes.map((m) => ({
      ...m,
      freq: m.freq * pitchMult,
      decay: m.decay / Math.max(0.5, decayMult),
    }));
  }
  return out;
}

/**
 * Deterministically synthesizes a 16-bit PCM `.wav` buffer from a preset name or recipe.
 * Layered studio presets render at 44.1 kHz stereo unless explicitly overridden.
 */
export function synthesizeWav(recipe = {}) {
  const base = recipe.preset ? SFX_PRESETS[recipe.preset] : null;
  if (recipe.preset && !base) {
    throw new Error(`Unknown SFX preset "${recipe.preset}"`);
  }
  const cfg = { ...(base || {}), ...recipe };
  const seed = Number(cfg.seed ?? 1337);
  const rng = mulberry32(seed);

  // Backwards-compatible legacy single-layer path
  if (!Array.isArray(cfg.layers) || cfg.layers.length === 0) {
    const sr = Math.max(8000, Number(cfg.sampleRate) || 22050);
    return renderLegacyMonoRecipe(cfg, sr, rng);
  }

  const sr = Math.max(16000, Number(cfg.sampleRate) || DEFAULT_SAMPLE_RATE);
  const duration = Math.max(0.03, Number(cfg.duration) || 0.3);
  const totalFrames = Math.max(64, Math.round(duration * sr));
  let left = new Float32Array(totalFrames);
  let right = new Float32Array(totalFrames);

  for (const layer of cfg.layers) {
    const type = layer.type || 'osc';
    if (type === 'fm') renderFmLayer(left, right, layer, sr);
    else if (type === 'modal') renderModalLayer(left, right, layer, sr, rng);
    else if (type === 'noise') renderNoiseLayer(left, right, layer, sr, rng);
    else if (type === 'pluck') renderPluckLayer(left, right, layer, sr, rng);
    else renderOscLayer(left, right, layer, sr, rng);
  }

  const fx = cfg.fx || {};
  if (fx.chorus) [left, right] = applyChorus(left, right, sr, fx.chorus);
  if (fx.delay) [left, right] = applyStereoDelay(left, right, sr, fx.delay);
  if (fx.reverb) [left, right] = applyStereoReverb(left, right, sr, fx.reverb);

  const interleaved = masterStereoPcm(left, right, sr, {
    targetPeak: fx.normalizePeak ?? 0.86,
    compThresholdDb: -12,
    compRatio: 2.0,
    ...(fx.eq || {}),
  });

  if (Number(cfg.channels) === 1) {
    const mono = new Float32Array(totalFrames);
    for (let i = 0; i < totalFrames; i++) {
      mono[i] = (interleaved[i * 2] + interleaved[i * 2 + 1]) * 0.5;
    }
    return encodePcmToWav(mono, { sampleRate: sr, channels: 1 });
  }
  return encodePcmToWav(interleaved, { sampleRate: sr, channels: 2 });
}

/**
 * Generates `count` deterministic natural variations of an SFX recipe or preset
 * (subtle pitch, filter cutoff, decay, and RNG shifts).
 */
export function synthesizeSfxVariations(recipe = {}, count = 3) {
  const base = recipe.preset ? SFX_PRESETS[recipe.preset] : null;
  if (recipe.preset && !base) {
    throw new Error(`Unknown SFX preset "${recipe.preset}"`);
  }
  const merged = { ...(base || {}), ...recipe };
  const baseSeed = Number(merged.seed ?? 1337);
  const nVar = Math.max(1, Math.min(8, Math.round(count)));
  const results = [];

  for (let i = 0; i < nVar; i++) {
    const varSeed = baseSeed + i * 97;
    const rng = mulberry32(varSeed);
    const pitchMult = i === 0 ? 1.0 : 1 + (rng() * 2 - 1) * 0.04;
    const filterMult = i === 0 ? 1.0 : 1 + (rng() * 2 - 1) * 0.08;
    const decayMult = i === 0 ? 1.0 : 1 + (rng() * 2 - 1) * 0.06;
    const layers = Array.isArray(merged.layers)
      ? merged.layers.map((l) => jitterLayer(l, pitchMult, filterMult, decayMult))
      : undefined;
    const wav = synthesizeWav({
      ...merged,
      seed: varSeed,
      ...(layers ? { layers } : {}),
    });
    results.push({ index: i + 1, seed: varSeed, wav });
  }
  return results;
}

/**
 * Generates `.wav` or `.ogg` files from a JSON SFX spec (`{ defaults?, format?, quality?, sounds: { name: recipe } }`).
 * If a sound entry has `variations: N`, writes `<name>_1.<ext> .. <name>_N.<ext>` (plus `<name>.<ext>` as variation 1).
 * Existing files are preserved unless `opts.force` is true (Mandate #9).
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
    const merged = { ...defaults, ...recipe };
    const varCount = Number(opts.variations ?? merged.variations ?? 0);
    if (varCount > 1) {
      const vars = synthesizeSfxVariations(merged, varCount);
      for (const v of vars) {
        const outFile = path.join(absOut, `${name}_${v.index}.${ext}`);
        if (fs.existsSync(outFile) && !opts.force) {
          skipped.push(outFile);
          continue;
        }
        writeAudioFile(outFile, v.wav, { quality });
        generated.push(outFile);
      }
      continue;
    }

    const outFile = path.join(absOut, `${name}.${ext}`);
    if (fs.existsSync(outFile) && !opts.force) {
      skipped.push(outFile);
      continue;
    }
    const wav = synthesizeWav(merged);
    writeAudioFile(outFile, wav, { quality });
    generated.push(outFile);
  }

  return { outDir: absOut, generated, skipped };
}
