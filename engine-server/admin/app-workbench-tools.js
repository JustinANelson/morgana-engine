'use strict';
// ----- Health (Playability Lint + Event Trace), Systems (Optional Modules), Snapshots & Live Atmosphere

function collectionToStudioKey(rawCol) {
  const s = String(rawCol || '').toLowerCase();
  const map = {
    maps: 'maps', map: 'maps',
    items: 'items', item: 'items',
    npcs: 'npcs', npc: 'npcs',
    spells: 'spells', spell: 'spells',
    quests: 'quests', quest: 'quests',
    shops: 'shops', shop: 'shops',
    recipes: 'recipes', recipe: 'recipes',
    resources: 'resources', resource: 'resources',
    classes: 'classes', class: 'classes',
    events: 'events', event: 'events',
    common_events: 'common_events', common_event: 'common_events',
    animations: 'animations', animation: 'animations',
    action_skills: 'action_skills', action_skill: 'action_skills',
    weapon_sets: 'weapon_sets', weapon_set: 'weapon_sets',
    tilesets: 'tilesets', tileset: 'tilesets',
  };
  return map[s] || null;
}

function permilleToClockText(pm) {
  const clamped = Math.max(0, Math.min(999, Number(pm) || 0));
  const totalMins = Math.floor((clamped / 1000) * 1440);
  const hh = String(Math.floor(totalMins / 60)).padStart(2, '0');
  const mm = String(totalMins % 60).padStart(2, '0');
  return hh + ':' + mm;
}

// ----- Health & Event Trace tab

async function health() {
  state.editing = true;
  let sevFilter = 'ALL';
  let traceEventId = '';
  let tracePlayer = '';
  let report = null;
  let traces = [];

  const lintWrap = el('div', { class: 'card' });
  const kpiWrap = el('div', { class: 'stats' });
  const traceWrap = el('div', { class: 'card' });

  function renderLint() {
    if (!report) {
      lintWrap.replaceChildren(el('h2', { text: 'Playability Lint' }), el('p', { class: 'muted', text: 'Playability lint unavailable.' }));
      kpiWrap.replaceChildren();
      return;
    }
    const st = report.stats || {};
    const allIssues = Array.isArray(report.issues) ? report.issues : [];
    const errCount = allIssues.filter((i) => i.severity === 'ERROR').length;
    kpiWrap.replaceChildren(
      stat((st.reachableMaps ?? 0) + ' / ' + (st.maps ?? 0), 'Reachable Maps'),
      stat((st.reachableTiles ?? 0) + ' / ' + (st.walkableTiles ?? 0), 'Reachable Tiles'),
      stat(st.obtainableItems ?? 0, 'Obtainable Items'),
      stat(st.chokePoints ?? 0, 'Choke Points'),
      stat(errCount, 'Errors', errCount > 0)
    );

    const filtered = sevFilter === 'ALL' ? allIssues : allIssues.filter((i) => i.severity === sevFilter);
    const sevBtns = [['ALL', 'All (' + allIssues.length + ')'], ['ERROR', 'Errors'], ['WARNING', 'Warnings'], ['INFO', 'Info']].map(([key, label]) =>
      el('button', {
        class: 'small' + (sevFilter === key ? ' primary' : ''),
        text: label,
        onclick: () => { sevFilter = key; renderLint(); },
      })
    );
    const rerunBtn = el('button', {
      class: 'small',
      text: 'Re-run Lint',
      onclick: async () => {
        try {
          report = await api('/api/lint/playability?severity=info');
          renderLint();
          banner('Playability lint refreshed.', 'ok');
        } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
      },
    });

    const rows = filtered.map((iss) => {
      const sev = String(iss.severity || 'INFO').toUpperCase();
      const sevCls = sev === 'ERROR' ? 'sev-error' : sev === 'WARNING' ? 'sev-warning' : 'sev-info';
      const targetParts = [];
      if (iss.collection) targetParts.push(String(iss.collection).toLowerCase());
      if (iss.id > 0) targetParts.push('#' + iss.id);
      if (iss.mapId > 0 && iss.collection !== 'MAPS') targetParts.push('(map ' + iss.mapId + ')');
      if (iss.x >= 0 && iss.y >= 0) targetParts.push('@' + iss.x + ',' + iss.y);
      const studioCol = collectionToStudioKey(iss.collection);
      const fixBtn = studioCol && iss.id > 0
        ? el('button', {
            class: 'small',
            text: 'Fix in Studio',
            onclick: () => { state.studioJump = { collection: studioCol, id: Number(iss.id) }; show('studio'); },
          })
        : '';
      return [
        el('span', { class: 'sev-pill ' + sevCls, text: sev }),
        el('code', { text: iss.code || '' }),
        targetParts.join(' '),
        iss.message || '',
        fixBtn,
      ];
    });

    lintWrap.replaceChildren(
      el('div', { class: 'actions workbench-mb' },
        el('h2', { text: 'Playability Lint' }),
        ...sevBtns,
        rerunBtn
      ),
      table(['Severity', 'Code', 'Target', 'Message', ''], rows, 'No playability issues match this filter.')
    );
  }

  function renderTrace() {
    const evInp = el('input', { type: 'number', class: 'workbench-input-sm', placeholder: 'Event ID', value: traceEventId });
    const plInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'Player name', value: tracePlayer });
    const refreshBtn = el('button', {
      class: 'small primary',
      text: 'Refresh Trace',
      onclick: async () => {
        traceEventId = evInp.value.trim();
        tracePlayer = plInp.value.trim();
        await fetchTrace();
        renderTrace();
      },
    });
    const rows = (traces || []).slice().reverse().map((t) => [
      t.tick ?? 0,
      el('span', { class: 'actions' },
        el('span', { text: '#' + t.eventId + ' ' + (t.eventName || '') }),
        t.eventId > 0 ? el('button', {
          class: 'small',
          text: 'Edit',
          onclick: () => { state.studioJump = { collection: 'events', id: Number(t.eventId) }; show('studio'); },
        }) : ''
      ),
      t.playerId || '',
      t.trigger || '',
      'Page ' + ((t.pageChosen ?? 0) + 1),
      (t.conditionChecks || []).join('; ') || '-',
      (t.commandsRun || []).join(' -> ') || '-',
    ]);
    traceWrap.replaceChildren(
      el('div', { class: 'actions workbench-mb' },
        el('h2', { text: 'Live Event Trace (' + rows.length + ')' }),
        evInp, plInp, refreshBtn
      ),
      table(['Tick', 'Event', 'Player', 'Trigger', 'Page', 'Conditions', 'Commands'], rows, 'No event executions traced yet.')
    );
  }

  async function fetchTrace() {
    const params = new URLSearchParams();
    if (traceEventId) params.set('eventId', traceEventId);
    if (tracePlayer) params.set('player', tracePlayer);
    params.set('limit', '64');
    traces = await api('/api/events/trace?' + params.toString()).catch(() => []);
  }

  render(kpiWrap, lintWrap, traceWrap);
  [report] = await Promise.all([
    api('/api/lint/playability?severity=info').catch(() => null),
    fetchTrace(),
  ]);
  renderLint();
  renderTrace();
}

