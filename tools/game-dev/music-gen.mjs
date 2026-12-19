import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { encodePcmToWav, writeAudioFile } from './lib/ogg-encode.mjs';

const DEFAULT_SAMPLE_RATE = 44100;

function mulberry32(seed) {
  let a = (seed >>> 0) || 1;
  return () => {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function midiToFreq(midi) {
  return 440 * Math.pow(2, (midi - 69) / 12);
}

/** Smoothly mixes stereo sample with constant-power panning (-1 left .. +1 right). */
function addPan(left, right, idx, sample, pan) {
  const angle = (Math.max(-1, Math.min(1, pan)) + 1) * (Math.PI / 4);
  left[idx] += sample * Math.cos(angle);
  right[idx] += sample * Math.sin(angle);
}

/** Karplus-Strong plucked acoustic guitar note with gentle body resonance. */
function renderGuitarNote(left, right, startSec, durSec, midi, vel, pan, sr, rng) {
  const freq = midiToFreq(midi);
  const start = Math.floor(startSec * sr);
  const len = Math.max(16, Math.round(durSec * sr));
  const period = Math.max(2, Math.round(sr / freq));
  const ring = new Float32Array(period);
  // Warm filtered pluck excitation
  let prevExc = 0;
  for (let i = 0; i < period; i++) {
    const white = rng() * 2 - 1;
    prevExc = prevExc * 0.55 + white * 0.45;
    ring[i] = prevExc;
  }
  const damping = 0.9962 - (freq > 350 ? 0.0012 : 0);
  let pos = 0;
  let last = 0;
  let bodyLp = 0;
  const maxLen = Math.min(len, left.length - start);
  for (let i = 0; i < maxLen; i++) {
    const cur = ring[pos];
    const next = (cur + last) * 0.5 * damping;
    last = cur;
    ring[pos] = next;
    pos++;
    if (pos >= period) pos = 0;
    const t = i / sr;
    const env = Math.min(1, t / 0.004) * Math.exp(-t * 1.45) * (t > durSec - 0.06 ? Math.max(0, (durSec - t) / 0.06) : 1);
    bodyLp += 0.14 * (cur - bodyLp);
    const s = (cur * 0.72 + bodyLp * 0.45) * env * vel;
    addPan(left, right, start + i, s, pan);
  }
}

/** Soft felt piano note (additive warm harmonics + subtle hammer thump). */
function renderPianoNote(left, right, startSec, durSec, midi, vel, pan, sr, rng) {
  const freq = midiToFreq(midi);
  const start = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - start);
  const twoPi = 2 * Math.PI;
  const detune = 1 + (rng() - 0.5) * 0.0018;
  const decayRate = 1.15 + Math.max(0, (midi - 60) * 0.045);

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = Math.min(1, t / 0.012);
    const rel = t > durSec - 0.12 ? Math.max(0, (durSec - t) / 0.12) : 1;
    const env = atk * rel;
    const h1 = Math.sin(twoPi * freq * t) * Math.exp(-t * decayRate);
    const h2 = 0.34 * Math.sin(twoPi * freq * 2 * detune * t) * Math.exp(-t * decayRate * 1.8);
    const h3 = 0.12 * Math.sin(twoPi * freq * 3 * t) * Math.exp(-t * decayRate * 2.9);
    const h4 = 0.04 * Math.sin(twoPi * freq * 4 * t) * Math.exp(-t * decayRate * 4.2);
    const hammer = t < 0.018 ? (rng() * 2 - 1) * Math.exp(-t * 280) * 0.08 : 0;
    const s = (h1 + h2 + h3 + h4 + hammer) * env * vel * 0.72;
    addPan(left, right, start + i, s, pan);
  }
}

/** Light woodwind / flute note with gentle breath onset and subtle vibrato. */
function renderFluteNote(left, right, startSec, durSec, midi, vel, pan, sr, rng) {
  const freq = midiToFreq(midi);
  const start = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - start);
  const twoPi = 2 * Math.PI;
  let phase = 0;
  let breathLp = 0;

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = Math.min(1, t / 0.085);
    const rel = t > durSec - 0.18 ? Math.max(0, (durSec - t) / 0.18) : 1;
    const vibAmt = Math.min(1, Math.max(0, (t - 0.14) / 0.25)) * 0.0045;
    const f = freq * (1 + Math.sin(twoPi * 5.2 * t) * vibAmt);
    phase += f / sr;
    const body = Math.sin(twoPi * phase) * 0.85 + Math.sin(twoPi * phase * 2) * 0.16 + Math.sin(twoPi * phase * 3) * 0.04;
    breathLp += 0.08 * ((rng() * 2 - 1) - breathLp);
    const breathEnv = Math.exp(-t * 8) * 0.12 + 0.03;
    const s = (body + breathLp * breathEnv) * atk * rel * vel * 0.56;
    addPan(left, right, start + i, s, pan);
  }
}

