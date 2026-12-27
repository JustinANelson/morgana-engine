'use strict';
// ----- content studio (no-code JSON + game.json editor with dirty guard, undo/redo, and CSV balance table)

const STUDIO_COLLECTIONS = [
  'game.json', 'items', 'npcs', 'maps', 'quests', 'shops', 'classes',
  'recipes', 'spells', 'resources', 'events', 'common_events',
  'animations', 'action_skills', 'weapon_sets', 'tilesets',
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

const STUDIO_TEMPLATES = {
  items: {
    'Consumable': { type: 'CONSUMABLE', price: 25, stackable: true, maxStack: 99 },
    'Tool': { type: 'TOOL', price: 120, stackable: false, maxStack: 1 },
    'Weapon': { type: 'WEAPON', price: 250, stackable: false, maxStack: 1, attackDamage: 8 },
    'Seed': { type: 'MATERIAL', price: 20, stackable: true, maxStack: 99 },
  },
  npcs: {
    'Villager': { level: 1, behavior: 'FRIENDLY_ROAM', chatGreeting: 'Hello there!' },
    'Merchant': { level: 1, behavior: 'SHOPKEEPER', shopId: 1 },
    'Monster': { level: 3, behavior: 'ATTACK_ON_SIGHT', attackDamage: 6, xpReward: 25 },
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

function csvEscape(val) {
  const s = val === undefined || val === null ? '' : String(val);
  return /[",\n\r]/.test(s) ? '"' + s.replace(/"/g, '""') + '"' : s;
}

function parseCsvRows(text) {
  const rows = [];
  let row = [], cell = '', inQuotes = false;
  for (let i = 0; i < text.length; i++) {
    const ch = text[i];
    if (inQuotes) {
      if (ch === '"' && text[i + 1] === '"') { cell += '"'; i++; }
      else if (ch === '"') inQuotes = false;
      else cell += ch;
    } else if (ch === '"') inQuotes = true;
    else if (ch === ',') { row.push(cell); cell = ''; }
    else if (ch === '\n' || ch === '\r') {
      if (ch === '\r' && text[i + 1] === '\n') i++;
      row.push(cell); cell = '';
      if (row.some((v) => v !== '')) rows.push(row);
      row = [];
    } else cell += ch;
  }
  row.push(cell);
  if (row.some((v) => v !== '')) rows.push(row);
  return rows;
}

async function studio() {
  state.editing = true;
  let currentCollection = 'items';
  let currentId = null;
  let docs = [];
  let mode = 'form';
  let currentSchema = null;
  let savedText = '';
  let undoStack = [];
  let redoStack = [];
  let targetBaseText = 'Select a document or click + New.';

  const selectCol = el('select', { id: 'studio-col' }, STUDIO_COLLECTIONS.map((c) => el('option', { value: c, text: c })));
  const docList = el('div', { class: 'studio-list' });
  const editor = el('textarea', { id: 'studio-editor', class: 'studio-editor', spellcheck: 'false', rows: '20' });
  const formHost = el('div', { id: 'studio-form', class: 'studio-form' });
  const tableHost = el('div', { id: 'studio-table', class: 'studio-table-host', hidden: true });
  const paneHost = el('div', { class: 'studio-pane' }, formHost, tableHost, editor);
  const studioGrid = el('div', { class: 'studio-grid' }, docList, paneHost);
  const targetLabel = el('span', { class: 'muted', text: targetBaseText });

  const formModeBtn = el('button', { class: 'small active', text: 'Form' });
  const tableModeBtn = el('button', { class: 'small', text: 'Table' });
  const jsonModeBtn = el('button', { class: 'small', text: 'JSON' });
  const undoBtn = el('button', { class: 'small', text: 'Undo', disabled: true });
  const redoBtn = el('button', { class: 'small', text: 'Redo', disabled: true });
  const modeGroup = el('div', { class: 'studio-mode-group' }, formModeBtn, tableModeBtn, jsonModeBtn);

  function isDirty() {
    return editor.value !== savedText;
  }

  function updateDirtyUi() {
    const dirty = isDirty();
    targetLabel.textContent = targetBaseText + (dirty ? ' * (unsaved)' : '');
    targetLabel.classList.toggle('studio-dirty', dirty);
    undoBtn.disabled = undoStack.length === 0;
    redoBtn.disabled = redoStack.length === 0;
  }

  function setTargetText(text) {
    targetBaseText = text;
    updateDirtyUi();
  }

  function pushUndo(prev) {
    if (undoStack.length && undoStack[undoStack.length - 1] === prev) return;
    undoStack.push(prev);
    if (undoStack.length > 50) undoStack.shift();
    redoStack = [];
    updateDirtyUi();
  }

  function confirmDiscardIfDirty() {
    if (!isDirty()) return true;
    return window.confirm('You have unsaved changes in ' + targetBaseText + '. Discard them?');
  }

  editor.addEventListener('input', () => updateDirtyUi());
  undoBtn.addEventListener('click', () => {
    if (!undoStack.length) return;
    redoStack.push(editor.value);
    editor.value = undoStack.pop();
    syncModeVisibility();
    updateDirtyUi();
  });
  redoBtn.addEventListener('click', () => {
    if (!redoStack.length) return;
    undoStack.push(editor.value);
    editor.value = redoStack.pop();
    syncModeVisibility();
    updateDirtyUi();
  });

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
    return cols;
  }

  async function renderBalanceTable() {
    tableHost.replaceChildren(el('p', { class: 'muted', text: 'Loading ' + currentCollection + ' table...' }));
    if (!docs.length) {
      tableHost.replaceChildren(el('p', { class: 'muted', text: 'No documents in ' + currentCollection + ' yet.' }));
      return;
    }
    let fullDocs;
    try {
      const bulk = await api('/api/content?collection=' + encodeURIComponent(currentCollection) + '&full=true');
      fullDocs = Array.isArray(bulk) && bulk.length && typeof bulk[0] === 'object' && 'id' in bulk[0] && !('path' in bulk[0])
        ? bulk
        : await Promise.all(docs.map((d) => api('/api/content/' + encodeURIComponent(currentCollection) + '/' + d.id)));
    } catch {
      fullDocs = await Promise.all(docs.map((d) => api('/api/content/' + encodeURIComponent(currentCollection) + '/' + d.id)));
    }
    const cols = deriveTableColumns(currentSchema, fullDocs);
    const dirtyIds = new Set();
    let filterText = '', sortKey = 'id', sortAsc = true;

    const filterInput = el('input', { type: 'search', class: 'studio-input studio-table-filter', placeholder: 'Filter rows by id or text...' });
    const dirtyBadge = el('span', { class: 'muted', text: '0 modified' });
    const saveAllBtn = el('button', { class: 'primary small', text: 'Save Modified Rows', disabled: true });
    const exportCsvBtn = el('button', { class: 'small', type: 'button', text: 'Export CSV' });
    const importCsvInput = el('input', { type: 'file', accept: '.csv,text/csv', hidden: true });
    const importCsvBtn = el('button', { class: 'small', type: 'button', text: 'Import CSV', onclick: () => importCsvInput.click() });
    const tbody = el('tbody');
    const thead = el('thead');

    function updateTableDirtyUi() {
      dirtyBadge.textContent = dirtyIds.size + ' modified';
      saveAllBtn.disabled = dirtyIds.size === 0;
    }

    exportCsvBtn.addEventListener('click', () => {
      const lines = [
        cols.map((c) => csvEscape(c.key)).join(','),
        ...fullDocs.map((d) => cols.map((c) => csvEscape(d[c.key])).join(',')),
      ];
      const blob = new Blob([lines.join('\n') + '\n'], { type: 'text/csv;charset=utf-8' });
      const a = document.createElement('a');
      a.href = URL.createObjectURL(blob);
      a.download = currentCollection + '.csv';
      a.click();
      URL.revokeObjectURL(a.href);
    });

    importCsvInput.addEventListener('change', async () => {
      const file = importCsvInput.files?.[0];
      importCsvInput.value = '';
      if (!file) return;
      const rows = parseCsvRows(await file.text());
      if (rows.length < 2) { banner('CSV needs a header row and at least one data row.', 'error'); return; }
      const headers = rows[0].map((h) => h.trim());
      const idIdx = headers.indexOf('id');
      if (idIdx < 0) { banner('CSV header must contain an "id" column.', 'error'); return; }
      const byId = new Map(fullDocs.map((d) => [Number(d.id), d]));
      let touched = 0;
      for (const r of rows.slice(1)) {
        const doc = byId.get(Number(r[idIdx]));
        if (!doc) continue;
        headers.forEach((h, i) => {
          if (h === 'id' || r[i] === undefined) return;
          const col = cols.find((c) => c.key === h);
          const raw = r[i];
          if (col?.node.type === 'boolean') doc[h] = raw === 'true' || raw === '1';
          else if (col?.node.type === 'integer') { const n = parseInt(raw, 10); if (!Number.isNaN(n)) doc[h] = n; }
          else if (col?.node.type === 'number') { const n = parseFloat(raw); if (!Number.isNaN(n)) doc[h] = n; }
          else doc[h] = raw;
        });
        dirtyIds.add(doc.id);
        touched++;
      }
      renderRows();
      updateTableDirtyUi();
      banner('Imported ' + touched + ' row(s) from CSV (click Save Modified Rows to apply).', 'ok');
    });

    function renderRows() {
      const q = filterText.trim().toLowerCase();
      const visible = fullDocs.filter((doc) => !q || cols.some((c) => String(doc[c.key] ?? '').toLowerCase().includes(q)));
      visible.sort((a, b) => {
        const av = a[sortKey], bv = b[sortKey];
        if (av === bv) return 0;
        if (av === undefined || av === null) return 1;
        if (bv === undefined || bv === null) return -1;
        const cmp = (typeof av === 'number' && typeof bv === 'number') ? av - bv : String(av).localeCompare(String(bv));
        return sortAsc ? cmp : -cmp;
      });
      tbody.replaceChildren(visible.map((doc) => {
        const tr = el('tr', { class: dirtyIds.has(doc.id) ? 'studio-row-dirty' : '' });
        for (const col of cols) {
          const val = doc[col.key];
          let cellEl;
          if (col.key === 'id') cellEl = el('span', { class: 'muted', text: '#' + val });
          else if (Array.isArray(col.node.enum)) {
            cellEl = el('select', { class: 'studio-input' }, col.node.enum.map((opt) => el('option', { value: String(opt), text: String(opt), selected: String(val ?? '') === String(opt) })));
            cellEl.addEventListener('change', () => { doc[col.key] = cellEl.value; dirtyIds.add(doc.id); tr.classList.add('studio-row-dirty'); updateTableDirtyUi(); });
          } else if (col.node.type === 'boolean') {
            cellEl = el('input', { type: 'checkbox', checked: Boolean(val) });
            cellEl.addEventListener('change', () => { doc[col.key] = cellEl.checked; dirtyIds.add(doc.id); tr.classList.add('studio-row-dirty'); updateTableDirtyUi(); });
          } else if (col.node.type === 'integer' || col.node.type === 'number') {
            cellEl = el('input', { type: 'number', class: 'studio-input', step: col.node.type === 'number' ? 'any' : '1', value: val == null ? '' : String(val) });
            cellEl.addEventListener('change', () => {
              if (cellEl.value === '') delete doc[col.key];
              else { const n = col.node.type === 'integer' ? parseInt(cellEl.value, 10) : parseFloat(cellEl.value); if (!Number.isNaN(n)) doc[col.key] = n; }
              dirtyIds.add(doc.id); tr.classList.add('studio-row-dirty'); updateTableDirtyUi();
            });
          } else {
            cellEl = el('input', { type: 'text', class: 'studio-input', value: val == null ? '' : String(val) });
            cellEl.addEventListener('input', () => { doc[col.key] = cellEl.value; dirtyIds.add(doc.id); tr.classList.add('studio-row-dirty'); updateTableDirtyUi(); });
          }
          tr.appendChild(el('td', {}, cellEl));
        }
        tr.appendChild(el('td', {}, el('button', { class: 'small', text: 'Edit', onclick: async () => { mode = 'form'; await loadDoc(doc.id); } })));
        return tr;
      }));
    }

    function renderHead() {
      const tr = el('tr');
      for (const col of cols) {
        const arrow = sortKey === col.key ? (sortAsc ? ' ▲' : ' ▼') : '';
        tr.appendChild(el('th', {}, el('button', {
          class: 'small ghost studio-sort-btn', text: col.key + arrow,
          onclick: () => { if (sortKey === col.key) sortAsc = !sortAsc; else { sortKey = col.key; sortAsc = true; } renderHead(); renderRows(); },
        })));
      }
      tr.appendChild(el('th', { text: '' }));
      thead.replaceChildren(tr);
    }

    filterInput.addEventListener('input', () => { filterText = filterInput.value; renderRows(); });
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
        updateTableDirtyUi();
      }
    });

    renderHead(); renderRows();
    tableHost.replaceChildren(
      el('div', { class: 'studio-table-toolbar' }, filterInput, exportCsvBtn, importCsvBtn, importCsvInput, dirtyBadge, saveAllBtn),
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
      formHost.hidden = true; editor.hidden = true;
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
          children.push(renderEventTreePreview(parsed, (updated) => {
            pushUndo(editor.value);
            editor.value = JSON.stringify(updated, null, 2);
            updateDirtyUi();
            syncModeVisibility();
          }));
        }
        if (currentCollection === 'weapon_sets') children.push(renderWeaponSetGraph(parsed));
        if (currentCollection === 'game.json') {
          const onVisualUpdate = (updated) => {
            pushUndo(editor.value);
            editor.value = JSON.stringify(updated, null, 2);
            updateDirtyUi();
            syncModeVisibility();
          };
          children.push(typeof renderInteractiveHudDesigner === 'function' ? renderInteractiveHudDesigner(parsed, onVisualUpdate) : renderHudPreviewBox(parsed));
          if (typeof renderFormulaCurvePanel === 'function') {
            children.push(renderFormulaCurvePanel(parsed, (updated) => {
              pushUndo(editor.value);
              editor.value = JSON.stringify(updated, null, 2);
              updateDirtyUi();
            }));
          }
        }
        children.push(renderSchemaForm(currentSchema, rootRef, parsed, (updated) => {
          pushUndo(editor.value);
          editor.value = JSON.stringify(updated, null, 2);
          updateDirtyUi();
        }));
        formHost.replaceChildren(...children);
      } catch {
        formHost.hidden = true; editor.hidden = false;
      }
    }
  }

  formModeBtn.addEventListener('click', () => { mode = 'form'; syncModeVisibility(); });
  tableModeBtn.addEventListener('click', () => { mode = 'table'; syncModeVisibility(); });
  jsonModeBtn.addEventListener('click', () => { mode = 'json'; syncModeVisibility(); });

  async function loadDoc(id) {
    currentId = id;
    if (currentCollection === 'game.json') {
      const raw = await api('/api/game-json');
      editor.value = savedText = JSON.stringify(raw, null, 2);
      setTargetText('Editing game.json');
    } else {
      const raw = await api('/api/content/' + encodeURIComponent(currentCollection) + '/' + id);
      editor.value = savedText = JSON.stringify(raw, null, 2);
      setTargetText('Editing ' + currentCollection + ' #' + id);
    }
    undoStack = []; redoStack = [];
    updateDirtyUi();
    syncModeVisibility();
  }

  async function loadCollection(col) {
    currentCollection = col;
    currentId = null;
    currentSchema = await fetchSchema(col);
    if ((col === 'events' || col === 'common_events') && typeof refreshSwitchVarRegistry === 'function') {
      refreshSwitchVarRegistry().catch(() => {});
    }
    if (col === 'game.json') {
      docList.replaceChildren(el('p', { class: 'muted', text: 'Editing root game.json rules.' }));
      await loadDoc(0);
      return;
    }
    docs = await api('/api/content?collection=' + encodeURIComponent(col));
    if (!docs.length) {
      docList.replaceChildren(el('p', { class: 'muted', text: 'No documents yet. Click + New.' }));
      editor.value = savedText = '';
      undoStack = []; redoStack = [];
      setTargetText('No document selected.');
      syncModeVisibility();
      return;
    }
    docList.replaceChildren(docs.map((d) => el('button', {
      class: 'small studio-item',
      text: '#' + d.id + ' ' + (d.name || ''),
      onclick: async () => {
        if (!confirmDiscardIfDirty()) return;
        try { await loadDoc(d.id); banner('', ''); } catch (e) { banner(e.message, 'error'); }
      },
    })));
    await loadDoc(docs[0].id);
  }

  selectCol.addEventListener('change', async () => {
    if (!confirmDiscardIfDirty()) { selectCol.value = currentCollection; return; }
    try { await loadCollection(selectCol.value); refreshTemplates(); banner('', ''); } catch (e) { banner(e.message, 'error'); }
  });

  const newBtn = el('button', {
    class: 'small', text: '+ New',
    onclick: () => {
      if (currentCollection === 'game.json' || !confirmDiscardIfDirty()) return;
      if (mode === 'table') mode = 'form';
      const nextId = docs.reduce((m, d) => Math.max(m, Number(d.id || 0)), 0) + 1;
      currentId = nextId;
      savedText = '';
      undoStack = []; redoStack = [];
      editor.value = JSON.stringify({ id: nextId, name: 'New ' + currentCollection.replace(/s$/, ''), schemaVersion: 2 }, null, 2);
      setTargetText('New ' + currentCollection + ' #' + nextId);
      syncModeVisibility();
    },
  });

  const dupBtn = el('button', {
    class: 'small', text: 'Duplicate',
    onclick: () => {
      if (currentCollection === 'game.json' || !editor.value.trim() || !confirmDiscardIfDirty()) return;
      try {
        const parsed = JSON.parse(editor.value);
        const nextId = docs.reduce((m, d) => Math.max(m, Number(d.id || 0)), 0) + 1;
        parsed.id = nextId;
        if (typeof parsed.name === 'string' && parsed.name.trim()) parsed.name = parsed.name + ' (Copy)';
        currentId = nextId; savedText = ''; undoStack = []; redoStack = [];
        if (mode === 'table') mode = 'form';
        editor.value = JSON.stringify(parsed, null, 2);
        setTargetText('Duplicated ' + currentCollection + ' #' + nextId);
        syncModeVisibility();
      } catch { banner('Cannot duplicate invalid JSON.', 'error'); }
    },
  });

  const tplSel = el('select', { class: 'workbench-input-sm' }, el('option', { value: '', text: '+ Template...' }));
  const refreshTemplates = () => {
    const tpls = STUDIO_TEMPLATES[currentCollection] || {};
    tplSel.replaceChildren(el('option', { value: '', text: '+ Template...' }), ...Object.keys(tpls).map((k) => el('option', { value: k, text: k })));
    tplSel.hidden = Object.keys(tpls).length === 0;
  };
  tplSel.addEventListener('change', () => {
    const name = tplSel.value; tplSel.value = '';
    if (!name || !confirmDiscardIfDirty()) return;
    const tpl = (STUDIO_TEMPLATES[currentCollection] || {})[name];
    if (!tpl) return;
    const nextId = docs.reduce((m, d) => Math.max(m, Number(d.id || 0)), 0) + 1;
    currentId = nextId; savedText = ''; undoStack = []; redoStack = [];
    if (mode === 'table') mode = 'form';
    editor.value = JSON.stringify({ id: nextId, name, schemaVersion: 2, ...tpl }, null, 2);
    setTargetText('New ' + name + ' #' + nextId);
    syncModeVisibility();
  });

  const saveBtn = el('button', {
    class: 'primary', text: 'Save & Hot-Reload',
    onclick: async () => {
      try {
        JSON.parse(editor.value);
        if (currentCollection === 'game.json') {
          const res = await apiRawPut('/api/game-json', editor.value);
          savedText = editor.value; updateDirtyUi(); banner(res.message, 'ok');
        } else {
          if (!currentId) throw new Error('Select a document or click + New first.');
          const res = await apiRawPut('/api/content/' + encodeURIComponent(currentCollection) + '/' + currentId, editor.value);
          delete CATALOG_CACHE[currentCollection];
          savedText = editor.value; updateDirtyUi(); banner(res.message, 'ok');
          await loadCollection(currentCollection);
        }
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });

  const deleteBtn = el('button', {
    class: 'small danger', text: 'Delete',
    onclick: async () => {
      if (currentCollection === 'game.json' || !currentId || !docs.some((d) => d.id === currentId)) return;
      if (!window.confirm('Delete ' + currentCollection + ' #' + currentId + ' permanently? References will be checked before removing.')) return;
      try {
        const res = await api('/api/content/' + encodeURIComponent(currentCollection) + '/' + currentId, 'DELETE');
        delete CATALOG_CACHE[currentCollection];
        banner(res.message || 'Deleted.', 'ok');
        await loadCollection(currentCollection);
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });

  render(el('div', { class: 'card' },
    el('h2', { text: 'No-Code Content Studio' }),
    el('p', { class: 'muted', text: 'Schema-driven forms with array repeaters, balance tables (CSV), undo/redo, dirty guards, templates, and live hot-reload.' }),
    el('div', { class: 'actions' }, selectCol, modeGroup, undoBtn, redoBtn, newBtn, dupBtn, deleteBtn, tplSel, saveBtn, targetLabel),
    studioGrid
  ));
  const jump = state.studioJump;
  state.studioJump = null;
  if (jump && jump.collection && STUDIO_COLLECTIONS.includes(jump.collection)) {
    currentCollection = jump.collection;
    selectCol.value = currentCollection;
  }
  await loadCollection(currentCollection);
  if (jump && jump.id) {
    try { await loadDoc(jump.id); } catch { /* ignore missing target */ }
  }
  refreshTemplates();
}