// ----- Systems (Optional Modules) tab

async function systems() {
  state.editing = true;
  const data = await api('/api/modules');
  const modules = Array.isArray(data.modules) ? data.modules : [];
  const genreTitles = data.genreTitles || {};
  const enabledState = new Map(modules.map((m) => [m.id, Boolean(m.enabled)]));
  const byId = new Map(modules.map((m) => [m.id, m]));

  const container = el('div');

  function applyPreset(tag) {
    for (const m of modules) {
      enabledState.set(m.id, tag === 'ALL' ? true : (m.tags || []).includes(tag));
    }
    draw();
  }

  function draw() {
    const presetBtns = [
      el('button', { class: 'small', text: 'Enable All', onclick: () => applyPreset('ALL') }),
      ...Object.entries(genreTitles).map(([tag, title]) =>
        el('button', { class: 'small', text: title, onclick: () => applyPreset(tag) })
      ),
    ];

    const saveBtn = el('button', {
      class: 'primary small',
      text: 'Save Systems (Live)',
      onclick: async () => {
        const disabled = [...enabledState.entries()].filter(([, on]) => !on).map(([id]) => id);
        try {
          const res = await api('/api/modules', 'PUT', { disabled });
          banner(res.message || 'Systems saved.', 'ok');
        } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
      },
    });

    const groups = new Map();
    for (const m of modules) {
      const groupTag = (m.tags && m.tags.length) ? m.tags[0] : 'general';
      if (!groups.has(groupTag)) groups.set(groupTag, []);
      groups.get(groupTag).push(m);
    }

    const groupCards = [...groups.entries()].map(([tag, list]) => {
      const heading = genreTitles[tag] || 'General';
      const grid = el('div', { class: 'module-grid' }, list.map((m) => {
        const isOn = Boolean(enabledState.get(m.id));
        const missingReqs = isOn ? (m.requires || []).filter((r) => !enabledState.get(r)) : [];
        const chk = el('input', {
          type: 'checkbox',
          checked: isOn,
          onchange: () => { enabledState.set(m.id, chk.checked); draw(); },
        });
        return el('label', { class: 'module-item' },
          el('div', { class: 'module-head' },
            chk,
            el('strong', { text: m.displayName || m.id }),
            el('code', { class: 'muted', text: m.id })
          ),
          m.description ? el('span', { class: 'studio-field-hint', text: m.description }) : null,
          missingReqs.length
            ? el('span', {
                class: 'module-warn',
                text: 'Requires: ' + missingReqs.map((r) => byId.get(r)?.displayName || r).join(', '),
              })
            : null
        );
      }));
      return el('div', { class: 'card' }, el('h3', { text: heading }), grid);
    });

    container.replaceChildren(
      el('div', { class: 'card' },
        el('div', { class: 'actions workbench-mb' },
          el('h2', { text: 'Optional Gameplay Systems' }),
          saveBtn
        ),
        el('p', { class: 'muted', text: 'Changes are saved to server.json and applied live. Clients see updated HUD options after signing in again.' }),
        el('div', { class: 'actions' }, presetBtns)
      ),
      ...groupCards
    );
  }

  render(container);
  draw();
}

