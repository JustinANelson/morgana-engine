// Isolated temp-copy sandbox launcher for parallel agent playtesting (never writes into games/ or server-data/).
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import net from 'node:net';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
const repoRoot = path.resolve(here, '..', '..');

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

/**
 * Copies [gameDir] into an isolated temp directory, allocates 3 free localhost ports, and optionally spawns
 * an --agent --web server-app process. Returns manifest details.
 */
export async function prepareSandbox(gameDir, { dryRun = false, manifestOut = null } = {}) {
  const absGame = path.resolve(gameDir);
  if (!fs.existsSync(absGame)) throw new Error(`Game directory not found: ${absGame}`);

  const tempRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-sandbox-'));
  const gameCopyDir = path.join(tempRoot, 'game');
  const dataDir = path.join(tempRoot, 'data');
  fs.cpSync(absGame, gameCopyDir, { recursive: true });
  fs.mkdirSync(dataDir, { recursive: true });

  const [tcpPort, wsPort, adminPort] = [await freePort(), await freePort(), await freePort()];
  const manifest = {
    tempRoot,
    gameCopyDir,
    dataDir,
    tcpPort,
    wsPort,
    adminPort,
    wsUrl: `ws://127.0.0.1:${wsPort}/`,
    adminUrl: `http://127.0.0.1:${adminPort}`,
    pid: null,
    dryRun,
  };

  if (!dryRun) {
    const isWin = process.platform === 'win32';
    const bin = path.join(repoRoot, 'server-app', 'build', 'install', 'server-app', 'bin', isWin ? 'server-app.bat' : 'server-app');
    if (!fs.existsSync(bin)) {
      throw new Error(`server-app distribution not found at ${bin}. Run .\\gradlew.bat :server-app:installDist first (or pass --dry-run).`);
    }
    const logFd = fs.openSync(path.join(tempRoot, 'server.log'), 'w');
    const args = ['--game', gameCopyDir, '--data', dataDir, '--port', String(tcpPort), '--ws-port', String(wsPort), '--admin-port', String(adminPort), '--agent', '--web'];
    const child = isWin
      ? spawn('cmd', ['/c', bin, ...args], { cwd: repoRoot, stdio: ['ignore', logFd, logFd], detached: true })
      : spawn(bin, args, { cwd: repoRoot, stdio: ['ignore', logFd, logFd], detached: true });
    child.unref();
    manifest.pid = child.pid;
  }

  const outFile = manifestOut ? path.resolve(manifestOut) : path.join(tempRoot, 'sandbox.json');
  fs.writeFileSync(outFile, JSON.stringify(manifest, null, 2));
  return { ...manifest, manifestPath: outFile };
}
