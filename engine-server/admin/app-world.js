'use strict';
// ----- world inspector

async function world() {
  state.editing = true;
  const maps = await api('/api/content?collection=maps');
  if (!maps.length) {
    render(el('div', { class: 'card' }, el('h2', { text: 'Live World Map Inspector' }), el('p', { class: 'muted', text: 'No maps found.' })));
    return;
  }

  let currentMapId = maps[0].id;
  let mapDetail = null;
  let mapStaticDoc = null;
  let selected = null;
  const mapSel = el('select', { id: 'world-map-sel', class: 'workbench-select' },
    maps.map((m) => el('option', { value: String(m.id), text: '#' + m.id + ' ' + (m.name || '') }))
  );
  const canvas = el('canvas', { class: 'world-canvas', width: '640', height: '420' });
  const detailBox = el('div', { class: 'world-inspector' }, el('p', { class: 'muted', text: 'Click any tile or entity on the map.' }));
  const statsLabel = el('span', { class: 'muted', text: '' });

  function drawWorld() {
    if (!mapDetail) return;
    const ctx = canvas.getContext('2d');
    const w = Math.max(1, mapDetail.width || 20);
    const h = Math.max(1, mapDetail.height || 20);
    const cw = canvas.width;
    const ch = canvas.height;
    const scale = Math.min(cw / w, ch / h);
    const ox = Math.floor((cw - w * scale) / 2);
    const oy = Math.floor((ch - h * scale) / 2);

    ctx.clearRect(0, 0, cw, ch);
    ctx.fillStyle = '#0f141e';
    ctx.fillRect(ox, oy, w * scale, h * scale);
    ctx.strokeStyle = '#283349';
    ctx.lineWidth = 1;
    ctx.strokeRect(ox, oy, w * scale, h * scale);

    // Subtle grid every 5 tiles
    ctx.strokeStyle = 'rgba(255,255,255,0.05)';
    for (let x = 5; x < w; x += 5) {
      ctx.beginPath(); ctx.moveTo(ox + x * scale, oy); ctx.lineTo(ox + x * scale, oy + h * scale); ctx.stroke();
    }
    for (let y = 5; y < h; y += 5) {
      ctx.beginPath(); ctx.moveTo(ox, oy + y * scale); ctx.lineTo(ox + w * scale, oy + y * scale); ctx.stroke();
    }

    const pt = (tx, ty) => ({ cx: ox + (tx + 0.5) * scale, cy: oy + (ty + 0.5) * scale });
    const r = Math.max(3, Math.min(8, scale * 0.35));

    // Static terrain overlays (blocked tiles & warps) underneath live entities
    if (mapStaticDoc?.tiles?.attributes && mapStaticDoc?.tiles?.attributeRows) {
      const attrs = mapStaticDoc.tiles.attributes;
      const rows = mapStaticDoc.tiles.attributeRows;
      for (let ty = 0; ty < Math.min(h, rows.length); ty++) {
        const cols = String(rows[ty]).split(',');
        for (let tx = 0; tx < Math.min(w, cols.length); tx++) {
          const idx = Number(cols[tx] || 0);
          if (idx <= 0 || idx > attrs.length) continue;
          const a = attrs[idx - 1];
          const t = a?._type || a?.type;
          if (t === 'blocked') {
            ctx.fillStyle = 'rgba(148, 163, 184, 0.22)';
            ctx.fillRect(ox + tx * scale, oy + ty * scale, Math.max(1, scale), Math.max(1, scale));
          } else if (t === 'warp') {
            const { cx, cy } = pt(tx, ty);
            ctx.fillStyle = '#c084fc';
            ctx.beginPath();
            ctx.moveTo(cx, cy - r); ctx.lineTo(cx + r, cy);
            ctx.lineTo(cx, cy + r); ctx.lineTo(cx - r, cy);
            ctx.closePath(); ctx.fill();
          }
        }
      }
    }

    for (const d of mapDetail.drops || []) {
      const { cx, cy } = pt(d.x, d.y);
      ctx.fillStyle = '#94a3b8';
      ctx.beginPath(); ctx.arc(cx, cy, Math.max(2, r * 0.6), 0, Math.PI * 2); ctx.fill();
    }
    for (const o of mapDetail.objects || []) {
      const { cx, cy } = pt(o.x, o.y);
      ctx.fillStyle = '#f59e0b';
      ctx.fillRect(cx - r * 0.7, cy - r * 0.7, r * 1.4, r * 1.4);
    }
    for (const n of mapDetail.npcs || []) {
      const { cx, cy } = pt(n.x, n.y);
      ctx.fillStyle = '#4ade80';
      ctx.fillRect(cx - r, cy - r, r * 2, r * 2);
    }
    for (const p of mapDetail.players || []) {
      const { cx, cy } = pt(p.x, p.y);
      ctx.fillStyle = '#38bdf8';
      ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill();
      ctx.fillStyle = '#f8fafc';
      ctx.font = '11px system-ui, sans-serif';
      ctx.fillText(p.name || 'Player', cx + r + 3, cy + 4);
    }
  }

  function showDetail(tileX, tileY) {
    if (!mapDetail) return;
    const hits = [];
    for (const p of mapDetail.players || []) {
      if (Math.abs(p.x - tileX) <= 1 && Math.abs(p.y - tileY) <= 1) hits.push({ kind: 'Player', data: p });
    }
    for (const n of mapDetail.npcs || []) {
      if (Math.abs(n.x - tileX) <= 1 && Math.abs(n.y - tileY) <= 1) hits.push({ kind: 'NPC', data: n });
    }
    for (const o of mapDetail.objects || []) {
      if (Math.abs(o.x - tileX) <= 1 && Math.abs(o.y - tileY) <= 1) hits.push({ kind: 'Object', data: o });
    }

    const warpName = el('input', { type: 'text', placeholder: 'Player name', class: 'workbench-input-sm' });
    const warpBtn = el('button', {
      class: 'small primary',
      text: 'Warp to (' + tileX + ',' + tileY + ')',
      onclick: async () => {
        if (!warpName.value.trim()) return;
        try {
          const res = await api('/api/players/warp', 'POST', { name: warpName.value.trim(), mapId: currentMapId, x: tileX, y: tileY });
          banner(res.message || 'Warped.', 'ok');
          await loadMap();
        } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
      },
    });

    const items = hits.length
      ? hits.map((h) => {
          const editCol = h.kind === 'NPC' ? 'npcs' : null;
          const editId = h.data.npcId || h.data.id || 0;
          const editBtn = editCol && editId > 0
            ? el('button', {
                class: 'small', type: 'button', text: 'Edit in Studio',
                onclick: () => { state.studioJump = { collection: editCol, id: Number(editId) }; show('studio'); },
              })
            : '';
          return el('div', { class: 'card' },
            el('div', { class: 'actions workbench-mb' },
              el('strong', { text: h.kind + ': ' + (h.data.name || h.data.kind || h.data.id || '') }),
              editBtn
            ),
            el('pre', { class: 'muted workbench-pre', text: JSON.stringify(h.data, null, 2) })
          );
        })
      : [el('p', { class: 'muted', text: 'Empty tile (' + tileX + ', ' + tileY + ').' })];

    detailBox.replaceChildren(
      el('div', { class: 'actions workbench-mb' }, warpName, warpBtn),
      ...items
    );
  }

  canvas.addEventListener('click', (ev) => {
    if (!mapDetail) return;
    const rect = canvas.getBoundingClientRect();
    const px = (ev.clientX - rect.left) * (canvas.width / rect.width);
    const py = (ev.clientY - rect.top) * (canvas.height / rect.height);
    const w = Math.max(1, mapDetail.width || 20);
    const h = Math.max(1, mapDetail.height || 20);
    const scale = Math.min(canvas.width / w, canvas.height / h);
    const ox = Math.floor((canvas.width - w * scale) / 2);
    const oy = Math.floor((canvas.height - h * scale) / 2);
    const tx = Math.max(0, Math.min(w - 1, Math.floor((px - ox) / scale)));
    const ty = Math.max(0, Math.min(h - 1, Math.floor((py - oy) / scale)));
    selected = { tx, ty };
    showDetail(tx, ty);
  });

  async function loadMap() {
    mapDetail = await api('/api/inspect/map?mapId=' + encodeURIComponent(currentMapId));
    try { mapStaticDoc = await api('/api/content/maps/' + encodeURIComponent(currentMapId)); } catch { mapStaticDoc = null; }
    statsLabel.textContent = (mapDetail.width + 'x' + mapDetail.height)
      + ' · ' + (mapDetail.players?.length || 0) + ' player(s), '
      + (mapDetail.npcs?.length || 0) + ' NPC(s), '
      + (mapDetail.objects?.length || 0) + ' object(s)';
    drawWorld();
    if (selected) showDetail(selected.tx, selected.ty);
  }

  mapSel.addEventListener('change', async () => {
    currentMapId = Number(mapSel.value);
    selected = null;
    try { await loadMap(); } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
  });

  const refreshBtn = el('button', { class: 'small', text: 'Refresh', onclick: () => loadMap().catch((e) => banner(e.message, 'error')) });
  const editMapBtn = el('button', { class: 'small', text: 'Edit Map in Studio', onclick: () => { state.studioJump = { collection: 'maps', id: currentMapId }; show('studio'); } });
  const legend = el('p', { class: 'legend', text: 'Blue circle = Player · Green square = NPC · Amber square = World Object · Purple diamond = Warp · Slate = Blocked · Gray dot = Drop' });
  const card = el('div', { class: 'card' },
    el('h2', { text: 'Live World Map Inspector' }),
    el('div', { class: 'actions workbench-mb' }, mapSel, refreshBtn, editMapBtn, statsLabel),
    el('div', { class: 'world-layout' }, el('div', {}, canvas, legend), detailBox)
  );
  render(card);
  await loadMap();
}

