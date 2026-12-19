// Multi-genre Background Music & Ambient Soundscape Studio for Morgana Engine.
// Supports offline DSP synthesis (synth), FluidSynth SF2 rendering (sf2), and Gemini Lyria 4
// Interactions API generation & multi-turn editing (lyria), plus Format-1 MIDI export with GM drums.

import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {
  DEFAULT_SAMPLE_RATE,
  addPan,
  applyChorus,
  applyStereoDelay,
  applyStereoReverb,
  createBiquad,
  createNoiseGen,
  decodeWavBuffer,
  loopifyStereoPcm,
  masterStereoPcm,
  mulberry32,
  wrapSeamlessLoop,
} from './lib/dsp.mjs';
import { AMBIENT_PRESETS, MUSIC_GENRES, MUSIC_PRESETS, composeArrangement } from './lib/music-genres.mjs';
import { gmDrumNoteFor, gmProgramFor, renderDrumHit, renderInstrumentNote } from './lib/music-instruments.mjs';
import { encodePcmToWav, writeAudioFile } from './lib/ogg-encode.mjs';

export { AMBIENT_PRESETS, MUSIC_GENRES, MUSIC_PRESETS, composeArrangement };

export function listMusicPresetsByGenre(genre) {
  const entries = Object.entries(MUSIC_PRESETS);
  if (!genre || genre === 'all') {
    return entries.map(([id, cfg]) => ({ id, genre: cfg.genre, mood: cfg.mood, key: cfg.key, bpm: cfg.bpm }));
  }
  return entries
    .filter(([, cfg]) => cfg.genre === genre)
    .map(([id, cfg]) => ({ id, genre: cfg.genre, mood: cfg.mood, key: cfg.key, bpm: cfg.bpm }));
}

/**
 * Deterministically synthesizes a seamless stereo multi-genre music loop as a 16-bit PCM WAV Buffer.
 */
export function synthesizeMusic({ preset = 'spring', bars, seed, sampleRate = DEFAULT_SAMPLE_RATE, bpm } = {}) {
  const sr = Math.max(16000, Math.round(sampleRate));
  const arr = composeArrangement({ preset, bars, bpm, seed });
  const cfg = arr.cfg;
  const tailSec = 2.8;
  const loopFrames = Math.round(arr.loopSec * sr);
  const totalFrames = Math.round((arr.loopSec + tailSec) * sr);
  const rng = mulberry32(seed ?? cfg.seed);

  let left = new Float32Array(totalFrames);
  let right = new Float32Array(totalFrames);

  for (const lane of ['bass', 'pad', 'arp', 'counter', 'lead']) {
    for (const ev of arr.tracks[lane]) {
      renderInstrumentNote(ev.voice, left, right, {
        startSec: ev.startBeat * arr.beatSec,
        durSec: ev.durBeat * arr.beatSec,
        midi: ev.midi,
        vel: ev.vel,
        pan: ev.pan,
      }, sr, rng);
    }
  }
  for (const hit of arr.tracks.drums) {
    renderDrumHit(hit.drum, left, right, {
      startSec: hit.startBeat * arr.beatSec,
      vel: hit.vel,
      pan: hit.pan,
    }, sr, rng);
  }

  if (cfg.chorus) [left, right] = applyChorus(left, right, sr, cfg.chorus);
  if (cfg.delay) [left, right] = applyStereoDelay(left, right, sr, cfg.delay);
  const revOpts = cfg.reverb || { roomSize: 0.78, damping: 0.35, wet: cfg.reverbWet ?? 0.28 };
  [left, right] = applyStereoReverb(left, right, sr, revOpts);

  const [loopL, loopR] = wrapSeamlessLoop(left, right, loopFrames, Math.round(sr * 0.25));
  const interleaved = masterStereoPcm(loopL, loopR, sr, {
    targetPeak: 0.84,
    compThresholdDb: -15,
    compRatio: 2.3,
    seamlessLoop: true,
    ...(cfg.eq || {}),
  });
  return encodePcmToWav(interleaved, { sampleRate: sr, channels: 2 });
}

/**
 * Deterministically synthesizes any of the 14 seamless stereo ambient nature/environment loops.
 */
