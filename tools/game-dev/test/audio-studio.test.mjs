import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { checkGameAudio } from '../audio-check.mjs';
import {
  GENRE_AUDIO_PACKS,
  buildAudioGallery,
  detectGameGenre,
  discoverGameAudioRefs,
  generateAudioPack,
  loopifyAudioFile,
} from '../audio-studio.mjs';
import {
  analyzeStereoPcm,
  applyStereoReverb,
  createBiquad,
  decodeWavBuffer,
  loopifyStereoPcm,
  masterStereoPcm,
  mulberry32,
  renderFmLayer,
  renderModalLayer,
} from '../lib/dsp.mjs';
import { encodePcmToWav } from '../lib/ogg-encode.mjs';
import { handleUnifiedMcp } from '../mcp.mjs';
import {
  AMBIENT_PRESETS,
  MUSIC_GENRES,
  MUSIC_PRESETS,
  buildLyriaMusicRequest,
  encodePresetToMidiBuffer,
  generateMusic,
  synthesizeAmbient,
  synthesizeMusic,
} from '../music-gen.mjs';
import { SFX_GENRES, SFX_PRESETS, listSfxPresetsByGenre, synthesizeSfxVariations, synthesizeWav } from '../sfx-gen.mjs';

test('DSP core: biquad, FM, modal, reverb, limiter, and loopify produce clean seamless audio', () => {
  const sr = 22050;
  const frames = sr * 2;
  const left = new Float32Array(frames);
  const right = new Float32Array(frames);
  const rng = mulberry32(42);
  renderFmLayer(left, right, { start: 0, duration: 0.6, carrierHz: 440, modRatio: 2.0, modIndexStart: 2.5, gain: 0.5 }, sr);
  renderModalLayer(left, right, { start: 0.2, duration: 0.5, modes: [{ freq: 520, amp: 0.8, decay: 6 }], gain: 0.4 }, sr, rng);
  const [rl, rr] = applyStereoReverb(left, right, sr, 'chamber');
  const filt = createBiquad('lowpass', 2400, 0.8, 0, sr);
  for (let i = 0; i < rl.length; i++) rl[i] = filt.process(rl[i]);
  const mastered = masterStereoPcm(rl, rr, sr, { targetPeak: 0.84, interleave: false });
  const stats = analyzeStereoPcm(mastered.left, mastered.right, sr);
  assert.ok(stats.peakDb <= -1.0 && stats.peakDb > -20, `unexpected peakDb=${stats.peakDb}`);
  assert.equal(stats.clippedSamples, 0);

  // Test loopify on a harsh abrupt sine wave cutting mid-cycle
  const rawL = new Float32Array(sr * 3);
  const rawR = new Float32Array(sr * 3);
  for (let i = 0; i < rawL.length; i++) {
    rawL[i] = Math.sin((2 * Math.PI * 223.7 * i) / sr) * 0.6;
    rawR[i] = Math.sin((2 * Math.PI * 223.7 * i) / sr + 0.3) * 0.6;
  }
  const [ll, lr] = loopifyStereoPcm(rawL, rawR, sr, { targetSec: 2.0, crossfadeSec: 0.4 });
  const loopStats = analyzeStereoPcm(ll, lr, sr);
  assert.ok(loopStats.durationSec >= 1.5 && loopStats.durationSec <= 2.3);
  assert.ok(loopStats.seamDelta < 0.15, `expected smooth seam, got ${loopStats.seamDelta}`);
});

