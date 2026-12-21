'use strict';
// ----- content studio (no-code JSON + game.json editor)

const STUDIO_COLLECTIONS = [
  'game.json', 'items', 'npcs', 'maps', 'quests', 'shops', 'classes',
  'recipes', 'spells', 'resources', 'events', 'common_events',
  'animations', 'action_skills', 'weapon_sets',
];

async function apiRawPut(path, rawText) {
  const response = await fetch(path, {
    method: 'PUT',
    headers: { Authorization: 'Bearer ' + state.token, 'Content-Type': 'application/json' },
    body: rawText,
    cache: 'no-store',
  });
  let data = null;
  try { data = await response.json(); } catch (e) { /* empty */ }
  if (response.status === 401) { signOut('That token was not accepted.'); throw new Error('unauthorized'); }
  if (!response.ok) throw new Error((data && data.error) || ('Save failed (' + response.status + ')'));
  return data;
}

const SCHEMA_CACHE = {};
const CATALOG_CACHE = {};

const ID_FIELD_COLLECTION = [
  [/itemId$/i, 'items'],
  [/npcId$/i, 'npcs'],
  [/mapId$/i, 'maps'],
  [/spellId$/i, 'spells'],
  [/questId$/i, 'quests'],
  [/shopId$/i, 'shops'],
  [/classId$/i, 'classes'],
  [/recipeId$/i, 'recipes'],
  [/animationId$/i, 'animations'],
  [/eventId$/i, 'events'],
];

function collectionForFieldName(fieldName) {
  for (const [re, col] of ID_FIELD_COLLECTION) {
    if (re.test(fieldName)) return col;
  }
  return null;
}

async function fetchSchema(col) {
  const key = col === 'game.json' ? 'game' : col;
  if (SCHEMA_CACHE[key] !== undefined) return SCHEMA_CACHE[key];
  try {
    const s = await api('/api/schemas/' + encodeURIComponent(key));
    SCHEMA_CACHE[key] = s;
    return s;
  } catch (e) {
    SCHEMA_CACHE[key] = null;
    return null;
  }
}

async function fetchCatalog(col) {
  if (CATALOG_CACHE[col]) return CATALOG_CACHE[col];
  try {
    const list = await api('/api/content?collection=' + encodeURIComponent(col));
    CATALOG_CACHE[col] = Array.isArray(list) ? list : [];
    return CATALOG_CACHE[col];
  } catch (e) {
    return [];
  }
}

