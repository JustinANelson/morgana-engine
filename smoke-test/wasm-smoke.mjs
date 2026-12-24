// Headless-browser smoke test for the shipping C++20 Emscripten WASM client.
// Usage:
//   1. Build the WASM client: .\client-cpp\scripts\build-itch.ps1 (or emcmake cmake -B client-cpp/build-web ...)
//   2. Run: node smoke-test/wasm-smoke.mjs [--web-dir path] [--game games/blank]
import { chromium } from 'playwright-core';
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, '..');
const isWindows = process.platform === 'win32';
const outDir = path.join(root, 'build', 'wasm-smoke');

function argValue(flag) {
  const idx = process.argv.indexOf(flag);
  return idx >= 0 && idx + 1 < process.argv.length ? process.argv[idx + 1] : '';
}

function resolveWebDir() {
  const explicit = argValue('--web-dir') || process.env.MORGANA_WASM_DIR;
  const candidates = explicit
    ? [path.resolve(root, explicit)]
    : [
        path.join(root, 'client-cpp', 'dist', 'itch'),
        path.join(root, 'client-cpp', 'dist-itch'),
        path.join(root, 'client-cpp', 'build-web'),
      ];
  const found = candidates.find((d) => fs.existsSync(path.join(d, 'index.html')));
  if (!found) {
    throw new Error(
      `No built C++20 WASM web directory found (checked: ${candidates.join(', ')}). ` +
      `Build it first with: .\\client-cpp\\scripts\\build-itch.ps1`
    );
  }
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
        else setTimeout(attempt, 300);
      });
    };
    attempt();
  });
}

const MIME = {
  '.html': 'text/html; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.json': 'application/json; charset=utf-8',
  '.png': 'image/png',
  '.wasm': 'application/wasm',
  '.css': 'text/css; charset=utf-8',
  '.data': 'application/octet-stream',
};