// ----- profiler & errors

async function profiler() {
  const [prof, errs] = await Promise.all([api('/api/profile'), api('/api/errors?limit=100')]);
  const sections = [...(prof.sections || [])].sort((a, b) => b.p95Us - a.p95Us);
  const maxP95 = Math.max(100, ...sections.map((s) => s.p95Us));

  const kpis = el('div', { class: 'stats' }, [
    stat(prof.tickCount || 0, 'Profiled Ticks'),
    stat(sections.length, 'Systems & Lua Hooks'),
    stat((prof.maps || []).length, 'Active Maps'),
    stat(errs.length, 'Recent Errors', errs.length > 0),
  ]);

  const secCard = el('div', { class: 'card' },
    el('h2', { text: 'System & Lua Hook Timings' }),
    table(
      ['Section', 'Count', 'Avg (µs)', 'P95 (µs)', 'Max (µs)', 'Load'],
      sections.map((s) => {
        const bar = el('progress', { class: 'workbench-bar', max: String(maxP95), value: String(s.p95Us) });
        const nameEl = s.p95Us > 1000 ? el('span', { class: 'warn-text', text: s.name }) : s.name;
        return [nameEl, s.count, s.avgUs.toFixed(1), s.p95Us.toFixed(1), s.maxUs.toFixed(1), bar];
      }),
      'No profiler samples recorded yet.'
    )
  );

  const mapCard = el('div', { class: 'card' },
    el('h2', { text: 'Map Population' }),
    table(
      ['Map', 'Players', 'NPCs', 'Objects', 'Drops'],
      (prof.maps || []).map((m) => ['#' + m.mapId + ' ' + m.name, m.players, m.npcs, m.worldObjects, m.groundItems]),
      'No active maps.'
    )
  );

  const errCard = el('div', { class: 'card' },
    el('h2', { text: 'Recent Errors & Script Failures (' + errs.length + ')' }),
    table(
      ['Time', 'Source', 'Message'],
      [...errs].reverse().map((e) => [when(e.atMillis), e.source, e.message]),
      'No errors recorded.'
    )
  );

  render(kpis, secCard, mapCard, errCard);
}

