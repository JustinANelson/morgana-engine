'use strict';
// The Morgana admin panel. Plain JavaScript, no libraries. Everything that comes from the server is put on the page with
// textContent (never as HTML), and the page's Content-Security-Policy forbids inline script and style.

const TOKEN_KEY = 'morgana-admin-token';
const REFRESH_MS = 5000;

const $ = (selector, root) => (root || document).querySelector(selector);

function el(tag, props, ...children) {
  const node = document.createElement(tag);
  for (const [key, value] of Object.entries(props || {})) {
    if (value === undefined || value === null || value === false) continue;
    if (key === 'class') node.className = value;
    else if (key === 'text') node.textContent = value;
    else if (key.startsWith('on')) node.addEventListener(key.slice(2), value);
    else node.setAttribute(key, value === true ? '' : value);
  }
  for (const child of children.flat()) {
    if (child === null || child === undefined || child === false) continue;
    node.append(child instanceof Node ? child : document.createTextNode(String(child)));
  }
  return node;
}

const state = { token: '', tab: 'overview', timer: null, consoleTimer: null, editing: false, lifecycle: null };
const consoleState = {
  level: 'ALL',
  filter: '',
  autoScroll: true,
  history: [],
  historyIndex: -1,
  lastVersion: -1,
  lastLevel: 'ALL',
  lastFilter: '',
  mounted: false,
};

function stored() {
  try { return sessionStorage.getItem(TOKEN_KEY) || ''; } catch (e) { return ''; }
}
function remember(token) {
  try { if (token) sessionStorage.setItem(TOKEN_KEY, token); else sessionStorage.removeItem(TOKEN_KEY); } catch (e) { /* storage may be blocked */ }
}

async function api(path, method, body) {
  const response = await fetch(path, {
    method: method || 'GET',
    headers: Object.assign({ Authorization: 'Bearer ' + state.token }, body ? { 'Content-Type': 'application/json' } : {}),
    body: body ? JSON.stringify(body) : undefined,
    cache: 'no-store',
  });
  let data = null;
  try { data = await response.json(); } catch (e) { /* an empty or non-JSON body */ }
  if (response.status === 401) {
    signOut('That token was not accepted.');
    throw new Error('unauthorized');
  }
  if (!response.ok) throw new Error((data && data.error) || ('Request failed (' + response.status + ')'));
  return data;
}

function banner(text, kind) {
  const node = $('#banner');
  node.textContent = text;
  node.className = 'banner' + (kind ? ' ' + kind : '');
  node.hidden = !text;
}

function when(ms) {
  return ms ? new Date(ms).toLocaleString() : '';
}

function duration(seconds) {
  const d = Math.floor(seconds / 86400), h = Math.floor((seconds % 86400) / 3600), m = Math.floor((seconds % 3600) / 60);
  return d ? d + ' d ' + h + ' h' : h ? h + ' h ' + m + ' min' : m + ' min';
}

function until(untilMillis) {
  return untilMillis ? 'until ' + when(untilMillis) : 'permanent';
}

// ----- sign in and out

function showLogin(show) {
  $('#login').hidden = !show;
  $('#view').hidden = show;
  $('#tabs').hidden = show;
  $('#signout').hidden = show;
  $('#server-state-pill').hidden = show;
}

function updateStatePill(lc) {
  const pill = $('#server-state-pill');
  if (!pill || !lc) return;
  pill.textContent = lc.running ? 'Running' : 'Stopped';
  pill.className = 'state-pill ' + (lc.running ? 'running' : 'stopped');
  pill.hidden = false;
}

function signOut(message) {
  state.token = '';
  state.lifecycle = null;
  consoleState.mounted = false;
  remember('');
  clearInterval(state.timer);
  state.timer = null;
  clearInterval(state.consoleTimer);
  state.consoleTimer = null;
  showLogin(true);
  banner(message || '', message ? 'error' : '');
  $('#token').value = '';
}

async function signIn(token) {
  state.token = token.trim();
  let lc = null;
  try {
    lc = await api('/api/lifecycle');
  } catch (e) {
    if (e.message !== 'unauthorized') { banner(e.message, 'error'); showLogin(true); }
    return;
  }
  state.lifecycle = lc;
  remember(state.token);
  banner('');
  showLogin(false);
  updateStatePill(lc);
  show(state.tab);
  clearInterval(state.timer);
  state.timer = setInterval(() => { if (!document.hidden && !state.editing) refresh(); }, REFRESH_MS);
}