export function synthesizeAmbient({ preset = 'birdsong', duration, seed, sampleRate = DEFAULT_SAMPLE_RATE } = {}) {
  const cfg = AMBIENT_PRESETS[preset];
  if (!cfg) {
    throw new Error(`Unknown ambient preset '${preset}'. Available: ${Object.keys(AMBIENT_PRESETS).join(', ')}`);
  }
  const sr = Math.max(16000, Math.round(sampleRate));
  const loopSec = Math.max(2, Number(duration ?? cfg.defaultDuration));
  const tailSec = 1.4;
  const loopFrames = Math.round(loopSec * sr);
  const totalFrames = Math.round((loopSec + tailSec) * sr);
  const rng = mulberry32(seed ?? cfg.seed);
  const ngL = createNoiseGen(rng);
  const ngR = createNoiseGen(rng);
  const twoPi = 2 * Math.PI;

  let left = new Float32Array(totalFrames);
  let right = new Float32Array(totalFrames);

  if (preset === 'birdsong') {
    const bpL = createBiquad('bandpass', 420, 0.7, 0, sr);
    const bpR = createBiquad('bandpass', 460, 0.7, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const swell = 0.55 + 0.45 * Math.sin(twoPi * (t / loopSec) * 2);
      left[i] = bpL.process(ngL.pink()) * 0.5 * swell;
      right[i] = bpR.process(ngR.pink()) * 0.5 * swell;
    }
    const chirps = Math.max(4, Math.round(loopSec * 0.75));
    for (let c = 0; c < chirps; c++) {
      const startSec = (c / chirps) * loopSec + rng() * (loopSec / chirps) * 0.7;
      const pan = (rng() - 0.5) * 1.4;
      const baseFreq = 2500 + rng() * 2300;
      const notes = 1 + Math.floor(rng() * 3);
      for (let k = 0; k < notes; k++) {
        const nt = startSec + k * (0.09 + rng() * 0.05);
        const ndur = 0.06 + rng() * 0.055;
        const sIdx = Math.floor(nt * sr);
        const eIdx = Math.min(totalFrames, sIdx + Math.round(ndur * sr));
        let phase = 0;
        for (let i = sIdx; i < eIdx; i++) {
          const u = (i - sIdx) / Math.max(1, eIdx - sIdx);
          phase += (baseFreq * (1 + Math.sin(u * Math.PI) * 0.28)) / sr;
          addPan(left, right, i, Math.sin(twoPi * phase) * Math.sin(u * Math.PI) * Math.exp(-u * 1.2) * 0.24, pan);
        }
      }
    }
  } else if (preset === 'rain' || preset === 'storm' || preset === 'cyber_rain') {
    const isStorm = preset === 'storm';
    const isCyber = preset === 'cyber_rain';
    const lpL = createBiquad('lowpass', isStorm ? 2600 : 1850, 0.75, 0, sr);
    const lpR = createBiquad('lowpass', isStorm ? 2400 : 1750, 0.75, 0, sr);
    const droneL = isCyber ? createBiquad('bandpass', 110, 4.5, 0, sr) : null;
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const gust = isStorm ? (0.68 + 0.32 * Math.sin(twoPi * (t / loopSec) * 3)) : 1.0;
      left[i] = lpL.process(ngL.pink()) * (isStorm ? 0.56 : 0.38) * gust;
      right[i] = lpR.process(ngR.pink()) * (isStorm ? 0.56 : 0.38) * gust;
      if (isCyber) {
        const d = (Math.sin(twoPi * 55 * t) * 0.08 + Math.sin(twoPi * 82.4 * t) * 0.05) + droneL.process(ngL.brown()) * 0.14;
        left[i] += d;
        right[i] += d;
      }
    }
    const drops = Math.round(loopSec * (isStorm ? 64 : 44));
    for (let d = 0; d < drops; d++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.8;
      const dur = 0.008 + rng() * 0.018;
      const f = 900 + rng() * 2600;
      const len = Math.min(totalFrames - idx, Math.round(dur * sr));
      const amp = 0.07 + rng() * 0.14;
      for (let i = 0; i < len; i++) {
        const t = i / sr;
        addPan(left, right, idx + i, (Math.sin(twoPi * f * t) * 0.5 + (rng() * 2 - 1) * 0.5) * Math.exp(-t / (dur * 0.28)) * amp, pan);
      }
    }
    if (isStorm) {
      const tStart = Math.floor(loopFrames * 0.32);
      const tLen = Math.min(totalFrames - tStart, Math.round(3.6 * sr));
      const tFilt = createBiquad('lowpass', 220, 1.1, 0, sr);
      for (let i = 0; i < tLen; i++) {
        const u = i / tLen;
        const env = Math.min(1, u / 0.08) * Math.exp(-u * 2.4) * 0.72;
        const s = tFilt.process(ngL.brown()) * env;
        left[tStart + i] += s;
        right[tStart + i] += s * 0.92;
      }
    }
  } else if (preset === 'hearth') {
    const lpL = createBiquad('lowpass', 180, 0.8, 0, sr);
    const lpR = createBiquad('lowpass', 190, 0.8, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const flicker = 0.72 + 0.28 * Math.sin(twoPi * 0.37 * t) * Math.sin(twoPi * 0.19 * t + 1.1);
      left[i] = lpL.process(ngL.brown()) * 0.85 * flicker;
      right[i] = lpR.process(ngR.brown()) * 0.85 * flicker;
    }
    const crackles = Math.round(loopSec * 16);
    for (let k = 0; k < crackles; k++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.1;
      const len = Math.min(totalFrames - idx, Math.round((0.003 + rng() * 0.012) * sr));
      const amp = 0.18 + rng() * 0.38;
      for (let i = 0; i < len; i++) {
        addPan(left, right, idx + i, (rng() * 2 - 1) * Math.exp(-i / Math.max(1, len * 0.22)) * amp, pan);
      }
    }
  } else if (preset === 'creek' || preset === 'ocean_waves') {
    const isOcean = preset === 'ocean_waves';
    const bpL = createBiquad('bandpass', isOcean ? 480 : 950, 0.9, 0, sr);
    const bpR = createBiquad('bandpass', isOcean ? 520 : 1050, 0.9, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      if ((i & 31) === 0) {
        const mod = isOcean
          ? 240 + 620 * Math.pow(0.5 + 0.5 * Math.sin(twoPi * (t / loopSec) * 2), 1.6)
          : 720 + 520 * Math.sin(twoPi * (t / loopSec) * 5 + Math.sin(twoPi * t * 1.7));
        bpL.setParams('bandpass', mod, 0.9, 0);
        bpR.setParams('bandpass', mod * 1.07, 0.9, 0);
      }
      const env = isOcean ? (0.35 + 0.65 * Math.pow(0.5 + 0.5 * Math.sin(twoPi * (t / loopSec) * 2), 1.4)) : 1.0;
      left[i] = bpL.process(ngL.pink()) * (isOcean ? 0.9 : 0.7) * env;
      right[i] = bpR.process(ngR.pink()) * (isOcean ? 0.9 : 0.7) * env;
    }
    if (!isOcean) {
      const bubbles = Math.round(loopSec * 12);
      for (let b = 0; b < bubbles; b++) {
        const idx = Math.floor(rng() * loopFrames);
        const pan = (rng() - 0.5) * 1.6;
        const f0 = 320 + rng() * 480;
        const len = Math.min(totalFrames - idx, Math.round((0.03 + rng() * 0.04) * sr));
        let phase = 0;
        for (let i = 0; i < len; i++) {
          const u = i / Math.max(1, len);
          phase += (f0 * (1 + u * 0.85)) / sr;
          addPan(left, right, idx + i, Math.sin(twoPi * phase) * Math.sin(u * Math.PI) * 0.14, pan);
        }
      }
    }
  } else if (preset === 'wind_howl') {
    const bpL = createBiquad('bandpass', 420, 4.2, 0, sr);
    const bpR = createBiquad('bandpass', 480, 4.0, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      if ((i & 31) === 0) {
        const fL = 240 + 360 * (0.5 + 0.5 * Math.sin(twoPi * (t / loopSec) * 2 + 0.4));
        const fR = 260 + 340 * (0.5 + 0.5 * Math.sin(twoPi * (t / loopSec) * 3));
        bpL.setParams('bandpass', fL, 4.2, 0);
        bpR.setParams('bandpass', fR, 4.0, 0);
      }
      left[i] = bpL.process(ngL.pink()) * 0.72;
      right[i] = bpR.process(ngR.pink()) * 0.72;
    }
  } else if (preset === 'forest_night') {
    const lpL = createBiquad('lowpass', 520, 0.8, 0, sr);
    const lpR = createBiquad('lowpass', 540, 0.8, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const swell = 0.6 + 0.4 * Math.sin(twoPi * (t / loopSec) * 2);
      left[i] = lpL.process(ngL.brown()) * 0.25 * swell;
      right[i] = lpR.process(ngR.brown()) * 0.25 * swell;
      // Soft cricket pulse trains
      const c1 = Math.sin(twoPi * 4120 * t) * Math.max(0, Math.sin(twoPi * 16 * t)) * Math.max(0, Math.sin(twoPi * 1.0 * t));
      const c2 = Math.sin(twoPi * 3680 * t) * Math.max(0, Math.sin(twoPi * 14 * t)) * Math.max(0, Math.sin(twoPi * 0.75 * t + 1.4));
      left[i] += c1 * 0.06 + c2 * 0.03;
      right[i] += c1 * 0.03 + c2 * 0.06;
    }
  } else if (preset === 'dungeon_drip' || preset === 'crypt_drone') {
    const isCrypt = preset === 'crypt_drone';
    const lpL = createBiquad('lowpass', isCrypt ? 140 : 220, 1.4, 0, sr);
    const lpR = createBiquad('lowpass', isCrypt ? 155 : 230, 1.4, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const mod = 0.7 + 0.3 * Math.sin(twoPi * (t / loopSec) * 2);
      let sL = lpL.process(ngL.brown()) * 0.65 * mod;
      let sR = lpR.process(ngR.brown()) * 0.65 * mod;
      if (isCrypt) {
        const dr = Math.sin(twoPi * 55 * t) * 0.1 + Math.sin(twoPi * 55.4 * t) * 0.08 + Math.sin(twoPi * 82.4 * t) * 0.06;
        sL += dr;
        sR += dr * 0.95;
      }
      left[i] = sL;
      right[i] = sR;
    }
    const drips = Math.max(3, Math.round(loopSec * 0.65));
    for (let d = 0; d < drips; d++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.5;
      const f0 = 760 + rng() * 680;
      const len = Math.min(totalFrames - idx, Math.round(0.08 * sr));
      let phase = 0;
      for (let i = 0; i < len; i++) {
        const u = i / Math.max(1, len);
        phase += (f0 * (1 + u * 0.55)) / sr;
        addPan(left, right, idx + i, Math.sin(twoPi * phase) * Math.exp(-u * 6.5) * 0.24, pan);
      }
    }
    [left, right] = applyStereoReverb(left, right, sr, 'cavern');
  } else if (preset === 'scifi_hum') {
    const bp = createBiquad('bandpass', 180, 2.2, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const hum = Math.sin(twoPi * 60 * t) * 0.18 + Math.sin(twoPi * 120 * t) * 0.08 + Math.sin(twoPi * 180 * t) * 0.04;
      const lfo = 0.8 + 0.2 * Math.sin(twoPi * (t / loopSec) * 3);
      const air = bp.process(ngL.pink()) * 0.22;
      left[i] = (hum + air) * lfo;
      right[i] = (hum * 0.96 + air * 1.04) * lfo;
    }
  } else {
    // tavern_murmur / market_day: warm modulated multi-band crowd ambience
    const isMarket = preset === 'market_day';
    const bpL = createBiquad('bandpass', isMarket ? 950 : 620, 1.0, 0, sr);
    const bpR = createBiquad('bandpass', isMarket ? 1120 : 740, 1.0, 0, sr);
    for (let i = 0; i < totalFrames; i++) {
      const t = i / sr;
      const modL = 0.65 + 0.35 * Math.sin(twoPi * (t / loopSec) * 4 + Math.sin(twoPi * t * 1.3));
      const modR = 0.65 + 0.35 * Math.sin(twoPi * (t / loopSec) * 5 + Math.sin(twoPi * t * 1.7));
      left[i] = bpL.process(ngL.pink()) * 0.55 * modL;
      right[i] = bpR.process(ngR.pink()) * 0.55 * modR;
    }
    const clinks = Math.round(loopSec * 0.8);
    for (let k = 0; k < clinks; k++) {
      const idx = Math.floor(rng() * loopFrames);
      const pan = (rng() - 0.5) * 1.4;
      const f = (isMarket ? 1800 : 2200) + rng() * 1400;
      const len = Math.min(totalFrames - idx, Math.round(0.09 * sr));
      for (let i = 0; i < len; i++) {
        const u = i / Math.max(1, len);
        addPan(left, right, idx + i, Math.sin(twoPi * f * (i / sr)) * Math.exp(-u * 8) * 0.08, pan);
      }
    }
  }

  const [loopL, loopR] = wrapSeamlessLoop(left, right, loopFrames, Math.round(sr * 0.3));
  const interleaved = masterStereoPcm(loopL, loopR, sr, { targetPeak: 0.72, compThresholdDb: -16, compRatio: 1.8, seamlessLoop: true });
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