// ----- tools

async function tools() {
  state.editing = true; // keep typed text when the page refreshes
  const [worldState, worldText, extraCards] = await Promise.all([
    api('/api/world/state').catch(() => null),
    api('/api/world/text').catch(() => ({})),
    typeof renderSnapshotsAndAtmosphereCards === 'function' ? renderSnapshotsAndAtmosphereCards(tools) : Promise.resolve([]),
  ]);

  const message = el('input', { id: 'announce', type: 'text', maxlength: '300', placeholder: 'Server restarting in five minutes', autocomplete: 'off' });
  const announce = el('form', { class: 'card form' },
    el('h2', { text: 'Announce to everyone online' }),
    el('div', { class: 'row' }, el('div', {}, el('label', { for: 'announce', text: 'Message' }), message), el('button', { type: 'submit', class: 'primary', text: 'Send' })));
  announce.addEventListener('submit', async (event) => {
    event.preventDefault();
    try {
      const result = await api('/api/broadcast', 'POST', { message: message.value });
      banner(result.message, 'ok');
      message.value = '';
    } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
  });

  const reload = el('div', { class: 'card' },
    el('h2', { text: 'Reload world content' }),
    el('p', { class: 'muted', text: 'Reads the content files from disk and applies them if they are all valid. Players stay connected.' }),
    el('button', { class: 'primary', text: 'Reload content', onclick: async () => {
      try { banner((await api('/api/reload', 'POST')).message, 'ok'); } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    } }));

  const worldCard = worldState ? el('div', { class: 'card' },
    el('h2', { text: 'Live World Clock & Flags' }),
    el('p', {
      class: 'muted',
      text: 'Tick ' + worldState.worldTick
        + (worldState.clockText ? ' · ' + worldState.clockText + ' (' + worldState.season + ' Day ' + worldState.dayOfSeason + ', Year ' + worldState.year + ', ' + worldState.phase + ')' : '')
        + ' · ' + worldState.worldTextCount + ' world_text key(s)',
    }),
    el('div', { class: 'actions workbench-mb' },
      [100, 600, 1200].map((n) => el('button', {
        class: 'small',
        text: 'Advance +' + n + ' ticks',
        onclick: async () => {
          try {
            const res = await api('/api/world/advance-ticks', 'POST', { ticks: n });
            banner(res.message, 'ok');
            await tools();
          } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
        },
      }))
    ),
    Object.keys(worldState.flags || {}).length
      ? el('div', { class: 'actions' }, Object.entries(worldState.flags).map(([flagId, on]) =>
          el('button', {
            class: 'small flag-pill ' + (on ? 'flag-on' : 'flag-off'),
            text: flagId + ': ' + (on ? 'ON' : 'OFF'),
            onclick: async () => {
              try {
                const res = await api('/api/world/flag', 'POST', { id: flagId, value: !on });
                banner(res.message, 'ok');
                await tools();
              } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
            },
          })
        ))
      : el('p', { class: 'muted', text: 'No worldFlags declared in game.json.' })
  ) : null;

  const wtKey = el('input', { type: 'text', class: 'workbench-select', placeholder: 'key (e.g. ship:paid_day)' });
  const wtVal = el('input', { type: 'text', placeholder: 'value (blank to delete)' });
  const wtSetBtn = el('button', {
    class: 'small primary',
    text: 'Set / Delete',
    onclick: async () => {
      if (!wtKey.value.trim()) return;
      try {
        const res = await api('/api/world/text', 'PUT', { key: wtKey.value.trim(), value: wtVal.value });
        banner(res.message, 'ok');
        await tools();
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });
  const wtCard = el('div', { class: 'card' },
    el('h2', { text: 'Live world_text Browser & Editor (' + Object.keys(worldText || {}).length + ')' }),
    el('div', { class: 'actions workbench-mb' }, wtKey, wtVal, wtSetBtn),
    table(
      ['Key', 'Value', ''],
      Object.entries(worldText || {}).map(([k, v]) => [
        k, v,
        el('button', { class: 'small', text: 'Edit', onclick: () => { wtKey.value = k; wtVal.value = v; wtVal.focus(); } }),
      ]),
      'No world_text entries.'
    )
  );

  const ticketUser = el('input', { id: 'ticket-user', type: 'text', placeholder: 'Account username', autocomplete: 'off' });
  const ticketOut = el('pre', { class: 'workbench-pre', hidden: true });
  const ticketForm = el('form', { class: 'card form' },
    el('h2', { text: 'Mint Dev Login Ticket' }),
    el('div', { class: 'row' },
      el('div', {}, el('label', { for: 'ticket-user', text: 'Username' }), ticketUser),
      el('button', { type: 'submit', class: 'primary', text: 'Mint Ticket' })),
    ticketOut
  );
  ticketForm.addEventListener('submit', async (event) => {
    event.preventDefault();
    try {
      const res = await api('/api/tickets', 'POST', { username: ticketUser.value.trim(), ttlSeconds: 600 });
      ticketOut.hidden = false;
      ticketOut.textContent = 'Ticket: ' + res.ticket + ' (expires in ' + res.expiresInSeconds + 's)\nCLI: morgana_client.exe --ticket ' + res.ticket;
      banner('Minted login ticket for ' + res.username + '.', 'ok');
    } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
  });

  render(worldCard, ...(extraCards || []), wtCard, ticketForm, announce, reload);
}