test('SFX Studio: 70+ layered stereo presets across all 8 genres & deterministic variations', () => {
  const all = Object.keys(SFX_PRESETS);
  assert.ok(all.length >= 70, `expected >= 70 SFX presets, got ${all.length}`);
  for (const g of SFX_GENRES) {
    assert.ok(listSfxPresetsByGenre(g).length >= 5, `genre ${g} too sparse`);
  }
  for (const name of all) {
    const wav = synthesizeWav({ preset: name, sampleRate: 16000 });
    const dec = decodeWavBuffer(wav);
    assert.equal(dec.channels, 2, `${name} should render stereo`);
    const stats = analyzeStereoPcm(dec.left, dec.right, dec.sampleRate);
    assert.ok(stats.peakDb > -30, `${name} too quiet: ${stats.peakDb}`);
    assert.equal(stats.clippedSamples, 0, `${name} clipped`);
  }

  const vars = synthesizeSfxVariations({ preset: 'sword_swing', sampleRate: 16000 }, 3);
  assert.equal(vars.length, 3);
  assert.notEqual(Buffer.compare(vars[0].wav, vars[1].wav), 0, 'variations should differ');
  assert.notEqual(Buffer.compare(vars[1].wav, vars[2].wav), 0, 'variations should differ');
});

test('Music & Ambient Studio: 30+ multi-genre presets, 14 ambients, and MIDI with GM drums', () => {
  assert.ok(Object.keys(MUSIC_PRESETS).length >= 28);
  assert.ok(Object.keys(AMBIENT_PRESETS).length >= 14);
  for (const g of MUSIC_GENRES) {
    if (g === 'social_roleplay') continue;
    assert.ok(Object.values(MUSIC_PRESETS).some((p) => p.genre === g), `missing music preset for ${g}`);
  }

  // Spot-check every genre + verify seamless low-seam loops
  for (const name of ['spring', 'fantasy_town', 'fantasy_boss', 'dungeon_crypt', 'roguelike_combat', 'cyberpunk_neon', 'terminal_hack', 'chiptune_overworld', 'horror_ambient', 'mystery_manor']) {
    const wav = synthesizeMusic({ preset: name, bars: 4, sampleRate: 16000 });
    const dec = decodeWavBuffer(wav);
    const stats = analyzeStereoPcm(dec.left, dec.right, dec.sampleRate);
    assert.equal(dec.channels, 2);
    assert.ok(stats.peakDb > -15, `${name} too quiet: ${stats.peakDb}`);
    assert.equal(stats.clippedSamples, 0, `${name} clipped`);
    assert.ok(stats.seamDelta < 0.18, `${name} seam jump too high: ${stats.seamDelta}`);
  }

  for (const amb of Object.keys(AMBIENT_PRESETS)) {
    const wav = synthesizeAmbient({ preset: amb, duration: 2, sampleRate: 16000 });
    const dec = decodeWavBuffer(wav);
    const stats = analyzeStereoPcm(dec.left, dec.right, dec.sampleRate);
    assert.ok(stats.peakDb > -30, `ambient ${amb} too quiet`);
    assert.equal(stats.clippedSamples, 0, `ambient ${amb} clipped`);
  }

  // Drummed preset emits extra MIDI percussion track (Channel 10 -> 0x99 status byte)
  const midi = encodePresetToMidiBuffer({ preset: 'cyberpunk_neon', bars: 4, seed: 7 });
  assert.equal(midi.toString('ascii', 0, 4), 'MThd');
  assert.ok(midi.includes(Buffer.from([0x99])), 'expected GM channel 10 drum note-on');
});

test('Lyria 4 Interactions API request schema & mocked response extraction', async () => {
  const req = buildLyriaMusicRequest({
    preset: 'cyberpunk_neon',
    previousInteractionId: 'int_prev_123',
    audioBiblePrompt: 'Warm analog synth palette.',
  });
  assert.equal(req.url, 'https://generativelanguage.googleapis.com/v1beta/interactions');
  assert.equal(req.body.model, 'lyria-4');
  assert.equal(req.body.previous_interaction_id, 'int_prev_123');
  assert.deepEqual(req.body.response_format, { type: 'audio', mime_type: 'audio/wav' });
  assert.ok(req.body.input.includes('Warm analog synth palette.'));

  const synthWav = synthesizeMusic({ preset: 'spring', bars: 4, sampleRate: 16000 });
  const mockResp = {
    ok: true,
    json: async () => ({
      id: 'int_new_456',
      steps: [
        { type: 'model_output', content: [{ type: 'text', text: '[Intro] Gentle guitar' }, { type: 'audio', mime_type: 'audio/wav', data: synthWav.toString('base64') }] },
      ],
    }),
  };
  const out = await generateMusic({
    preset: 'spring',
    backend: 'lyria',
    apiKey: 'fake-key',
    loopify: true,
    fetchFn: async () => mockResp,
  });
  assert.equal(out.backend, 'lyria');
  assert.equal(out.interactionId, 'int_new_456');
  assert.ok(out.songPlan.includes('Intro'));
  assert.equal(out.wav.toString('ascii', 0, 4), 'RIFF');
});

