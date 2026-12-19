import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { discoverGameAudioRefs } from './audio-studio.mjs';
import { analyzeStereoPcm, decodeWavBuffer } from './lib/dsp.mjs';
import { probeFfmpeg } from './lib/ogg-encode.mjs';

const MAX_FILE_BYTES = 4 * 1024 * 1024;
const MAX_TOTAL_BYTES = 32 * 1024 * 1024;

function analyzeAudioFile(filePath) {
  const ext = path.extname(filePath).toLowerCase();
  if (ext === '.wav') {
    try {
      const dec = decodeWavBuffer(fs.readFileSync(filePath));
      return analyzeStereoPcm(dec.left, dec.right, dec.sampleRate);
    } catch { /* fall back to ffmpeg */ }
  }
  const status = probeFfmpeg();
  if (!status.available) return null;
  const res = spawnSync(
    'ffmpeg',
    ['-hide_banner', '-loglevel', 'error', '-i', filePath, '-f', 's16le', '-ac', '2', '-ar', '22050', 'pipe:1'],
    { maxBuffer: 64 * 1024 * 1024 },
  );
  if (res.error || res.status !== 0 || !res.stdout || res.stdout.length < 8) return null;
  const buf = res.stdout;
  const frames = Math.floor(buf.length / 4);
  const left = new Float32Array(frames);
  const right = new Float32Array(frames);
  for (let i = 0; i < frames; i++) {
    left[i] = buf.readInt16LE(i * 4) / 32768;
    right[i] = buf.readInt16LE(i * 4 + 2) / 32768;
  }
  return analyzeStereoPcm(left, right, 22050);
}

function masterFileInPlace(filePath, { isMusic, normalize, trimSilence, targetLufs, quality = 5 }) {
  const status = probeFfmpeg();
  if (!status.available) {
    throw new Error('ffmpeg is required for --normalize / --trim-silence.');
  }
  const filters = [];
  if (trimSilence && !isMusic) {
    filters.push('silenceremove=start_periods=1:start_threshold=-50dB:stop_periods=-1:stop_threshold=-50dB');
  }
  if (normalize) {
    const target = targetLufs ?? (isMusic ? -16 : -14);
    filters.push(`loudnorm=I=${target}:TP=-1.5:LRA=11`);
  }
  if (filters.length === 0) return false;

  const ext = path.extname(filePath).toLowerCase();
  const tmpOut = path.join(os.tmpdir(), `morgana-master-${Date.now()}-${Math.floor(Math.random() * 1e6)}${ext}`);
  try {
    const args = ['-hide_banner', '-loglevel', 'error', '-y', '-i', filePath, '-af', filters.join(',')];
    if (ext === '.ogg') args.push('-c:a', 'libvorbis', '-q:a', String(quality));
    args.push(tmpOut);
    const res = spawnSync('ffmpeg', args, { encoding: 'utf8' });
    if (res.error || res.status !== 0) {
      throw new Error(`ffmpeg mastering failed on '${filePath}': ${res.stderr || res.error?.message || res.status}`);
    }
    fs.copyFileSync(tmpOut, filePath);
    return true;
  } finally {
    fs.rmSync(tmpOut, { force: true });
  }
}

/**
 * Scans `<gameDir>/assets/{music,sounds}` for `.ogg`/`.wav` audio, validates size budgets,
 * loudness/LUFS, phase correlation, DC offset, clipping, and loop seams, optionally normalizes
 * loudness (`-16 LUFS` music, `-14 LUFS` SFX) and trims SFX silence, and optionally audits
 * `data/` references against shipped assets.
 */