// ---- Standard MIDI File (Format 1 with GM percussion ch 10), SF2 FluidSynth, and Lyria 4 backends ----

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
  chunks.push(Buffer.from([0x00, 0xff, 0x2f, 0x00]));
  const data = Buffer.concat(chunks);
  const hdr = Buffer.alloc(8);
  hdr.write('MTrk', 0, 'ascii');
  hdr.writeUInt32BE(data.length, 4);
  return Buffer.concat([hdr, data]);
}

/** Encodes a built-in music preset deterministically as a Format-1 Standard MIDI File Buffer. */
export function encodePresetToMidiBuffer({ preset = 'spring', bars, bpm, seed } = {}) {
  const ppq = 480;
  const arr = composeArrangement({ preset, bars, bpm, seed });
  const mpqn = Math.round(60_000_000 / arr.bpm);

  const tempoTrack = buildMidiTrack([
    { tick: 0, order: 0, bytes: Buffer.from([0xff, 0x51, 0x03, (mpqn >> 16) & 0xff, (mpqn >> 8) & 0xff, mpqn & 0xff]) },
    { tick: 0, order: 1, bytes: Buffer.from([0xff, 0x58, 0x04, arr.beatsPerBar, 2, 24, 8]) },
  ]);

  const tracks = [tempoTrack];
  const laneChannels = [
    { lane: 'bass', ch: 0, vol: 98, pan: 64 },
    { lane: 'arp', ch: 1, vol: 80, pan: 46 },
    { lane: 'lead', ch: 2, vol: 108, pan: 64 },
    { lane: 'pad', ch: 3, vol: 68, pan: 64 },
    { lane: 'counter', ch: 4, vol: 72, pan: 88 },
  ];

  for (const spec of laneChannels) {
    const notes = arr.tracks[spec.lane];
    if (!notes || notes.length === 0) continue;
    const ev = [
      { tick: 0, order: 0, bytes: Buffer.from([0xc0 | spec.ch, gmProgramFor(notes[0].voice)]) },
      { tick: 0, order: 0, bytes: Buffer.from([0xb0 | spec.ch, 7, spec.vol]) },
      { tick: 0, order: 0, bytes: Buffer.from([0xb0 | spec.ch, 10, spec.pan]) },
    ];
    for (const n of notes) {
      const t0 = Math.max(0, Math.round(n.startBeat * ppq));
      const t1 = Math.max(t0 + 20, Math.round((n.startBeat + n.durBeat) * ppq));
      const midi = Math.max(21, Math.min(108, Math.round(n.midi)));
      const vel = Math.max(1, Math.min(127, Math.round(n.vel * 220)));
      ev.push({ tick: t0, order: 2, bytes: Buffer.from([0x90 | spec.ch, midi, vel]) });
      ev.push({ tick: t1, order: 1, bytes: Buffer.from([0x80 | spec.ch, midi, 0]) });
    }
    tracks.push(buildMidiTrack(ev));
  }

  // Channel 10 (index 9) GM percussion track
  if (arr.tracks.drums.length > 0) {
    const drumEv = [];
    for (const hit of arr.tracks.drums) {
      const t0 = Math.max(0, Math.round(hit.startBeat * ppq));
      const note = gmDrumNoteFor(hit.drum);
      const vel = Math.max(1, Math.min(127, Math.round(hit.vel * 127)));
      drumEv.push({ tick: t0, order: 2, bytes: Buffer.from([0x99, note, vel]) });
      drumEv.push({ tick: t0 + 80, order: 1, bytes: Buffer.from([0x89, note, 0]) });
    }
    tracks.push(buildMidiTrack(drumEv));
  }

  const mthd = Buffer.alloc(14);
  mthd.write('MThd', 0, 'ascii');
  mthd.writeUInt32BE(6, 4);
  mthd.writeUInt16BE(1, 8);
  mthd.writeUInt16BE(tracks.length, 10);
  mthd.writeUInt16BE(ppq, 12);
  return Buffer.concat([mthd, ...tracks]);
}

