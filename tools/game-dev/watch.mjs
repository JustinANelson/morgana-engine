import fs from 'node:fs';
import path from 'node:path';
import { checkGame } from './check.mjs';
import { compileDialoguePath } from './dlg-compile.mjs';

function resolveAdminToken(opts) {
  if (opts.token) return opts.token;
  if (opts.dataDir) {
    const tokenPath = path.join(path.resolve(opts.dataDir), 'admin-token.txt');
    if (fs.existsSync(tokenPath)) {
      return fs.readFileSync(tokenPath, 'utf8').trim();
    }
  }
  return null;
}

function readReloadStatus(absGame) {
  const statusFile = path.join(absGame, '.reload-status.json');
  if (!fs.existsSync(statusFile)) return null;
  try {
    const stat = fs.statSync(statusFile);
    if (Date.now() - stat.mtimeMs > 15_000) return null;
    return JSON.parse(fs.readFileSync(statusFile, 'utf8'));
  } catch {
    return null;
  }
}

/**
 * Runs a single compile + check + optional live `/api/reload` pass.
 */
export async function runWatchPass(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const compiled = { dialogues: [] };

  if (opts.dialoguesDir && fs.existsSync(opts.dialoguesDir)) {
    const eventsOut = path.join(absGame, 'data', 'events');
    const res = compileDialoguePath(opts.dialoguesDir, eventsOut, { force: Boolean(opts.force) });
    compiled.dialogues = res.compiled;
  }

  const check = checkGame(absGame);
  let reloaded = null;
  let reloadStatus = null;

  if (check.ok && opts.adminUrl) {
    const token = resolveAdminToken(opts);
    if (token) {
      const url = `${opts.adminUrl.replace(/\/$/, '')}/api/reload`;
      try {
        const resp = await fetch(url, {
          method: 'POST',
          headers: { Authorization: `Bearer ${token}` },
        });
        reloaded = { ok: resp.ok, status: resp.status, body: await resp.text() };
        reloadStatus = readReloadStatus(absGame);
      } catch (err) {
        reloaded = { ok: false, error: err.message };
      }
    } else {
      reloaded = { ok: false, error: 'Missing admin token (--token or --data)' };
    }
  }

  return { check, compiled, reloaded, reloadStatus };
}

function watchTargetSafe(target, isDir, onEvent, watchers) {
  try {
    watchers.push(fs.watch(target, { recursive: isDir }, onEvent));
  } catch {
    // Fallback for platforms where recursive fs.watch is unsupported (older Linux kernels).
    watchers.push(fs.watch(target, onEvent));
    if (isDir) {
      for (const entry of fs.readdirSync(target, { withFileTypes: true })) {
        if (entry.isDirectory()) {
          watchTargetSafe(path.join(target, entry.name), true, onEvent, watchers);
        }
      }
    }
  }
}

/**
 * Watches `gameDir` (data, scripts, assets, game.json) and optional dialogues,
 * running `runWatchPass` on debounced file changes with a trailing queue so
 * edits arriving mid-pass are never dropped.
 */
export function startWatcher(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const debounceMs = Math.max(50, Number(opts.debounceMs ?? 200));
  const targets = [
    path.join(absGame, 'data'),
    path.join(absGame, 'scripts'),
    path.join(absGame, 'assets'),
    path.join(absGame, 'game.json'),
  ];
  if (opts.dialoguesDir) targets.push(path.resolve(opts.dialoguesDir));

  let timer = null;
  let running = false;
  let queuedReason = null;
  const watchers = [];

  const execute = async (reason) => {
    running = true;
    try {
      const res = await runWatchPass(absGame, opts);
      const ts = new Date().toLocaleTimeString();
      console.log(`[${ts}] (${reason}) check: ${res.check.errors.length} error(s), ${res.check.warnings.length} warning(s)`);
      if (String(reason).toLowerCase().includes('game.json') || res.reloadStatus?.restartRequired) {
        console.log('  NOTICE: game.json structural changes require a server restart to take effect.');
      }
      for (const e of res.check.errors) console.log(`  ERROR: ${e}`);
      for (const w of res.check.warnings) console.log(`  WARN:  ${w}`);
      if (res.reloaded) {
        console.log(`  reload: ${res.reloaded.ok ? 'OK' : 'FAILED'} (${res.reloaded.status || res.reloaded.error})`);
      }
      if (Array.isArray(res.reloadStatus?.rejected) && res.reloadStatus.rejected.length > 0) {
        for (const r of res.reloadStatus.rejected.slice(0, 5)) {
          console.log(`  REJECTED: ${r.file || r.path || '?'} -> ${JSON.stringify(r.errors || r)}`);
        }
      }
    } finally {
      running = false;
      if (queuedReason !== null) {
        const next = queuedReason;
        queuedReason = null;
        await execute(next);
      }
    }
  };

  const trigger = (reason) => {
    if (running) {
      queuedReason = reason;
      return;
    }
    if (timer) clearTimeout(timer);
    timer = setTimeout(() => {
      timer = null;
      execute(reason);
    }, debounceMs);
  };

  for (const target of targets) {
    if (!fs.existsSync(target)) continue;
    const isDir = fs.statSync(target).isDirectory();
    watchTargetSafe(target, isDir, (_ev, file) => {
      trigger(file ? String(file) : path.basename(target));
    }, watchers);
  }

  return {
    close() {
      if (timer) clearTimeout(timer);
      for (const w of watchers) w.close();
    },
  };
}