/** Warm acoustic bass note. */
function renderBassNote(left, right, startSec, durSec, midi, vel, sr) {
  const freq = midiToFreq(midi);
  const start = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - start);
  const twoPi = 2 * Math.PI;

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = Math.min(1, t / 0.015);
    const rel = t > durSec - 0.08 ? Math.max(0, (durSec - t) / 0.08) : 1;
    const env = atk * Math.exp(-t * 1.9) * rel;
    const s = (Math.sin(twoPi * freq * t) * 0.85 + Math.sin(twoPi * freq * 2 * t) * 0.22) * env * vel * 0.72;
    addPan(left, right, start + i, s, 0);
  }
}

/** Delicate celesta / chime sparkle note for winter & cavern textures. */
function renderChimeNote(left, right, startSec, durSec, midi, vel, pan, sr) {
  const freq = midiToFreq(midi);
  const start = Math.floor(startSec * sr);
  const len = Math.min(Math.round(durSec * sr), left.length - start);
  const twoPi = 2 * Math.PI;

  for (let i = 0; i < len; i++) {
    const t = i / sr;
    const atk = Math.min(1, t / 0.004);
    const rel = t > durSec - 0.06 ? Math.max(0, (durSec - t) / 0.06) : 1;
    const s = (
      Math.sin(twoPi * freq * t) * Math.exp(-t * 2.1) +
      0.28 * Math.sin(twoPi * freq * 2.0 * t) * Math.exp(-t * 3.8) +
      0.1 * Math.sin(twoPi * freq * 3.01 * t) * Math.exp(-t * 5.2)
    ) * atk * rel * vel * 0.48;
    addPan(left, right, start + i, s, pan);
  }
}

/** Lightweight stereo Schroeder-style reverb (4 parallel combs + 2 allpasses per channel). */
function applyStereoReverb(left, right, sr, wet = 0.26) {
  const scale = sr / 44100;
  const combDelaysL = [1116, 1188, 1277, 1356].map((d) => Math.max(8, Math.round(d * scale)));
  const combDelaysR = [1139, 1211, 1300, 1379].map((d) => Math.max(8, Math.round(d * scale)));
  const apDelays = [225, 556].map((d) => Math.max(8, Math.round(d * scale)));
  const feedback = 0.78;

  function processChannel(input, combDelays) {
    const combs = combDelays.map((d) => ({ buf: new Float32Array(d), idx: 0, lp: 0 }));
    const aps = apDelays.map((d) => ({ buf: new Float32Array(d), idx: 0 }));
    const out = new Float32Array(input.length);

    for (let i = 0; i < input.length; i++) {
      const x = input[i];
      let sum = 0;
      for (let c = 0; c < combs.length; c++) {
        const cm = combs[c];
        const y = cm.buf[cm.idx];
        cm.lp = cm.lp * 0.35 + y * 0.65;
        cm.buf[cm.idx] = x + cm.lp * feedback;
        cm.idx++;
        if (cm.idx >= cm.buf.length) cm.idx = 0;
        sum += y;
      }
      let sig = sum * 0.25;
      for (let a = 0; a < aps.length; a++) {
        const ap = aps[a];
        const bufOut = ap.buf[ap.idx];
        const g = 0.5;
        ap.buf[ap.idx] = sig + bufOut * g;
        sig = bufOut - sig * g;
        ap.idx++;
        if (ap.idx >= ap.buf.length) ap.idx = 0;
      }
      out[i] = x * (1 - wet) + sig * wet;
    }
    return out;
  }

  return [processChannel(left, combDelaysL), processChannel(right, combDelaysR)];
}

/** Wraps the reverb/decay tail beyond `loopFrames` back into the start for a seamless loop. */
function wrapSeamlessLoop(left, right, loopFrames, fadeFrames) {
  const outL = new Float32Array(loopFrames);
  const outR = new Float32Array(loopFrames);
  const tailLen = Math.max(0, left.length - loopFrames);

  for (let i = 0; i < loopFrames; i++) {
    outL[i] = left[i];
    outR[i] = right[i];
  }
  for (let i = 0; i < tailLen; i++) {
    const dest = i % loopFrames;
    const fade = tailLen > fadeFrames && i > tailLen - fadeFrames
      ? (tailLen - i) / fadeFrames
      : 1;
    outL[dest] += left[loopFrames + i] * fade;
    outR[dest] += right[loopFrames + i] * fade;
  }
  return [outL, outR];
}

/** Soft limiter + peak normalization so loops sit evenly around -1 dBFS max. */
function masterStereo(left, right, targetPeak = 0.85) {
  let maxAbs = 0;
  for (let i = 0; i < left.length; i++) {
    const a = Math.abs(left[i]);
    const b = Math.abs(right[i]);
    if (a > maxAbs) maxAbs = a;
    if (b > maxAbs) maxAbs = b;
  }
  const scale = maxAbs > 0.0001 ? Math.min(2.2, targetPeak / maxAbs) : 1;
  const interleaved = new Float32Array(left.length * 2);
  for (let i = 0; i < left.length; i++) {
    interleaved[i * 2] = Math.tanh(left[i] * scale);
    interleaved[i * 2 + 1] = Math.tanh(right[i] * scale);
  }
  return interleaved;
}

/**
 * Built-in cozy seasonal & location music presets.
 * Chords are arrays of MIDI note numbers; melodies reference scale degrees inside each preset's key.
 */
