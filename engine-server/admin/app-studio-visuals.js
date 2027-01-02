'use strict';
// ----- Authenticated Assets Gallery/Uploader, Interactive HUD Designer, Formula Curve Plotter & Switch/Var Registry

const ASSET_BLOB_CACHE = new Map();
const HUD_BUILTIN_PIECES = [
  'status', 'menu_dock', 'corner_buttons', 'menu_button', 'hotbar', 'action_ring',
  'minimap', 'chat', 'quest_tracker', 'party_frames', 'dungeon_hud', 'gm_bar',
  'toasts', 'tips', 'low_hp_warning', 'movement_stick',
];
const HUD_ANCHORS = [
  'top_left', 'top', 'top_right',
  'left', 'center', 'right',
  'bottom_left', 'bottom', 'bottom_right',
  'unit_frame',
];
const HUD_SOURCE_PRESETS = ['vital:hp', 'vital:mp', 'vital:sp', 'level', 'clock', 'var:score', 'item:1'];
const HUD_ACTION_PRESETS = ['open:inventory', 'open:quests', 'open:crafting', 'open:chat', 'open:menu', 'command:/reload', 'common_event:1'];

async function fetchAssetBlobUrl(relPath) {
  if (ASSET_BLOB_CACHE.has(relPath)) return ASSET_BLOB_CACHE.get(relPath);
  const res = await fetch('/api/assets/' + relPath.split('/').map(encodeURIComponent).join('/'), {
    headers: { Authorization: 'Bearer ' + state.token },
    cache: 'no-store',
  });
  if (!res.ok) throw new Error('Failed to load ' + relPath);
  const url = URL.createObjectURL(await res.blob());
  ASSET_BLOB_CACHE.set(relPath, url);
  return url;
}

function formatBytes(n) {
  const num = Number(n || 0);
  if (num < 1024) return num + ' B';
  if (num < 1024 * 1024) return (num / 1024).toFixed(1) + ' KB';
  return (num / (1024 * 1024)).toFixed(2) + ' MB';
}

// ----- Assets tab

