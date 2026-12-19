// Studio-grade stereo instrument & percussion voices for Morgana Engine's multi-genre music studio.
// All voices are pure, deterministic functions of (startSec, durSec, midi, vel, pan, sr, rng).

import {
  DEFAULT_SAMPLE_RATE,
  addPan,
  clamp,
  createBiquad,
  createNoiseGen,
  midiToFreq,
  mulberry32,
  polyBlep,
  renderFmLayer,
  renderModalLayer,
  renderNoiseLayer,
  renderOscLayer,
  renderPluckLayer,
} from './dsp.mjs';

function renderGuitar(left, right, p, sr, rng) {
  renderPluckLayer(left, right, {
    start: p.startSec, duration: p.durSec, freq: midiToFreq(p.midi),
    brightness: 0.46, pickPos: 0.24, bodyMix: 0.44, gain: p.vel * 0.85, pan: p.pan,
  }, sr, rng);
}

function renderHarp(left, right, p, sr, rng) {
  renderPluckLayer(left, right, {
    start: p.startSec, duration: p.durSec * 1.25, freq: midiToFreq(p.midi),
    brightness: 0.68, pickPos: 0.34, bodyMix: 0.28, damping: 0.9978, gain: p.vel * 0.72, pan: p.pan,
  }, sr, rng);
}

function renderLute(left, right, p, sr, rng) {
  renderPluckLayer(left, right, {
    start: p.startSec, duration: p.durSec, freq: midiToFreq(p.midi),
    brightness: 0.74, pickPos: 0.14, bodyMix: 0.36, damping: 0.9945, gain: p.vel * 0.78, pan: p.pan,
  }, sr, rng);
}

function renderPiano(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  const start = Math.floor(p.startSec * sr);
  const len = Math.min(Math.round(p.durSec * sr), left.length - start);
  if (len <= 0) return;
  const twoPi = 2 * Math.PI;
  const detune = 1 + (rng() - 0.5) * 0.0022;
  const decayRate = 1.05 + Math.max(0, (p.midi - 58) * 0.042);

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = clamp(t / 0.009, 0, 1);
    const rel = t > p.durSec - 0.14 ? clamp((p.durSec - t) / 0.14, 0, 1) : 1;
    const env = atk * rel;
    const h1 = Math.sin(twoPi * freq * t) * Math.exp(-t * decayRate);
    const h2 = 0.36 * Math.sin(twoPi * freq * 2 * detune * t) * Math.exp(-t * decayRate * 1.75);
    const h3 = 0.14 * Math.sin(twoPi * freq * 3 * t) * Math.exp(-t * decayRate * 2.8);
    const h4 = 0.05 * Math.sin(twoPi * freq * 4 * t) * Math.exp(-t * decayRate * 4.0);
    const h5 = 0.02 * Math.sin(twoPi * freq * 5.01 * t) * Math.exp(-t * decayRate * 5.2);
    const hammer = t < 0.016 ? (rng() * 2 - 1) * Math.exp(-t * 290) * 0.09 : 0;
    addPan(left, right, start + i, (h1 + h2 + h3 + h4 + h5 + hammer) * env * p.vel * 0.68, p.pan);
  }
}

function renderFlute(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  const start = Math.floor(p.startSec * sr);
  const len = Math.min(Math.round(p.durSec * sr), left.length - start);
  if (len <= 0) return;
  const twoPi = 2 * Math.PI;
  let phase = 0;
  let breathLp = 0;
  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = clamp(t / 0.08, 0, 1);
    const rel = t > p.durSec - 0.16 ? clamp((p.durSec - t) / 0.16, 0, 1) : 1;
    const vibAmt = clamp((t - 0.14) / 0.25, 0, 1) * 0.0048;
    const f = freq * (1 + Math.sin(twoPi * 5.2 * t) * vibAmt);
    phase += f / sr;
    const body = Math.sin(twoPi * phase) * 0.84 + Math.sin(twoPi * phase * 2) * 0.17 + Math.sin(twoPi * phase * 3) * 0.05;
    breathLp += 0.09 * ((rng() * 2 - 1) - breathLp);
    const breathEnv = Math.exp(-t * 7.5) * 0.14 + 0.03;
    addPan(left, right, start + i, (body + breathLp * breathEnv) * atk * rel * p.vel * 0.56, p.pan);
  }
}

