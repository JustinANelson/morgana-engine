// Shared native-first server binary discovery, spawning, and cleanup for morgana-ctl.
import { spawn, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';

export function resolveServerBin({
  root,
  mode = 'auto',
  env = process.env,
  platform = process.platform,
}) {
  const isWin = platform === 'win32';
  const isBatchPath = (p) => isWin && /\.(bat|cmd)$/i.test(p);

  const explicit = env?.MORGANA_SERVER_BIN;
  if (explicit) {
    const resolved = path.resolve(root, explicit);
    if (!fs.existsSync(resolved)) {
      throw new Error(`MORGANA_SERVER_BIN not found at ${resolved}`);
    }
    return { path: resolved, kind: 'custom', isBatch: isBatchPath(resolved) };
  }

  const normalizedMode = String(mode || 'auto').toLowerCase();
  if (!['auto', 'native', 'jvm'].includes(normalizedMode)) {
    throw new Error(`Unknown --server mode '${mode}' (expected auto, native, or jvm)`);
  }

  const nativeExe = isWin ? 'morgana_server_app.exe' : 'morgana_server_app';
  const nativeCandidates = [
    path.join(root, 'build', 'cpp', 'engine-server', nativeExe),
    path.join(root, 'build', 'cpp', 'engine-server', 'Release', nativeExe),
    path.join(root, 'build', 'cpp', 'engine-server', 'RelWithDebInfo', nativeExe),
  ];
  const jvmBin = path.join(
    root,
    'server-app',
    'build',
    'install',
    'server-app',
    'bin',
    isWin ? 'server-app.bat' : 'server-app'
  );

  if (normalizedMode === 'native') {
    const found = nativeCandidates.find((c) => fs.existsSync(c));
    if (!found) {
      throw new Error(
        `Native morgana_server_app not found (checked: ${nativeCandidates.join(', ')}). ` +
        `Build with: cmake --build build/cpp --parallel`
      );
    }
    return { path: found, kind: 'native', isBatch: false };
  }

  if (normalizedMode === 'jvm') {
    if (!fs.existsSync(jvmBin)) {
      throw new Error(
        `server-app not installed at ${jvmBin}. ` +
        `Run: .\\gradlew.bat :server-app:installDist`
      );
    }
    return { path: jvmBin, kind: 'jvm', isBatch: isBatchPath(jvmBin) };
  }

  const nativeFound = nativeCandidates.find((c) => fs.existsSync(c));
  if (nativeFound) {
    return { path: nativeFound, kind: 'native', isBatch: false };
  }
  if (fs.existsSync(jvmBin)) {
    return { path: jvmBin, kind: 'jvm', isBatch: isBatchPath(jvmBin) };
  }
  throw new Error(
    `No server binary found (checked: ${[...nativeCandidates, jvmBin].join(', ')}). ` +
    `Build native with: cmake --build build/cpp --parallel or JVM with: .\\gradlew.bat :server-app:installDist`
  );
}

function quoteWinCmdArg(arg) {
  return `"${String(arg).replace(/"/g, '""')}"`;
}

export function spawnServerProcess(
  resolved,
  args,
  { cwd, stdio = ['ignore', 'pipe', 'pipe'], platform = process.platform } = {}
) {
  const isWin = platform === 'win32';
  if (resolved.isBatch && isWin) {
    const inner = `${quoteWinCmdArg(resolved.path)} ${args.map(quoteWinCmdArg).join(' ')}`;
    return spawn('cmd.exe', ['/d', '/s', '/c', `"${inner}"`], {
      cwd,
      stdio,
      windowsVerbatimArguments: true,
    });
  }
  return spawn(resolved.path, args, {
    cwd,
    stdio,
    detached: !isWin,
  });
}

export function killProcessTree(child, platform = process.platform) {
  if (!child || child.exitCode !== null) return;
  try {
    if (platform === 'win32') {
      spawnSync('taskkill', ['/pid', String(child.pid), '/T', '/F'], { stdio: 'ignore' });
    } else {
      process.kill(-child.pid, 'SIGKILL');
    }
  } catch {
    /* already exited */
  }
}
