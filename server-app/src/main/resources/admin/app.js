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

const views = { overview, console: consoleView, players, reports, sanctions, audit, studio, assets: assetsView, world, atlas: atlasView, health, systems, profiler, tools };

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
      if (lc.webSocketPort > 0) {
        actions.push(el('a', {
          class: 'small ghost',
          target: '_blank',
          rel: 'noopener',
          href: 'http://' + window.location.hostname + ':' + lc.webSocketPort + '/wiki/',
          text: 'Game Wiki ↗',
        }));
      }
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

// ----- start

document.addEventListener('DOMContentLoaded', () => {
  for (const button of document.querySelectorAll('.tab')) button.addEventListener('click', () => show(button.dataset.tab));
  $('#signout').addEventListener('click', () => signOut(''));
  $('#login-form').addEventListener('submit', (event) => { event.preventDefault(); signIn($('#token').value); });
  const saved = stored();
  if (saved) signIn(saved); else showLogin(true);
});