function renderBass(left, right, p, sr) {
  const freq = midiToFreq(p.midi);
  const start = Math.floor(p.startSec * sr);
  const len = Math.min(Math.round(p.durSec * sr), left.length - start);
  if (len <= 0) return;
  const twoPi = 2 * Math.PI;
  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = clamp(t / 0.012, 0, 1);
    const rel = t > p.durSec - 0.08 ? clamp((p.durSec - t) / 0.08, 0, 1) : 1;
    const env = atk * Math.exp(-t * 1.65) * rel;
    const s = Math.sin(twoPi * freq * t) * 0.84 + Math.sin(twoPi * freq * 2 * t) * 0.24 + Math.sin(twoPi * freq * 3 * t) * 0.06;
    addPan(left, right, start + i, s * env * p.vel * 0.72, 0);
  }
}

function renderChime(left, right, p, sr) {
  renderFmLayer(left, right, {
    start: p.startSec, duration: p.durSec, carrierHz: midiToFreq(p.midi),
    modRatio: 2.0, modIndexStart: 1.35, modIndexEnd: 0.08, modDecay: 4.0,
    attack: 0.003, decayRate: 2.3, gain: p.vel * 0.46, pan: p.pan,
  }, sr);
}

function renderMarimba(left, right, p, sr, rng) {
  const f = midiToFreq(p.midi);
  renderModalLayer(left, right, {
    start: p.startSec, duration: Math.min(0.65, p.durSec),
    modes: [{ freq: f, amp: 1.0, decay: 7.5 }, { freq: f * 3.98, amp: 0.32, decay: 22 }],
    strikeMs: 3.5, strikeNoise: 0.14, gain: p.vel * 0.62, pan: p.pan,
  }, sr, rng);
}

function renderStrings(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  const atk = Math.min(0.28, p.durSec * 0.32);
  const rel = Math.min(0.32, p.durSec * 0.35);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'saw', freqStart: freq, freqEnd: freq,
    unison: 4, detuneCents: 18, attack: atk, decay: 0.18, sustain: 0.82, release: rel,
    vibratoFreq: 5.1, vibratoDepth: 0.0035, vibratoDelay: 0.18,
    filterType: 'lowpass', filterStartHz: Math.min(2800, freq * 4.5), filterEndHz: Math.min(2000, freq * 3.2), filterQ: 0.85,
    gain: p.vel * 0.34, pan: p.pan,
  }, sr, rng);
}

function renderBrass(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'saw', freqStart: freq, freqEnd: freq,
    unison: 2, detuneCents: 9, attack: 0.045, decay: 0.14, sustain: 0.72, release: Math.min(0.16, p.durSec * 0.28),
    vibratoFreq: 4.8, vibratoDepth: 0.0028, vibratoDelay: 0.22,
    filterType: 'lowpass', filterStartHz: freq * 2.2, filterEndHz: freq * 5.8, filterQ: 1.5,
    gain: p.vel * 0.36, pan: p.pan,
  }, sr, rng);
}

function renderOrgan(left, right, p, sr) {
  const freq = midiToFreq(p.midi);
  const start = Math.floor(p.startSec * sr);
  const len = Math.min(Math.round(p.durSec * sr), left.length - start);
  if (len <= 0) return;
  const twoPi = 2 * Math.PI;
  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = clamp(t / 0.018, 0, 1);
    const rel = t > p.durSec - 0.09 ? clamp((p.durSec - t) / 0.09, 0, 1) : 1;
    const s = (
      Math.sin(twoPi * freq * 0.5 * t) * 0.32 +
      Math.sin(twoPi * freq * t) * 0.45 +
      Math.sin(twoPi * freq * 2 * t) * 0.26 +
      Math.sin(twoPi * freq * 3 * t) * 0.14 +
      Math.sin(twoPi * freq * 4 * t) * 0.08
    );
    addPan(left, right, start + i, s * atk * rel * p.vel * 0.42, p.pan);
  }
}

function renderPad(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  const atk = Math.min(0.45, p.durSec * 0.35);
  const rel = Math.min(0.55, p.durSec * 0.38);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'saw', freqStart: freq, freqEnd: freq,
    unison: 5, detuneCents: 20, attack: atk, decay: 0.25, sustain: 0.78, release: rel,
    filterType: 'lowpass', filterStartHz: Math.min(1800, freq * 2.5), filterEndHz: Math.min(1200, freq * 1.9), filterQ: 1.0,
    gain: p.vel * 0.28, pan: p.pan,
  }, sr, rng);
}