function serveStatic(dir, port) {
  const server = http.createServer((req, res) => {
    const url = new URL(req.url, 'http://127.0.0.1');
    let rel = decodeURIComponent(url.pathname);
    if (rel === '/') rel = '/index.html';
    const file = path.resolve(dir, '.' + rel);
    if (!file.startsWith(path.resolve(dir)) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
      res.writeHead(404).end('not found');
      return;
    }
    res.writeHead(200, {
      'Content-Type': MIME[path.extname(file)] || 'application/octet-stream',
      'Cache-Control': 'no-store',
    });
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((resolve) => server.listen(port, '127.0.0.1', () => resolve(server)));
}

function findChrome() {
  const candidates = process.env.CHROME_PATH
    ? [process.env.CHROME_PATH]
    : isWindows
      ? [process.env.PROGRAMFILES, process.env['PROGRAMFILES(X86)'], process.env.LOCALAPPDATA]
          .filter(Boolean)
          .flatMap((b) => [
            path.join(b, 'Google', 'Chrome', 'Application', 'chrome.exe'),
            path.join(b, 'Microsoft', 'Edge', 'Application', 'msedge.exe'),
          ])
      : process.platform === 'darwin'
        ? ['/Applications/Google Chrome.app/Contents/MacOS/Google Chrome']
        : ['/usr/bin/google-chrome', '/usr/bin/google-chrome-stable', '/usr/bin/chromium', '/usr/bin/chromium-browser'];
  return candidates.find((c) => fs.existsSync(c));
}

function killTree(child) {
  if (!child || child.exitCode !== null) return;
  try {
    if (isWindows) spawnSync('taskkill', ['/pid', String(child.pid), '/T', '/F'], { stdio: 'ignore' });
    else process.kill(-child.pid, 'SIGKILL');
  } catch { /* ignore */ }
}

async function main() {
  const webDir = resolveWebDir();
  const gameArg = argValue('--game') || 'games/blank';
  const chrome = findChrome();
  if (!chrome) throw new Error('No Chrome/Edge binary found; set CHROME_PATH.');

  const serverBin = path.join(root, 'server-app', 'build', 'install', 'server-app', 'bin', isWindows ? 'server-app.bat' : 'server-app');
  if (!fs.existsSync(serverBin)) {
    throw new Error(`server-app not installed at ${serverBin}. Run: .\\gradlew.bat :server-app:installDist`);
  }

  fs.mkdirSync(outDir, { recursive: true });
  const tempRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-wasm-smoke-'));
  const dataDir = path.join(tempRoot, 'data');
  fs.mkdirSync(dataDir, { recursive: true });

  const tcpPort = await freePort();
  const wsPort = await freePort();
  const adminPort = await freePort();
  const httpPort = await freePort();

  let httpServer = null;
  let serverProc = null;
  let browser = null;

  try {
    serverProc = spawn(
      isWindows ? 'cmd.exe' : serverBin,
      isWindows
        ? ['/c', serverBin, '--game', path.resolve(root, gameArg), '--data', dataDir, '--port', String(tcpPort), '--ws-port', String(wsPort), '--admin-port', String(adminPort), '--dev-login']
        : ['--game', path.resolve(root, gameArg), '--data', dataDir, '--port', String(tcpPort), '--ws-port', String(wsPort), '--admin-port', String(adminPort), '--dev-login'],
      { cwd: root, stdio: ['ignore', 'pipe', 'pipe'], detached: !isWindows }
    );
    await waitForPort(adminPort, 60_000, 'server-app admin');
    await waitForPort(wsPort, 30_000, 'server-app ws');

    const token = fs.readFileSync(path.join(dataDir, 'admin-token.txt'), 'utf8').trim();
    const { makeApi, runTool } = await import('../tools/morgana-ctl/tools.mjs');
    const api = makeApi({ url: `http://127.0.0.1:${adminPort}`, token });

    httpServer = await serveStatic(webDir, httpPort);
    browser = await chromium.launch({
      executablePath: chrome,
      headless: process.env.SMOKE_HEADED !== '1',
      args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--mute-audio'],
    });

    const viewportArg = argValue('--viewports') || 'desktop';
    const viewportPresets = {
      desktop: { width: 1280, height: 720, hasTouch: false, isMobile: false },
      mobile: { width: 390, height: 844, hasTouch: true, isMobile: true },
    };
    const requested = viewportArg.split(',').map((v) => v.trim()).filter((v) => viewportPresets[v]);
    if (requested.length === 0) requested.push('desktop');

    const errors = [];
    for (const vpName of requested) {
      const vp = viewportPresets[vpName];
      const ticketRes = await runTool('provision_tester', {
        username: 'WasmSmoke',
        clientUrl: `http://127.0.0.1:${httpPort}/`,
        connect: `127.0.0.1:${wsPort}`,
      }, api);
      const ctx = await browser.newContext({
        viewport: { width: vp.width, height: vp.height },
        hasTouch: vp.hasTouch,
        isMobile: vp.isMobile,
      });
      const page = await ctx.newPage();
      page.on('pageerror', (e) => errors.push(`[${vpName}] pageerror: ${e.message}`));
      page.on('console', (m) => {
        if (m.type() === 'error') errors.push(`[${vpName}] console.error: ${m.text()}`);
      });

      await page.goto(ticketRes.loginUrl, { waitUntil: 'domcontentloaded' });
      await page.waitForSelector('canvas', { timeout: 30_000 });
      await page.waitForTimeout(4000);

      const shotPath = path.join(outDir, `wasm-${vpName}.png`);
      await page.screenshot({ path: shotPath });
      console.log(`[wasm-smoke] Screenshot saved (${vpName}):`, shotPath);
      await ctx.close();
    }

    const playerDetail = await runTool('inspect_player', { name: 'WasmSmoke' }, api);
    console.log('[wasm-smoke] Player online:', playerDetail.name, 'mapId=', playerDetail.mapId, 'pos=', playerDetail.x, playerDetail.y);

    if (errors.length > 0) {
      throw new Error(`Browser errors detected:\n${errors.join('\n')}`);
    }
    console.log('[wasm-smoke] PASS');
  } finally {
    await browser?.close().catch(() => {});
    httpServer?.close();
    killTree(serverProc);
    fs.rmSync(tempRoot, { recursive: true, force: true });
  }
}

main().catch((err) => {
  console.error('[wasm-smoke] FAIL:', err.message);
  process.exit(1);
});