// ----- tabs

const views = { overview, console: consoleView, players, reports, sanctions, audit, studio, world, profiler, tools };

function show(tab) {
  const leavingConsole = state.tab === 'console' && tab !== 'console';
  state.tab = tab;
  state.editing = false;
  if (leavingConsole) {
    consoleState.mounted = false;
    clearInterval(state.consoleTimer);
    state.consoleTimer = null;
  }
  for (const button of document.querySelectorAll('.tab')) button.classList.toggle('active', button.dataset.tab === tab);
  if (tab === 'console') {
    consoleState.mounted = false;
    clearInterval(state.consoleTimer);
    state.consoleTimer = setInterval(() => {
      if (!document.hidden && state.tab === 'console') pollConsoleLogs(false);
    }, 1500);
  }
  refresh();
}

async function refresh() {
  try {
    await views[state.tab]();
    updateBadges();
  } catch (e) {
    if (e.message !== 'unauthorized') banner(e.message, 'error');
  }
}

async function updateBadges() {
  try {
    const lc = await api('/api/lifecycle');
    state.lifecycle = lc;
    updateStatePill(lc);
    const players = $('#count-players'), reports = $('#count-reports');
    if (!lc.running) {
      players.hidden = true;
      reports.hidden = true;
      return;
    }
    const s = await api('/api/status');
    players.textContent = s.playersOnline; players.hidden = false;
    reports.textContent = s.openReports; reports.hidden = s.openReports === 0;
  } catch (e) { /* the view already reported it */ }
}

function render(...nodes) {
  const view = $('#view');
  view.replaceChildren(...nodes.flat().filter(Boolean));
}

function table(headers, rows, emptyText) {
  if (!rows.length) return el('p', { class: 'empty', text: emptyText });
  return el('div', { class: 'table-wrap' }, el('table', {},
    el('thead', {}, el('tr', {}, headers.map((h) => el('th', { text: h })))),
    el('tbody', {}, rows.map((cells) => el('tr', {}, cells.map((c) => el('td', {}, c)))))
  ));
}

function stat(label, value, warn) {
  return el('div', { class: 'stat' + (warn ? ' warn' : '') }, el('div', { class: 'value', text: String(value) }), el('div', { class: 'label', text: label }));
}

// ----- overview

async function runLifecycleAction(label, path, confirmText) {
  if (confirmText && !confirm(confirmText)) return;
  const buttons = document.querySelectorAll('.lifecycle-btn');
  buttons.forEach((b) => { b.disabled = true; });
  banner(label, '');
  try {
    const res = await api(path, 'POST');
    banner(res.message || 'Done.', 'ok');
    await refresh();
  } catch (e) {
    if (e.message !== 'unauthorized') banner(e.message, 'error');
    buttons.forEach((b) => { b.disabled = false; });
  }
}

function buildLifecycleCard(lc) {
  const pill = el('span', { class: 'state-pill ' + (lc.running ? 'running' : 'stopped'), text: lc.running ? 'Running' : 'Stopped' });
  const meta = el('div', { class: 'lifecycle-meta' },
    el('span', { class: 'lifecycle-title', text: lc.gameName || 'Morgana Server' }),
    pill,
    lc.portsSummary ? el('code', { text: lc.portsSummary }) : null
  );
  const actions = [];
  if (lc.canControl) {
    if (lc.running) {
      actions.push(
        el('button', { class: 'small lifecycle-btn', text: 'Save World', onclick: () => runLifecycleAction('Saving world...', '/api/lifecycle/save') }),
        el('button', { class: 'small lifecycle-btn', text: 'Reload Content', onclick: () => runLifecycleAction('Reloading content...', '/api/reload') }),
        el('button', { class: 'small lifecycle-btn', text: 'Restart', onclick: () => runLifecycleAction('Restarting server...', '/api/lifecycle/restart', 'Save and restart the game server? Connected players will be disconnected.') }),
        el('button', { class: 'small danger lifecycle-btn', text: 'Stop Server', onclick: () => runLifecycleAction('Stopping server...', '/api/lifecycle/stop', 'Save and stop the game server? Connected players will be disconnected.') })
      );
    } else {
      actions.push(
        el('button', { class: 'small primary lifecycle-btn', text: 'Start Server', onclick: () => runLifecycleAction('Starting server...', '/api/lifecycle/start') })
      );
    }
  }
  return el('div', { class: 'card' },
    el('div', { class: 'lifecycle-bar' },
      meta,
      actions.length ? el('div', { class: 'actions' }, actions) : el('span', { class: 'muted', text: 'Lifecycle control unavailable in embedded mode.' })
    )
  );
}