async function assetsView() {
  state.editing = true;
  const data = await api('/api/assets');
  const allAssets = Array.isArray(data.assets) ? data.assets : [];
  const errors = Array.isArray(data.errors) ? data.errors : [];
  let kindFilter = 'ALL';
  let pendingB64 = '';
  let pendingPreviewUrl = '';

  const kindSel = el('select', { class: 'workbench-input-sm' },
    ['ICON', 'SPRITE', 'TILESET', 'PAPERDOLL', 'PROJECTILE', 'ANIMATION'].map((k) => el('option', { value: k, text: k }))
  );
  const idInp = el('input', { type: 'number', class: 'workbench-input-sm', min: '1', value: '1', placeholder: 'Asset ID' });
  const previewImg = el('img', { class: 'asset-thumb', alt: 'Preview', hidden: true });
  const fileInp = el('input', { type: 'file', accept: 'image/png' });
  fileInp.addEventListener('change', () => {
    const f = fileInp.files?.[0];
    if (!f) { pendingB64 = ''; previewImg.hidden = true; return; }
    if (pendingPreviewUrl) URL.revokeObjectURL(pendingPreviewUrl);
    pendingPreviewUrl = URL.createObjectURL(f);
    previewImg.src = pendingPreviewUrl;
    previewImg.hidden = false;
    const reader = new FileReader();
    reader.onload = () => {
      const s = String(reader.result || '');
      const comma = s.indexOf(',');
      pendingB64 = comma >= 0 ? s.slice(comma + 1) : s;
    };
    reader.readAsDataURL(f);
  });

  const uploadBtn = el('button', {
    class: 'primary small', text: 'Upload & Hot-Swap',
    onclick: async () => {
      const assetId = parseInt(idInp.value, 10);
      if (!assetId || assetId <= 0) { banner('Enter a positive Asset ID.', 'error'); return; }
      if (!pendingB64) { banner('Choose a PNG file first.', 'error'); return; }
      try {
        const res = await api('/api/assets/upload', 'POST', { kind: kindSel.value, assetId, pngBase64: pendingB64 });
        for (const key of [...ASSET_BLOB_CACHE.keys()]) {
          if (key.endsWith('/' + assetId + '.png')) { URL.revokeObjectURL(ASSET_BLOB_CACHE.get(key)); ASSET_BLOB_CACHE.delete(key); }
        }
        banner(res.message || 'Uploaded.', 'ok');
        await assetsView();
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });

  const galleryGrid = el('div', { class: 'asset-grid' });
  const filterWrap = el('div', { class: 'actions workbench-mb' });

  function renderGallery() {
    const cats = ['ALL', 'ICON', 'SPRITE', 'TILESET', 'PAPERDOLL', 'PROJECTILE', 'ANIMATION', 'MUSIC', 'SOUND'];
    filterWrap.replaceChildren(cats.map((c) => el('button', {
      class: 'small' + (kindFilter === c ? ' primary' : ''),
      text: c,
      onclick: () => { kindFilter = c; renderGallery(); },
    })));
    const shown = kindFilter === 'ALL' ? allAssets : allAssets.filter((a) => a.kind === kindFilter);
    if (!shown.length) {
      galleryGrid.replaceChildren(el('p', { class: 'muted', text: 'No assets found in this category.' }));
      return;
    }
    galleryGrid.replaceChildren(shown.map((a) => {
      const lower = a.path.toLowerCase();
      let mediaHost = el('div', { class: 'asset-placeholder muted', text: a.kind });
      if (lower.endsWith('.png')) {
        const img = el('img', { class: 'asset-thumb', alt: a.path });
        mediaHost = img;
        fetchAssetBlobUrl(a.path).then((u) => { img.src = u; }).catch(() => { img.alt = 'Failed'; });
      } else if (lower.endsWith('.ogg') || lower.endsWith('.wav')) {
        const aud = el('audio', { controls: true, class: 'asset-audio' });
        mediaHost = aud;
        fetchAssetBlobUrl(a.path).then((u) => { aud.src = u; }).catch(() => {});
      }
      return el('div', { class: 'asset-card' },
        mediaHost,
        el('div', { class: 'asset-meta' },
          el('code', { text: a.path }),
          el('span', { class: 'muted', text: a.kind + ' · ' + formatBytes(a.sizeBytes) })
        )
      );
    }));
  }

  const errCard = errors.length
    ? el('div', { class: 'card' },
        el('h3', { class: 'warn-text', text: 'Asset Scan Errors (' + errors.length + ')' }),
        el('ul', {}, errors.map((e) => el('li', { text: e }))))
    : null;

  render(
    errCard,
    el('div', { class: 'card' },
      el('h2', { text: 'Upload PNG Asset (Live Hot-Swap)' }),
      el('div', { class: 'actions' }, kindSel, idInp, fileInp, previewImg, uploadBtn)
    ),
    el('div', { class: 'card' },
      el('h2', { text: 'Game Assets (' + allAssets.length + ')' }),
      filterWrap,
      galleryGrid
    )
  );
  renderGallery();
}

// ----- Interactive Visual HUD Designer (game.json -> hud)

let activeHudViewport = 'desktop';

function renderInteractiveHudDesigner(gj, onChange) {
  const hud = (gj.hud && typeof gj.hud === 'object') ? gj.hud : { hide: [], panels: [], readouts: [], buttons: [] };
  if (!Array.isArray(hud.hide)) hud.hide = [];
  if (!Array.isArray(hud.panels)) hud.panels = [];
  if (!Array.isArray(hud.readouts)) hud.readouts = [];
  if (!Array.isArray(hud.buttons)) hud.buttons = [];
  gj.hud = hud;

  const commit = () => onChange({ ...gj, hud });
  const det = el('details', { class: 'studio-details', open: true },
    el('summary', { text: 'Interactive HUD Designer (' + hud.panels.length + ' panel(s), ' + hud.readouts.length + ' readout(s), ' + hud.buttons.length + ' button(s))' })
  );

  const stage = el('div', { class: 'hud-stage-grid hud-vp-' + activeHudViewport });
  const vpBar = el('div', { class: 'actions workbench-mb' },
    [['desktop', 'Desktop 16:9'], ['deck', 'Deck 16:10'], ['mobile', 'Mobile 9:19']].map(([k, lbl]) =>
      el('button', {
        class: 'small' + (activeHudViewport === k ? ' primary' : ''),
        type: 'button', text: lbl,
        onclick: () => { activeHudViewport = k; drawStage(); },
      })
    )
  );

  const hideSet = new Set(hud.hide);
  const hideGrid = el('details', { class: 'studio-details' },
    el('summary', { text: 'Hide Built-in HUD Pieces (' + hud.hide.length + ' hidden)' }),
    el('div', { class: 'actions' }, HUD_BUILTIN_PIECES.map((piece) => {
      const chk = el('input', {
        type: 'checkbox', checked: hideSet.has(piece),
        onchange: () => {
          if (chk.checked) hideSet.add(piece); else hideSet.delete(piece);
          hud.hide = [...hideSet];
          commit();
        },
      });
      return el('label', { class: 'hud-hide-chip' }, chk, ' ' + piece);
    }))
  );

  function drawStage() {
    stage.className = 'hud-stage-grid hud-vp-' + activeHudViewport;
    const gridCells = ['top_left', 'top', 'top_right', 'left', 'center', 'right', 'bottom_left', 'bottom', 'bottom_right'];
    const makeCell = (anchor) => {
      const panels = hud.panels.filter((p) => (p.anchor || 'top_left') === anchor);
      const cell = el('div', { class: 'hud-anchor-cell' }, el('span', { class: 'hud-anchor-lbl', text: anchor }));
      for (const p of panels) {
        const pReadouts = hud.readouts.filter((r) => r.panel === p.id);
        const pButtons = hud.buttons.filter((b) => b.panel === p.id);
        const pBox = el('div', { class: 'hud-panel-box' + (p.direction === 'row' ? ' hud-dir-row' : '') },
          el('div', { class: 'hud-panel-head' },
            el('strong', { text: p.id }),
            el('button', {
              class: 'small danger', type: 'button', text: 'x',
              onclick: () => {
                hud.panels = hud.panels.filter((x) => x.id !== p.id);
                hud.readouts = hud.readouts.filter((r) => r.panel !== p.id);
                hud.buttons = hud.buttons.filter((b) => b.panel !== p.id);
                commit();
              },
            })
          ),
          ...pReadouts.map((r) => el('div', { class: 'hud-chip hud-readout-' + (r.style || 'text') },
            el('span', { text: (r.label || r.source) + (r.style === 'bar' || r.style === 'gauge' ? ' [===]' : '') }),
            el('button', {
              class: 'hud-x', type: 'button', text: 'x',
              onclick: () => { hud.readouts = hud.readouts.filter((x) => x !== r); commit(); },
            })
          )),
          ...pButtons.map((b) => el('div', { class: 'hud-chip' + (b.shape === 'round' ? ' hud-round' : '') },
            el('span', { text: '[' + (b.label || b.action) + ']' }),
            el('button', {
              class: 'hud-x', type: 'button', text: 'x',
              onclick: () => { hud.buttons = hud.buttons.filter((x) => x !== b); commit(); },
            })
          ))
        );
        cell.appendChild(pBox);
      }
      return cell;
    };
    stage.replaceChildren(...gridCells.map(makeCell));
  }

  // Quick Add controls
  const pIdInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'panel_id' });
  const pAncSel = el('select', { class: 'workbench-input-sm' }, HUD_ANCHORS.map((a) => el('option', { value: a, text: a })));
  const pDirSel = el('select', { class: 'workbench-input-sm' }, ['column', 'row'].map((d) => el('option', { value: d, text: d })));
  const addPanelBtn = el('button', {
    class: 'small', type: 'button', text: '+ Panel',
    onclick: () => {
      const id = (pIdInp.value.trim() || ('panel_' + (hud.panels.length + 1)));
      hud.panels.push({ id, anchor: pAncSel.value, direction: pDirSel.value, x: 8, y: 8 });
      pIdInp.value = '';
      commit();
    },
  });

  const panelOptions = () => hud.panels.map((p) => el('option', { value: p.id, text: p.id }));
  const rPanelSel = el('select', { class: 'workbench-input-sm' }, panelOptions());
  const rSrcInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'vital:hp', value: 'vital:hp', list: 'dl-hud-sources' });
  const rStyleSel = el('select', { class: 'workbench-input-sm' }, ['bar', 'gauge', 'pips', 'text'].map((s) => el('option', { value: s, text: s })));
  const rLblInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'Label' });
  const addReadoutBtn = el('button', {
    class: 'small', type: 'button', text: '+ Readout',
    onclick: () => {
      if (!hud.panels.length) { banner('Add a HUD panel first.', 'error'); return; }
      hud.readouts.push({ id: 'r_' + (hud.readouts.length + 1), panel: rPanelSel.value || hud.panels[0].id, source: rSrcInp.value.trim() || 'vital:hp', style: rStyleSel.value, label: rLblInp.value.trim() });
      commit();
    },
  });

  const bPanelSel = el('select', { class: 'workbench-input-sm' }, panelOptions());
  const bLblInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'Button' });
  const bActInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'open:inventory', value: 'open:inventory', list: 'dl-hud-actions' });
  const bShapeSel = el('select', { class: 'workbench-input-sm' }, ['rect', 'round'].map((s) => el('option', { value: s, text: s })));
  const addBtnBtn = el('button', {
    class: 'small', type: 'button', text: '+ Button',
    onclick: () => {
      if (!hud.panels.length) { banner('Add a HUD panel first.', 'error'); return; }
      hud.buttons.push({ id: 'b_' + (hud.buttons.length + 1), panel: bPanelSel.value || hud.panels[0].id, label: bLblInp.value.trim() || 'Btn', action: bActInp.value.trim() || 'open:inventory', shape: bShapeSel.value });
      commit();
    },
  });

  if (!document.getElementById('dl-hud-sources')) {
    document.body.appendChild(el('datalist', { id: 'dl-hud-sources' }, HUD_SOURCE_PRESETS.map((v) => el('option', { value: v }))));
  }
  if (!document.getElementById('dl-hud-actions')) {
    document.body.appendChild(el('datalist', { id: 'dl-hud-actions' }, HUD_ACTION_PRESETS.map((v) => el('option', { value: v }))));
  }

  drawStage();
  det.append(
    vpBar,
    stage,
    el('div', { class: 'actions workbench-mb' }, pIdInp, pAncSel, pDirSel, addPanelBtn),
    el('div', { class: 'actions workbench-mb' }, rPanelSel, rSrcInp, rStyleSel, rLblInp, addReadoutBtn),
    el('div', { class: 'actions workbench-mb' }, bPanelSel, bLblInp, bActInp, bShapeSel, addBtnBtn),
    hideGrid
  );
  return det;
}