function renderSynthLead(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'saw', freqStart: freq, freqEnd: freq,
    unison: 3, detuneCents: 13, attack: 0.015, decay: 0.12, sustain: 0.65, release: Math.min(0.18, p.durSec * 0.3),
    vibratoFreq: 5.8, vibratoDepth: 0.0045, vibratoDelay: 0.15,
    filterType: 'lowpass', filterStartHz: Math.min(5800, freq * 7.5), filterEndHz: Math.min(1800, freq * 2.8), filterQ: 2.1,
    gain: p.vel * 0.34, pan: p.pan,
  }, sr, rng);
}

function renderSynthBass(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'saw', freqStart: freq, freqEnd: freq,
    unison: 2, detuneCents: 6, attack: 0.006, decay: 0.14, sustain: 0.55, release: Math.min(0.08, p.durSec * 0.25),
    filterType: 'lowpass', filterStartHz: Math.min(1400, freq * 9), filterEndHz: Math.min(260, freq * 2.2), filterQ: 2.4,
    drive: 1.35, gain: p.vel * 0.48, pan: 0,
  }, sr, rng);
}

function renderArpSynth(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'pulse', duty: 0.32, freqStart: freq, freqEnd: freq,
    unison: 2, detuneCents: 10, attack: 0.004, decay: 0.1, sustain: 0.28, release: Math.min(0.08, p.durSec * 0.25),
    filterType: 'lowpass', filterStartHz: Math.min(4800, freq * 6.5), filterEndHz: Math.min(950, freq * 1.8), filterQ: 2.2,
    gain: p.vel * 0.32, pan: p.pan,
  }, sr, rng);
}

function renderChipPulse(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'pulse', duty: 0.25, freqStart: freq, freqEnd: freq,
    attack: 0.003, decay: 0.06, sustain: 0.72, release: Math.min(0.04, p.durSec * 0.2),
    vibratoFreq: 6.2, vibratoDepth: 0.004, vibratoDelay: 0.12,
    gain: p.vel * 0.34, pan: p.pan,
  }, sr, rng);
}

function renderChipSquare(left, right, p, sr, rng) {
  const freq = midiToFreq(p.midi);
  renderOscLayer(left, right, {
    start: p.startSec, duration: p.durSec, wave: 'square', freqStart: freq, freqEnd: freq,
    attack: 0.003, decay: 0.05, sustain: 0.75, release: Math.min(0.04, p.durSec * 0.2),
    vibratoFreq: 6.0, vibratoDepth: 0.0045, vibratoDelay: 0.1,
    gain: p.vel * 0.32, pan: p.pan,
  }, sr, rng);
}

function renderChipTri(left, right, p, sr) {
  const freq = midiToFreq(p.midi);
  const start = Math.floor(p.startSec * sr);
  const len = Math.min(Math.round(p.durSec * sr), left.length - start);
  if (len <= 0) return;
  let phase = 0;
  for (let i = 0; i < len; i++) {
    const t = i / sr;
    phase += freq / sr;
    const f = phase - Math.floor(phase);
    const tri = 1 - 4 * Math.abs(Math.round(f - 0.25) - (f - 0.25));
    // NES 4-bit stepped triangle feel
    const stepped = Math.round(tri * 7) / 7;
    const rel = t > p.durSec - 0.015 ? clamp((p.durSec - t) / 0.015, 0, 1) : 1;
    addPan(left, right, start + i, stepped * rel * p.vel * 0.56, 0);
  }
}

export function renderInstrumentNote(voice, left, right, params, sr = DEFAULT_SAMPLE_RATE, rng = mulberry32(1)) {
  switch (voice) {
    case 'guitar': return renderGuitar(left, right, params, sr, rng);
    case 'harp': return renderHarp(left, right, params, sr, rng);
    case 'lute': return renderLute(left, right, params, sr, rng);
    case 'piano': return renderPiano(left, right, params, sr, rng);
    case 'flute': return renderFlute(left, right, params, sr, rng);
    case 'bass': return renderBass(left, right, params, sr);
    case 'chime': return renderChime(left, right, params, sr);
    case 'marimba': return renderMarimba(left, right, params, sr, rng);
    case 'strings': return renderStrings(left, right, params, sr, rng);
    case 'brass': return renderBrass(left, right, params, sr, rng);
    case 'organ': return renderOrgan(left, right, params, sr);
    case 'pad': return renderPad(left, right, params, sr, rng);
    case 'synth_lead': return renderSynthLead(left, right, params, sr, rng);
    case 'synth_bass': return renderSynthBass(left, right, params, sr, rng);
    case 'arp_synth': return renderArpSynth(left, right, params, sr, rng);
    case 'chip_pulse': return renderChipPulse(left, right, params, sr, rng);
    case 'chip_square': return renderChipSquare(left, right, params, sr, rng);
    case 'chip_tri': return renderChipTri(left, right, params, sr);
    default: return renderPiano(left, right, params, sr, rng);
  }
}