export const MUSIC_PRESETS = {
  spring: {
    bpm: 92,
    beatsPerBar: 4,
    defaultBars: 8,
    reverbWet: 0.28,
    lead: 'flute',
    arp: 'guitar',
    chords: [
      [53, 57, 60, 64], // Fmaj7
      [55, 59, 62, 67], // G6
      [52, 55, 59, 62], // Em7
      [57, 60, 64, 67], // Am7
      [53, 57, 60, 64], // Fmaj7
      [50, 53, 57, 60], // Dm7
      [55, 59, 62, 65], // G7
      [48, 52, 55, 60], // C
    ],
    scale: [60, 62, 64, 65, 67, 69, 71, 72, 74, 76, 79],
    melodyRhythm: [0, 1.5, 2, 3, 0, 1, 2.5, 3.5],
    seed: 101,
  },
  summer: {
    bpm: 104,
    beatsPerBar: 4,
    defaultBars: 8,
    reverbWet: 0.22,
    lead: 'guitar',
    arp: 'guitar',
    chords: [
      [55, 59, 62, 67], // G
      [50, 54, 57, 62], // D
      [52, 55, 59, 64], // Em
      [48, 52, 55, 60], // C
      [55, 59, 62, 67], // G
      [48, 52, 55, 64], // Cadd9
      [50, 54, 57, 60], // D7
      [55, 59, 62, 67], // G
    ],
    scale: [67, 69, 71, 72, 74, 76, 78, 79, 81, 83],
    melodyRhythm: [0, 0.5, 1.5, 2.5, 3, 0, 1, 2, 3.5],
    seed: 202,
  },
  fall: {
    bpm: 80,
    beatsPerBar: 3,
    defaultBars: 8,
    reverbWet: 0.34,
    lead: 'piano',
    arp: 'guitar',
    chords: [
      [50, 53, 57, 60], // Dm7
      [55, 58, 62, 65], // Gm7
      [48, 52, 55, 58], // C7
      [53, 57, 60, 64], // Fmaj7
      [46, 50, 53, 57], // Bbmaj7
      [50, 53, 57, 62], // Dm
      [45, 49, 52, 55], // A7
      [50, 53, 57, 60], // Dm7
    ],
    scale: [62, 64, 65, 67, 69, 70, 72, 74, 76, 77],
    melodyRhythm: [0, 1.5, 2, 0, 1, 2.5],
    seed: 303,
  },
  winter: {
    bpm: 72,
    beatsPerBar: 4,
    defaultBars: 8,
    reverbWet: 0.42,
    lead: 'chime',
    arp: 'piano',
    chords: [
      [57, 60, 64, 69], // Am
      [53, 57, 60, 64], // Fmaj7
      [48, 52, 55, 60], // C
      [55, 59, 62, 67], // G
      [50, 53, 57, 60], // Dm7
      [57, 60, 64, 67], // Am7
      [52, 55, 59, 62], // Em7
      [57, 60, 64, 69], // Am
    ],
    scale: [69, 71, 72, 74, 76, 77, 79, 81, 84],
    melodyRhythm: [0, 2, 3, 0, 1.5, 2.5],
    seed: 404,
  },
  indoors: {
    bpm: 84,
    beatsPerBar: 4,
    defaultBars: 8,
    reverbWet: 0.25,
    lead: 'piano',
    arp: 'piano',
    chords: [
      [53, 57, 60, 64], // Fmaj7
      [50, 53, 57, 60], // Dm7
      [55, 58, 62, 65], // Gm7
      [48, 52, 55, 60], // C
      [53, 57, 60, 62], // F6
      [46, 50, 53, 57], // Bbmaj7
      [48, 52, 55, 58], // C7
      [53, 57, 60, 64], // Fmaj7
    ],
    scale: [65, 67, 69, 70, 72, 74, 76, 77, 79],
    melodyRhythm: [0, 1, 2.5, 3, 0, 2, 3],
    seed: 505,
  },
  mine: {
    bpm: 64,
    beatsPerBar: 4,
    defaultBars: 8,
    reverbWet: 0.52,
    lead: 'chime',
    arp: 'piano',
    chords: [
      [45, 48, 52, 57], // Am (low)
      [41, 45, 48, 52], // Fmaj7
      [43, 47, 50, 55], // G
      [40, 43, 47, 52], // Em
      [45, 48, 52, 55], // Am7
      [38, 41, 45, 50], // Dm
      [40, 44, 47, 52], // E
      [45, 48, 52, 57], // Am
    ],
    scale: [64, 67, 69, 71, 72, 76, 79],
    melodyRhythm: [0, 2.5, 1, 3],
    seed: 606,
  },
};

/** Built-in ambient nature loop presets. */
export const AMBIENT_PRESETS = {
  birdsong: {
    defaultDuration: 16,
    description: 'Sunny meadow breeze with soft distant birdsong chirps',
    seed: 701,
  },
  rain: {
    defaultDuration: 16,
    description: 'Gentle steady rain patter with soft droplet impacts',
    seed: 702,
  },
  hearth: {
    defaultDuration: 16,
    description: 'Warm crackling fireplace rumble with stochastic wood pops',
    seed: 703,
  },
  creek: {
    defaultDuration: 16,
    description: 'Babbling brook with softly modulated resonant water streams',
    seed: 704,
  },
};