async function overview() {
  const lc = await api('/api/lifecycle');
  state.lifecycle = lc;
  updateStatePill(lc);
  const controlCard = buildLifecycleCard(lc);
  if (!lc.running) {
    render(
      controlCard,
      el('div', { class: 'card' },
        el('h2', { text: 'Game server is stopped' }),
        el('p', { class: 'muted', text: 'The Admin Workbench stays online so you can inspect logs, run console commands, and start the server back up whenever you are ready.' }),
        el('div', { class: 'actions' },
          lc.canControl ? el('button', { class: 'primary', text: 'Start Server', onclick: () => runLifecycleAction('Starting server...', '/api/lifecycle/start') }) : null,
          el('button', { text: 'Open Console & Logs', onclick: () => show('console') })
        )
      )
    );
    return;
  }
  const [s, samples] = await Promise.all([api('/api/status'), api('/api/metrics')]);
  const canvas = el('canvas', { width: '1000', height: '280', role: 'img', 'aria-label': 'Players online and tick time over the last hours' });
  render(
    controlCard,
    el('div', { class: 'stats' },
      stat('Players online', s.playersOnline),
      stat('Uptime', duration(s.uptimeSeconds)),
      stat('Tick (average)', s.tickAvgMs.toFixed(2) + ' ms', s.tickAvgMs > 25),
      stat('Tick (worst, last minute)', s.tickMaxMs.toFixed(1) + ' ms', s.tickMaxMs > 50),
      stat('Memory', s.heapUsedMb + ' / ' + s.heapMaxMb + ' MB', s.heapUsedMb > s.heapMaxMb * 0.9),
      stat('Open reports', s.openReports, s.openReports > 0),
      stat('Bans / mutes', s.activeBans + ' / ' + s.activeMutes),
      stat('Accounts / characters', s.accounts + ' / ' + s.characters),
      stat('Maps', s.maps),
    ),
    el('div', { class: 'card' },
      el('h2', { text: 'Players online and tick time' }), canvas,
      el('p', { class: 'legend', text: 'One sample a minute for the last three hours. Gold: players. Red: average tick time (the game runs at 20 ticks a second, so a tick must stay well under 50 ms).' })),
    s.disabledModules.length
      ? el('div', { class: 'card' }, el('h2', { text: 'Switched-off modules' }), el('p', { text: s.disabledModules.join(', ') }))
      : null
  );
  drawChart(canvas, samples);
}

// ----- console & logs

function formatLogTime(ms) {
  if (!ms) return '';
  const d = new Date(ms);
  const pad = (n) => String(n).padStart(2, '0');
  return pad(d.getHours()) + ':' + pad(d.getMinutes()) + ':' + pad(d.getSeconds());
}

async function pollConsoleLogs(force) {
  const out = $('#console-output');
  if (!out) return;
  try {
    const q = '/api/logs?level=' + encodeURIComponent(consoleState.level) + '&filter=' + encodeURIComponent(consoleState.filter) + '&limit=400';
    const data = await api(q);
    if (!force && data.version === consoleState.lastVersion && consoleState.level === consoleState.lastLevel && consoleState.filter === consoleState.lastFilter) {
      return;
    }
    consoleState.lastVersion = data.version;
    consoleState.lastLevel = consoleState.level;
    consoleState.lastFilter = consoleState.filter;
    if (!data.available) {
      out.replaceChildren(el('div', { class: 'log-line log-warn', text: 'Log buffer is not attached for this server mode.' }));
      return;
    }
    const entries = data.entries || [];
    if (!entries.length) {
      out.replaceChildren(el('div', { class: 'log-line log-debug', text: 'No matching log entries.' }));
      return;
    }
    const frag = document.createDocumentFragment();
    for (const entry of entries) {
      const lvl = String(entry.level || 'INFO').toUpperCase();
      const cls = lvl === 'ERROR' ? 'log-error' : lvl === 'WARN' ? 'log-warn' : (lvl === 'DEBUG' || lvl === 'TRACE') ? 'log-debug' : 'log-info';
      frag.appendChild(el('div', {
        class: 'log-line ' + cls,
        text: formatLogTime(entry.timestampMillis) + ' [' + lvl + '] ' + entry.logger + ': ' + entry.message,
      }));
    }
    out.replaceChildren(frag);
    if (consoleState.autoScroll) {
      out.scrollTop = out.scrollHeight;
    }
  } catch (e) {
    if (e.message !== 'unauthorized') banner(e.message, 'error');
  }
}