export function probeFluidSynth() {
  const res = spawnSync('fluidsynth', ['--version'], { encoding: 'utf8' });
  return !res.error && res.status === 0;
}

/**
 * Builds the official Gemini Interactions API (`v1beta/interactions`) request payload for `lyria-4`
 * (also supports `lyria-3.5` and `lyria-3-clip-preview`).
 */
export function buildLyriaMusicRequest({
  preset = 'spring',
  prompt,
  model,
  previousInteractionId,
  referenceAudioPath,
  audioBiblePrompt,
} = {}) {
  const useModel = model || process.env.GEMINI_MUSIC_MODEL || 'lyria-4';
  const presetPrompt = MUSIC_PRESETS[preset]?.lyriaPrompt || MUSIC_PRESETS.spring.lyriaPrompt;
  const parts = [];
  if (audioBiblePrompt) parts.push(String(audioBiblePrompt).trim());
  parts.push(prompt || presetPrompt);
  const fullPrompt = parts.filter(Boolean).join(' ');

  let input = fullPrompt;
  if (referenceAudioPath && fs.existsSync(referenceAudioPath)) {
    const ext = path.extname(referenceAudioPath).toLowerCase();
    const mimeType = ext === '.mp3' ? 'audio/mp3' : 'audio/wav';
    const data = fs.readFileSync(referenceAudioPath).toString('base64');
    input = [
      { type: 'audio', mime_type: mimeType, data },
      { type: 'text', text: fullPrompt },
    ];
  }

  const body = {
    model: useModel,
    input,
  };
  if (previousInteractionId) {
    body.previous_interaction_id = previousInteractionId;
  }
  if (!String(useModel).includes('clip')) {
    body.response_format = { type: 'audio', mime_type: 'audio/wav' };
  }

  return {
    url: 'https://generativelanguage.googleapis.com/v1beta/interactions',
    headers: {
      'Content-Type': 'application/json',
      'x-goog-api-key': '<GEMINI_API_KEY>',
    },
    model: useModel,
    body,
  };
}

