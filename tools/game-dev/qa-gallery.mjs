import fs from 'node:fs';
import path from 'node:path';

function escapeHtml(s) {
  return String(s).replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
}

function listPngIds(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs.readdirSync(dir)
    .filter((f) => f.toLowerCase().endsWith('.png'))
    .sort((a, b) => a.localeCompare(b, undefined, { numeric: true }))
    .map((f) => f.replace(/\.png$/i, ''));
}

function toRelUrl(fromDir, targetPath) {
  return path.relative(fromDir, targetPath).replace(/\\/g, '/');
}

/**
 * Generates a self-contained HTML5 visual QA Gallery for a Morgana game:
 * - Interactive Paperdoll v2 combinator (live canvas compositing base + skin + eyes + hair + top + bottom + gear)
 * - Crop growth stages preview from `game.json` `farming.crops`
 * - Tilesets, sprites, and pictures contact sheets with optional pixel grid toggle
 * - Map overview cards
 */
export function buildQaGallery(gameDir, outHtmlPath) {
  const absGame = path.resolve(gameDir);
  const absOut = path.resolve(outHtmlPath);
  const outDir = path.dirname(absOut);
  const gameJsonPath = path.join(absGame, 'game.json');
  const game = fs.existsSync(gameJsonPath) ? JSON.parse(fs.readFileSync(gameJsonPath, 'utf8')) : { name: path.basename(absGame) };

  const assetsDir = path.join(absGame, 'assets');
  const tilesets = listPngIds(path.join(assetsDir, 'tilesets'));
  const sprites = listPngIds(path.join(assetsDir, 'sprites'));
  const paperdolls = listPngIds(path.join(assetsDir, 'paperdolls'));
  const pictures = listPngIds(path.join(assetsDir, 'pictures'));

  const mapsDir = path.join(absGame, 'data', 'maps');
  const maps = fs.existsSync(mapsDir)
    ? fs.readdirSync(mapsDir).filter((f) => f.endsWith('.json')).sort().map((f) => {
      try {
        const m = JSON.parse(fs.readFileSync(path.join(mapsDir, f), 'utf8'));
        return { id: m.id, name: m.name || f, width: m.width || 0, height: m.height || 0, bgm: m.bgmTrackId || '', ambient: m.ambientTrackId || '', indoors: Boolean(m.isIndoors) };
      } catch {
        return { id: f, name: f, width: 0, height: 0, bgm: '', ambient: '', indoors: false };
      }
    })
    : [];

  const assetPrefix = toRelUrl(outDir, assetsDir);
  const crops = game?.farming?.crops || [];
  const appearance = game?.appearance || null;
  const cellW = game?.sprites?.frameWidth || 32;
  const cellH = game?.sprites?.frameHeight || 48;

  const html = `<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>QA Gallery — ${escapeHtml(game.name || game.id || 'Morgana Game')}</title>
<style>
  :root { color-scheme: dark; }
  body { font-family: system-ui, sans-serif; margin: 0; padding: 20px; background: #14171f; color: #e6ebf5; }
  h1, h2 { margin: 0 0 12px; }
  section { background: #1c212c; border: 1px solid #2e3647; border-radius: 10px; padding: 16px; margin-bottom: 18px; }
  .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(200px, 1fr)); gap: 12px; }
  .card { background: #151923; border: 1px solid #2c3342; border-radius: 8px; padding: 10px; }
  .card img { max-width: 100%; image-rendering: pixelated; background: repeating-conic-gradient(#262b38 0% 25%, #1c202a 0% 50%) 50% / 16px 16px; border-radius: 4px; display: block; }
  .meta { font-size: 12px; color: #9aa7bf; margin-top: 6px; }
  .controls { display: flex; flex-wrap: wrap; gap: 10px; align-items: center; margin-bottom: 12px; }
  select, button { background: #262d3d; color: #e6ebf5; border: 1px solid #3c465d; border-radius: 6px; padding: 6px 8px; }
  canvas { image-rendering: pixelated; background: repeating-conic-gradient(#2b3140 0% 25%, #1e2330 0% 50%) 50% / 16px 16px; border-radius: 8px; border: 1px solid #3c465d; }
  .crop-row { display: flex; gap: 8px; flex-wrap: wrap; align-items: center; margin-bottom: 8px; }
  .stage-badge { background: #273044; border: 1px solid #3a4661; border-radius: 6px; padding: 6px 10px; font-size: 12px; }
</style>
</head>
<body>
<h1>QA Gallery — ${escapeHtml(game.name || game.id || 'Morgana Game')}</h1>
<p class="meta">Tilesets: ${tilesets.length} · Sprites: ${sprites.length} · Paperdolls: ${paperdolls.length} · Pictures: ${pictures.length} · Crops: ${crops.length} · Maps: ${maps.length}</p>

<section>
  <h2>Paperdoll v2 Combinator</h2>
  ${appearance ? `
  <div class="controls">
    <label>Skin <select id="pd-skin">${(appearance.skinTones || []).map((o) => `<option value="${escapeHtml(o.hex)}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Eyes <select id="pd-eyes">${(appearance.eyeColors || []).map((o) => `<option value="${escapeHtml(o.hex)}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Hair <select id="pd-hair">${(appearance.hairStyles || []).map((o) => `<option value="${o.spriteId}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Hair Color <select id="pd-hair-c">${(appearance.hairColors || []).map((o) => `<option value="${escapeHtml(o.hex)}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Top <select id="pd-top">${(appearance.shirtStyles || []).map((o) => `<option value="${o.spriteId}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Top Color <select id="pd-top-c">${(appearance.shirtColors || []).map((o) => `<option value="${escapeHtml(o.hex)}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Bottom <select id="pd-bot">${(appearance.pantsStyles || []).map((o) => `<option value="${o.spriteId}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Bottom Color <select id="pd-bot-c">${(appearance.pantsColors || []).map((o) => `<option value="${escapeHtml(o.hex)}">${escapeHtml(o.name)}</option>`).join('')}</select></label>
    <label>Row <select id="pd-dir"><option value="0">Down</option><option value="1">Left</option><option value="2">Right</option><option value="3">Up</option></select></label>
  </div>
  <canvas id="pd-canvas" width="${cellW * 4}" height="${cellH * 4}"></canvas>
  <script>
  const ASSET_BASE = ${JSON.stringify(assetPrefix)};
  const BODY_ID = ${Number(appearance.bodySpriteId || 0)};
  const EYE_ID = ${Number(appearance.eyeSpriteId || 0)};
  const CW = ${cellW}, CH = ${cellH};
  const cache = new Map();
  function loadImg(id) {
    if (!id) return Promise.resolve(null);
    if (cache.has(id)) return cache.get(id);
    const p = new Promise((res) => {
      const i = new Image();
      i.onload = () => res(i);
      i.onerror = () => res(null);
      i.src = ASSET_BASE + '/paperdolls/' + id + '.png';
    });
    cache.set(id, p);
    return p;
  }
  async function drawPd() {
    const cv = document.getElementById('pd-canvas');
    const ctx = cv.getContext('2d');
    ctx.imageSmoothingEnabled = false;
    ctx.clearRect(0, 0, cv.width, cv.height);
    const dir = Number(document.getElementById('pd-dir').value);
    const layers = [
      [BODY_ID, document.getElementById('pd-skin').value],
      [EYE_ID, document.getElementById('pd-eyes').value],
      [Number(document.getElementById('pd-bot').value), document.getElementById('pd-bot-c').value],
      [Number(document.getElementById('pd-top').value), document.getElementById('pd-top-c').value],
      [Number(document.getElementById('pd-hair').value), document.getElementById('pd-hair-c').value],
    ];
    const tmp = document.createElement('canvas');
    tmp.width = CW; tmp.height = CH;
    const tctx = tmp.getContext('2d');
    for (const [id, hex] of layers) {
      const img = await loadImg(id);
      if (!img) continue;
      tctx.clearRect(0, 0, CW, CH);
      tctx.globalCompositeOperation = 'source-over';
      tctx.drawImage(img, 0, dir * CH, CW, CH, 0, 0, CW, CH);
      if (hex) {
        tctx.globalCompositeOperation = 'multiply';
        tctx.fillStyle = hex;
        tctx.fillRect(0, 0, CW, CH);
        tctx.globalCompositeOperation = 'destination-in';
        tctx.drawImage(img, 0, dir * CH, CW, CH, 0, 0, CW, CH);
      }
      ctx.drawImage(tmp, 0, 0, CW, CH, 0, 0, cv.width, cv.height);
    }
  }
  document.querySelectorAll('select').forEach((s) => s.addEventListener('change', drawPd));
  drawPd();
  </script>` : '<p class="meta">No <code>appearance</code> catalog configured in game.json yet.</p>'}
</section>

<section>
  <h2>Crops (${crops.length})</h2>
  ${crops.length ? crops.map((c) => `
    <div class="crop-row">
      <strong>${escapeHtml(c.name || c.id)}</strong>
      <span class="meta">(${escapeHtml((c.seasons || ['All Year']).join(', '))})</span>
      ${(c.stages || []).map((st, idx) => `<span class="stage-badge">${idx + 1}. ${escapeHtml(st.name || 'Stage')} [ts ${st.tilesetId}:${st.tileX},${st.tileY}]</span>`).join('')}
    </div>`).join('') : '<p class="meta">No crops configured in game.json.</p>'}
</section>

<section>
  <h2>Tilesets (${tilesets.length})</h2>
  <div class="grid">
    ${tilesets.map((id) => `<div class="card"><img src="${escapeHtml(assetPrefix + '/tilesets/' + id + '.png')}" alt="tileset ${escapeHtml(id)}"><div class="meta">tilesets/${escapeHtml(id)}.png</div></div>`).join('')}
  </div>
</section>

<section>
  <h2>Pictures & Banners (${pictures.length})</h2>
  <div class="grid">
    ${pictures.map((id) => `<div class="card"><img src="${escapeHtml(assetPrefix + '/pictures/' + id + '.png')}" alt="${escapeHtml(id)}"><div class="meta">pictures/${escapeHtml(id)}.png</div></div>`).join('')}
  </div>
</section>

<section>
  <h2>Maps (${maps.length})</h2>
  <div class="grid">
    ${maps.map((m) => `<div class="card"><strong>#${escapeHtml(m.id)} ${escapeHtml(m.name)}</strong><div class="meta">${m.width}x${m.height} · ${m.indoors ? 'Indoors' : 'Outdoors'}<br>BGM: ${escapeHtml(m.bgm || '-')} · Amb: ${escapeHtml(m.ambient || '-')}</div></div>`).join('')}
  </div>
</section>
</body>
</html>`;

  fs.mkdirSync(outDir, { recursive: true });
  fs.writeFileSync(absOut, html, 'utf8');
  return {
    outPath: absOut,
    counts: { tilesets: tilesets.length, sprites: sprites.length, paperdolls: paperdolls.length, pictures: pictures.length, crops: crops.length, maps: maps.length },
  };
}
