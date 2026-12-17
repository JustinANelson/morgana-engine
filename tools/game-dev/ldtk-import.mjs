import fs from 'node:fs';
import path from 'node:path';

/**
 * Converts an LDtk JSON project (`*.ldtk`) into Morgana Engine `map_NNN.json` files.
 * Preserves existing files unless `opts.force` is true (Mandate #9).
 */
export function importLdtkWorld(ldtkPath, outDir, opts = {}) {
  const absIn = path.resolve(ldtkPath);
  const absOut = path.resolve(outDir);
  const ldtk = JSON.parse(fs.readFileSync(absIn, 'utf8'));
  const firstId = Math.max(1, Number(opts.firstId ?? 1));
  const levels = Array.isArray(ldtk.levels) ? ldtk.levels : [];

  fs.mkdirSync(absOut, { recursive: true });
  const imported = [];
  const skipped = [];

  for (let i = 0; i < levels.length; i++) {
    const lvl = levels[i];
    const id = firstId + i;
    const padded = String(id).padStart(3, '0');
    const outFile = path.join(absOut, `map_${padded}.json`);
    if (fs.existsSync(outFile) && !opts.force) {
      skipped.push(outFile);
      continue;
    }

    const layerInsts = Array.isArray(lvl.layerInstances) ? lvl.layerInstances : [];
    const gridSize = layerInsts[0]?.__gridSize || ldtk.defaultGridSize || 32;
    const width = Math.max(1, Math.round((lvl.pxWid || gridSize * 10) / gridSize));
    const height = Math.max(1, Math.round((lvl.pxHei || gridSize * 10) / gridSize));

    const layers = [];
    const attributes = [];
    const npcSpawns = [];

    // LDtk layerInstances are top-to-bottom; reverse so ground comes first
    for (const li of [...layerInsts].reverse()) {
      const lGrid = li.__gridSize || gridSize;
      const tiles = [...(li.gridTiles || []), ...(li.autoLayerTiles || [])];
      if (tiles.length > 0) {
        const arr = new Array(width * height).fill(0);
        for (const t of tiles) {
          const tx = Math.floor((t.px?.[0] || 0) / lGrid);
          const ty = Math.floor((t.px?.[1] || 0) / lGrid);
          if (tx >= 0 && tx < width && ty >= 0 && ty < height) {
            arr[ty * width + tx] = Number(t.t ?? 0) + 1;
          }
        }
        layers.push({ name: li.__identifier || `layer_${layers.length}`, tiles: arr });
      }

      if (Array.isArray(li.intGridCsv) && li.intGridCsv.length > 0 && /coll|block|solid/i.test(li.__identifier || '')) {
        for (let idx = 0; idx < li.intGridCsv.length; idx++) {
          if (li.intGridCsv[idx] > 0) {
            const x = idx % width;
            const y = Math.floor(idx / width);
            attributes.push({ x, y, _type: 'blocked' });
          }
        }
      }

      for (const ent of li.entityInstances || []) {
        const ex = Math.floor((ent.px?.[0] || 0) / lGrid);
        const ey = Math.floor((ent.px?.[1] || 0) / lGrid);
        const fields = {};
        for (const fi of ent.fieldInstances || []) fields[fi.__identifier] = fi.__value;
        if (/npc/i.test(ent.__identifier || '') && Number(fields.npcId || 0) > 0) {
          npcSpawns.push({ npcId: Number(fields.npcId), x: ex, y: ey });
        } else if (/warp/i.test(ent.__identifier || '') && Number(fields.targetMapId || 0) > 0) {
          attributes.push({
            x: ex,
            y: ey,
            _type: 'warp',
            targetMapId: Number(fields.targetMapId),
            targetX: Number(fields.targetX ?? 0),
            targetY: Number(fields.targetY ?? 0),
          });
        }
      }
    }

    const mapDoc = {
      id,
      name: lvl.identifier || `Map ${id}`,
      width,
      height,
      moral: 'SAFE',
      schemaVersion: 2,
      revision: 1,
      tiles: {
        palette: [],
        layers,
        attributes,
      },
      npcSpawns,
    };

    fs.writeFileSync(outFile, JSON.stringify(mapDoc, null, 2) + '\n', 'utf8');
    imported.push(outFile);
  }

  return { outDir: absOut, imported, skipped };
}
