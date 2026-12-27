#!/usr/bin/env node
// Data-driven JSON playtest runner built on morgana-ctl.
// Connects to a running --agent server (--url / --data) or spawns a throwaway server on free ports (--game).
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { makeApi, resolveConfig, runTool } from './tools.mjs';

function getByPath(obj, dotPath) {
  if (!dotPath) return obj;
  let cur = obj;
  for (const part of String(dotPath).split('.')) {
    if (cur === null || cur === undefined) return undefined;
    cur = cur[part];
  }
  return cur;
}

export function evaluateAssertions(result, assertSpec, stepLabel) {
  if (!assertSpec || typeof assertSpec !== 'object') return;

  if (assertSpec.equals && typeof assertSpec.equals === 'object') {
    for (const [dotPath, expected] of Object.entries(assertSpec.equals)) {
      const actual = getByPath(result, dotPath);
      if (JSON.stringify(actual) !== JSON.stringify(expected)) {
        throw new Error(`${stepLabel}: expected ${dotPath} == ${JSON.stringify(expected)}, got ${JSON.stringify(actual)}`);
      }
    }
  }

  if (Array.isArray(assertSpec.exists)) {
    for (const dotPath of assertSpec.exists) {
      const actual = getByPath(result, dotPath);
      if (actual === undefined || actual === null) {
        throw new Error(`${stepLabel}: expected ${dotPath} to exist, got ${actual}`);
      }
    }
  }

  if (typeof assertSpec.minCount === 'number') {
    const count = Array.isArray(result) ? result.length : 0;
    if (count < assertSpec.minCount) {
      throw new Error(`${stepLabel}: expected at least ${assertSpec.minCount} items, got ${count}`);
    }
  }

  if (typeof assertSpec.maxCount === 'number') {
    const count = Array.isArray(result) ? result.length : 0;
    if (count > assertSpec.maxCount) {
      throw new Error(`${stepLabel}: expected at most ${assertSpec.maxCount} items, got ${count}`);
    }
  }

  if (typeof assertSpec.contains === 'string') {
    const text = JSON.stringify(result);
    if (!text.includes(assertSpec.contains)) {
      throw new Error(`${stepLabel}: expected result to contain "${assertSpec.contains}"`);
    }
  }
}

export async function runPlaytestScenario(scenario, api, env = process.env) {
  const steps = Array.isArray(scenario?.steps) ? scenario.steps : [];
  const results = [];
  for (let i = 0; i < steps.length; i++) {
    const step = steps[i];
    const label = step.label || `step[${i}] ${step.action}`;
    const out = await runTool(step.action, step.args || {}, api, env);
    evaluateAssertions(out, step.assert, label);
    results.push({ label, ok: true, out });
  }
  return { name: scenario?.name || 'playtest', passed: results.length, results };
}

/** The game folder called `game`: looked for from the current folder first (a game in its own repo), then from the engine's. */
export function resolveGameDir(game, root, cwd = process.cwd()) {
  const tried = [...new Set([path.resolve(cwd, game), path.resolve(root, game)])];
  const found = tried.find((dir) => fs.existsSync(path.join(dir, 'game.json')));
  if (!found) throw new Error(`no game.json for "${game}"; looked in ${tried.join(' and ')}`);
  return found;
}

function freePort() {
  return new Promise((resolve, reject) => {
    const s = net.createServer();
    s.on('error', reject);
    s.listen(0, '127.0.0.1', () => {
      const { port } = s.address();
      s.close(() => resolve(port));
    });
  });
}

function waitForPort(port, timeoutMs, label) {
  const deadline = Date.now() + timeoutMs;
  return new Promise((resolve, reject) => {
    const attempt = () => {
      const sock = net.connect(port, '127.0.0.1');
      sock.once('connect', () => { sock.destroy(); resolve(); });
      sock.once('error', () => {
        sock.destroy();
        if (Date.now() > deadline) reject(new Error(`${label} did not open port ${port} in ${timeoutMs} ms`));
        else setTimeout(attempt, 250);
      });
    };
    attempt();
  });
}

