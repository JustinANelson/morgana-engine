'use strict';
// ----- schema resolution, generic repeater form renderer, event tree preview & HUD previewer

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
  [/resourceId$/i, 'resources'],
  [/animationId$/i, 'animations'],
  [/eventId$/i, 'events'],
  [/commonEventId$/i, 'common_events'],
  [/skillId$/i, 'action_skills'],
  [/tilesetId$/i, 'tilesets'],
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

function defaultValueForSchema(rootSchema, schemaNode) {
  const node = resolveSchemaNode(rootSchema, schemaNode);
  if (Array.isArray(node.enum) && node.enum.length) return node.enum[0];
  if (node.const !== undefined) return node.const;
  if (node.type === 'boolean') return false;
  if (node.type === 'integer' || node.type === 'number') return node.minimum ?? 0;
  if (node.type === 'string') return '';
  if (node.type === 'array') return [];
  if (node.type === 'object') {
    const obj = {};
    for (const reqKey of node.required || []) {
      const prop = node.properties?.[reqKey];
      obj[reqKey] = prop ? defaultValueForSchema(rootSchema, prop) : '';
    }
    return obj;
  }
  return '';
}

function renderArrayRepeater(rootSchema, itemSchema, value, onChange, fieldName) {
  const items = Array.isArray(value) ? value.map((v) => v) : [];
  const wrap = el('div', { class: 'studio-repeater' });
  const rowsHost = el('div', { class: 'studio-repeater-rows' });

  const emit = () => onChange(items.slice());

  const rebuild = () => {
    rowsHost.replaceChildren(...items.map((entry, idx) => {
      const row = el('div', { class: 'studio-repeater-row' });
      const head = el('div', { class: 'studio-repeater-head' },
        el('span', { class: 'muted', text: '#' + (idx + 1) }),
        el('button', {
          class: 'small', type: 'button', text: '^', disabled: idx === 0,
          onclick: () => {
            if (idx === 0) return;
            [items[idx - 1], items[idx]] = [items[idx], items[idx - 1]];
            emit(); rebuild();
          },
        }),
        el('button', {
          class: 'small', type: 'button', text: 'v', disabled: idx >= items.length - 1,
          onclick: () => {
            if (idx >= items.length - 1) return;
            [items[idx], items[idx + 1]] = [items[idx + 1], items[idx]];
            emit(); rebuild();
          },
        }),
        el('button', {
          class: 'small danger', type: 'button', text: 'Remove',
          onclick: () => { items.splice(idx, 1); emit(); rebuild(); },
        })
      );
      const editor = renderSchemaForm(rootSchema, itemSchema, entry, (next) => {
        items[idx] = next;
        emit();
      }, fieldName);
      row.append(head, editor);
      return row;
    }));
  };

  const addBtn = el('button', {
    class: 'small', type: 'button', text: '+ Add item',
    onclick: () => {
      items.push(defaultValueForSchema(rootSchema, itemSchema));
      emit();
      rebuild();
    },
  });

  rebuild();
  wrap.append(rowsHost, addBtn);
  return wrap;
}

