import fs from 'node:fs';
import path from 'node:path';

/**
 * Applies 4-bit cardinal bitmask (N=1, E=2, S=4, W=8) autotile rules to a Morgana map JSON.
 * Supports `tiles.layers[layerIndex].cells` (sparse or dense) or flat `tiles.layers[layerIndex].tiles`.
 */
export function applyAutotileRules(mapPath, rulesPath, opts = {}) {
  const absMap = path.resolve(mapPath);
  const absRules = path.resolve(rulesPath);
  const mapDoc = JSON.parse(fs.readFileSync(absMap, 'utf8'));
  const rulesDoc = JSON.parse(fs.readFileSync(absRules, 'utf8'));
  const layerIdx = Number(opts.layer ?? 0);
  const rules = Array.isArray(rulesDoc.rules) ? rulesDoc.rules : [];

  const w = Number(mapDoc.width || 0);
  const h = Number(mapDoc.height || 0);
  const layer = mapDoc.tiles?.layers?.[layerIdx];
  if (!layer || w <= 0 || h <= 0) {
    throw new Error(`Invalid map or missing layer ${layerIdx} in ${absMap}`);
  }

  let changedTiles = 0;

  // Support dense flat array `layer.tiles` (length w*h) or `layer.data`
  const arrKey = Array.isArray(layer.tiles) ? 'tiles' : Array.isArray(layer.data) ? 'data' : null;
  if (arrKey) {
    const grid = [...layer[arrKey]];
    const orig = [...grid];
    for (const rule of rules) {
      const matchSet = new Set((rule.matchTiles || []).map(Number));
      const maskMap = rule.maskMap || {};
      for (let y = 0; y < h; y++) {
        for (let x = 0; x < w; x++) {
          const idx = y * w + x;
          if (!matchSet.has(Number(orig[idx]))) continue;
          let mask = 0;
          if (y > 0 && matchSet.has(Number(orig[(y - 1) * w + x]))) mask |= 1; // N
          if (x + 1 < w && matchSet.has(Number(orig[y * w + (x + 1)]))) mask |= 2; // E
          if (y + 1 < h && matchSet.has(Number(orig[(y + 1) * w + x]))) mask |= 4; // S
          if (x > 0 && matchSet.has(Number(orig[y * w + (x - 1)]))) mask |= 8; // W
          const repl = maskMap[String(mask)];
          if (repl !== undefined && Number(repl) !== grid[idx]) {
            grid[idx] = Number(repl);
            changedTiles++;
          }
        }
      }
    }
    layer[arrKey] = grid;
  } else if (Array.isArray(layer.cells)) {
    const byCoord = new Map();
    for (const c of layer.cells) byCoord.set(`${c.x},${c.y}`, c);
    const origTile = new Map();
    for (const [k, c] of byCoord.entries()) origTile.set(k, Number(c.tileId ?? c.tile ?? 0));

    for (const rule of rules) {
      const matchSet = new Set((rule.matchTiles || []).map(Number));
      const maskMap = rule.maskMap || {};
      for (const [k, cell] of byCoord.entries()) {
        const cur = origTile.get(k);
        if (!matchSet.has(cur)) continue;
        const x = Number(cell.x), y = Number(cell.y);
        let mask = 0;
        if (matchSet.has(origTile.get(`${x},${y - 1}`))) mask |= 1;
        if (matchSet.has(origTile.get(`${x + 1},${y}`))) mask |= 2;
        if (matchSet.has(origTile.get(`${x},${y + 1}`))) mask |= 4;
        if (matchSet.has(origTile.get(`${x - 1},${y}`))) mask |= 8;
        const repl = maskMap[String(mask)];
        if (repl !== undefined) {
          const field = cell.tileId !== undefined ? 'tileId' : 'tile';
          if (Number(repl) !== Number(cell[field])) {
            cell[field] = Number(repl);
            changedTiles++;
          }
        }
      }
    }
  } else {
    throw new Error(`Unsupported tile layer structure at layer ${layerIdx}`);
  }

  if (opts.write && changedTiles > 0) {
    fs.writeFileSync(absMap, JSON.stringify(mapDoc, null, 2) + '\n', 'utf8');
  }

  return { mapPath: absMap, changedTiles, wrote: Boolean(opts.write && changedTiles > 0), mapDoc };
}