// ----- Pure Recursive-Descent Formula Evaluator & Live SVG Curve Plotter (CSP-safe, no eval/Function)

function evalFormulaExpr(expr, env) {
  const s = String(expr || '').trim();
  if (!s) return 0;
  let pos = 0;
  const skipWs = () => { while (pos < s.length && /\s/.test(s[pos])) pos++; };
  const peek = () => { skipWs(); return s[pos] || ''; };

  function parseTernary() {
    let cond = parseOr();
    if (peek() === '?') {
      pos++;
      const t = parseTernary();
      if (peek() === ':') pos++;
      const f = parseTernary();
      return cond ? t : f;
    }
    return cond;
  }
  function parseOr() {
    let v = parseAnd();
    while (skipWs() || s.slice(pos, pos + 2) === '||') {
      if (s.slice(pos, pos + 2) !== '||') break;
      pos += 2; const r = parseAnd(); v = (v || r) ? 1 : 0;
    }
    return v;
  }
  function parseAnd() {
    let v = parseCmp();
    while (skipWs() || s.slice(pos, pos + 2) === '&&') {
      if (s.slice(pos, pos + 2) !== '&&') break;
      pos += 2; const r = parseCmp(); v = (v && r) ? 1 : 0;
    }
    return v;
  }
  function parseCmp() {
    let v = parseAdd();
    skipWs();
    for (const op of ['<=', '>=', '==', '!=', '<', '>']) {
      if (s.startsWith(op, pos)) {
        pos += op.length;
        const r = parseAdd();
        if (op === '<=') return v <= r ? 1 : 0;
        if (op === '>=') return v >= r ? 1 : 0;
        if (op === '==') return v === r ? 1 : 0;
        if (op === '!=') return v !== r ? 1 : 0;
        if (op === '<') return v < r ? 1 : 0;
        return v > r ? 1 : 0;
      }
    }
    return v;
  }
  function parseAdd() {
    let v = parseMul();
    while (true) {
      const c = peek();
      if (c === '+') { pos++; v += parseMul(); }
      else if (c === '-') { pos++; v -= parseMul(); }
      else break;
    }
    return v;
  }
  function parseMul() {
    let v = parseUnary();
    while (true) {
      const c = peek();
      if (c === '*') { pos++; v *= parseUnary(); }
      else if (c === '/') { pos++; const d = parseUnary(); v = d === 0 ? 0 : Math.trunc(v / d); }
      else if (c === '%') { pos++; const d = parseUnary(); v = d === 0 ? 0 : v % d; }
      else break;
    }
    return v;
  }
  function parseUnary() {
    const c = peek();
    if (c === '-') { pos++; return -parseUnary(); }
    if (c === '+') { pos++; return parseUnary(); }
    if (c === '(') { pos++; const v = parseTernary(); if (peek() === ')') pos++; return v; }
    if (/[0-9]/.test(c)) {
      let end = pos;
      while (end < s.length && /[0-9.]/.test(s[end])) end++;
      const num = parseFloat(s.slice(pos, end)); pos = end;
      return Number.isFinite(num) ? num : 0;
    }
    if (/[a-zA-Z_]/.test(c)) {
      let end = pos;
      while (end < s.length && /[a-zA-Z0-9_.]/.test(s[end])) end++;
      const name = s.slice(pos, end); pos = end;
      if (peek() === '(') {
        pos++;
        const args = [];
        if (peek() !== ')') {
          args.push(parseTernary());
          while (peek() === ',') { pos++; args.push(parseTernary()); }
        }
        if (peek() === ')') pos++;
        if (name === 'min') return Math.min(...args);
        if (name === 'max') return Math.max(...args);
        if (name === 'abs') return Math.abs(args[0] || 0);
        if (name === 'floor') return Math.floor(args[0] || 0);
        if (name === 'clamp') return Math.max(args[1] ?? 0, Math.min(args[2] ?? 0, args[0] ?? 0));
        return 0;
      }
      return Number(env[name] ?? 0);
    }
    return 0;
  }
  try { const res = parseTernary(); return Number.isFinite(res) ? Math.trunc(res) : 0; } catch { return 0; }
}