/**
 * Deterministically synthesizes a seamless stereo music loop as a 16-bit PCM WAV Buffer.
 */
export function synthesizeMusic({ preset = 'spring', bars, seed, sampleRate = DEFAULT_SAMPLE_RATE, bpm } = {}) {
  const cfg = MUSIC_PRESETS[preset];
  if (!cfg) {
    throw new Error(`Unknown music preset '${preset}'. Available: ${Object.keys(MUSIC_PRESETS).join(', ')}`);
  }
  const sr = Math.max(16000, Math.round(sampleRate));
  const useBpm = bpm ? Math.max(40, Math.min(180, Number(bpm))) : cfg.bpm;
  const useBars = Math.max(2, Math.round(bars ?? cfg.defaultBars));
  const beatSec = 60 / useBpm;
  const barSec = beatSec * cfg.beatsPerBar;
  const loopSec = useBars * barSec;
  const tailSec = 2.6;
  const loopFrames = Math.round(loopSec * sr);
  const totalFrames = Math.round((loopSec + tailSec) * sr);
  const rng = mulberry32(seed ?? cfg.seed);

  const left = new Float32Array(totalFrames);
  const right = new Float32Array(totalFrames);

  let melodyIdx = Math.floor(cfg.scale.length / 2);

  for (let b = 0; b < useBars; b++) {
    const chord = cfg.chords[b % cfg.chords.length];
    const barStart = b * barSec;

    // Bass root on beat 1 (and fifth lightly in 4/4)
    renderBassNote(left, right, barStart, barSec * 0.92, chord[0] - 12, 0.34, sr);
    if (cfg.beatsPerBar === 4) {
      renderBassNote(left, right, barStart + beatSec * 2, barSec * 0.45, chord[2] - 12, 0.2, sr);
    }

    // Arpeggiated accompaniment across the bar
    const step = 0.5;
    const stepsPerBar = Math.round(cfg.beatsPerBar / step);
    for (let s = 0; s < stepsPerBar; s++) {
      const nIdx = s % chord.length;
      const note = chord[nIdx] + (s >= chord.length ? 12 : 0);
      const t = barStart + s * step * beatSec;
      const pan = ((s % 2 === 0) ? -0.32 : 0.32);
      const vel = (s === 0 ? 0.34 : 0.22) * (0.9 + rng() * 0.18);
      if (cfg.arp === 'guitar') {
        renderGuitarNote(left, right, t, beatSec * 1.9, note, vel, pan, sr, rng);
      } else {
        renderPianoNote(left, right, t, beatSec * 2.2, note, vel * 0.9, pan, sr, rng);
      }
    }

    // Gentle melodic motif
    const rhythm = cfg.melodyRhythm;
    const hitCount = cfg.beatsPerBar === 3 ? 3 : 4;
    for (let m = 0; m < hitCount; m++) {
      if (rng() < 0.18 && m > 0) continue; // breathing space
      const beatOffset = rhythm[(b * 2 + m) % rhythm.length];
      if (beatOffset >= cfg.beatsPerBar) continue;
      const t = barStart + beatOffset * beatSec;
      const stepDelta = Math.floor(rng() * 5) - 2; // -2..+2
      melodyIdx = Math.max(0, Math.min(cfg.scale.length - 1, melodyIdx + stepDelta));
      const note = cfg.scale[melodyIdx];
      const dur = beatSec * (rng() < 0.4 ? 1.85 : 1.15);
      const vel = (m === 0 ? 0.36 : 0.28) * (0.9 + rng() * 0.18);
      const pan = (rng() - 0.5) * 0.35;

      if (cfg.lead === 'flute') {
        renderFluteNote(left, right, t, dur, note, vel, pan, sr, rng);
      } else if (cfg.lead === 'guitar') {
        renderGuitarNote(left, right, t, dur * 1.3, note, vel * 1.05, pan, sr, rng);
      } else if (cfg.lead === 'chime') {
        renderChimeNote(left, right, t, dur * 1.8, note, vel, pan, sr);
      } else {
        renderPianoNote(left, right, t, dur * 1.5, note, vel, pan, sr, rng);
      }
    }
  }

  const [revL, revR] = applyStereoReverb(left, right, sr, cfg.reverbWet);
  const [loopL, loopR] = wrapSeamlessLoop(revL, revR, loopFrames, Math.round(sr * 0.25));
  const interleaved = masterStereo(loopL, loopR, 0.82);
  return encodePcmToWav(interleaved, { sampleRate: sr, channels: 2 });
}

/**
 * Deterministically synthesizes a seamless stereo ambient nature loop as a 16-bit PCM WAV Buffer.
 */