function finalizeExternalAudioToWav(inputPath, { loudnorm = true, loopify = true, targetSec } = {}) {
  const tmpOut = path.join(os.tmpdir(), `morgana-music-final-${Date.now()}-${Math.floor(Math.random() * 1e6)}.wav`);
  try {
    const args = ['-hide_banner', '-loglevel', 'error', '-y', '-i', inputPath];
    if (loudnorm) args.push('-af', 'loudnorm=I=-16:TP=-1.5:LRA=11');
    args.push('-ar', '44100', '-ac', '2', '-c:a', 'pcm_s16le', tmpOut);
    const res = spawnSync('ffmpeg', args, { encoding: 'utf8' });
    const rawWav = (!res.error && res.status === 0 && fs.existsSync(tmpOut))
      ? fs.readFileSync(tmpOut)
      : fs.readFileSync(inputPath);
    if (!loopify) return rawWav;
    try {
      const dec = decodeWavBuffer(rawWav);
      const [l, r] = loopifyStereoPcm(dec.left, dec.right, dec.sampleRate, { targetSec, crossfadeSec: 1.5 });
      const mastered = masterStereoPcm(l, r, dec.sampleRate, { targetPeak: 0.84, compThresholdDb: -15, compRatio: 2.0, seamlessLoop: true });
      return encodePcmToWav(mastered, { sampleRate: dec.sampleRate, channels: 2 });
    } catch {
      return rawWav;
    }
  } finally {
    fs.rmSync(tmpOut, { force: true });
  }
}