function resolveSchemaNode(root, node) {
  if (!node || typeof node !== 'object') return {};
  let cur = node;
  for (let i = 0; i < 6; i++) {
    if (cur.$ref && root && root.$defs) {
      const defName = String(cur.$ref).replace(/^#\/\$defs\//, '');
      if (root.$defs[defName]) { cur = root.$defs[defName]; continue; }
    }
    if (Array.isArray(cur.anyOf)) {
      const nonNull = cur.anyOf.find((x) => x && x.type !== 'null');
      if (nonNull) { cur = nonNull; continue; }
    }
    break;
  }
  return cur;
}

function renderSchemaForm(rootSchema, schemaNode, value, onChange, fieldName = '') {
  const node = resolveSchemaNode(rootSchema, schemaNode);
  if (node.type === 'object' && node.properties) {
    const obj = (value && typeof value === 'object' && !Array.isArray(value)) ? { ...value } : {};
    const wrap = el('div', { class: 'studio-form-group' });
    for (const [propKey, propSchema] of Object.entries(node.properties)) {
      const resolved = resolveSchemaNode(rootSchema, propSchema);
      const val = obj[propKey];
      const updateProp = (nextVal) => {
        if (nextVal === undefined) delete obj[propKey];
        else obj[propKey] = nextVal;
        onChange(obj);
      };
      if (resolved.type === 'object' && resolved.properties) {
        const det = el('details', { class: 'studio-details' },
          el('summary', { text: propKey }),
          renderSchemaForm(rootSchema, resolved, val, updateProp, propKey)
        );
        wrap.appendChild(det);
      } else {
        const row = el('div', { class: 'studio-field' },
          el('label', { class: 'studio-label', text: propKey }),
          renderSchemaForm(rootSchema, resolved, val, updateProp, propKey)
        );
        wrap.appendChild(row);
      }
    }
    return wrap;
  }
  if (Array.isArray(node.enum)) {
    const sel = el('select', { class: 'studio-input' },
      node.enum.map((opt) => el('option', { value: String(opt), text: String(opt), selected: String(value ?? '') === String(opt) }))
    );
    sel.addEventListener('change', () => onChange(sel.value));
    return sel;
  }
  if (node.type === 'boolean') {
    const chk = el('input', { type: 'checkbox', checked: Boolean(value) });
    chk.addEventListener('change', () => onChange(chk.checked));
    return chk;
  }
  if (node.type === 'integer' || node.type === 'number') {
    const attrs = { type: 'number', class: 'studio-input', value: value === undefined || value === null ? '' : String(value) };
    if (node.type === 'number') attrs.step = 'any';
    const col = collectionForFieldName(fieldName);
    if (col) attrs.list = 'dl-' + col;
    const inp = el('input', attrs);
    inp.addEventListener('change', () => {
      if (inp.value === '') { onChange(undefined); return; }
      const n = node.type === 'integer' ? parseInt(inp.value, 10) : parseFloat(inp.value);
      if (!Number.isNaN(n)) onChange(n);
    });
    if (col && !document.getElementById('dl-' + col)) {
      const dl = el('datalist', { id: 'dl-' + col });
      document.body.appendChild(dl);
      fetchCatalog(col).then((items) => {
        dl.replaceChildren(items.map((it) => el('option', { value: String(it.id), text: '#' + it.id + ' ' + (it.name || '') })));
      });
    }
    return inp;
  }
  if (node.type === 'string') {
    const inp = el('input', { type: 'text', class: 'studio-input', value: value == null ? '' : String(value) });
    inp.addEventListener('input', () => onChange(inp.value));
    return inp;
  }
  // Fallback for arrays, oneOf, maps, or untyped nodes: inline JSON textarea so nothing is lost.
  const ta = el('textarea', { class: 'studio-json-inline', rows: '3', spellcheck: 'false' });
  ta.value = value === undefined ? '' : JSON.stringify(value, null, 2);
  ta.addEventListener('change', () => {
    const txt = ta.value.trim();
    if (!txt) { onChange(undefined); ta.classList.remove('invalid'); return; }
    try { onChange(JSON.parse(txt)); ta.classList.remove('invalid'); }
    catch (e) { ta.classList.add('invalid'); }
  });
  return ta;
}

async function studio() {
  state.editing = true;
  let currentCollection = 'items';
  let currentId = null;
  let docs = [];
  let mode = 'form'; // 'form' | 'table' | 'json'
  let currentSchema = null;

  const selectCol = el('select', { id: 'studio-col' }, STUDIO_COLLECTIONS.map((c) => el('option', { value: c, text: c })));
  const docList = el('div', { class: 'studio-list' });
  const editor = el('textarea', { id: 'studio-editor', class: 'studio-editor', spellcheck: 'false', rows: '20' });
  const formHost = el('div', { id: 'studio-form', class: 'studio-form' });
  const tableHost = el('div', { id: 'studio-table', class: 'studio-table-host', hidden: true });
  const paneHost = el('div', { class: 'studio-pane' }, formHost, tableHost, editor);
  const studioGrid = el('div', { class: 'studio-grid' }, docList, paneHost);
  const targetLabel = el('span', { class: 'muted', text: 'Select a document or click + New.' });

  const formModeBtn = el('button', { class: 'small active', text: 'Form' });
  const tableModeBtn = el('button', { class: 'small', text: 'Table' });
  const jsonModeBtn = el('button', { class: 'small', text: 'JSON' });
  const modeGroup = el('div', { class: 'studio-mode-group' }, formModeBtn, tableModeBtn, jsonModeBtn);

  function deriveTableColumns(schema, fullDocs) {
    const props = (schema && schema.properties) ? schema.properties : {};
    const cols = [];
    const seen = new Set();
    const pushCol = (key, node) => {
      if (seen.has(key)) return;
      seen.add(key);
      cols.push({ key, node: node || { type: typeof (fullDocs[0]?.[key]) === 'number' ? 'number' : typeof (fullDocs[0]?.[key]) === 'boolean' ? 'boolean' : 'string' } });
    };
    if ('id' in props || fullDocs.some((d) => 'id' in d)) pushCol('id', props.id || { type: 'integer' });
    if ('name' in props || fullDocs.some((d) => 'name' in d)) pushCol('name', props.name || { type: 'string' });
    for (const [k, rawNode] of Object.entries(props)) {
      if (cols.length >= 12) break;
      if (k === 'schemaVersion' || seen.has(k)) continue;
      const resolved = resolveSchemaNode(schema, rawNode);
      if (Array.isArray(resolved.enum) || resolved.type === 'string' || resolved.type === 'integer' || resolved.type === 'number' || resolved.type === 'boolean') {
        pushCol(k, resolved);
      }
    }
    if (cols.length < 3 && fullDocs.length > 0) {
      for (const k of Object.keys(fullDocs[0])) {
        if (cols.length >= 12) break;
        if (k === 'schemaVersion' || seen.has(k)) continue;
        const v = fullDocs[0][k];
        if (v === null || typeof v === 'string' || typeof v === 'number' || typeof v === 'boolean') {
          pushCol(k, null);
        }
      }
    }
    return cols;
  }

  async function renderBalanceTable() {
    tableHost.replaceChildren(el('p', { class: 'muted', text: 'Loading ' + currentCollection + ' table...' }));
    if (!docs.length) {
      tableHost.replaceChildren(el('p', { class: 'muted', text: 'No documents in ' + currentCollection + ' yet.' }));
      return;
    }
    const fullDocs = await Promise.all(
      docs.map((d) => api('/api/content/' + encodeURIComponent(currentCollection) + '/' + d.id))
    );
    const cols = deriveTableColumns(currentSchema, fullDocs);
    const dirtyIds = new Set();
    let filterText = '';
    let sortKey = 'id';
    let sortAsc = true;

    const filterInput = el('input', { type: 'search', class: 'studio-input studio-table-filter', placeholder: 'Filter rows by id or text...' });
    const dirtyBadge = el('span', { class: 'muted', text: '0 modified' });
    const saveAllBtn = el('button', { class: 'primary small', text: 'Save Modified Rows', disabled: true });
    const tbody = el('tbody');
    const thead = el('thead');

    function updateDirtyUi() {
      dirtyBadge.textContent = dirtyIds.size + ' modified';
      saveAllBtn.disabled = dirtyIds.size === 0;
    }

    function renderRows() {
      const q = filterText.trim().toLowerCase();
      const visible = fullDocs.filter((doc) => {
        if (!q) return true;
        return cols.some((c) => String(doc[c.key] ?? '').toLowerCase().includes(q));
      });
      visible.sort((a, b) => {
        const av = a[sortKey];
        const bv = b[sortKey];
        if (av === bv) return 0;
        if (av === undefined || av === null) return 1;
        if (bv === undefined || bv === null) return -1;
        const cmp = (typeof av === 'number' && typeof bv === 'number')
          ? av - bv
          : String(av).localeCompare(String(bv));
        return sortAsc ? cmp : -cmp;
      });

      tbody.replaceChildren(visible.map((doc) => {
        const tr = el('tr', { class: dirtyIds.has(doc.id) ? 'studio-row-dirty' : '' });
        for (const col of cols) {
          const val = doc[col.key];
          let cellEl;
          if (col.key === 'id') {
            cellEl = el('span', { class: 'muted', text: '#' + val });
          } else if (Array.isArray(col.node.enum)) {
            cellEl = el('select', { class: 'studio-input' },
              col.node.enum.map((opt) => el('option', { value: String(opt), text: String(opt), selected: String(val ?? '') === String(opt) }))
            );
            cellEl.addEventListener('change', () => {
              doc[col.key] = cellEl.value;
              dirtyIds.add(doc.id);
              tr.classList.add('studio-row-dirty');
              updateDirtyUi();
            });
          } else if (col.node.type === 'boolean') {
            cellEl = el('input', { type: 'checkbox', checked: Boolean(val) });
            cellEl.addEventListener('change', () => {
              doc[col.key] = cellEl.checked;
              dirtyIds.add(doc.id);
              tr.classList.add('studio-row-dirty');
              updateDirtyUi();
            });
          } else if (col.node.type === 'integer' || col.node.type === 'number') {
            cellEl = el('input', {
              type: 'number',
              class: 'studio-input',
              step: col.node.type === 'number' ? 'any' : '1',
              value: val === undefined || val === null ? '' : String(val),
            });
            cellEl.addEventListener('change', () => {
              if (cellEl.value === '') delete doc[col.key];
              else {
                const n = col.node.type === 'integer' ? parseInt(cellEl.value, 10) : parseFloat(cellEl.value);
                if (!Number.isNaN(n)) doc[col.key] = n;
              }
              dirtyIds.add(doc.id);
              tr.classList.add('studio-row-dirty');
              updateDirtyUi();
            });
          } else {
            cellEl = el('input', { type: 'text', class: 'studio-input', value: val == null ? '' : String(val) });
            cellEl.addEventListener('input', () => {
              doc[col.key] = cellEl.value;
              dirtyIds.add(doc.id);
              tr.classList.add('studio-row-dirty');
              updateDirtyUi();
            });
          }
          tr.appendChild(el('td', {}, cellEl));
        }
        const editBtn = el('button', {
          class: 'small',
          text: 'Edit',
          onclick: async () => {
            mode = 'form';
            await loadDoc(doc.id);
          },
        });
        tr.appendChild(el('td', {}, editBtn));
        return tr;
      }));
    }

    function renderHead() {
      const tr = el('tr');
      for (const col of cols) {
        const arrow = sortKey === col.key ? (sortAsc ? ' ▲' : ' ▼') : '';
        const btn = el('button', {
          class: 'small ghost studio-sort-btn',
          text: col.key + arrow,
          onclick: () => {
            if (sortKey === col.key) sortAsc = !sortAsc;
            else { sortKey = col.key; sortAsc = true; }
            renderHead();
            renderRows();
          },
        });
        tr.appendChild(el('th', {}, btn));
      }
      tr.appendChild(el('th', { text: '' }));
      thead.replaceChildren(tr);
    }

    filterInput.addEventListener('input', () => {
      filterText = filterInput.value;
      renderRows();
    });

    saveAllBtn.addEventListener('click', async () => {
      const toSave = fullDocs.filter((d) => dirtyIds.has(d.id));
      if (!toSave.length) return;
      saveAllBtn.disabled = true;
      try {
        for (const doc of toSave) {
          await apiRawPut('/api/content/' + encodeURIComponent(currentCollection) + '/' + doc.id, JSON.stringify(doc, null, 2));
          dirtyIds.delete(doc.id);
        }
        delete CATALOG_CACHE[currentCollection];
        banner('Saved ' + toSave.length + ' modified row(s) in ' + currentCollection + '.', 'ok');
        await loadCollection(currentCollection);
      } catch (e) {
        if (e.message !== 'unauthorized') banner(e.message, 'error');
        updateDirtyUi();
      }
    });

    renderHead();
    renderRows();
    tableHost.replaceChildren(
      el('div', { class: 'studio-table-toolbar' }, filterInput, dirtyBadge, saveAllBtn),
      el('div', { class: 'studio-table-wrap' }, el('table', { class: 'studio-table' }, thead, tbody))
    );
  }

  function syncModeVisibility() {
    const canTable = currentCollection !== 'game.json';
    tableModeBtn.disabled = !canTable;
    if (mode === 'table' && !canTable) mode = 'form';

    formModeBtn.classList.toggle('active', mode === 'form');
    tableModeBtn.classList.toggle('active', mode === 'table');
    jsonModeBtn.classList.toggle('active', mode === 'json');

    const isTable = mode === 'table';
    studioGrid.classList.toggle('studio-grid-table', isTable);
    docList.hidden = isTable;
    tableHost.hidden = !isTable;

    if (isTable) {
      formHost.hidden = true;
      editor.hidden = true;
      renderBalanceTable().catch((e) => { if (e.message !== 'unauthorized') banner(e.message, 'error'); });
      return;
    }

    const useForm = mode === 'form' && currentSchema && editor.value.trim();
    formHost.hidden = !useForm;
    editor.hidden = Boolean(useForm);
    if (useForm) {
      try {
        const parsed = JSON.parse(editor.value);
        const rootRef = resolveSchemaNode(currentSchema, currentSchema);
        const children = [];
        if (currentCollection === 'events' || currentCollection === 'common_events') {
          children.push(renderEventTreePreview(parsed));
        }
        if (currentCollection === 'game.json') {
          children.push(renderHudPreviewBox(parsed));
        }
        children.push(renderSchemaForm(currentSchema, rootRef, parsed, (updated) => {
          editor.value = JSON.stringify(updated, null, 2);
        }));
        formHost.replaceChildren(...children);
      } catch (e) {
        formHost.hidden = true;
        editor.hidden = false;
      }
    }
  }

  const STUDIO_TEMPLATES = {
    items: {
      'Consumable': { type: 'CONSUMABLE', price: 25, stackable: true, maxStack: 99, healHp: 20 },
      'Tool': { type: 'TOOL', price: 120, stackable: false, maxStack: 1 },
      'Weapon': { type: 'WEAPON', price: 250, stackable: false, maxStack: 1, attackDamage: 8 },
      'Seed': { type: 'MATERIAL', price: 20, stackable: true, maxStack: 99 },
    },
    npcs: {
      'Villager': { level: 1, maxHp: 50, behavior: 'PASSIVE', dialogue: 'Hello there!' },
      'Merchant': { level: 1, maxHp: 50, behavior: 'PASSIVE', shopId: 1 },
      'Monster': { level: 3, maxHp: 45, behavior: 'HOSTILE', attackDamage: 6, xpReward: 25 },
    },
    quests: {
      'Collect Quest': { summary: 'Gather supplies.', startText: 'Please bring me 3 herbs.', completionText: 'Thank you!', objectives: [{ type: 'COLLECT_ITEM', targetId: 1, requiredCount: 3 }], reward: { xp: 50, currencyAmount: 25 } },
      'Talk Quest': { summary: 'Speak with the elder.', startText: 'Go speak with the elder.', completionText: 'Well done.', objectives: [{ type: 'TALK_TO_NPC', targetId: 1, requiredCount: 1 }], reward: { xp: 30, currencyAmount: 15 } },
    },
    events: {
      'Simple Dialogue': { mapId: 1, tileX: 0, tileY: 0, pages: [{ pageIndex: 0, trigger: 'ACTION_INTERACT', commands: [{ _type: 'dialogue', speakerName: 'Villager', text: 'Welcome to town!', choices: [] }] }] },
      'Shopkeeper': { mapId: 1, tileX: 0, tileY: 0, pages: [{ pageIndex: 0, trigger: 'ACTION_INTERACT', commands: [{ _type: 'dialogue', speakerName: 'Merchant', text: 'Care to browse?', choices: [{ label: 'Browse', commands: [{ _type: 'open_shop', shopId: 1 }] }, { label: 'Leave', commands: [] }] }] }] },
    },
  };

  function renderEventTreePreview(doc) {
    const pages = Array.isArray(doc?.pages) ? doc.pages : [{ commands: doc?.commands || [] }];
    const renderCmdList = (cmds, depth) => {
      const box = el('div', { class: depth > 0 ? 'event-tree-branch' : '' });
      for (const c of cmds || []) {
        const t = c?._type || c?.pkt || 'cmd';
        let label = t;
        if (t === 'dialogue') label = (c.speakerName || 'NPC') + ': "' + (c.text || '') + '"';
        else if (t === 'if') label = 'IF ' + (c.condition?.type || '') + ' ' + (c.condition?.quest || c.condition?.key || '');
        else if (t === 'open_shop') label = 'Open Shop #' + c.shopId;
        else if (t === 'start_quest' || t === 'complete_quest') label = t + ' #' + c.questId;
        else if (t === 'give_item' || t === 'take_item') label = t + ' #' + c.itemId + ' x' + (c.amount ?? 1);
        else if (t === 'message') label = 'Message: ' + (c.text || '');
        const node = el('div', { class: 'event-node', text: label });
        box.appendChild(node);
        if (t === 'dialogue' && Array.isArray(c.choices)) {
          for (const ch of c.choices) {
            box.appendChild(el('div', { class: 'event-node event-choice', text: '* ' + (ch.label || '') }));
            if (Array.isArray(ch.commands) && ch.commands.length) box.appendChild(renderCmdList(ch.commands, depth + 1));
          }
        }
        if (t === 'if') {
          if (Array.isArray(c.then) && c.then.length) box.appendChild(renderCmdList(c.then, depth + 1));
          if (Array.isArray(c.otherwise) && c.otherwise.length) {
            box.appendChild(el('div', { class: 'event-node muted', text: 'ELSE' }));
            box.appendChild(renderCmdList(c.otherwise, depth + 1));
          }
        }
      }
      return box;
    };
    const det = el('details', { class: 'studio-details workbench-mb', open: true },
      el('summary', { text: 'Visual Event Tree (' + pages.length + ' page(s))' })
    );
    pages.forEach((p, idx) => {
      det.appendChild(el('div', { class: 'muted', text: 'Page ' + idx + ' (' + (p.trigger || 'MANUAL') + ')' }));
      det.appendChild(renderCmdList(p.commands || [], 0));
    });
    return det;
  }

  let hudViewport = 'desktop';
  function renderHudPreviewBox(gj) {
    const hud = gj?.hud || {};
    const panels = Array.isArray(hud.panels) ? hud.panels : [];
    const readouts = Array.isArray(hud.readouts) ? hud.readouts : [];
    const buttons = Array.isArray(hud.buttons) ? hud.buttons : [];
    const det = el('details', { class: 'studio-details workbench-mb' },
      el('summary', { text: 'HUD Safe-Area Previewer (' + panels.length + ' panel(s), ' + readouts.length + ' readout(s), ' + buttons.length + ' button(s))' })
    );
    const vpBox = el('div', { class: 'hud-preview-box hud-vp-' + hudViewport });
    const renderChips = () => {
      const chips = [
        ...panels.map((p) => el('span', { class: 'hud-chip', text: 'Panel: ' + (p.title || p.id || 'panel') })),
        ...readouts.map((r) => el('span', { class: 'hud-chip', text: (r.label || r.source || 'readout') })),
        ...buttons.map((b) => el('span', { class: 'hud-chip', text: '[' + (b.label || b.action || 'btn') + ']' })),
      ];
      vpBox.className = 'hud-preview-box hud-vp-' + hudViewport;
      vpBox.replaceChildren(...(chips.length ? chips : [el('span', { class: 'muted', text: 'No custom HUD elements declared.' })]));
    };
    const btns = el('div', { class: 'actions workbench-mb' },
      [['desktop', 'Desktop (16:9)'], ['deck', 'Steam Deck (16:10)'], ['mobile', 'Mobile (9:19)']].map(([k, lbl]) =>
        el('button', { class: 'small', type: 'button', text: lbl, onclick: () => { hudViewport = k; renderChips(); } })
      )
    );
    renderChips();
    det.append(btns, vpBox);
    return det;
  }

  formModeBtn.addEventListener('click', () => { mode = 'form'; syncModeVisibility(); });
  tableModeBtn.addEventListener('click', () => { mode = 'table'; syncModeVisibility(); });
  jsonModeBtn.addEventListener('click', () => { mode = 'json'; syncModeVisibility(); });

  async function loadDoc(id) {
    currentId = id;
    if (currentCollection === 'game.json') {
      const raw = await api('/api/game-json');
      editor.value = JSON.stringify(raw, null, 2);
      targetLabel.textContent = 'Editing game.json';
    } else {
      const raw = await api('/api/content/' + encodeURIComponent(currentCollection) + '/' + id);
      editor.value = JSON.stringify(raw, null, 2);
      targetLabel.textContent = 'Editing ' + currentCollection + ' #' + id;
    }
    syncModeVisibility();
  }

  async function loadCollection(col) {
    currentCollection = col;
    currentId = null;
    currentSchema = await fetchSchema(col);
    if (col === 'game.json') {
      docList.replaceChildren(el('p', { class: 'muted', text: 'Editing root game.json rules.' }));
      await loadDoc(0);
      return;
    }
    docs = await api('/api/content?collection=' + encodeURIComponent(col));
    if (!docs.length) {
      docList.replaceChildren(el('p', { class: 'muted', text: 'No documents yet. Click + New.' }));
      editor.value = '';
      targetLabel.textContent = 'No document selected.';
      syncModeVisibility();
      return;
    }
    docList.replaceChildren(docs.map((d) => el('button', {
      class: 'small studio-item',
      text: '#' + d.id + ' ' + (d.name || ''),
      onclick: async () => {
        try { await loadDoc(d.id); banner('', ''); } catch (e) { banner(e.message, 'error'); }
      },
    })));
    await loadDoc(docs[0].id);
  }

  selectCol.addEventListener('change', async () => {
    try { await loadCollection(selectCol.value); refreshTemplates(); banner('', ''); } catch (e) { banner(e.message, 'error'); }
  });

  const newBtn = el('button', {
    class: 'small',
    text: '+ New',
    onclick: () => {
      if (currentCollection === 'game.json') return;
      if (mode === 'table') mode = 'form';
      const maxId = docs.reduce((m, d) => Math.max(m, Number(d.id || 0)), 0);
      const nextId = maxId + 1;
      currentId = nextId;
      editor.value = JSON.stringify({ id: nextId, name: 'New ' + currentCollection.replace(/s$/, ''), schemaVersion: 2 }, null, 2);
      targetLabel.textContent = 'New ' + currentCollection + ' #' + nextId + ' (unsaved)';
      syncModeVisibility();
    },
  });

  const dupBtn = el('button', {
    class: 'small',
    text: 'Duplicate',
    onclick: () => {
      if (currentCollection === 'game.json' || !editor.value.trim()) return;
      try {
        const parsed = JSON.parse(editor.value);
        const maxId = docs.reduce((m, d) => Math.max(m, Number(d.id || 0)), 0);
        const nextId = maxId + 1;
        parsed.id = nextId;
        if (typeof parsed.name === 'string' && parsed.name.trim()) parsed.name = parsed.name + ' (Copy)';
        currentId = nextId;
        if (mode === 'table') mode = 'form';
        editor.value = JSON.stringify(parsed, null, 2);
        targetLabel.textContent = 'Duplicated ' + currentCollection + ' #' + nextId + ' (unsaved)';
        syncModeVisibility();
      } catch (e) { banner('Cannot duplicate invalid JSON.', 'error'); }
    },
  });

  const tplSel = el('select', { class: 'workbench-input-sm' },
    el('option', { value: '', text: '+ Template...' })
  );
  const refreshTemplates = () => {
    const tpls = STUDIO_TEMPLATES[currentCollection] || {};
    tplSel.replaceChildren(
      el('option', { value: '', text: '+ Template...' }),
      ...Object.keys(tpls).map((k) => el('option', { value: k, text: k }))
    );
    tplSel.hidden = Object.keys(tpls).length === 0;
  };
  tplSel.addEventListener('change', () => {
    const name = tplSel.value;
    if (!name) return;
    const tpls = STUDIO_TEMPLATES[currentCollection] || {};
    const tpl = tpls[name];
    tplSel.value = '';
    if (!tpl) return;
    const maxId = docs.reduce((m, d) => Math.max(m, Number(d.id || 0)), 0);
    const nextId = maxId + 1;
    currentId = nextId;
    if (mode === 'table') mode = 'form';
    editor.value = JSON.stringify({ id: nextId, name, schemaVersion: 2, ...tpl }, null, 2);
    targetLabel.textContent = 'New ' + name + ' #' + nextId + ' (unsaved)';
    syncModeVisibility();
  });

  const saveBtn = el('button', {
    class: 'primary',
    text: 'Save & Hot-Reload',
    onclick: async () => {
      try {
        JSON.parse(editor.value);
        if (currentCollection === 'game.json') {
          const res = await apiRawPut('/api/game-json', editor.value);
          banner(res.message, 'ok');
        } else {
          if (!currentId) throw new Error('Select a document or click + New first.');
          const res = await apiRawPut('/api/content/' + encodeURIComponent(currentCollection) + '/' + currentId, editor.value);
          delete CATALOG_CACHE[currentCollection];
          banner(res.message, 'ok');
          await loadCollection(currentCollection);
        }
      } catch (e) {
        if (e.message !== 'unauthorized') banner(e.message, 'error');
      }
    },
  });

  const card = el('div', { class: 'card' },
    el('h2', { text: 'No-Code Content Studio' }),
    el('p', { class: 'muted', text: 'Edit game content or game.json with schema-driven forms, balance tables, entity ID pickers, templates, and live hot-reload.' }),
    el('div', { class: 'actions' }, selectCol, modeGroup, newBtn, dupBtn, tplSel, saveBtn, targetLabel),
    studioGrid
  );
  render(card);
  await loadCollection(currentCollection);
  refreshTemplates();
}
