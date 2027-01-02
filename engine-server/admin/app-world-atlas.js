'use strict';
// ----- World Atlas (map neighbor/warp graph) & Browser 2D Map Painter

const ATLAS_LAYERS = ['GROUND', 'MASK_1', 'MASK_2', 'FRINGE_1', 'FRINGE_2'];

function normalizeMapToCells(doc) {
  const w = Math.max(1, Number(doc.width || 20));
  const h = Math.max(1, Number(doc.height || 20));
  const total = w * h;
  if (Array.isArray(doc.cells) && doc.cells.length === total) {
    return doc.cells.map((c) => (c && typeof c === 'object' ? JSON.parse(JSON.stringify(c)) : {}));
  }
  const cells = Array.from({ length: total }, () => ({}));
  const tiles = doc.tiles;
  if (tiles && typeof tiles === 'object') {
    const palette = Array.isArray(tiles.palette) ? tiles.palette : [];
    const attrs = Array.isArray(tiles.attributes) ? tiles.attributes : [];
    const layerData = tiles.layers || {};
    for (const lk of ATLAS_LAYERS) {
      const rows = layerData[lk];
      if (!Array.isArray(rows)) continue;
      for (let y = 0; y < Math.min(h, rows.length); y++) {
        const cols = String(rows[y]).split(',');
        for (let x = 0; x < Math.min(w, cols.length); x++) {
          const pIdx = Number(cols[x] || 0);
          if (pIdx <= 0 || pIdx > palette.length) continue;
          const cell = cells[y * w + x];
          cell.layers = cell.layers || {};
          cell.layers[lk] = { ...palette[pIdx - 1] };
        }
      }
    }
    const attrRows = tiles.attributeRows;
    if (Array.isArray(attrRows)) {
      for (let y = 0; y < Math.min(h, attrRows.length); y++) {
        const cols = String(attrRows[y]).split(',');
        for (let x = 0; x < Math.min(w, cols.length); x++) {
          const aIdx = Number(cols[x] || 0);
          if (aIdx <= 0 || aIdx > attrs.length) continue;
          cells[y * w + x].attribute = JSON.parse(JSON.stringify(attrs[aIdx - 1]));
        }
      }
    }
  }
  return cells;
}