export function synthesizeAmbient({ preset = 'birdsong', duration, seed, sampleRate = DEFAULT_SAMPLE_RATE } = {}) {
  const cfg = AMBIENT_PRESETS[preset];
  if (!cfg) {
    throw new Error(`Unknown ambient preset '${preset}'. Available: ${Object.keys(AMBIENT_PRESETS).join(', ')}`);
  }
  const sr = Math.max(16000, Math.round(sampleRate));
  const loopSec = Math.max(2, Number(duration ?? cfg.defaultDuration));
  const tailSec = 1.2;
  const loopFrames = Math.round(loopSec * sr);
  const totalFrames = Math.round((loopSec + tailSec) * sr);
  const rng = mulberry32(seed ?? cfg.seed);

  const left = new Float32Array(totalFrames);
  const right = new Float32Array(totalFrames);
  const twoPi = 2 * Math.PI;

  if (preset === 'birdsong') {
    // Soft breeze (slowly modulated pink-ish noise)
    let lpL = 0, lpR = 0, lp2L = 0, lp2R = 0;
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const swell = 0.55 + 0.45 * Math.sin(twoPi * t / loopSec * 2);
      const nL = rng() * 2 - 1;
      const nR = rng() * 2 - 1;
      lpL += 0.035 * (nL - lpL);
      lpR += 0.035 * (nR - lpR);
      lp2L += 0.012 * (lpL - lp2L);
      lp2R += 0.012 * (lpR - lp2R);
      left[i] = (lpL - lp2L) * 0.45 * swell;
      right[i] = (lpR - lp2R) * 0.45 * swell;
    }
    // Periodic chirps
    const chirpCount = Math.max(4, Math.round(loopSec * 0.75));
    for (let c = 0; c < chirpCount; c++) {
      const startSec = (c / chirpCount) * loopSec + rng() * (loopSec / chirpCount) * 0.7;
      const pan = (rng() - 0.5) * 1.4;
      const baseFreq = 2600 + rng() * 2200;
      const notes = 1 + Math.floor(rng() * 3);
      for (let n = 0; n < notes; n++) {
        const nt = startSec + n * (0.09 + rng() * 0.05);
        const ndur = 0.065 + rng() * 0.055;
        const startIdx = Math.floor(nt * sr);
        const endIdx = Math.min(totalFrames, startIdx + Math.round(ndur * sr));
        let phase = 0;
        for (let i = startIdx; i < endIdx; i++) {
          const lt = (i - startIdx) / sr;
          const u = lt / ndur;
          const freq = baseFreq * (1 + Math.sin(u * Math.PI) * 0.28 + (rng() - 0.5) * 0.005);
          phase += freq / sr;
          const env = Math.sin(u * Math.PI) * Math.exp(-u * 1.2) * 0.22;
          addPan(left, right, i, Math.sin(twoPi * phase) * env, pan);
        }
      }
    }
  } else if (preset === 'rain') {
    let lpL = 0, lpR = 0;
    for (let i = 0; i < totalFrames; i++) {
      const nL = rng() * 2 - 1;
      const nR = rng() * 2 - 1;
      lpL += 0.22 * (nL - lpL);
      lpR += 0.22 * (nR - lpR);
      left[i] = lpL * 0.28;
      right[i] = lpR * 0.28;
    }
    // Gentle rain droplet patter
    const drops = Math.round(loopSec * 48);
    for (let d = 0; d < drops; d++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.8;
      const dur = 0.008 + rng() * 0.018;
      const f = 900 + rng() * 2600;
      const len = Math.min(totalFrames - idx, Math.round(dur * sr));
      const amp = 0.06 + rng() * 0.14;
      for (let i = 0; i < len; i++) {
        const t = i / sr;
        const env = Math.exp(-t / (dur * 0.28));
        addPan(left, right, idx + i, (Math.sin(twoPi * f * t) * 0.5 + (rng() * 2 - 1) * 0.5) * env * amp, pan);
      }
    }
  } else if (preset === 'hearth') {
    // Low warm fire rumble
    let rumbleL = 0, rumbleR = 0;
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const flicker = 0.72 + 0.28 * Math.sin(twoPi * 0.37 * t) * Math.sin(twoPi * 0.19 * t + 1.1);
      rumbleL += 0.016 * ((rng() * 2 - 1) - rumbleL);
      rumbleR += 0.016 * ((rng() * 2 - 1) - rumbleR);
      left[i] = rumbleL * 1.5 * flicker;
      right[i] = rumbleR * 1.5 * flicker;
    }
    // Wood crackles & pops
    const crackles = Math.round(loopSec * 14);
    for (let k = 0; k < crackles; k++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.1;
      const popDur = 0.003 + rng() * 0.012;
      const len = Math.min(totalFrames - idx, Math.round(popDur * sr));
      const amp = 0.15 + rng() * 0.38;
      for (let i = 0; i < len; i++) {
        const env = Math.exp(-i / Math.max(1, len * 0.22));
        addPan(left, right, idx + i, (rng() * 2 - 1) * env * amp, pan);
      }
    }
  } else if (preset === 'creek') {
    // Babbling brook: two resonant low-passed noise streams modulated asynchronously
    let lpL1 = 0, lpL2 = 0, lpR1 = 0, lpR2 = 0;
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const modL = 0.07 + 0.05 * Math.sin(twoPi * t / loopSec * 5 + Math.sin(twoPi * t * 1.7));
      const modR = 0.07 + 0.05 * Math.sin(twoPi * t / loopSec * 7 + Math.sin(twoPi * t * 2.1));
      const nL = rng() * 2 - 1;
      const nR = rng() * 2 - 1;
      lpL1 += modL * (nL - lpL1);
      lpL2 += 0.015 * (lpL1 - lpL2);
      lpR1 += modR * (nR - lpR1);
      lpR2 += 0.015 * (lpR1 - lpR2);
      left[i] = (lpL1 - lpL2) * 0.72 + lpL2 * 0.32;
      right[i] = (lpR1 - lpR2) * 0.72 + lpR2 * 0.32;
    }
    // Tiny bubble plinks
    const bubbles = Math.round(loopSec * 12);
    for (let b = 0; b < bubbles; b++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.6;
      const f0 = 320 + rng() * 480;
      const dur = 0.03 + rng() * 0.04;
      const len = Math.min(totalFrames - idx, Math.round(dur * sr));
      let phase = 0;
      for (let i = 0; i < len; i++) {
        const u = i / Math.max(1, len);
        const f = f0 * (1 + u * 0.85);
        phase += f / sr;
        addPan(left, right, idx + i, Math.sin(twoPi * phase) * Math.sin(u * Math.PI) * 0.14, pan);
      }
    }
  }

  const [loopL, loopR] = wrapSeamlessLoop(left, right, loopFrames, Math.round(sr * 0.3));
  const interleaved = masterStereo(loopL, loopR, 0.72);
  return encodePcmToWav(interleaved, { sampleRate: sr, channels: 2 });
}

