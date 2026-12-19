import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { hasFfmpeg, writeAudioFile } from '../lib/ogg-encode.mjs';
import {
  AMBIENT_PRESETS,
  MUSIC_PRESETS,
  encodePresetToMidiBuffer,
  generateAmbientFromSpec,
  generateMusic,
  generateMusicFromSpec,
  synthesizeAmbient,
  synthesizeMusic,
} from '../music-gen.mjs';
import { SFX_PRESETS } from '../sfx-gen.mjs';

function wavInfo(buf) {
  assert.equal(buf.toString('ascii', 0, 4), 'RIFF');
  assert.equal(buf.toString('ascii', 8, 12), 'WAVE');
  const channels = buf.readUInt16LE(22);
  const sampleRate = buf.readUInt32LE(24);
  const dataSize = buf.readUInt32LE(40);
  let maxAmp = 0;
  for (let i = 44; i < 44 + dataSize; i += 2) {
    const a = Math.abs(buf.readInt16LE(i));
    if (a > maxAmp) maxAmp = a;
  }
  return { channels, sampleRate, dataSize, maxAmp };
}

test('MUSIC_PRESETS exposes all 6 seasonal/location presets', () => {
  for (const name of ['spring', 'summer', 'fall', 'winter', 'indoors', 'mine']) {
    assert.ok(MUSIC_PRESETS[name], `missing music preset ${name}`);
  }
});

test('synthesizeMusic is deterministic and produces non-silent stereo WAV', () => {
  const a = synthesizeMusic({ preset: 'spring', bars: 2, seed: 42, sampleRate: 16000 });
  const b = synthesizeMusic({ preset: 'spring', bars: 2, seed: 42, sampleRate: 16000 });
  assert.equal(Buffer.compare(a, b), 0, 'same seed must produce identical output');
  const info = wavInfo(a);
  assert.equal(info.channels, 2);
  assert.equal(info.sampleRate, 16000);
  assert.ok(info.maxAmp > 5000, `expected audible signal, got maxAmp=${info.maxAmp}`);
});

test('every music preset synthesizes cleanly', () => {
  for (const name of Object.keys(MUSIC_PRESETS)) {
    const wav = synthesizeMusic({ preset: name, bars: 2, sampleRate: 16000 });
    const info = wavInfo(wav);
    assert.equal(info.channels, 2);
    assert.ok(info.maxAmp > 2000, `preset ${name} too quiet: ${info.maxAmp}`);
  }
});

test('synthesizeAmbient is deterministic and covers birdsong, rain, hearth, creek', () => {
  for (const name of ['birdsong', 'rain', 'hearth', 'creek']) {
    assert.ok(AMBIENT_PRESETS[name], `missing ambient preset ${name}`);
    const a = synthesizeAmbient({ preset: name, duration: 2, seed: 99, sampleRate: 16000 });
    const b = synthesizeAmbient({ preset: name, duration: 2, seed: 99, sampleRate: 16000 });
    assert.equal(Buffer.compare(a, b), 0, `ambient ${name} must be deterministic`);
    const info = wavInfo(a);
    assert.equal(info.channels, 2);
    assert.ok(info.maxAmp > 1500, `ambient ${name} too quiet: ${info.maxAmp}`);
  }
});

test('spec batch generation respects no-overwrite guard', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-music-test-'));
  try {
    const musicSpec = path.join(tmp, 'music.json');
    fs.writeFileSync(musicSpec, JSON.stringify({
      format: 'wav',
      defaults: { bars: 2, sampleRate: 16000 },
      tracks: { spring: { preset: 'spring' }, indoors: { preset: 'indoors' } },
    }));
    const outMusic = path.join(tmp, 'out-music');
    const first = generateMusicFromSpec(musicSpec, outMusic);
    assert.equal(first.generated.length, 2);
    assert.equal(first.skipped.length, 0);

    const second = generateMusicFromSpec(musicSpec, outMusic);
    assert.equal(second.generated.length, 0);
    assert.equal(second.skipped.length, 2);

    const ambSpec = path.join(tmp, 'ambient.json');
    fs.writeFileSync(ambSpec, JSON.stringify({
      format: 'wav',
      defaults: { duration: 2, sampleRate: 16000 },
      loops: { rain: { preset: 'rain' } },
    }));
    const outAmb = path.join(tmp, 'out-amb');
    const ambRes = generateAmbientFromSpec(ambSpec, outAmb);
    assert.equal(ambRes.generated.length, 1);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('OGG Vorbis encoding produces valid OggS file when ffmpeg+libvorbis is available', () => {
  if (!hasFfmpeg()) return;
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-ogg-test-'));
  try {
    const wav = synthesizeMusic({ preset: 'summer', bars: 2, sampleRate: 22050 });
    const oggPath = path.join(tmp, 'summer.ogg');
    writeAudioFile(oggPath, wav, { quality: 4 });
    const bytes = fs.readFileSync(oggPath);
    assert.equal(bytes.toString('ascii', 0, 4), 'OggS');
    assert.ok(bytes.length > 1000);
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('MIDI export is deterministic with valid MThd header', () => {
  const a = encodePresetToMidiBuffer({ preset: 'fall', bars: 4, seed: 123 });
  const b = encodePresetToMidiBuffer({ preset: 'fall', bars: 4, seed: 123 });
  assert.equal(a.toString('ascii', 0, 4), 'MThd');
  assert.equal(Buffer.compare(a, b), 0);
  assert.ok(a.length > 100);
});

test('generateMusic dry-run returns payloads for lyria and sf2 backends', async () => {
  const lyria = await generateMusic({ preset: 'spring', backend: 'lyria', dryRun: true, apiKey: 'test' });
  assert.equal(lyria.backend, 'lyria');
  assert.ok(lyria.request.url.includes('/v1beta/interactions'));
  assert.equal(lyria.request.body.model, 'lyria-4');
  assert.equal(lyria.request.headers['x-goog-api-key'], '<GEMINI_API_KEY>');

  const sf2 = await generateMusic({ preset: 'winter', backend: 'sf2', soundfont: 'gm.sf2', dryRun: true });
  assert.equal(sf2.backend, 'sf2');
  assert.ok(sf2.command.includes('fluidsynth'));
});

test('expanded surface footsteps and foley presets exist', () => {
  for (const k of ['footstep_grass', 'footstep_wood', 'footstep_stone', 'footstep_water', 'footstep_snow', 'footstep_soil', 'anvil_clang', 'fish_cast', 'fish_reel', 'spell_fire', 'spell_ice', 'spell_heal']) {
    assert.ok(SFX_PRESETS[k], `missing SFX preset ${k}`);
  }
});
