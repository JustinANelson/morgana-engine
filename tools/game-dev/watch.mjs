import fs from 'node:fs';
import path from 'node:path';
import { checkGame } from './check.mjs';
import { compileDialoguePath } from './dlg-compile.mjs';
import { generateSfxFromSpec } from './sfx-gen.mjs';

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

/**
 * Runs a single compile + check + optional live `/api/reload` pass.
 */
export async function runWatchPass(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const compiled = { dialogues: [], sfx: [] };

  if (opts.dialoguesDir && fs.existsSync(opts.dialoguesDir)) {
    const eventsOut = path.join(absGame, 'data', 'events');
    const res = compileDialoguePath(opts.dialoguesDir, eventsOut, { force: Boolean(opts.force) });
    compiled.dialogues = res.compiled;
  }

  if (opts.sfxSpec && fs.existsSync(opts.sfxSpec)) {
    const sfxOut = path.join(absGame, 'assets', 'audio', 'sfx');
    const res = generateSfxFromSpec(opts.sfxSpec, sfxOut, { force: Boolean(opts.force) });
    compiled.sfx = res.generated;
  }

  const check = checkGame(absGame);
  let reloaded = null;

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
      } catch (err) {
        reloaded = { ok: false, error: err.message };
      }
    } else {
      reloaded = { ok: false, error: 'Missing admin token (--token or --data)' };
    }
  }

  return { check, compiled, reloaded };
}

/**
 * Watches `gameDir` (data, scripts, game.json) and optional dialogues/sfx-spec,
 * running `runWatchPass` on debounced file changes.
 */
export function startWatcher(gameDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const debounceMs = Math.max(50, Number(opts.debounceMs ?? 200));
  const targets = [
    path.join(absGame, 'data'),
    path.join(absGame, 'scripts'),
    path.join(absGame, 'game.json'),
  ];
  if (opts.dialoguesDir) targets.push(path.resolve(opts.dialoguesDir));
  if (opts.sfxSpec) targets.push(path.resolve(opts.sfxSpec));

  let timer = null;
  let running = false;
  const watchers = [];

  const trigger = (reason) => {
    if (timer) clearTimeout(timer);
    timer = setTimeout(async () => {
      if (running) return;
      running = true;
      try {
        const res = await runWatchPass(absGame, opts);
        const ts = new Date().toLocaleTimeString();
        console.log(`[${ts}] (${reason}) check: ${res.check.errors.length} error(s), ${res.check.warnings.length} warning(s)`);
        for (const e of res.check.errors) console.log(`  ERROR: ${e}`);
        for (const w of res.check.warnings) console.log(`  WARN:  ${w}`);
        if (res.reloaded) {
          console.log(`  reload: ${res.reloaded.ok ? 'OK' : 'FAILED'} (${res.reloaded.status || res.reloaded.error})`);
        }
      } finally {
        running = false;
      }
    }, debounceMs);
  };

  for (const target of targets) {
    if (!fs.existsSync(target)) continue;
    const isDir = fs.statSync(target).isDirectory();
    const w = fs.watch(target, { recursive: isDir }, (_ev, file) => {
      trigger(file ? String(file) : path.basename(target));
    });
    watchers.push(w);
  }

  return {
    close() {
      if (timer) clearTimeout(timer);
      for (const w of watchers) w.close();
    },
  };
}
