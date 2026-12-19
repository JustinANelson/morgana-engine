import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { checkGameAudio } from '../audio-check.mjs';
import { hasFfmpeg, writeAudioFile } from '../lib/ogg-encode.mjs';
import { synthesizeMusic } from '../music-gen.mjs';
import { synthesizeWav } from '../sfx-gen.mjs';

test('audio-check reports budget, stats, and normalizes OGG/WAV cleanly', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-audiocheck-'));
  try {
    fs.mkdirSync(path.join(tmp, 'assets', 'music'), { recursive: true });
    fs.mkdirSync(path.join(tmp, 'assets', 'sounds'), { recursive: true });
    const musicWav = synthesizeMusic({ preset: 'spring', bars: 2, sampleRate: 22050 });
    const sfxWav = synthesizeWav({ preset: 'coin' });
    const musicFile = path.join(tmp, 'assets', 'music', hasFfmpeg() ? 'spring.ogg' : 'spring.wav');
    const sfxFile = path.join(tmp, 'assets', 'sounds', hasFfmpeg() ? 'coin.ogg' : 'coin.wav');
    writeAudioFile(musicFile, musicWav, { quality: 4 });
    writeAudioFile(sfxFile, sfxWav, { quality: 4 });

    const rep = checkGameAudio(tmp, { normalize: hasFfmpeg() });
    assert.equal(rep.ok, true);
    assert.equal(rep.fileCount, 2);
    assert.ok(rep.totalBytes > 1000);
    if (hasFfmpeg()) {
      assert.equal(rep.files[0].mastered, true);
      assert.ok(rep.files[0].durationSec > 0);
    }
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