// ----- Playtest Checkpoints & Live Atmosphere cards (mounted inside Tools tab)

async function renderSnapshotsAndAtmosphereCards(reloadToolsFn) {
  const [snapshots, maps] = await Promise.all([
    api('/api/sim/snapshots').catch(() => []),
    api('/api/content?collection=maps').catch(() => []),
  ]);

  const snapName = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'checkpoint_1', maxlength: '40' });
  const saveSnapBtn = el('button', {
    class: 'small primary',
    text: 'Save Checkpoint',
    onclick: async () => {
      const name = snapName.value.trim();
      if (!name) { banner('Enter a checkpoint name.', 'error'); return; }
      try {
        const res = await api('/api/sim/snapshot', 'POST', { name });
        banner(res.message || 'Checkpoint saved.', 'ok');
        await reloadToolsFn();
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });
  const snapCard = el('div', { class: 'card' },
    el('h2', { text: 'Playtest Checkpoints (Snapshots)' }),
    el('div', { class: 'actions workbench-mb' }, snapName, saveSnapBtn),
    table(
      ['Name', 'World Tick', 'Captured', ''],
      (snapshots || []).map((s) => [
        s.name,
        s.worldTick,
        when(s.capturedAtMs),
        el('button', {
          class: 'small',
          text: 'Restore',
          onclick: async () => {
            if (!window.confirm('Restore world state to checkpoint "' + s.name + '"?')) return;
            try {
              const res = await api('/api/sim/restore', 'POST', { name: s.name });
              banner(res.message || 'Checkpoint restored.', 'ok');
              await reloadToolsFn();
            } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
          },
        }),
      ]),
      'No checkpoints saved yet.'
    )
  );

  const mapSel = el('select', { class: 'workbench-select' },
    (maps || []).map((m) => el('option', { value: String(m.id), text: '#' + m.id + ' ' + (m.name || '') }))
  );
  const weatherSel = el('select', { class: 'workbench-input-sm' },
    ['NONE', 'RAIN', 'SNOW', 'FOG', 'ASH'].map((w) => el('option', { value: w, text: w }))
  );
  const applyWeatherBtn = el('button', {
    class: 'small primary',
    text: 'Apply Weather',
    onclick: async () => {
      try {
        const res = await api('/api/world/weather', 'POST', {
          mapId: Number(mapSel.value || 1),
          weather: weatherSel.value,
        });
        banner(res.message || 'Weather updated.', 'ok');
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });

  const dayInp = el('input', { type: 'number', class: 'workbench-input-sm', placeholder: 'Day', min: '1' });
  const seasonInp = el('input', { type: 'text', class: 'workbench-input-sm', placeholder: 'Season (e.g. Spring)' });
  const timeLbl = el('code', { text: '08:00' });
  const timeSlider = el('input', {
    type: 'range', min: '0', max: '999', value: '333',
    oninput: () => { timeLbl.textContent = permilleToClockText(timeSlider.value); },
  });
  const setClockBtn = el('button', {
    class: 'small primary',
    text: 'Set Clock',
    onclick: async () => {
      try {
        const body = { timeOfDayPermille: Number(timeSlider.value) };
        if (dayInp.value.trim()) body.day = Number(dayInp.value);
        if (seasonInp.value.trim()) body.season = seasonInp.value.trim();
        const res = await api('/api/world/clock', 'POST', body);
        banner(res.message || 'Clock updated.', 'ok');
        await reloadToolsFn();
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });

  const atmoCard = el('div', { class: 'card' },
    el('h2', { text: 'Live Weather & World Clock' }),
    maps.length ? el('div', { class: 'actions workbench-mb' }, mapSel, weatherSel, applyWeatherBtn) : null,
    el('div', { class: 'actions' }, dayInp, seasonInp, timeSlider, timeLbl, setClockBtn)
  );

  return [snapCard, atmoCard];
}
