// Non-destructive semantic map patcher for Morgana schemaVersion 2 map JSON files.
// Edits only the targeted tiles/attributes/spawns while preserving all other hand-authored data.
import fs from 'node:fs';
import path from 'node:path';

function ensurePaletteIndex(mapDoc, tilesetId, srcTileX, srcTileY) {
  if (!mapDoc.tiles) mapDoc.tiles = { palette: [], layers: {}, attributes: [], attributeRows: [] };
  if (!Array.isArray(mapDoc.tiles.palette)) mapDoc.tiles.palette = [];
  const pal = mapDoc.tiles.palette;
  for (let i = 0; i < pal.length; i++) {
    const p = pal[i];
    if (Number(p.tilesetId) === tilesetId && Number(p.srcTileX) === srcTileX && Number(p.srcTileY) === srcTileY) {
      return i + 1;
    }
  }
  pal.push({ tilesetId, srcTileX, srcTileY });
  return pal.length;
}

function ensureLayerGrid(mapDoc, layerName, w, h) {
  if (!mapDoc.tiles) mapDoc.tiles = { palette: [], layers: {}, attributes: [], attributeRows: [] };
  if (!mapDoc.tiles.layers) mapDoc.tiles.layers = {};
  if (!Array.isArray(mapDoc.tiles.layers[layerName])) {
    mapDoc.tiles.layers[layerName] = Array.from({ length: h }, () => Array(w).fill('0').join(','));
  }
  return mapDoc.tiles.layers[layerName].map((row) => String(row).split(',').map((v) => Number(v || 0)));
}

function writeLayerGrid(mapDoc, layerName, grid) {
  mapDoc.tiles.layers[layerName] = grid.map((row) => row.join(','));
}

function ensureAttrGrid(mapDoc, w, h) {
  if (!mapDoc.tiles) mapDoc.tiles = { palette: [], layers: {}, attributes: [], attributeRows: [] };
  if (!Array.isArray(mapDoc.tiles.attributes)) mapDoc.tiles.attributes = [];
  if (!Array.isArray(mapDoc.tiles.attributeRows)) {
    mapDoc.tiles.attributeRows = Array.from({ length: h }, () => Array(w).fill('0').join(','));
  }
  return mapDoc.tiles.attributeRows.map((row) => String(row).split(',').map((v) => Number(v || 0)));
}

function writeAttrGrid(mapDoc, grid) {
  mapDoc.tiles.attributeRows = grid.map((row) => row.join(','));
}

function ensureAttrIndex(mapDoc, attrObj) {
  const attrs = mapDoc.tiles.attributes;
  const sig = JSON.stringify(attrObj);
  for (let i = 0; i < attrs.length; i++) {
    if (JSON.stringify(attrs[i]) === sig) return i + 1;
  }
  attrs.push(attrObj);
  return attrs.length;
}

function touchBounds(bounds, x, y) {
  bounds.minX = Math.min(bounds.minX, x);
  bounds.minY = Math.min(bounds.minY, y);
  bounds.maxX = Math.max(bounds.maxX, x);
  bounds.maxY = Math.max(bounds.maxY, y);
}

/**
 * Applies an ordered list of non-destructive spatial ops to a map JSON file.
 * Returns { ok, mapId, modifiedTiles, boundingBox, targetMapsModified }.
 */