async function atlasView() {
  state.editing = true;
  let subMode = 'atlas';
  let maps = await api('/api/content?collection=maps&full=true').catch(() => []);
  if (!Array.isArray(maps)) maps = [];
  let selectedMapId = maps[0]?.id || 0;

  // Painter state
  let paintDoc = null;
  let paintCells = [];
  let undoStack = [];
  let redoStack = [];
  let activeLayer = 'GROUND';
  let activeTool = 'paint';
  let tilesetId = 1;
  let srcX = 0;
  let srcY = 0;
  let tsImage = null;
  let warpTargetMap = 1;
  let warpTargetX = 5;
  let warpTargetY = 5;
  let isDrawing = false;

  const host = el('div');

  function getPositions() {
    const pos = new Map();
    const cols = Math.max(1, Math.ceil(Math.sqrt(maps.length)));
    maps.forEach((m, i) => {
      const hasWorld = typeof m.worldX === 'number' && typeof m.worldY === 'number';
      pos.set(m.id, {
        x: hasWorld ? m.worldX : (i % cols) * 140 + 40,
        y: hasWorld ? m.worldY : Math.floor(i / cols) * 100 + 40,
      });
    });
    return pos;
  }

  function renderAtlas() {
    const canvas = el('canvas', { class: 'world-canvas', width: '720', height: '420' });
    const sideCard = el('div', { class: 'world-inspector' });
    const positions = getPositions();

    function drawGraph() {
      const ctx = canvas.getContext('2d');
      ctx.clearRect(0, 0, canvas.width, canvas.height);
      ctx.fillStyle = '#0f141e';
      ctx.fillRect(0, 0, canvas.width, canvas.height);
      if (!maps.length) return;
      const xs = [...positions.values()].map((p) => p.x);
      const ys = [...positions.values()].map((p) => p.y);
      const minX = Math.min(...xs), maxX = Math.max(...xs, minX + 120);
      const minY = Math.min(...ys), maxY = Math.max(...ys, minY + 120);
      const toScreen = (p) => ({
        sx: 60 + ((p.x - minX) / (maxX - minX)) * (canvas.width - 160),
        sy: 50 + ((p.y - minY) / (maxY - minY)) * (canvas.height - 120),
      });

      const byId = new Map(maps.map((m) => [m.id, m]));
      // Neighbor links (green)
      ctx.strokeStyle = '#4ade80';
      ctx.lineWidth = 2;
      for (const m of maps) {
        const n = m.neighbors || {};
        const p1 = toScreen(positions.get(m.id));
        for (const tid of [n.northMapId, n.southMapId, n.eastMapId, n.westMapId]) {
          if (!tid || !byId.has(tid)) continue;
          const p2 = toScreen(positions.get(tid));
          ctx.beginPath(); ctx.moveTo(p1.sx + 44, p1.sy + 20); ctx.lineTo(p2.sx + 44, p2.sy + 20); ctx.stroke();
        }
      }
      // Warp links (purple dashed)
      ctx.strokeStyle = '#c084fc';
      ctx.setLineDash([4, 4]);
      for (const m of maps) {
        const p1 = toScreen(positions.get(m.id));
        const attrs = m.tiles?.attributes || [];
        const targets = new Set(attrs.filter((a) => (a?._type || a?.type) === 'warp').map((a) => Number(a.targetMapId || 0)));
        for (const tid of targets) {
          if (!tid || !byId.has(tid) || tid === m.id) continue;
          const p2 = toScreen(positions.get(tid));
          ctx.beginPath(); ctx.moveTo(p1.sx + 44, p1.sy + 20); ctx.lineTo(p2.sx + 44, p2.sy + 20); ctx.stroke();
        }
      }
      ctx.setLineDash([]);

      for (const m of maps) {
        const { sx, sy } = toScreen(positions.get(m.id));
        const sel = m.id === selectedMapId;
        ctx.fillStyle = sel ? '#3b4f73' : '#1e293b';
        ctx.strokeStyle = sel ? '#d8a25e' : '#475569';
        ctx.lineWidth = sel ? 2.5 : 1;
        ctx.fillRect(sx, sy, 92, 42);
        ctx.strokeRect(sx, sy, 92, 42);
        ctx.fillStyle = '#f8fafc';
        ctx.font = '11px system-ui, sans-serif';
        ctx.fillText('#' + m.id + ' ' + String(m.name || '').slice(0, 11), sx + 6, sy + 18);
        ctx.fillStyle = '#94a3b8';
        ctx.fillText((m.width || 0) + 'x' + (m.height || 0), sx + 6, sy + 34);
      }
      canvas._toHit = (mx, my) => {
        for (const m of maps) {
          const { sx, sy } = toScreen(positions.get(m.id));
          if (mx >= sx && mx <= sx + 92 && my >= sy && my <= sy + 42) return m.id;
        }
        return 0;
      };
    }

    function drawSide() {
      const m = maps.find((x) => x.id === selectedMapId);
      if (!m) { sideCard.replaceChildren(el('p', { class: 'muted', text: 'Select a map node.' })); return; }
      const n = m.neighbors || {};
      const makeSel = (val) => el('select', { class: 'workbench-input-sm' },
        el('option', { value: '0', text: '(None)' }),
        ...maps.map((om) => el('option', { value: String(om.id), text: '#' + om.id + ' ' + (om.name || ''), selected: Number(val || 0) === om.id }))
      );
      const nSel = makeSel(n.northMapId), sSel = makeSel(n.southMapId), eSel = makeSel(n.eastMapId), wSel = makeSel(n.westMapId);
      const saveNeighbors = el('button', {
        class: 'small primary', text: 'Save Neighbors',
        onclick: async () => {
          const next = { ...m, neighbors: { northMapId: Number(nSel.value), southMapId: Number(sSel.value), eastMapId: Number(eSel.value), westMapId: Number(wSel.value) } };
          try {
            const res = await api('/api/content/maps/' + m.id, 'PUT', next);
            Object.assign(m, next);
            drawGraph();
            banner(res.message || 'Neighbors saved.', 'ok');
          } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
        },
      });
      sideCard.replaceChildren(
        el('div', { class: 'card' },
          el('h3', { text: '#' + m.id + ' ' + (m.name || '') }),
          el('p', { class: 'muted', text: (m.width || 0) + 'x' + (m.height || 0) + ' · ' + (m.moral || 'SAFE_ZONE') }),
          el('div', { class: 'actions workbench-mb' },
            el('button', { class: 'small primary', text: 'Open in 2D Painter', onclick: () => openPainterFor(m.id) }),
            el('button', { class: 'small', text: 'Edit in Studio', onclick: () => { state.studioJump = { collection: 'maps', id: m.id }; show('studio'); } })
          ),
          el('div', { class: 'studio-form-group' },
            el('div', { class: 'studio-field' }, el('label', { text: 'North' }), nSel),
            el('div', { class: 'studio-field' }, el('label', { text: 'South' }), sSel),
            el('div', { class: 'studio-field' }, el('label', { text: 'East' }), eSel),
            el('div', { class: 'studio-field' }, el('label', { text: 'West' }), wSel)
          ),
          el('div', { class: 'actions' }, saveNeighbors)
        )
      );
    }

    canvas.addEventListener('click', (ev) => {
      const r = canvas.getBoundingClientRect();
      const hit = canvas._toHit?.((ev.clientX - r.left) * (canvas.width / r.width), (ev.clientY - r.top) * (canvas.height / r.height));
      if (hit) { selectedMapId = hit; drawGraph(); drawSide(); }
    });

    drawGraph();
    drawSide();
    host.replaceChildren(
      el('div', { class: 'card' },
        el('div', { class: 'actions workbench-mb' },
          el('h2', { text: 'World Atlas & Seamless Links' }),
          el('button', { class: 'small', text: '2D Map Painter', onclick: () => openPainterFor(selectedMapId) })
        ),
        el('div', { class: 'world-layout' },
          el('div', {}, canvas, el('p', { class: 'legend', text: 'Green = Neighbor seam · Purple dashed = Warp link' })),
          sideCard
        )
      )
    );
  }

  async function loadTilesetPng(id) {
    tsImage = null;
    try {
      const url = await fetchAssetBlobUrl('tilesets/' + id + '.png');
      const img = new Image();
      img.onload = () => { tsImage = img; renderPainter(); };
      img.src = url;
    } catch { /* fallback solid tiles */ }
  }

  function openPainterFor(id) {
    const found = maps.find((m) => m.id === id) || maps[0];
    if (!found) return;
    selectedMapId = found.id;
    paintDoc = JSON.parse(JSON.stringify(found));
    paintCells = normalizeMapToCells(paintDoc);
    undoStack = []; redoStack = [];
    subMode = 'painter';
    loadTilesetPng(tilesetId);
    renderPainter();
  }

  function renderPainter() {
    if (!paintDoc) { renderAtlas(); return; }
    const w = Math.max(1, Number(paintDoc.width || 20));
    const h = Math.max(1, Number(paintDoc.height || 20));
    const cellPx = Math.max(14, Math.min(32, Math.floor(640 / w)));
    const mapCanvas = el('canvas', { class: 'world-canvas', width: String(w * cellPx), height: String(h * cellPx) });
    const palCanvas = el('canvas', { class: 'world-canvas', width: '256', height: '256' });

    function drawMap() {
      const ctx = mapCanvas.getContext('2d');
      ctx.clearRect(0, 0, mapCanvas.width, mapCanvas.height);
      const ts = Number(paintDoc.tileSize || 32);
      for (let y = 0; y < h; y++) {
        for (let x = 0; x < w; x++) {
          const cell = paintCells[y * w + x] || {};
          ctx.fillStyle = (x + y) % 2 === 0 ? '#111827' : '#0f172a';
          ctx.fillRect(x * cellPx, y * cellPx, cellPx, cellPx);
          const layers = cell.layers || {};
          for (const lk of ATLAS_LAYERS) {
            const tile = layers[lk];
            if (!tile) continue;
            if (tsImage && Number(tile.tilesetId) === tilesetId) {
              ctx.drawImage(tsImage, (tile.srcTileX || 0) * ts, (tile.srcTileY || 0) * ts, ts, ts, x * cellPx, y * cellPx, cellPx, cellPx);
            } else {
              ctx.fillStyle = lk === 'GROUND' ? '#2e6f40' : '#4b83a6';
              ctx.fillRect(x * cellPx + 1, y * cellPx + 1, cellPx - 2, cellPx - 2);
            }
          }
          const attr = cell.attribute;
          const at = attr?._type || attr?.type;
          if (at === 'blocked') {
            ctx.fillStyle = 'rgba(239,68,68,0.42)';
            ctx.fillRect(x * cellPx, y * cellPx, cellPx, cellPx);
          } else if (at === 'warp') {
            ctx.fillStyle = 'rgba(192,132,252,0.58)';
            ctx.fillRect(x * cellPx + 3, y * cellPx + 3, cellPx - 6, cellPx - 6);
          }
        }
      }
    }

    function drawPalette() {
      const ctx = palCanvas.getContext('2d');
      ctx.clearRect(0, 0, palCanvas.width, palCanvas.height);
      ctx.fillStyle = '#0f172a';
      ctx.fillRect(0, 0, palCanvas.width, palCanvas.height);
      if (tsImage) ctx.drawImage(tsImage, 0, 0, palCanvas.width, palCanvas.height);
      else {
        ctx.fillStyle = '#94a3b8';
        ctx.font = '12px system-ui, sans-serif';
        ctx.fillText('No tilesets/' + tilesetId + '.png', 16, 32);
      }
      const step = 32;
      ctx.strokeStyle = '#fbbf24';
      ctx.lineWidth = 2;
      ctx.strokeRect(srcX * step, srcY * step, step, step);
    }

    function applyAt(ev) {
      const r = mapCanvas.getBoundingClientRect();
      const tx = Math.floor(((ev.clientX - r.left) * (mapCanvas.width / r.width)) / cellPx);
      const ty = Math.floor(((ev.clientY - r.top) * (mapCanvas.height / r.height)) / cellPx);
      if (tx < 0 || ty < 0 || tx >= w || ty >= h) return;
      const cell = paintCells[ty * w + tx];
      if (activeTool === 'paint') {
        cell.layers = cell.layers || {};
        cell.layers[activeLayer] = { tilesetId, srcTileX: srcX, srcTileY: srcY };
      } else if (activeTool === 'erase') {
        if (cell.layers) delete cell.layers[activeLayer];
        if (activeLayer === 'GROUND') delete cell.attribute;
      } else if (activeTool === 'block') {
        cell.attribute = (cell.attribute?._type === 'blocked') ? undefined : { _type: 'blocked' };
      } else if (activeTool === 'warp') {
        cell.attribute = { _type: 'warp', targetMapId: warpTargetMap, targetX: warpTargetX, targetY: warpTargetY };
      }
      drawMap();
    }

    mapCanvas.addEventListener('mousedown', (ev) => {
      undoStack.push(JSON.stringify(paintCells));
      if (undoStack.length > 40) undoStack.shift();
      redoStack = [];
      isDrawing = true;
      applyAt(ev);
    });
    mapCanvas.addEventListener('mousemove', (ev) => { if (isDrawing) applyAt(ev); });
    window.addEventListener('mouseup', () => { isDrawing = false; });

    palCanvas.addEventListener('click', (ev) => {
      const r = palCanvas.getBoundingClientRect();
      srcX = Math.max(0, Math.floor(((ev.clientX - r.left) * (palCanvas.width / r.width)) / 32));
      srcY = Math.max(0, Math.floor(((ev.clientY - r.top) * (palCanvas.height / r.height)) / 32));
      drawPalette();
    });

    const mapSel = el('select', { class: 'workbench-input-sm', onchange: () => openPainterFor(Number(mapSel.value)) },
      maps.map((m) => el('option', { value: String(m.id), text: '#' + m.id + ' ' + (m.name || ''), selected: m.id === paintDoc.id }))
    );
    const layerSel = el('select', { class: 'workbench-input-sm', onchange: () => { activeLayer = layerSel.value; } },
      ATLAS_LAYERS.map((l) => el('option', { value: l, text: l, selected: l === activeLayer }))
    );
    const tsInp = el('input', { type: 'number', class: 'workbench-input-sm', min: '1', value: String(tilesetId), onchange: () => { tilesetId = Math.max(1, Number(tsInp.value) || 1); loadTilesetPng(tilesetId); } });
    const toolBtns = ['paint', 'erase', 'block', 'warp'].map((t) => el('button', {
      class: 'small' + (activeTool === t ? ' primary' : ''), text: t.toUpperCase(),
      onclick: () => { activeTool = t; renderPainter(); },
    }));

    const saveBtn = el('button', {
      class: 'small primary', text: 'Save Map (Hot-Reload)',
      onclick: async () => {
        const outDoc = { ...paintDoc, cells: paintCells };
        delete outDoc.tiles;
        try {
          const res = await api('/api/content/maps/' + paintDoc.id, 'PUT', outDoc);
          const idx = maps.findIndex((m) => m.id === paintDoc.id);
          if (idx >= 0) maps[idx] = outDoc;
          banner(res.message || 'Map saved.', 'ok');
        } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
      },
    });

    drawMap();
    drawPalette();
    host.replaceChildren(
      el('div', { class: 'card' },
        el('div', { class: 'actions workbench-mb' },
          el('h2', { text: '2D Browser Map Painter' }),
          el('button', { class: 'small', text: 'Back to Atlas', onclick: () => { subMode = 'atlas'; renderAtlas(); } }),
          mapSel, layerSel, ...toolBtns,
          el('button', { class: 'small', text: 'Undo', disabled: !undoStack.length, onclick: () => { redoStack.push(JSON.stringify(paintCells)); paintCells = JSON.parse(undoStack.pop()); renderPainter(); } }),
          el('button', { class: 'small', text: 'Redo', disabled: !redoStack.length, onclick: () => { undoStack.push(JSON.stringify(paintCells)); paintCells = JSON.parse(redoStack.pop()); renderPainter(); } }),
          saveBtn
        ),
        el('div', { class: 'world-layout' },
          mapCanvas,
          el('div', {},
            el('div', { class: 'actions workbench-mb' }, el('span', { class: 'muted', text: 'Tileset #' }), tsInp, el('code', { text: '(' + srcX + ',' + srcY + ')' })),
            palCanvas,
            activeTool === 'warp' ? el('div', { class: 'actions workbench-mb' },
              el('input', { type: 'number', class: 'workbench-input-sm', placeholder: 'Map', value: String(warpTargetMap), onchange: (e) => { warpTargetMap = Number(e.target.value) || 1; } }),
              el('input', { type: 'number', class: 'workbench-input-sm', placeholder: 'X', value: String(warpTargetX), onchange: (e) => { warpTargetX = Number(e.target.value) || 0; } }),
              el('input', { type: 'number', class: 'workbench-input-sm', placeholder: 'Y', value: String(warpTargetY), onchange: (e) => { warpTargetY = Number(e.target.value) || 0; } })
            ) : null
          )
        )
      )
    );
  }

  render(host);
  if (subMode === 'painter') renderPainter(); else renderAtlas();
}
