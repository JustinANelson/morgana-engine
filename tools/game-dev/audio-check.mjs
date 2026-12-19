import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { probeFfmpeg } from './lib/ogg-encode.mjs';

const MAX_FILE_BYTES = 4 * 1024 * 1024;
const MAX_TOTAL_BYTES = 32 * 1024 * 1024;

function toDb(linear) {
  if (linear <= 1e-6) return -120;
  return Number((20 * Math.log10(linear)).toFixed(2));
}

function decodeStatsViaFfmpeg(filePath) {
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
  let maxAbs = 0;
  let sumSq = 0;
  for (let i = 0; i < frames * 2; i++) {
    const s = buf.readInt16LE(i * 2) / 32768;
    const a = Math.abs(s);
    if (a > maxAbs) maxAbs = a;
    sumSq += s * s;
  }
  const rms = Math.sqrt(sumSq / Math.max(1, frames * 2));
  // Seam jump between final frame and first frame (detects clicks at loop wrap).
  const firstL = buf.readInt16LE(0) / 32768;
  const firstR = buf.readInt16LE(2) / 32768;
  const lastL = buf.readInt16LE((frames - 1) * 4) / 32768;
  const lastR = buf.readInt16LE((frames - 1) * 4 + 2) / 32768;
  const seamDelta = Number(Math.max(Math.abs(lastL - firstL), Math.abs(lastR - firstR)).toFixed(4));
  return {
    durationSec: Number((frames / 22050).toFixed(2)),
    peakDb: toDb(maxAbs),
    rmsDb: toDb(rms),
    seamDelta,
  };
}

function masterFileInPlace(filePath, { isMusic, normalize, trimSilence, quality = 5 }) {
  const status = probeFfmpeg();
  if (!status.available) {
    throw new Error('ffmpeg is required for --normalize / --trim-silence.');
  }
  const filters = [];
  if (trimSilence && !isMusic) {
    filters.push('silenceremove=start_periods=1:start_threshold=-50dB:stop_periods=-1:stop_threshold=-50dB');
  }
  if (normalize) {
    const target = isMusic ? -16 : -14;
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
 * Scans `<gameDir>/assets/{music,sounds}` for `.ogg`/`.wav` audio, validates size budgets and loop seams,
 * and optionally normalizes loudness (`-16 LUFS` music, `-14 LUFS` SFX) and trims SFX silence.
 */
export function checkGameAudio(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const dirs = [
    { name: 'music', dir: path.join(absGame, 'assets', 'music'), isMusic: true },
    { name: 'sounds', dir: path.join(absGame, 'assets', 'sounds'), isMusic: false },
  ];

  const files = [];
  const errors = [];
  const warnings = [];
  let totalBytes = 0;

  for (const d of dirs) {
    if (!fs.existsSync(d.dir)) continue;
    for (const entry of fs.readdirSync(d.dir).sort()) {
      const full = path.join(d.dir, entry);
      if (!fs.statSync(full).isFile()) continue;
      const ext = path.extname(entry).toLowerCase();
      if (ext !== '.ogg' && ext !== '.wav') continue;

      let mastered = false;
      if (opts.normalize || opts.trimSilence) {
        mastered = masterFileInPlace(full, {
          isMusic: d.isMusic,
          normalize: Boolean(opts.normalize),
          trimSilence: Boolean(opts.trimSilence),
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
      const stats = decodeStatsViaFfmpeg(full);
      if (stats) {
        if (stats.peakDb > -0.1) warnings.push(`${rel}: peak ${stats.peakDb} dBFS risks clipping`);
        if (stats.rmsDb < -55) warnings.push(`${rel}: nearly silent (RMS ${stats.rmsDb} dBFS)`);
        if (d.isMusic && stats.seamDelta > 0.18) {
          warnings.push(`${rel}: noticeable loop seam discontinuity (${stats.seamDelta})`);
        }
      }
      files.push({ path: rel, kind: d.name, sizeBytes, mastered, ...(stats || {}) });
    }
  }

  if (totalBytes > MAX_TOTAL_BYTES) {
    errors.push(`Total audio size ${totalBytes} bytes exceeds 32 MB game asset limit`);
  }

  return {
    ok: errors.length === 0,
    gameDir: absGame,
    fileCount: files.length,
    totalBytes,
    files,
    errors,
    warnings,
  };
}