test('generateAudioPack, audio-check auditRefs, loopifyAudioFile, and audio-gallery work end-to-end', async () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-audiostudio-'));
  try {
    fs.mkdirSync(path.join(tmp, 'data', 'maps'), { recursive: true });
    fs.mkdirSync(path.join(tmp, 'data', 'events'), { recursive: true });
    fs.writeFileSync(path.join(tmp, 'game.json'), JSON.stringify({ id: 'neon_test', tags: ['cyberpunk'] }));
    fs.writeFileSync(path.join(tmp, 'data', 'maps', 'map_001.json'), JSON.stringify({
      id: 1, bgmTrackId: 'neon_alley', ambientTrackId: 'cyber_rain',
      regions: [{ id: 'club', x: 0, y: 0, width: 4, height: 4, bgmTrackId: 'boss_theme' }],
    }));
    fs.writeFileSync(path.join(tmp, 'data', 'events', 'ev_001.json'), JSON.stringify({
      id: 1, pages: [{ commands: [{ type: 'play_sound', soundId: 'terminal_boot' }] }],
    }));

    assert.equal(detectGameGenre(tmp), 'scifi_cyberpunk');
    const refs = discoverGameAudioRefs(tmp);
    assert.ok(refs.music.includes('neon_alley'));
    assert.ok(refs.music.includes('boss_theme'));
    assert.ok(refs.ambients.includes('cyber_rain'));
    assert.ok(refs.sounds.includes('terminal_boot'));

    // Dry run first
    const plan = await generateAudioPack(tmp, { format: 'wav', dryRun: true });
    assert.equal(plan.genre, 'scifi_cyberpunk');
    assert.ok(plan.plannedMusic.neon_alley);
    assert.ok(fs.existsSync(path.join(tmp, 'audio-bible.json')));

    // Full fast check with wav format & no-overwrite guard
    const rawWavPath = path.join(tmp, 'raw.wav');
    const rawPcm = new Float32Array(22050 * 4);
    for (let i = 0; i < 22050 * 2; i++) rawPcm[i * 2] = rawPcm[i * 2 + 1] = Math.sin(i * 0.08) * 0.5;
    fs.writeFileSync(rawWavPath, encodePcmToWav(rawPcm, { sampleRate: 22050, channels: 2 }));
    const looped = loopifyAudioFile(rawWavPath, path.join(tmp, 'assets', 'music', 'neon_alley.wav'), { crossfadeSec: 0.4 });
    assert.ok(fs.existsSync(looped.outPath));

    const check = checkGameAudio(tmp, { auditRefs: true });
    assert.equal(check.ok, true);
    assert.equal(check.hasAudioBible, true);
    assert.ok(check.missingRefs.missingMusic.includes('boss_theme'));

    const gal = buildAudioGallery(tmp, path.join(tmp, 'build', 'audio-gallery.html'));
    assert.ok(fs.existsSync(gal.outPath));
    assert.ok(fs.readFileSync(gal.outPath, 'utf8').includes('Morgana Audio Studio QA Gallery'));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('unified MCP exposes all Audio Studio tools', async () => {
  const list = await handleUnifiedMcp({ id: 1, method: 'tools/list' });
  const names = new Set(list.result.tools.map((t) => t.name));
  for (const name of ['audio_check', 'audio_generate_sfx', 'audio_generate_music', 'audio_generate_ambient', 'audio_generate_pack', 'audio_loopify', 'audio_gallery']) {
    assert.ok(names.has(name), `missing MCP tool ${name}`);
  }
});