export function patchMapFile(mapPath, ops, { outPath = null, dryRun = false } = {}) {
  const absMap = path.resolve(mapPath);
  const mapDoc = JSON.parse(fs.readFileSync(absMap, 'utf8'));
  const w = Number(mapDoc.width || 0);
  const h = Number(mapDoc.height || 0);
  if (w <= 0 || h <= 0) throw new Error(`Invalid map dimensions in ${absMap}`);

  let modifiedTiles = 0;
  const bounds = { minX: w, minY: h, maxX: -1, maxY: -1 };
  const targetMapsModified = [];

  for (const op of ops) {
    const kind = op.op || op.type;
    switch (kind) {
      case 'paint_region': {
        const layer = op.layer || 'GROUND';
        const grid = ensureLayerGrid(mapDoc, layer, w, h);
        const palIdx = ensurePaletteIndex(mapDoc, Number(op.tilesetId), Number(op.srcX ?? 0), Number(op.srcY ?? 0));
        const x0 = Math.max(0, Number(op.x));
        const y0 = Math.max(0, Number(op.y));
        const x1 = Math.min(w, x0 + Number(op.w ?? 1));
        const y1 = Math.min(h, y0 + Number(op.h ?? 1));
        for (let y = y0; y < y1; y++) {
          for (let x = x0; x < x1; x++) {
            if (grid[y][x] !== palIdx) { grid[y][x] = palIdx; modifiedTiles++; touchBounds(bounds, x, y); }
          }
        }
        writeLayerGrid(mapDoc, layer, grid);
        break;
      }
      case 'carve_path': {
        const layer = op.layer || 'GROUND';
        const grid = ensureLayerGrid(mapDoc, layer, w, h);
        const attrGrid = op.clearCollision !== false ? ensureAttrGrid(mapDoc, w, h) : null;
        const palIdx = ensurePaletteIndex(mapDoc, Number(op.tilesetId), Number(op.srcX ?? 0), Number(op.srcY ?? 0));
        const half = Math.floor(Math.max(1, Number(op.width ?? 1)) / 2);
        const pts = op.points || [];
        const stamp = (cx, cy) => {
          for (let dy = -half; dy <= half; dy++) {
            for (let dx = -half; dx <= half; dx++) {
              const x = cx + dx; const y = cy + dy;
              if (x < 0 || y < 0 || x >= w || y >= h) continue;
              if (grid[y][x] !== palIdx) { grid[y][x] = palIdx; modifiedTiles++; touchBounds(bounds, x, y); }
              if (attrGrid && attrGrid[y][x] > 0 && mapDoc.tiles.attributes[attrGrid[y][x] - 1]?._type === 'blocked') {
                attrGrid[y][x] = 0;
              }
            }
          }
        };
        for (let i = 0; i < pts.length - 1; i++) {
          let [x0, y0] = pts[i];
          const [x1, y1] = pts[i + 1];
          stamp(x0, y0);
          while (x0 !== x1 || y0 !== y1) {
            if (x0 !== x1) x0 += Math.sign(x1 - x0);
            else if (y0 !== y1) y0 += Math.sign(y1 - y0);
            stamp(x0, y0);
          }
        }
        if (pts.length === 1) stamp(pts[0][0], pts[0][1]);
        writeLayerGrid(mapDoc, layer, grid);
        if (attrGrid) writeAttrGrid(mapDoc, attrGrid);
        break;
      }
      case 'place_prop': {
        const layer = op.layer || 'MASK';
        const grid = ensureLayerGrid(mapDoc, layer, w, h);
        const attrGrid = op.blockBase !== false ? ensureAttrGrid(mapDoc, w, h) : null;
        const blockedIdx = attrGrid ? ensureAttrIndex(mapDoc, { _type: 'blocked' }) : 0;
        const fw = Math.max(1, Number(op.footprintW ?? 1));
        const fh = Math.max(1, Number(op.footprintH ?? 1));
        for (let dy = 0; dy < fh; dy++) {
          for (let dx = 0; dx < fw; dx++) {
            const x = Number(op.x) + dx;
            const y = Number(op.y) + dy;
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            const palIdx = ensurePaletteIndex(mapDoc, Number(op.tilesetId), Number(op.srcX ?? 0) + dx, Number(op.srcY ?? 0) + dy);
            if (grid[y][x] !== palIdx) { grid[y][x] = palIdx; modifiedTiles++; touchBounds(bounds, x, y); }
            if (attrGrid && dy === fh - 1) attrGrid[y][x] = blockedIdx;
          }
        }
        writeLayerGrid(mapDoc, layer, grid);
        if (attrGrid) writeAttrGrid(mapDoc, attrGrid);
        break;
      }
      case 'clear_rect': {
        const layers = Array.isArray(op.layers) ? op.layers : Object.keys(mapDoc.tiles?.layers || {});
        const x0 = Math.max(0, Number(op.x));
        const y0 = Math.max(0, Number(op.y));
        const x1 = Math.min(w, x0 + Number(op.w ?? 1));
        const y1 = Math.min(h, y0 + Number(op.h ?? 1));
        for (const layer of layers) {
          if (!mapDoc.tiles?.layers?.[layer]) continue;
          const grid = ensureLayerGrid(mapDoc, layer, w, h);
          for (let y = y0; y < y1; y++) {
            for (let x = x0; x < x1; x++) {
              if (grid[y][x] !== 0) { grid[y][x] = 0; modifiedTiles++; touchBounds(bounds, x, y); }
            }
          }
          writeLayerGrid(mapDoc, layer, grid);
        }
        break;
      }
      case 'place_npc': {
        if (!Array.isArray(mapDoc.npcSpawns)) mapDoc.npcSpawns = [];
        const nextSlot = mapDoc.npcSpawns.reduce((m, s) => Math.max(m, Number(s.slotIndex ?? -1)), -1) + 1;
        mapDoc.npcSpawns.push({
          slotIndex: nextSlot,
          npcId: Number(op.npcId),
          spawnX: Number(op.x),
          spawnY: Number(op.y),
          respawnTicks: Number(op.respawnTicks ?? 60),
        });
        modifiedTiles++;
        touchBounds(bounds, Number(op.x), Number(op.y));
        break;
      }
      case 'link_warp_pair': {
        const absTarget = path.resolve(path.dirname(absMap), op.targetMapPath);
        const targetDoc = JSON.parse(fs.readFileSync(absTarget, 'utf8'));
        const attrGrid = ensureAttrGrid(mapDoc, w, h);
        const warpIdx = ensureAttrIndex(mapDoc, {
          _type: 'warp',
          targetMapId: Number(targetDoc.id),
          targetX: Number(op.toX),
          targetY: Number(op.toY),
        });
        if (op.fromY >= 0 && op.fromY < h && op.fromX >= 0 && op.fromX < w) {
          attrGrid[op.fromY][op.fromX] = warpIdx;
          modifiedTiles++;
          touchBounds(bounds, op.fromX, op.fromY);
        }
        writeAttrGrid(mapDoc, attrGrid);
        if (!op.oneWay) {
          const tw = Number(targetDoc.width || 0);
          const th = Number(targetDoc.height || 0);
          const tGrid = ensureAttrGrid(targetDoc, tw, th);
          const backIdx = ensureAttrIndex(targetDoc, {
            _type: 'warp',
            targetMapId: Number(mapDoc.id),
            targetX: Number(op.fromX),
            targetY: Number(op.fromY),
          });
          if (op.toY >= 0 && op.toY < th && op.toX >= 0 && op.toX < tw) {
            tGrid[op.toY][op.toX] = backIdx;
          }
          writeAttrGrid(targetDoc, tGrid);
          if (!dryRun) fs.writeFileSync(absTarget, JSON.stringify(targetDoc, null, 4));
          targetMapsModified.push(absTarget);
        }
        break;
      }
      default:
        throw new Error(`Unknown patch-map op: ${kind}`);
    }
  }

  const dest = outPath ? path.resolve(outPath) : absMap;
  if (!dryRun) fs.writeFileSync(dest, JSON.stringify(mapDoc, null, 4));
  return {
    ok: true,
    mapId: mapDoc.id,
    outPath: dest,
    modifiedTiles,
    boundingBox: bounds.maxX >= 0 ? bounds : null,
    targetMapsModified,
  };
}
