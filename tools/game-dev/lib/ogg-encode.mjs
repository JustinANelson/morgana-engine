import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

let cachedFfmpegStatus = null;

/**
 * Checks whether `ffmpeg` with `libvorbis` encoding is available on PATH.
 * Returns `{ available: boolean, hasVorbis: boolean, command: string }`.
 */
export function probeFfmpeg() {
  if (cachedFfmpegStatus) return cachedFfmpegStatus;
  const ver = spawnSync('ffmpeg', ['-hide_banner', '-version'], { encoding: 'utf8' });
  if (ver.error || ver.status !== 0) {
    cachedFfmpegStatus = { available: false, hasVorbis: false, command: 'ffmpeg' };
    return cachedFfmpegStatus;
  }
  const enc = spawnSync('ffmpeg', ['-hide_banner', '-encoders'], { encoding: 'utf8' });
  const hasVorbis = enc.status === 0 && /\blibvorbis\b/.test(`${enc.stdout || ''}\n${enc.stderr || ''}`);
  cachedFfmpegStatus = { available: true, hasVorbis, command: 'ffmpeg' };
  return cachedFfmpegStatus;
}

export function hasFfmpeg() {
  const s = probeFfmpeg();
  return s.available && s.hasVorbis;
}

/**
 * Encodes interleaved Float32 PCM samples (-1..1) into a 16-bit PCM WAV Buffer.
 * Supports mono (channels=1) and stereo (channels=2).
 */
export function encodePcmToWav(samples, { sampleRate = 44100, channels = 1 } = {}) {
  const sr = Math.max(8000, Math.round(sampleRate));
  const ch = channels === 2 ? 2 : 1;
  const numSamples = samples.length;
  const dataSize = numSamples * 2;
  const buf = Buffer.alloc(44 + dataSize);

  buf.write('RIFF', 0);
  buf.writeUInt32LE(36 + dataSize, 4);
  buf.write('WAVE', 8);
  buf.write('fmt ', 12);
  buf.writeUInt32LE(16, 16); // PCM chunk size
  buf.writeUInt16LE(1, 20); // PCM format
  buf.writeUInt16LE(ch, 22);
  buf.writeUInt32LE(sr, 24);
  buf.writeUInt32LE(sr * ch * 2, 28); // byte rate
  buf.writeUInt16LE(ch * 2, 32); // block align
  buf.writeUInt16LE(16, 34); // bits per sample
  buf.write('data', 36);
  buf.writeUInt32LE(dataSize, 40);

  for (let i = 0; i < numSamples; i++) {
    const clamped = Math.max(-1, Math.min(1, samples[i] || 0));
    const int16 = clamped < 0 ? Math.round(clamped * 32768) : Math.round(clamped * 32767);
    buf.writeInt16LE(int16, 44 + i * 2);
  }
  return buf;
}

/**
 * Writes a WAV Buffer to `outPath`. If `outPath` ends with `.ogg`, transcodes via `ffmpeg`
 * (`libvorbis`, quality `q:a`) into an OGG Vorbis file; otherwise writes the WAV bytes directly.
 */
export function writeAudioFile(outPath, wavBuffer, { quality = 5 } = {}) {
  const absOut = path.resolve(outPath);
  fs.mkdirSync(path.dirname(absOut), { recursive: true });

  if (absOut.toLowerCase().endsWith('.ogg')) {
    const status = probeFfmpeg();
    if (!status.available) {
      throw new Error(`Cannot write OGG file '${outPath}': ffmpeg was not found on PATH. Install ffmpeg (with libvorbis) or output a .wav file.`);
    }
    if (!status.hasVorbis) {
      throw new Error(`Cannot write OGG file '${outPath}': ffmpeg is installed but lacks the libvorbis encoder. Install an ffmpeg build with libvorbis or output a .wav file.`);
    }
    const q = Math.max(0, Math.min(10, Number(quality) || 5));
    const res = spawnSync(
      'ffmpeg',
      ['-hide_banner', '-loglevel', 'error', '-y', '-f', 'wav', '-i', 'pipe:0', '-c:a', 'libvorbis', '-q:a', String(q), absOut],
      { input: wavBuffer, maxBuffer: 64 * 1024 * 1024 },
    );
    if (res.error) {
      throw new Error(`ffmpeg failed while encoding '${outPath}': ${res.error.message}`);
    }
    if (res.status !== 0) {
      const stderr = (res.stderr || Buffer.alloc(0)).toString('utf8').trim();
      throw new Error(`ffmpeg exited with code ${res.status} while encoding '${outPath}': ${stderr}`);
    }
    return absOut;
  }

  fs.writeFileSync(absOut, wavBuffer);
  return absOut;
}