function extractInteractionsAudio(data) {
  if (data?.output_audio?.data) {
    return {
      data: data.output_audio.data,
      mimeType: data.output_audio.mime_type || 'audio/wav',
    };
  }
  const steps = Array.isArray(data?.steps) ? data.steps : [];
  for (let s = steps.length - 1; s >= 0; s--) {
    const step = steps[s];
    if (step?.type !== 'model_output') continue;
    const content = Array.isArray(step.content) ? step.content : [];
    for (let c = content.length - 1; c >= 0; c--) {
      const item = content[c];
      if (item?.type === 'audio' && item.data) {
        return { data: item.data, mimeType: item.mime_type || 'audio/wav' };
      }
    }
  }
  return null;
}

function extractInteractionsText(data) {
  if (typeof data?.output_text === 'string' && data.output_text.trim()) return data.output_text;
  const steps = Array.isArray(data?.steps) ? data.steps : [];
  const texts = [];
  for (const step of steps) {
    if (step?.type !== 'model_output') continue;
    for (const item of step.content || []) {
      if (item?.type === 'text' && item.text) texts.push(item.text);
    }
  }
  return texts.join('\n').trim();
}

/**
 * Generates music via `auto|synth|sf2|lyria` backend and returns
 * `{ backend, wav?, dryRun?, request?, command?, interactionId?, songPlan? }`.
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

  let audioBiblePrompt = opts.audioBiblePrompt;
  if (!audioBiblePrompt && opts.biblePath && fs.existsSync(opts.biblePath)) {
    try {
      const bible = JSON.parse(fs.readFileSync(opts.biblePath, 'utf8'));
      audioBiblePrompt = bible.musicStylePrompt || '';
    } catch { /* ignore invalid bible */ }
  }

  if (opts.dryRun) {
    if (backend === 'lyria') {
      return {
        backend,
        dryRun: true,
        request: buildLyriaMusicRequest({
          preset,
          prompt: opts.prompt,
          model: opts.model,
          previousInteractionId: opts.previousInteractionId,
          referenceAudioPath: opts.referenceAudioPath,
          audioBiblePrompt,
        }),
      };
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
      return { backend, wav: finalizeExternalAudioToWav(rawWav, { loudnorm: true, loopify: opts.loopify !== false, targetSec: opts.targetSec }) };
    } finally {
      fs.rmSync(tmpDir, { recursive: true, force: true });
    }
  }

  if (backend === 'lyria') {
    if (!apiKey) throw new Error('GEMINI_API_KEY is required when --backend lyria is used.');
    const req = buildLyriaMusicRequest({
      preset,
      prompt: opts.prompt,
      model: opts.model,
      previousInteractionId: opts.previousInteractionId,
      referenceAudioPath: opts.referenceAudioPath,
      audioBiblePrompt,
    });
    const fetchFn = opts.fetchFn || globalThis.fetch;
    const resp = await fetchFn(req.url, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        'x-goog-api-key': apiKey,
      },
      body: JSON.stringify(req.body),
    });
    if (!resp.ok) {
      throw new Error(`Lyria music API failed (${resp.status}): ${(await resp.text()).slice(0, 400)}`);
    }
    const data = await resp.json();
    const audioPart = extractInteractionsAudio(data);
    if (!audioPart) throw new Error('Lyria Interactions API returned no audio output.');
    const mime = String(audioPart.mimeType || 'audio/wav');
    const ext = mime.includes('wav') ? 'wav' : mime.includes('ogg') ? 'ogg' : 'mp3';
    const tmpRaw = path.join(os.tmpdir(), `morgana-lyria-${Date.now()}-${Math.floor(Math.random() * 1e6)}.${ext}`);
    try {
      fs.writeFileSync(tmpRaw, Buffer.from(audioPart.data, 'base64'));
      return {
        backend,
        model: req.model,
        interactionId: data.id || null,
        songPlan: extractInteractionsText(data),
        wav: finalizeExternalAudioToWav(tmpRaw, { loudnorm: true, loopify: opts.loopify !== false, targetSec: opts.targetSec }),
      };
    } finally {
      fs.rmSync(tmpRaw, { force: true });
    }
  }

  throw new Error(`Unknown music backend '${backend}'. Expected: auto, synth, sf2, lyria.`);
}