/** 15 studio percussion voices (acoustic, orchestral, cyber/synthwave, and NES chiptune). */
export function renderDrumHit(drum, left, right, { startSec = 0, vel = 0.7, pan = 0 } = {}, sr = DEFAULT_SAMPLE_RATE, rng = mulberry32(7)) {
  switch (drum) {
    case 'kick':
      renderOscLayer(left, right, { start: startSec, duration: 0.22, wave: 'sine', freqStart: 138, freqEnd: 46, pitchCurve: 0.45, attack: 0.002, decay: 0.08, sustain: 0.08, release: 0.1, drive: 1.4, gain: vel * 0.72, pan: 0 }, sr, rng);
      renderNoiseLayer(left, right, { start: startSec, duration: 0.025, noise: 'white', filterType: 'bandpass', filterStartHz: 2400, filterQ: 1.5, gain: vel * 0.16, pan: 0 }, sr, rng);
      break;
    case 'cyber_kick':
      renderOscLayer(left, right, { start: startSec, duration: 0.26, wave: 'sine', freqStart: 185, freqEnd: 42, pitchCurve: 0.38, attack: 0.002, decay: 0.1, sustain: 0.12, release: 0.12, drive: 2.0, gain: vel * 0.78, pan: 0 }, sr, rng);
      break;
    case 'snare':
      renderOscLayer(left, right, { start: startSec, duration: 0.14, wave: 'triangle', freqStart: 210, freqEnd: 120, attack: 0.002, decay: 0.05, sustain: 0.05, release: 0.06, gain: vel * 0.42, pan }, sr, rng);
      renderNoiseLayer(left, right, { start: startSec, duration: 0.18, noise: 'white', filterType: 'bandpass', filterStartHz: 2600, filterEndHz: 1400, filterQ: 0.9, attack: 0.002, decay: 0.06, sustain: 0.12, release: 0.09, gain: vel * 0.46, pan }, sr, rng);
      break;
    case 'cyber_snare':
      renderOscLayer(left, right, { start: startSec, duration: 0.16, wave: 'triangle', freqStart: 240, freqEnd: 110, attack: 0.002, decay: 0.06, sustain: 0.05, release: 0.08, drive: 1.6, gain: vel * 0.46, pan }, sr, rng);
      renderNoiseLayer(left, right, { start: startSec, duration: 0.26, noise: 'white', filterType: 'highpass', filterStartHz: 1400, attack: 0.002, decay: 0.14, sustain: 0.18, release: 0.09, gain: vel * 0.5, pan }, sr, rng);
      break;
    case 'hihat_closed':
      renderNoiseLayer(left, right, { start: startSec, duration: 0.055, noise: 'white', filterType: 'highpass', filterStartHz: 6800, filterQ: 0.9, attack: 0.001, decay: 0.025, sustain: 0.04, release: 0.02, gain: vel * 0.26, pan }, sr, rng);
      break;
    case 'hihat_open':
      renderNoiseLayer(left, right, { start: startSec, duration: 0.24, noise: 'white', filterType: 'highpass', filterStartHz: 6200, filterQ: 0.9, attack: 0.002, decay: 0.08, sustain: 0.18, release: 0.12, gain: vel * 0.26, pan }, sr, rng);
      break;
    case 'shaker':
      renderNoiseLayer(left, right, { start: startSec, duration: 0.075, noise: 'pink', filterType: 'bandpass', filterStartHz: 5200, filterQ: 1.8, attack: 0.012, decay: 0.025, sustain: 0.1, release: 0.03, gain: vel * 0.24, pan }, sr, rng);
      break;
    case 'tambourine':
      renderModalLayer(left, right, { start: startSec, duration: 0.14, modes: [{ freq: 5400, amp: 0.5, decay: 28 }, { freq: 7200, amp: 0.4, decay: 34 }], strikeNoise: 0.45, gain: vel * 0.24, pan }, sr, rng);
      break;
    case 'rimshot':
      renderModalLayer(left, right, { start: startSec, duration: 0.06, modes: [{ freq: 820, amp: 0.8, decay: 70 }, { freq: 1680, amp: 0.5, decay: 85 }], strikeNoise: 0.3, gain: vel * 0.38, pan }, sr, rng);
      break;
    case 'timpani':
      renderOscLayer(left, right, { start: startSec, duration: 0.62, wave: 'sine', freqStart: 108, freqEnd: 74, pitchCurve: 0.35, attack: 0.006, decay: 0.22, sustain: 0.2, release: 0.28, drive: 1.3, gain: vel * 0.62, pan }, sr, rng);
      renderNoiseLayer(left, right, { start: startSec, duration: 0.06, noise: 'brown', filterType: 'lowpass', filterStartHz: 420, gain: vel * 0.24, pan }, sr, rng);
      break;
    case 'taiko':
      renderOscLayer(left, right, { start: startSec, duration: 0.5, wave: 'sine', freqStart: 132, freqEnd: 58, pitchCurve: 0.42, attack: 0.004, decay: 0.16, sustain: 0.18, release: 0.22, drive: 1.7, gain: vel * 0.68, pan }, sr, rng);
      renderNoiseLayer(left, right, { start: startSec, duration: 0.08, noise: 'brown', filterType: 'bandpass', filterStartHz: 320, filterQ: 1.1, gain: vel * 0.32, pan }, sr, rng);
      break;
    case 'hand_drum':
      renderOscLayer(left, right, { start: startSec, duration: 0.18, wave: 'sine', freqStart: 195, freqEnd: 112, attack: 0.003, decay: 0.07, sustain: 0.1, release: 0.08, gain: vel * 0.48, pan }, sr, rng);
      renderNoiseLayer(left, right, { start: startSec, duration: 0.05, noise: 'pink', filterType: 'bandpass', filterStartHz: 1100, gain: vel * 0.2, pan }, sr, rng);
      break;
    case 'chip_kick':
      renderOscLayer(left, right, { start: startSec, duration: 0.14, wave: 'triangle', freqStart: 220, freqEnd: 55, pitchCurve: 0.4, attack: 0.001, decay: 0.06, sustain: 0.05, release: 0.04, gain: vel * 0.58, pan: 0 }, sr, rng);
      break;
    case 'chip_snare':
      renderNoiseLayer(left, right, { start: startSec, duration: 0.12, noise: 'lfsr', lfsrDiv: 4, filterType: 'bandpass', filterStartHz: 1800, attack: 0.001, decay: 0.04, sustain: 0.1, release: 0.05, gain: vel * 0.36, pan }, sr, rng);
      break;
    case 'chip_hat':
      renderNoiseLayer(left, right, { start: startSec, duration: 0.04, noise: 'lfsr', lfsrDiv: 2, filterType: 'highpass', filterStartHz: 4200, attack: 0.001, decay: 0.018, sustain: 0.04, release: 0.015, gain: vel * 0.22, pan }, sr, rng);
      break;
    default:
      break;
  }
}