function renderFormulaCurvePanel(gj, onChange) {
  const targets = [
    { label: 'XP Curve (progression.xpFormula)', get: () => gj.progression?.xpFormula || '', set: (v) => { gj.progression = gj.progression || {}; gj.progression.xpFormula = v; } },
    { label: 'Physical Damage', get: () => gj.combat?.physicalDamage || '', set: (v) => { gj.combat = gj.combat || {}; gj.combat.physicalDamage = v; } },
    { label: 'Magic Damage', get: () => gj.combat?.magicDamage || '', set: (v) => { gj.combat = gj.combat || {}; gj.combat.magicDamage = v; } },
    { label: 'Damage Taken', get: () => gj.combat?.damageTaken || '', set: (v) => { gj.combat = gj.combat || {}; gj.combat.damageTaken = v; } },
  ];
  (gj.vitals || []).forEach((vit, idx) => {
    targets.push({ label: 'Vital Max: ' + (vit.id || idx), get: () => vit.max || '', set: (v) => { gj.vitals[idx].max = v; } });
  });

  let activeIdx = 0;
  const sel = el('select', { class: 'workbench-select' }, targets.map((t, i) => el('option', { value: String(i), text: t.label })));
  const exprInp = el('input', { type: 'text', class: 'studio-input', value: targets[0].get() });
  const svgNS = 'http://www.w3.org/2000/svg';
  const svg = document.createElementNS(svgNS, 'svg');
  svg.setAttribute('viewBox', '0 0 420 140');
  svg.setAttribute('class', 'formula-svg');
  const statsSpan = el('span', { class: 'muted', text: '' });

  function redrawCurve() {
    const expr = exprInp.value;
    const pts = [];
    for (let lv = 1; lv <= 50; lv++) {
      pts.push(evalFormulaExpr(expr, { level: lv, str: 10 + lv * 2, int: 10 + lv * 2, def: 8 + lv, armor: 5 + lv, weapon: 10 + lv, damage: 20 + lv * 3 }));
    }
    const minV = Math.min(...pts);
    const maxV = Math.max(...pts, minV + 1);
    const dAttr = pts.map((v, i) => {
      const x = (i / 49) * 390 + 15;
      const y = 125 - ((v - minV) / (maxV - minV)) * 105;
      return (i === 0 ? 'M' : 'L') + x.toFixed(1) + ' ' + y.toFixed(1);
    }).join(' ');
    const path = document.createElementNS(svgNS, 'path');
    path.setAttribute('d', dAttr);
    path.setAttribute('fill', 'none');
    path.setAttribute('stroke', '#d8a25e');
    path.setAttribute('stroke-width', '2.5');
    svg.replaceChildren(path);
    statsSpan.textContent = 'Lv1: ' + pts[0] + ' · Lv25: ' + pts[24] + ' · Lv50: ' + pts[49];
  }

  sel.addEventListener('change', () => { activeIdx = Number(sel.value); exprInp.value = targets[activeIdx].get(); redrawCurve(); });
  exprInp.addEventListener('input', () => { targets[activeIdx].set(exprInp.value); redrawCurve(); onChange({ ...gj }); });

  const varChips = ['level', 'str', 'int', 'def', 'armor', 'weapon', 'damage'].map((v) =>
    el('button', { class: 'small', type: 'button', text: v, onclick: () => { exprInp.value += (exprInp.value && !exprInp.value.endsWith(' ') ? ' ' : '') + v; exprInp.dispatchEvent(new Event('input')); } })
  );
  const presetBtns = [
    ['Linear', '100 * level'],
    ['RPG Curve', '50 * level * level + 50 * level'],
    ['Soft-Cap', '100 + min(level, 30) * 15'],
  ].map(([lbl, formula]) =>
    el('button', { class: 'small', type: 'button', text: lbl, onclick: () => { exprInp.value = formula; exprInp.dispatchEvent(new Event('input')); } })
  );

  redrawCurve();
  return el('details', { class: 'studio-details' },
    el('summary', { text: 'Formula Builder & Curve Plotter (Lv 1-50)' }),
    el('div', { class: 'actions workbench-mb' }, sel, statsSpan),
    exprInp,
    el('div', { class: 'actions workbench-mb' }, ...varChips, ...presetBtns),
    svg
  );
}