function generateFromSpec(specPath, outDir, opts, synthFn, presetsKey) {
  const absSpec = path.resolve(specPath);
  const absOut = path.resolve(outDir);
  const raw = JSON.parse(fs.readFileSync(absSpec, 'utf8'));
  const format = String(opts.format || raw.format || 'ogg').toLowerCase().replace(/^\./, '');
  const quality = opts.quality ?? raw.quality ?? 5;
  const items = raw[presetsKey] || raw.tracks || raw.loops || {};

  fs.mkdirSync(absOut, { recursive: true });
  const generated = [];
  const skipped = [];

  for (const [name, cfg] of Object.entries(items)) {
    const ext = format === 'wav' ? 'wav' : 'ogg';
    const outFile = path.join(absOut, `${name}.${ext}`);
    if (fs.existsSync(outFile) && !opts.force) {
      skipped.push(outFile);
      continue;
    }
    const wav = synthFn({ ...(raw.defaults || {}), ...cfg });
    writeAudioFile(outFile, wav, { quality });
    generated.push(outFile);
  }
  return { outDir: absOut, generated, skipped };
}

export function generateMusicFromSpec(specPath, outDir, opts = {}) {
  return generateFromSpec(specPath, outDir, opts, synthesizeMusic, 'tracks');
}

export function generateAmbientFromSpec(specPath, outDir, opts = {}) {
  return generateFromSpec(specPath, outDir, opts, synthesizeAmbient, 'loops');
}

// ---- Standard MIDI File (Format 1), SF2 FluidSynth, and Lyria backends ---------------------------

const LYRIA_PROMPTS = {
  spring: 'Gentle cozy acoustic guitar fingerpicking with soft felt piano and light wooden flute melody, sunny spring village meadow, calm seamless instrumental game loop, no vocals.',
  summer: 'Warm bright acoustic guitar strumming, light marimba accents, breezy golden summer countryside, cheerful relaxed instrumental game loop, no vocals.',
  fall: 'Wistful waltz in 3/4 time on soft felt piano and warm nylon guitar, autumn harvest twilight, cozy nostalgic instrumental game loop, no vocals.',
  winter: 'Soft delicate piano arpeggios and shimmering celesta chimes, quiet snowy evening by a cottage window, peaceful instrumental game loop, no vocals.',
  indoors: 'Intimate warm felt piano and soft acoustic backing inside a sunlit wooden farmhouse, gentle cozy instrumental game loop, no vocals.',
  mine: 'Sparse atmospheric echoing celesta chimes and low resonant piano chords inside a calm subterranean cavern, gentle instrumental game loop, no vocals.',
};

function writeVarLen(value) {
  let v = Math.max(0, Math.round(value));
  const bytes = [v & 0x7f];
  while ((v >>= 7) > 0) bytes.unshift((v & 0x7f) | 0x80);
  return Buffer.from(bytes);
}

function buildMidiTrack(events) {
  const sorted = [...events].sort((a, b) => a.tick - b.tick || a.order - b.order);
  const chunks = [];
  let lastTick = 0;
  for (const ev of sorted) {
    const delta = Math.max(0, ev.tick - lastTick);
    lastTick = ev.tick;
    chunks.push(writeVarLen(delta), ev.bytes);
  }
  chunks.push(Buffer.from([0x00, 0xff, 0x2f, 0x00])); // End of track
  const data = Buffer.concat(chunks);
  const hdr = Buffer.alloc(8);
  hdr.write('MTrk', 0, 'ascii');
  hdr.writeUInt32BE(data.length, 4);
  return Buffer.concat([hdr, data]);
}

function gmProgramFor(voice) {
  if (voice === 'flute') return 73; // Flute
  if (voice === 'guitar') return 24; // Acoustic Guitar (nylon)
  if (voice === 'chime') return 8; // Celesta
  if (voice === 'bass') return 32; // Acoustic Bass
  return 0; // Acoustic Grand Piano
}

