import fs from 'node:fs';
import path from 'node:path';
import { spawnSync } from 'node:child_process';
import { optimizePngBuffer } from './png-optimize.mjs';

export function findAsepriteExecutable(explicitPath) {
  if (explicitPath && fs.existsSync(explicitPath)) return explicitPath;
  if (process.env.ASEPRITE_PATH && fs.existsSync(process.env.ASEPRITE_PATH)) return process.env.ASEPRITE_PATH;
  const cmd = process.platform === 'win32' ? 'where' : 'which';
  const res = spawnSync(cmd, ['aseprite'], { encoding: 'utf8' });
  if (res.status === 0 && res.stdout.trim()) {
    return res.stdout.trim().split(/\r?\n/)[0];
  }
  return null;
}

export function planAsepriteExports(srcDir, gameDir, opts = {}) {
  const absSrc = path.resolve(srcDir);
  const absGame = path.resolve(gameDir);
  const sub = opts.sub || 'sprites';
  const outDir = path.join(absGame, 'assets', sub);
  if (!fs.existsSync(absSrc)) return [];

  return fs.readdirSync(absSrc)
    .filter((f) => /\.(aseprite|ase)$/i.test(f))
    .sort()
    .map((file) => {
      const base = file.replace(/\.(aseprite|ase)$/i, '');
      return {
        source: path.join(absSrc, file),
        target: path.join(outDir, `${base}.png`),
      };
    });
}

/**
 * Batch-exports `.aseprite` / `.ase` files into `<gameDir>/assets/<sub>/*.png`
 * and runs lossless PNG optimization on each exported sheet.
 */
export function syncAsepriteAssets(srcDir, gameDir, opts = {}) {
  const jobs = planAsepriteExports(srcDir, gameDir, opts);
  if (opts.dryRun) {
    return { dryRun: true, jobs, exported: [] };
  }
  const exe = findAsepriteExecutable(opts.aseprite);
  if (!exe) {
    throw new Error('Aseprite executable not found (pass --aseprite <path>, set ASEPRITE_PATH, or add aseprite to PATH)');
  }

  const exported = [];
  for (const job of jobs) {
    fs.mkdirSync(path.dirname(job.target), { recursive: true });
    const res = spawnSync(exe, ['-b', job.source, '--sheet', job.target], { encoding: 'utf8' });
    if (res.status !== 0) {
      throw new Error(`Aseprite failed for ${job.source}: ${res.stderr || res.stdout}`);
    }
    const raw = fs.readFileSync(job.target);
    const opt = optimizePngBuffer(raw);
    if (opt.changed) fs.writeFileSync(job.target, opt.buffer);
    exported.push({ ...job, bytes: opt.optimizedBytes, savedBytes: opt.originalBytes - opt.optimizedBytes });
  }

  return { dryRun: false, exe, jobs, exported };
}
