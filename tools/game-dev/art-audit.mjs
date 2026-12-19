// art-bible.json loader and visual/audio cohesion auditor for Morgana Engine games.
import fs from 'node:fs';
import path from 'node:path';
import { decodePngRgba } from './atlas-pack.mjs';

const SURFACE_TAGS = ['grass', 'wood', 'stone', 'water', 'snow', 'soil'];

export function loadArtBible(gameDir) {
  if (!gameDir) return null;
  const p = path.join(path.resolve(gameDir), 'art-bible.json');
  if (!fs.existsSync(p)) return null;
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}

function hexToRgb(hex) {
  const clean = String(hex).trim().replace(/^#/, '');
  if (clean.length !== 6) return null;
  const n = parseInt(clean, 16);
  if (Number.isNaN(n)) return null;
  return [(n >> 16) & 0xff, (n >> 8) & 0xff, n & 0xff];
}

function nearestColorDist(r, g, b, paletteRgb) {
  let best = Infinity;
  for (const [pr, pg, pb] of paletteRgb) {
    const d = Math.hypot(r - pr, g - pg, b - pb);
    if (d < best) best = d;
  }
  return best;
}

/**
 * Audits a game's assets against optional art-bible.json:
 * - Palette drift (RGB Euclidean distance from master palette)
 * - Tileset / sprite dimension alignment
 * - Tileset surface tags missing matching assets/sounds/footstep_<tag>.ogg
 */
export function auditArt(gameDir) {
  const abs = path.resolve(gameDir);
  const bible = loadArtBible(abs);
  const errors = [];
  const warnings = [];
  const paletteRgb = (bible?.palette || []).map(hexToRgb).filter(Boolean);
  const maxDelta = Number(bible?.maxPaletteDelta ?? 95);
  const tileSize = Number(bible?.tileSize ?? 32);
  let checkedPngs = 0;

  const tilesetDir = path.join(abs, 'assets', 'tilesets');
  if (fs.existsSync(tilesetDir)) {
    for (const f of fs.readdirSync(tilesetDir).sort()) {
      if (!f.endsWith('.png')) continue;
      try {
        const img = decodePngRgba(fs.readFileSync(path.join(tilesetDir, f)));
        const pixels = img.rgba || img.data;
        checkedPngs++;
        if (img.width % tileSize !== 0 || img.height % tileSize !== 0) {
          errors.push({ code: 'TILESET_GRID_MISMATCH', file: `assets/tilesets/${f}`, hint: `${img.width}x${img.height} is not a multiple of tileSize=${tileSize}.` });
        }
        if (paletteRgb.length > 0 && pixels) {
          let driftSum = 0;
          let count = 0;
          const step = Math.max(4, Math.floor((img.width * img.height) / 512) * 4);
          for (let i = 0; i < pixels.length; i += step) {
            if (pixels[i + 3] < 128) continue;
            driftSum += nearestColorDist(pixels[i], pixels[i + 1], pixels[i + 2], paletteRgb);
            count++;
          }
          if (count > 0 && driftSum / count > maxDelta) {
            warnings.push({ code: 'PALETTE_DRIFT', file: `assets/tilesets/${f}`, avgDelta: Math.round(driftSum / count), hint: `Average distance ${Math.round(driftSum / count)} exceeds art-bible maxPaletteDelta=${maxDelta}.` });
          }
        }
      } catch (e) {
        warnings.push({ code: 'PNG_READ_ERROR', file: `assets/tilesets/${f}`, hint: String(e.message || e) });
      }
    }
  }

  // Check footstep audio coverage for surface tags used in data/tilesets/*.json
  const usedTags = new Set();
  const tsDataDir = path.join(abs, 'data', 'tilesets');
  if (fs.existsSync(tsDataDir)) {
    for (const f of fs.readdirSync(tsDataDir)) {
      if (!f.endsWith('.json')) continue;
      try {
        const doc = JSON.parse(fs.readFileSync(path.join(tsDataDir, f), 'utf8'));
        const text = JSON.stringify(doc.properties || doc.tiles || {});
        for (const tag of SURFACE_TAGS) {
          if (text.includes(`"${tag}"`)) usedTags.add(tag);
        }
      } catch { /* ignore */ }
    }
  }
  const soundsDir = path.join(abs, 'assets', 'sounds');
  for (const tag of [...usedTags].sort()) {
    const ogg = path.join(soundsDir, `footstep_${tag}.ogg`);
    const wav = path.join(soundsDir, `footstep_${tag}.wav`);
    if (!fs.existsSync(ogg) && !fs.existsSync(wav)) {
      warnings.push({
        code: 'MISSING_SURFACE_AUDIO',
        tag,
        hint: `Tileset uses surface tag '${tag}' but assets/sounds/footstep_${tag}.ogg is missing.`,
        fixCommand: `node tools/game-dev/cli.mjs sfx --preset footstep_${tag} --out assets/sounds/footstep_${tag}.ogg`,
      });
    }
  }

  return {
    ok: errors.length === 0,
    hasArtBible: Boolean(bible),
    checkedPngs,
    usedSurfaceTags: [...usedTags].sort(),
    errors,
    warnings,
  };
}