/** Encodes a built-in music preset deterministically as a Format-1 Standard MIDI File Buffer. */
export function encodePresetToMidiBuffer({ preset = 'spring', bars, bpm, seed } = {}) {
  const cfg = MUSIC_PRESETS[preset];
  if (!cfg) {
    throw new Error(`Unknown music preset '${preset}'. Available: ${Object.keys(MUSIC_PRESETS).join(', ')}`);
  }
  const ppq = 480;
  const useBpm = bpm ? Math.max(40, Math.min(180, Number(bpm))) : cfg.bpm;
  const useBars = Math.max(2, Math.round(bars ?? cfg.defaultBars));
  const rng = mulberry32(seed ?? cfg.seed);
  const mpqn = Math.round(60_000_000 / useBpm);

  const tempoTrack = buildMidiTrack([
    { tick: 0, order: 0, bytes: Buffer.from([0xff, 0x51, 0x03, (mpqn >> 16) & 0xff, (mpqn >> 8) & 0xff, mpqn & 0xff]) },
    { tick: 0, order: 1, bytes: Buffer.from([0xff, 0x58, 0x04, cfg.beatsPerBar, 2, 24, 8]) },
  ]);

  const bassEv = [{ tick: 0, order: 0, bytes: Buffer.from([0xc0, gmProgramFor('bass')]) }];
  const arpEv = [{ tick: 0, order: 0, bytes: Buffer.from([0xc1, gmProgramFor(cfg.arp)]) }];
  const leadEv = [{ tick: 0, order: 0, bytes: Buffer.from([0xc2, gmProgramFor(cfg.lead)]) }];

  const addNote = (arr, ch, startBeat, durBeat, midi, vel) => {
    const t0 = Math.max(0, Math.round(startBeat * ppq));
    const t1 = Math.max(t0 + 20, Math.round((startBeat + durBeat) * ppq));
    const n = Math.max(21, Math.min(108, Math.round(midi)));
    const v = Math.max(1, Math.min(127, Math.round(vel)));
    arr.push({ tick: t0, order: 2, bytes: Buffer.from([0x90 | ch, n, v]) });
    arr.push({ tick: t1, order: 1, bytes: Buffer.from([0x80 | ch, n, 0]) });
  };

  let melodyIdx = Math.floor(cfg.scale.length / 2);
  for (let b = 0; b < useBars; b++) {
    const chord = cfg.chords[b % cfg.chords.length];
    const barBeat = b * cfg.beatsPerBar;
    addNote(bassEv, 0, barBeat, cfg.beatsPerBar * 0.9, chord[0] - 12, 82);
    if (cfg.beatsPerBar === 4) {
      addNote(bassEv, 0, barBeat + 2, 1.8, chord[2] - 12, 64);
    }

    const stepsPerBar = Math.round(cfg.beatsPerBar / 0.5);
    for (let s = 0; s < stepsPerBar; s++) {
      const note = chord[s % chord.length] + (s >= chord.length ? 12 : 0);
      const vel = (s === 0 ? 74 : 52) + Math.round((rng() - 0.5) * 10);
      addNote(arpEv, 1, barBeat + s * 0.5, 1.35, note, vel);
    }

    const hitCount = cfg.beatsPerBar === 3 ? 3 : 4;
    for (let m = 0; m < hitCount; m++) {
      if (rng() < 0.18 && m > 0) continue;
      const offset = cfg.melodyRhythm[(b * 2 + m) % cfg.melodyRhythm.length];
      if (offset >= cfg.beatsPerBar) continue;
      melodyIdx = Math.max(0, Math.min(cfg.scale.length - 1, melodyIdx + (Math.floor(rng() * 5) - 2)));
      const dur = rng() < 0.4 ? 1.8 : 1.05;
      addNote(leadEv, 2, barBeat + offset, dur, cfg.scale[melodyIdx], m === 0 ? 86 : 70);
    }
  }

  const tracks = [tempoTrack, buildMidiTrack(bassEv), buildMidiTrack(arpEv), buildMidiTrack(leadEv)];
  const mthd = Buffer.alloc(14);
  mthd.write('MThd', 0, 'ascii');
  mthd.writeUInt32BE(6, 4);
  mthd.writeUInt16BE(1, 8); // Format 1
  mthd.writeUInt16BE(tracks.length, 10);
  mthd.writeUInt16BE(ppq, 12);
  return Buffer.concat([mthd, ...tracks]);
}

export function probeFluidSynth() {
  const res = spawnSync('fluidsynth', ['--version'], { encoding: 'utf8' });
  return !res.error && res.status === 0;
}

/** Builds the redacted request payload for Google's Lyria music generation API (`lyria-4`). */
export function buildLyriaMusicRequest({ preset = 'spring', prompt, model } = {}) {
  const useModel = model || process.env.GEMINI_MUSIC_MODEL || 'lyria-4';
  const usePrompt = prompt || LYRIA_PROMPTS[preset] || LYRIA_PROMPTS.spring;
  return {
    url: `https://generativelanguage.googleapis.com/v1beta/models/${encodeURIComponent(useModel)}:generateContent`,
    model: useModel,
    body: {
      contents: [{ role: 'user', parts: [{ text: usePrompt }] }],
      generationConfig: {
        responseModalities: ['AUDIO'],
      },
    },
  };
}