export function gmProgramFor(voice) {
  switch (voice) {
    case 'flute': return 73;
    case 'guitar': return 24;
    case 'harp': return 46;
    case 'lute': return 24;
    case 'chime': return 8;
    case 'marimba': return 12;
    case 'bass': return 32;
    case 'synth_bass': return 38;
    case 'strings': return 48;
    case 'brass': return 61;
    case 'organ': return 19;
    case 'pad': return 89;
    case 'synth_lead': return 81;
    case 'arp_synth': return 80;
    case 'chip_pulse': return 80;
    case 'chip_square': return 80;
    case 'chip_tri': return 38;
    case 'piano':
    default: return 0;
  }
}

export function gmDrumNoteFor(drum) {
  switch (drum) {
    case 'kick':
    case 'cyber_kick':
    case 'chip_kick': return 36;
    case 'snare':
    case 'cyber_snare':
    case 'chip_snare': return 38;
    case 'rimshot': return 37;
    case 'hihat_closed':
    case 'chip_hat': return 42;
    case 'hihat_open': return 46;
    case 'shaker': return 70;
    case 'tambourine': return 54;
    case 'timpani':
    case 'taiko': return 41;
    case 'hand_drum': return 62;
    default: return 42;
  }
}

export function renderPolyBlepQuick(wave, phase, dt) {
  return wave === 'saw' ? (2 * phase - 1) - polyBlep(phase, dt) : Math.sin(2 * Math.PI * phase);
}

export { createBiquad, createNoiseGen };