async function runConsoleCommand(raw) {
  const cmd = raw.trim();
  if (!cmd) return;
  if (consoleState.history[consoleState.history.length - 1] !== cmd) {
    consoleState.history.push(cmd);
  }
  consoleState.historyIndex = consoleState.history.length;
  try {
    const res = await api('/api/console', 'POST', { command: cmd });
    if (!res.ok) banner((res.lines || []).join(' ') || 'Command failed.', 'error');
    else banner((res.lines || []).slice(-1)[0] || 'Done.', 'ok');
    await pollConsoleLogs(true);
    updateBadges();
  } catch (e) {
    if (e.message !== 'unauthorized') banner(e.message, 'error');
  }
}

async function consoleView() {
  if (consoleState.mounted && $('#console-output')) {
    await pollConsoleLogs(false);
    return;
  }
  consoleState.mounted = true;
  state.editing = true; // keep focus & input across background refreshes

  const levelSel = el('select', { 'aria-label': 'Log level' },
    ['ALL', 'INFO', 'WARN', 'ERROR'].map((lvl) => el('option', { value: lvl, text: lvl, selected: consoleState.level === lvl }))
  );
  levelSel.addEventListener('change', () => {
    consoleState.level = levelSel.value;
    pollConsoleLogs(true);
  });

  const filterInp = el('input', { type: 'text', placeholder: 'Filter logs...', value: consoleState.filter, autocomplete: 'off' });
  let filterDebounce = null;
  filterInp.addEventListener('input', () => {
    consoleState.filter = filterInp.value;
    clearTimeout(filterDebounce);
    filterDebounce = setTimeout(() => pollConsoleLogs(true), 120);
  });

  const autoCheck = el('input', { type: 'checkbox', checked: consoleState.autoScroll });
  autoCheck.addEventListener('change', () => { consoleState.autoScroll = autoCheck.checked; });

  const clearBtn = el('button', {
    class: 'small',
    text: 'Clear',
    onclick: async () => {
      try {
        await api('/api/logs/clear', 'POST');
        await pollConsoleLogs(true);
      } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    },
  });

  const quickBtns = ['help', 'status', 'players', 'save', 'reload'].map((cmd) =>
    el('button', { class: 'small', text: cmd, onclick: () => runConsoleCommand(cmd) })
  );

  const output = el('div', { id: 'console-output', class: 'console-log', role: 'log', 'aria-live': 'polite' });

  const cmdInp = el('input', {
    type: 'text',
    placeholder: 'Enter console command (e.g. help, status, broadcast Hello, start, stop, restart)...',
    autocomplete: 'off',
    spellcheck: 'false',
  });
  cmdInp.addEventListener('keydown', (e) => {
    if (e.key === 'ArrowUp' && consoleState.history.length) {
      e.preventDefault();
      consoleState.historyIndex = Math.max(0, consoleState.historyIndex - 1);
      cmdInp.value = consoleState.history[consoleState.historyIndex] || '';
    } else if (e.key === 'ArrowDown' && consoleState.history.length) {
      e.preventDefault();
      consoleState.historyIndex = Math.min(consoleState.history.length, consoleState.historyIndex + 1);
      cmdInp.value = consoleState.historyIndex >= consoleState.history.length ? '' : consoleState.history[consoleState.historyIndex];
    }
  });

  const cmdForm = el('form', { class: 'console-cmd-form' },
    el('span', { class: 'console-prompt', text: '>' }),
    cmdInp,
    el('button', { type: 'submit', class: 'primary', text: 'Run' })
  );
  cmdForm.addEventListener('submit', async (e) => {
    e.preventDefault();
    const raw = cmdInp.value;
    cmdInp.value = '';
    await runConsoleCommand(raw);
    cmdInp.focus();
  });

  render(
    el('div', { class: 'card' },
      el('div', { class: 'console-toolbar' },
        levelSel,
        filterInp,
        el('label', { class: 'console-autoscroll' }, autoCheck, 'Auto-scroll'),
        clearBtn,
        el('span', { class: 'actions' }, quickBtns)
      ),
      output,
      cmdForm
    )
  );
  await pollConsoleLogs(true);
}