function finalizeExternalAudioToWav(inputPath, { loudnorm = true } = {}) {
  const tmpOut = path.join(os.tmpdir(), `morgana-music-final-${Date.now()}-${Math.floor(Math.random() * 1e6)}.wav`);
  try {
    const args = ['-hide_banner', '-loglevel', 'error', '-y', '-i', inputPath];
    if (loudnorm) args.push('-af', 'loudnorm=I=-16:TP=-1.5:LRA=11');
    args.push('-ar', '44100', '-ac', '2', tmpOut);
    const res = spawnSync('ffmpeg', args, { encoding: 'utf8' });
    if (res.error || res.status !== 0) {
      return fs.readFileSync(inputPath);
    }
    return fs.readFileSync(tmpOut);
  } finally {
    fs.rmSync(tmpOut, { force: true });
  }
}

/**
 * Generates music via `auto|synth|sf2|lyria` backend and returns `{ backend, wav?, dryRun?, request?, command? }`.
 */
export async function generateMusic(opts = {}) {
  const preset = opts.preset || 'spring';
  const apiKey = opts.apiKey ?? process.env.GEMINI_API_KEY;
  let backend = String(opts.backend || 'synth').toLowerCase();
  if (backend === 'auto') {
    if (apiKey) backend = 'lyria';
    else if (opts.soundfont && probeFluidSynth()) backend = 'sf2';
    else backend = 'synth';
  }

  if (opts.dryRun) {
    if (backend === 'lyria') {
      return { backend, dryRun: true, request: buildLyriaMusicRequest({ preset, prompt: opts.prompt, model: opts.model }) };
    }
    if (backend === 'sf2') {
      return {
        backend,
        dryRun: true,
        soundfont: opts.soundfont || '<soundfont.sf2>',
        midi: opts.midi || `<generated:${preset}.mid>`,
        command: ['fluidsynth', '-ni', opts.soundfont || '<soundfont.sf2>', opts.midi || `<generated:${preset}.mid>`, '-F', '<out.wav>', '-r', '44100'],
      };
    }
    return { backend: 'synth', dryRun: true, preset, bars: opts.bars ?? MUSIC_PRESETS[preset]?.defaultBars ?? 8 };
  }

  if (backend === 'synth') {
    return { backend, wav: synthesizeMusic({ preset, bars: opts.bars, bpm: opts.bpm, seed: opts.seed }) };
  }

  if (backend === 'sf2') {
    if (!opts.soundfont) throw new Error('--soundfont <file.sf2> is required when --backend sf2 is used.');
    if (!probeFluidSynth()) throw new Error('fluidsynth was not found on PATH. Install FluidSynth or use --backend synth.');
    const tmpDir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-sf2-'));
    try {
      const midPath = opts.midi ? path.resolve(opts.midi) : path.join(tmpDir, `${preset}.mid`);
      if (!opts.midi) fs.writeFileSync(midPath, encodePresetToMidiBuffer({ preset, bars: opts.bars, bpm: opts.bpm, seed: opts.seed }));
      const rawWav = path.join(tmpDir, 'raw.wav');
      const res = spawnSync('fluidsynth', ['-ni', path.resolve(opts.soundfont), midPath, '-F', rawWav, '-r', '44100'], { encoding: 'utf8' });
      if (res.error || res.status !== 0) {
        throw new Error(`fluidsynth failed: ${res.stderr || res.error?.message || res.status}`);
      }
      return { backend, wav: finalizeExternalAudioToWav(rawWav, { loudnorm: true }) };
    } finally {
      fs.rmSync(tmpDir, { recursive: true, force: true });
    }
  }

  if (backend === 'lyria') {
    if (!apiKey) throw new Error('GEMINI_API_KEY is required when --backend lyria is used.');
    const req = buildLyriaMusicRequest({ preset, prompt: opts.prompt, model: opts.model });
    const resp = await fetch(`${req.url}?key=${encodeURIComponent(apiKey)}`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(req.body),
    });
    if (!resp.ok) {
      throw new Error(`Lyria music API failed (${resp.status}): ${(await resp.text()).slice(0, 400)}`);
    }
    const data = await resp.json();
    const parts = data?.candidates?.[0]?.content?.parts || [];
    const audioPart = parts.find((p) => p?.inlineData?.data);
    if (!audioPart) throw new Error('Lyria API returned no audio data in response.');
    const mime = String(audioPart.inlineData.mimeType || 'audio/mpeg');
    const ext = mime.includes('wav') ? 'wav' : mime.includes('ogg') ? 'ogg' : 'mp3';
    const tmpRaw = path.join(os.tmpdir(), `morgana-lyria-${Date.now()}.${ext}`);
    try {
      fs.writeFileSync(tmpRaw, Buffer.from(audioPart.inlineData.data, 'base64'));
      return { backend, wav: finalizeExternalAudioToWav(tmpRaw, { loudnorm: true }) };
    } finally {
      fs.rmSync(tmpRaw, { force: true });
    }
  }

  throw new Error(`Unknown music backend '${backend}'. Expected: auto, synth, sf2, lyria.`);
}