export function checkGameAudio(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const biblePath = path.join(absGame, 'audio-bible.json');
  let bible = null;
  if (fs.existsSync(biblePath)) {
    try { bible = JSON.parse(fs.readFileSync(biblePath, 'utf8')); } catch { bible = null; }
  }
  const maxSeam = Number(bible?.maxSeamDelta ?? 0.18);

  const dirs = [
    { name: 'music', dir: path.join(absGame, 'assets', 'music'), isMusic: true },
    { name: 'sounds', dir: path.join(absGame, 'assets', 'sounds'), isMusic: false },
  ];

  const files = [];
  const errors = [];
  const warnings = [];
  const presentMusic = new Set();
  const presentSounds = new Set();
  let totalBytes = 0;

  for (const d of dirs) {
    if (!fs.existsSync(d.dir)) continue;
    for (const entry of fs.readdirSync(d.dir).sort()) {
      const full = path.join(d.dir, entry);
      if (!fs.statSync(full).isFile()) continue;
      const ext = path.extname(entry).toLowerCase();
      if (ext !== '.ogg' && ext !== '.wav') continue;

      const baseId = entry.slice(0, -ext.length);
      if (d.isMusic) presentMusic.add(baseId);
      else {
        presentSounds.add(baseId);
        presentSounds.add(baseId.replace(/_\d+$/, ''));
      }

      let mastered = false;
      if (opts.normalize || opts.trimSilence) {
        mastered = masterFileInPlace(full, {
          isMusic: d.isMusic,
          normalize: Boolean(opts.normalize),
          trimSilence: Boolean(opts.trimSilence),
          targetLufs: d.isMusic ? bible?.targetMusicLufs : bible?.targetSfxLufs,
          quality: opts.quality ?? 5,
        });
      }

      const sizeBytes = fs.statSync(full).size;
      totalBytes += sizeBytes;
      const rel = `${d.name}/${entry}`;
      if (sizeBytes > MAX_FILE_BYTES) {
        errors.push(`${rel}: ${sizeBytes} bytes exceeds 4 MB per-file limit`);
      }
      if (ext === '.wav') {
        warnings.push(`${rel}: uncompressed .wav (convert to .ogg for runtime AssetManifest)`);
      }
      const stats = analyzeAudioFile(full);
      if (stats) {
        if (stats.peakDb > -0.1 || stats.clippedSamples > 0) warnings.push(`${rel}: peak ${stats.peakDb} dBFS (${stats.clippedSamples} clipped samples) risks clipping`);
        if (stats.rmsDb < -55) warnings.push(`${rel}: nearly silent (RMS ${stats.rmsDb} dBFS)`);
        if (stats.dcOffset > 0.02) warnings.push(`${rel}: high DC offset (${stats.dcOffset})`);
        if (stats.stereoCorrelation < -0.25) warnings.push(`${rel}: negative stereo correlation (${stats.stereoCorrelation}) may cause mono cancellation`);
        if (d.isMusic && stats.seamDelta > maxSeam) {
          warnings.push(`${rel}: noticeable loop seam discontinuity (${stats.seamDelta} > ${maxSeam})`);
        }
      }
      files.push({ path: rel, kind: d.name, sizeBytes, mastered, ...(stats || {}) });
    }
  }

  let missingRefs = null;
  if (opts.auditRefs) {
    const refs = discoverGameAudioRefs(absGame);
    const missingMusic = refs.music.filter((id) => !presentMusic.has(id));
    const missingAmbients = refs.ambients.filter((id) => !presentSounds.has(id) && !presentMusic.has(id));
    const missingSounds = refs.sounds.filter((id) => !presentSounds.has(id));
    missingRefs = { missingMusic, missingAmbients, missingSounds };
    for (const id of missingMusic) warnings.push(`missing music/${id}.ogg (referenced in data/)`);
    for (const id of missingAmbients) warnings.push(`missing ambient ${id}.ogg (referenced in data/)`);
    for (const id of missingSounds) warnings.push(`missing sounds/${id}.ogg (referenced in data/)`);
  }

  if (totalBytes > MAX_TOTAL_BYTES) {
    errors.push(`Total audio size ${totalBytes} bytes exceeds 32 MB game asset limit`);
  }

  return {
    ok: errors.length === 0,
    gameDir: absGame,
    fileCount: files.length,
    totalBytes,
    hasAudioBible: Boolean(bible),
    files,
    ...(missingRefs ? { missingRefs } : {}),
    errors,
    warnings,
  };
}