function killTree(child) {
  if (!child || child.exitCode !== null) return;
  try {
    if (process.platform === 'win32') spawnSync('taskkill', ['/pid', String(child.pid), '/T', '/F'], { stdio: 'ignore' });
    else process.kill(-child.pid, 'SIGKILL');
  } catch { /* ignore */ }
}

async function main() {
  const args = process.argv.slice(2);
  const scenarioPath = args.find((a) => !a.startsWith('--'));
  if (!scenarioPath || args.includes('--help')) {
    console.log('Usage: node tools/morgana-ctl/playtest.mjs <scenario.json> [--game <dir>] [--url <url> --token <tok> | --data <dir>]');
    return;
  }

  const flagVal = (f) => {
    const i = args.indexOf(f);
    return i >= 0 && i + 1 < args.length ? args[i + 1] : '';
  };

  const scenario = JSON.parse(fs.readFileSync(path.resolve(scenarioPath), 'utf8'));
  const urlFlag = flagVal('--url');
  const dataFlag = flagVal('--data');
  const tokenFlag = flagVal('--token');

  if (urlFlag || dataFlag || tokenFlag) {
    const api = makeApi(resolveConfig({ url: urlFlag, dataDir: dataFlag, token: tokenFlag }));
    const summary = await runPlaytestScenario(scenario, api);
    console.log(`[playtest] PASS: ${summary.name} (${summary.passed} steps)`);
    return;
  }

  // Spawn a throwaway server-app for the scenario's game
  const here = path.dirname(fileURLToPath(import.meta.url));
  const root = path.resolve(here, '..', '..');
  const isWin = process.platform === 'win32';
  const serverBin = path.join(root, 'server-app', 'build', 'install', 'server-app', 'bin', isWin ? 'server-app.bat' : 'server-app');
  if (!fs.existsSync(serverBin)) {
    throw new Error(`server-app not installed at ${serverBin}. Run .\\gradlew.bat :server-app:installDist or pass --url / --data.`);
  }

  const gameDir = resolveGameDir(flagVal('--game') || scenario.game || 'games/blank', root);
  const tempRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-playtest-'));
  const dataDir = path.join(tempRoot, 'data');
  fs.mkdirSync(dataDir, { recursive: true });

  const tcpPort = await freePort();
  const wsPort = await freePort();
  const adminPort = await freePort();
  let proc = null;

  try {
    const args = ['--game', gameDir, '--data', dataDir, '--port', String(tcpPort), '--ws-port', String(wsPort), '--admin-port', String(adminPort), '--dev-login'];
    const quoteWin = (s) => `"${String(s).replace(/"/g, '""')}"`;
    proc = isWin
      ? spawn('cmd.exe', ['/d', '/s', '/c', `"${quoteWin(serverBin)} ${args.map(quoteWin).join(' ')}"`], { cwd: root, stdio: ['ignore', 'pipe', 'pipe'], windowsVerbatimArguments: true })
      : spawn(serverBin, args, { cwd: root, stdio: ['ignore', 'pipe', 'pipe'], detached: true });
    await waitForPort(adminPort, 60_000, 'server-app admin');
    const token = fs.readFileSync(path.join(dataDir, 'admin-token.txt'), 'utf8').trim();
    const api = makeApi({ url: `http://127.0.0.1:${adminPort}`, token });
    const summary = await runPlaytestScenario(scenario, api);
    console.log(`[playtest] PASS: ${summary.name} (${summary.passed} steps)`);
  } finally {
    killTree(proc);
    fs.rmSync(tempRoot, { recursive: true, force: true });
  }
}

const isEntrypoint = process.argv[1] && path.resolve(process.argv[1]) === path.resolve(fileURLToPath(import.meta.url));
if (isEntrypoint) {
  main().catch((err) => {
    console.error(`[playtest] FAIL: ${err.message}`);
    process.exit(1);
  });
}