function renderSchemaForm(rootSchema, schemaNode, value, onChange, fieldName = '') {
  const node = resolveSchemaNode(rootSchema, schemaNode);
  if (node.type === 'object' && node.properties) {
    const obj = (value && typeof value === 'object' && !Array.isArray(value)) ? { ...value } : {};
    const requiredSet = new Set(Array.isArray(node.required) ? node.required : []);
    const wrap = el('div', { class: 'studio-form-group' });
    for (const [propKey, propSchema] of Object.entries(node.properties)) {
      const resolved = resolveSchemaNode(rootSchema, propSchema);
      const val = obj[propKey];
      const isReq = requiredSet.has(propKey);
      const desc = propSchema?.description || resolved?.description || '';
      const updateProp = (nextVal) => {
        if (nextVal === undefined) delete obj[propKey];
        else obj[propKey] = nextVal;
        onChange(obj);
      };
      const labelText = isReq ? propKey + ' *' : propKey;
      const hintEl = desc ? el('span', { class: 'studio-field-hint', text: desc }) : null;

      if ((resolved.type === 'object' && resolved.properties) || (resolved.type === 'array' && resolved.items)) {
        const countTag = Array.isArray(val) ? ' (' + val.length + ')' : '';
        const det = el('details', { class: 'studio-details' },
          el('summary', { text: labelText + countTag, title: desc || undefined }),
          hintEl || '',
          renderSchemaForm(rootSchema, resolved, val, updateProp, propKey)
        );
        wrap.appendChild(det);
      } else {
        const lblWrap = el('div', { class: 'studio-label-wrap' },
          el('label', { class: 'studio-label', text: labelText, title: desc || undefined }),
          hintEl || ''
        );
        const row = el('div', { class: 'studio-field' },
          lblWrap,
          renderSchemaForm(rootSchema, resolved, val, updateProp, propKey)
        );
        wrap.appendChild(row);
      }
    }
    return wrap;
  }
  if (node.type === 'array' && node.items) {
    const resolvedItem = resolveSchemaNode(rootSchema, node.items);
    if (!Array.isArray(resolvedItem.oneOf)) {
      return renderArrayRepeater(rootSchema, node.items, value, onChange, fieldName);
    }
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
    if (typeof node.minimum === 'number') attrs.min = String(node.minimum);
    if (typeof node.maximum === 'number') attrs.max = String(node.maximum);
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
    const attrs = { type: 'text', class: 'studio-input', value: value == null ? '' : String(value) };
    if (typeof node.minLength === 'number') attrs.minlength = String(node.minLength);
    if (typeof node.maxLength === 'number') attrs.maxlength = String(node.maxLength);
    const inp = el('input', attrs);
    inp.addEventListener('input', () => onChange(inp.value));
    return inp;
  }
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

function summarizeEventCommand(c) {
  const t = c?._type || c?.pkt || 'cmd';
  if (t === 'dialogue') return (c.speakerName || 'NPC') + ': "' + (c.text || '') + '"';
  if (t === 'if') return 'IF ' + (c.condition?.type || '') + ' ' + (c.condition?.key || c.condition?.quest || c.condition?.targetId || '');
  if (t === 'open_shop') return 'Open Shop #' + c.shopId;
  if (t === 'open_bank') return 'Open Bank';
  if (t === 'open_crafting') return 'Open Crafting (' + (c.stationType || 'ANYWHERE') + ')';
  if (t === 'start_quest' || t === 'complete_quest') return t + ' #' + c.questId;
  if (t === 'give_item' || t === 'take_item') return t + ' #' + c.itemId + ' x' + (c.amount ?? 1);
  if (t === 'give_xp') return 'Give XP +' + (c.amount ?? 0);
  if (t === 'teach_spell') return 'Teach Spell #' + c.spellId;
  if (t === 'warp_player') return 'Warp -> Map #' + c.mapId + ' (' + c.tileX + ',' + c.tileY + ')';
  if (t === 'set_switch') return 'Switch ' + (c.switchId || '') + ' = ' + Boolean(c.value);
  if (t === 'set_variable') return 'Var ' + (c.variableId || '') + ' = ' + (c.value ?? 0);
  if (t === 'add_variable') return 'Var ' + (c.variableId || '') + ' += ' + (c.delta ?? 1);
  if (t === 'play_sound') return 'Sound: ' + (c.soundId || '');
  if (t === 'play_music') return 'Music: ' + (c.trackId || '');
  if (t === 'wait') return 'Wait ' + (c.ticks ?? 0) + ' ticks';
  if (t === 'run_common_event') return 'Run Common Event #' + c.commonEventId;
  if (t === 'heal_player') return 'Heal Full';
  if (t === 'message') return 'Message: ' + (c.text || '');
  if (t === 'label') return 'Label: ' + (c.name || '');
  if (t === 'jump_to_label') return 'Jump -> ' + (c.name || '');
  if (t === 'stop') return 'Stop Event';
  return t;
}

function renderEventTreePreview(doc) {
  const pages = Array.isArray(doc?.pages) ? doc.pages : [{ commands: doc?.commands || [] }];
  const renderCmdList = (cmds, depth) => {
    const box = el('div', { class: depth > 0 ? 'event-tree-branch' : '' });
    for (const c of cmds || []) {
      const t = c?._type || c?.pkt || 'cmd';
      box.appendChild(el('div', { class: 'event-node', text: summarizeEventCommand(c) }));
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
      if (t === 'loop' && Array.isArray(c.commands) && c.commands.length) {
        box.appendChild(renderCmdList(c.commands, depth + 1));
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