function drawChart(canvas, samples) {
  const ctx = canvas.getContext('2d');
  const styles = getComputedStyle(document.documentElement);
  const w = canvas.width, h = canvas.height, pad = 24;
  ctx.clearRect(0, 0, w, h);
  ctx.strokeStyle = styles.getPropertyValue('--line').trim();
  ctx.fillStyle = styles.getPropertyValue('--muted').trim();
  ctx.font = '20px system-ui, sans-serif';
  ctx.beginPath(); ctx.moveTo(pad, h - pad); ctx.lineTo(w - pad, h - pad); ctx.stroke();
  if (samples.length < 2) { ctx.fillText('Collecting samples (one a minute)...', pad + 10, h / 2); return; }
  const line = (values, max, color) => {
    ctx.strokeStyle = color; ctx.lineWidth = 3; ctx.beginPath();
    values.forEach((v, i) => {
      const x = pad + (i / (values.length - 1)) * (w - 2 * pad);
      const y = h - pad - (v / max) * (h - 2 * pad);
      if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();
  };
  const maxPlayers = Math.max(5, ...samples.map((x) => x.players));
  const maxTick = Math.max(50, ...samples.map((x) => x.tickAvgMs));
  line(samples.map((x) => x.players), maxPlayers, styles.getPropertyValue('--accent').trim());
  line(samples.map((x) => x.tickAvgMs), maxTick, styles.getPropertyValue('--danger').trim());
  ctx.fillStyle = styles.getPropertyValue('--muted').trim();
  ctx.fillText(maxPlayers + ' players', pad + 4, 22);
  ctx.fillText(maxTick.toFixed(0) + ' ms', w - pad - 70, 22);
}

// ----- players

function actionForm(title, fields, submitLabel, onSubmit, onCancel) {
  state.editing = true;
  const inputs = {};
  const form = el('form', { class: 'card form' },
    el('h2', { text: title }),
    el('div', { class: 'row' }, fields.map((f) => {
      inputs[f.name] = el('input', { id: 'f-' + f.name, type: 'text', placeholder: f.placeholder || '', value: f.value || '', maxlength: f.max || 200, autocomplete: 'off' });
      return el('div', {}, el('label', { for: 'f-' + f.name, text: f.label }), inputs[f.name]);
    }),
      el('button', { type: 'submit', class: 'primary', text: submitLabel }),
      el('button', { type: 'button', text: 'Cancel', onclick: () => { state.editing = false; onCancel(); } })),
  );
  form.addEventListener('submit', async (event) => {
    event.preventDefault();
    const values = {};
    for (const [name, input] of Object.entries(inputs)) values[name] = input.value;
    try {
      const result = await onSubmit(values);
      banner(result.message, 'ok');
    } catch (e) {
      if (e.message !== 'unauthorized') banner(e.message, 'error');
    }
    state.editing = false;
    refresh();
  });
  return form;
}

async function players() {
  const [list, accounts] = await Promise.all([api('/api/players'), api('/api/accounts')]);
  let form = null;
  let inspected = null;

  const renderInspector = () => {
    if (!inspected) return null;
    const itemInp = el('input', { type: 'number', class: 'workbench-input-sm', placeholder: 'Item ID', min: '1' });
    const amtInp = el('input', { type: 'number', class: 'workbench-input-sm', value: '1', min: '1', max: '9999' });
    const giveBtn = el('button', {
      class: 'small primary',
      text: 'Give Item',
      onclick: async () => {
        const id = parseInt(itemInp.value, 10);
        const amt = parseInt(amtInp.value, 10) || 1;
        if (!id) return;
        try {
          const res = await api('/api/players/give', 'POST', { name: inspected.name, itemId: id, amount: amt });
          banner(res.message, 'ok');
          inspected = await api('/api/inspect/player?name=' + encodeURIComponent(inspected.name));
          draw();
        } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
      },
    });
    const mapInp = el('input', { type: 'number', class: 'workbench-input-sm', value: String(inspected.mapId), min: '1' });
    const xInp = el('input', { type: 'number', class: 'workbench-input-sm', value: String(inspected.x), min: '0' });
    const yInp = el('input', { type: 'number', class: 'workbench-input-sm', value: String(inspected.y), min: '0' });
    const warpBtn = el('button', {
      class: 'small',
      text: 'Warp',
      onclick: async () => {
        try {
          const res = await api('/api/players/warp', 'POST', {
            name: inspected.name,
            mapId: parseInt(mapInp.value, 10) || inspected.mapId,
            x: parseInt(xInp.value, 10) || 0,
            y: parseInt(yInp.value, 10) || 0,
          });
          banner(res.message, 'ok');
          inspected = await api('/api/inspect/player?name=' + encodeURIComponent(inspected.name));
          draw();
        } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
      },
    });

    const vitalsStr = Object.entries(inspected.vitals || {}).map(([k, v]) => k + ': ' + v + '/' + ((inspected.maxVitals || {})[k] ?? '?')).join(' · ');
    const bagStr = (inspected.bag || []).map((s) => '#' + s.itemId + ' x' + s.amount).join(', ') || '(empty)';

    return el('div', { class: 'card' },
      el('div', { class: 'actions workbench-mb' },
        el('h2', { text: 'Inspecting ' + inspected.name + ' (Lv ' + inspected.level + ')' }),
        el('button', { class: 'small ghost', text: 'Close', onclick: () => { inspected = null; state.editing = false; draw(); } })
      ),
      el('p', { class: 'muted', text: 'Account: ' + inspected.account + ' · Map #' + inspected.mapId + ' (' + inspected.x + ', ' + inspected.y + ') · ' + vitalsStr }),
      el('div', { class: 'actions workbench-mb' }, itemInp, amtInp, giveBtn, mapInp, xInp, yInp, warpBtn),
      el('div', { class: 'inspector-grid' },
        el('div', {}, el('strong', { text: 'Bag' }), el('p', { class: 'muted', text: bagStr })),
        el('div', {}, el('strong', { text: 'Quests' }), el('pre', { class: 'workbench-pre', text: JSON.stringify(inspected.quests || {}, null, 2) })),
        el('div', {}, el('strong', { text: 'Variables' }), el('pre', { class: 'workbench-pre', text: JSON.stringify(inspected.variables || {}, null, 2) }))
      )
    );
  };

  const draw = () => render(
    el('div', { class: 'card' }, el('h2', { text: 'Online now (' + list.length + ')' }), table(
      ['Name', 'Level', 'Map', 'Tile', 'Access', ''],
      list.map((p) => [
        p.name, p.level, p.mapId, p.tileX + ', ' + p.tileY, p.access,
        el('span', { class: 'actions' },
          el('button', {
            class: 'small',
            text: 'Inspect',
            onclick: async () => {
              try {
                state.editing = true;
                inspected = await api('/api/inspect/player?name=' + encodeURIComponent(p.name));
                draw();
              } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
            },
          }),
          el('button', { class: 'small', text: 'Kick', onclick: () => ask('Kick ' + p.name, [{ name: 'reason', label: 'Reason' }], 'Kick', (v) => api('/api/players/kick', 'POST', { name: p.name, reason: v.reason })) }),
          el('button', { class: 'small', text: 'Mute', onclick: () => ask('Mute ' + p.name, [{ name: 'duration', label: 'For how long (30m, 12h, 7d, perm)', value: '30m', max: 8 }, { name: 'reason', label: 'Reason' }], 'Mute', (v) => api('/api/players/mute', 'POST', { name: p.name, duration: v.duration, reason: v.reason })) }),
          el('button', { class: 'small danger', text: 'Ban', onclick: () => ask('Ban ' + p.name, [{ name: 'duration', label: 'For how long (blank = permanent)', max: 8 }, { name: 'reason', label: 'Reason' }], 'Ban', (v) => api('/api/players/ban', 'POST', { name: p.name, duration: v.duration, reason: v.reason })) })
        ),
      ]),
      'Nobody is online.'
    )),
    renderInspector(),
    el('div', { class: 'card' },
      el('div', { class: 'actions workbench-mb' },
        el('h2', { text: 'Accounts (' + accounts.length + ')' }),
        el('button', {
          class: 'small primary',
          text: 'Create Account',
          onclick: () => ask(
            'Create Account',
            [{ name: 'username', label: 'Username' }, { name: 'password', label: 'Password (optional — blank for ticket-only)' }],
            'Create Account',
            (v) => api('/api/accounts', 'POST', { username: v.username, password: v.password })
          ),
        })
      ),
      table(
        ['Username', 'Access', 'Characters', 'Banned', ''],
        accounts.map((a) => [
          a.username,
          a.access,
          a.characters,
          a.banned ? 'Yes' : 'No',
          el('button', {
            class: 'small',
            text: 'Set Access',
            onclick: () => ask(
              'Set Access for ' + a.username,
              [{ name: 'access', label: 'Access (Player, Moderator, Developer, Admin)', value: a.access }],
              'Set Access',
              (v) => api('/api/accounts/access', 'POST', { username: a.username, access: v.access })
            ),
          }),
        ]),
        'No accounts yet.'
      )
    ),
    form
  );
  const ask = (title, fields, label, send) => {
    form = actionForm(title, fields, label, send, () => { form = null; draw(); });
    draw();
    $('input', form).focus();
  };
  draw();
}

// ----- reports

async function reports() {
  const list = await api('/api/reports');
  let form = null;
  const draw = () => render(
    el('div', { class: 'card' }, el('h2', { text: 'Open reports (' + list.length + ')' }), table(
      ['#', 'When', 'From', 'About', 'What happened', ''],
      list.map((r) => [
        r.id, when(r.atMillis), r.reporterName, r.targetName, r.reason,
        el('button', { class: 'small', text: 'Close', onclick: () => {
          form = actionForm('Close report #' + r.id, [{ name: 'note', label: 'Note (optional)' }], 'Close report', (v) => api('/api/reports/close', 'POST', { id: r.id, note: v.note }), () => { form = null; draw(); });
          draw(); $('input', form).focus();
        } }),
      ]),
      'No open reports.'
    )),
    form
  );
  draw();
}

// ----- bans and mutes

async function sanctions() {
  const [bans, mutes] = await Promise.all([api('/api/sanctions?kind=ban'), api('/api/sanctions?kind=mute')]);
  const lift = (kind, name) => async () => {
    try {
      const result = await api('/api/players/' + (kind === 'ban' ? 'unban' : 'unmute'), 'POST', { name });
      banner(result.message, 'ok');
    } catch (e) { if (e.message !== 'unauthorized') banner(e.message, 'error'); }
    refresh();
  };
  const block = (title, kind, list) => el('div', { class: 'card' }, el('h2', { text: title + ' (' + list.length + ')' }), table(
    ['Account', 'Until', 'By', 'Reason', ''],
    list.map((s) => [s.accountName, until(s.untilMillis), s.byName, s.reason, el('button', { class: 'small', text: 'Lift', onclick: lift(kind, s.accountName) })]),
    'None.'
  ));
  render(block('Bans', 'ban', bans), block('Mutes', 'mute', mutes));
}

// ----- audit log

async function audit() {
  const list = (await api('/api/audit?limit=200')).slice().reverse();
  render(el('div', { class: 'card' }, el('h2', { text: 'Moderation audit log (newest first)' }), table(
    ['When', 'Who', 'Action', 'About', 'Detail'],
    list.map((a) => [when(a.atMillis), a.actor, a.action, a.target, a.detail]),
    'Nothing logged yet.'
  )));
}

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
      ? hits.map((h) => el('div', { class: 'card' },
          el('strong', { text: h.kind + ': ' + (h.data.name || h.data.kind || h.data.id || '') }),
          el('pre', { class: 'muted workbench-pre', text: JSON.stringify(h.data, null, 2) })
        ))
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
  const legend = el('p', { class: 'legend', text: 'Blue circle = Player · Green square = NPC · Amber square = World Object · Gray dot = Drop' });
  const card = el('div', { class: 'card' },
    el('h2', { text: 'Live World Map Inspector' }),
    el('div', { class: 'actions workbench-mb' }, mapSel, refreshBtn, statsLabel),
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
  const [worldState, worldText] = await Promise.all([
    api('/api/world/state').catch(() => null),
    api('/api/world/text').catch(() => ({})),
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

  render(worldCard, wtCard, ticketForm, announce, reload);
}

// ----- start

document.addEventListener('DOMContentLoaded', () => {
  for (const button of document.querySelectorAll('.tab')) button.addEventListener('click', () => show(button.dataset.tab));
  $('#signout').addEventListener('click', () => signOut(''));
  $('#login-form').addEventListener('submit', (event) => { event.preventDefault(); signIn($('#token').value); });
  const saved = stored();
  if (saved) signIn(saved); else showLogin(true);
});