// ----- Switch & Variable Registry (populates datalists for Content Studio inputs)

function collectKeysFromCommands(cmds, switches, vars) {
  if (!Array.isArray(cmds)) return;
  for (const c of cmds) {
    if (!c || typeof c !== 'object') continue;
    if (c.switchId) switches.add(String(c.switchId));
    if (c.variableId) vars.add(String(c.variableId));
    if (c.condition?.key) {
      if (c.condition.type === 'SWITCH') switches.add(String(c.condition.key));
      else if (c.condition.type === 'VARIABLE') vars.add(String(c.condition.key));
    }
    collectKeysFromCommands(c.then, switches, vars);
    collectKeysFromCommands(c.otherwise, switches, vars);
    collectKeysFromCommands(c.commands, switches, vars);
    if (Array.isArray(c.choices)) c.choices.forEach((ch) => collectKeysFromCommands(ch?.commands, switches, vars));
  }
}

async function refreshSwitchVarRegistry() {
  const switches = new Set();
  const vars = new Set();
  const [evs, cevs] = await Promise.all([
    api('/api/content?collection=events&full=true').catch(() => []),
    api('/api/content?collection=common_events&full=true').catch(() => []),
  ]);
  for (const ev of (Array.isArray(evs) ? evs : [])) {
    for (const p of ev.pages || []) {
      if (p.condition?.requiredSwitchId) switches.add(String(p.condition.requiredSwitchId));
      if (p.condition?.variableId) vars.add(String(p.condition.variableId));
      collectKeysFromCommands(p.commands, switches, vars);
    }
  }
  for (const ce of (Array.isArray(cevs) ? cevs : [])) {
    collectKeysFromCommands(ce.commands, switches, vars);
  }
  const syncList = (id, set) => {
    let dl = document.getElementById(id);
    if (!dl) { dl = el('datalist', { id }); document.body.appendChild(dl); }
    dl.replaceChildren([...set].sort().map((k) => el('option', { value: k })));
  };
  syncList('dl-switches', switches);
  syncList('dl-variables', vars);
}
