import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { checkGame } from './check.mjs';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const ENGINE_ROOT = path.resolve(HERE, '..', '..');

const EXCLUDE_NAMES = new Set(['.git', 'node_modules', '.gradle', 'build', 'server-data', '.DS_Store', 'Thumbs.db']);

function copyDirFiltered(src, dst) {
  if (!fs.existsSync(src)) return 0;
  fs.mkdirSync(dst, { recursive: true });
  let count = 0;
  for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
    if (EXCLUDE_NAMES.has(entry.name)) continue;
    const s = path.join(src, entry.name);
    const d = path.join(dst, entry.name);
    if (entry.isDirectory()) {
      count += copyDirFiltered(s, d);
    } else if (entry.isFile()) {
      fs.copyFileSync(s, d);
      count++;
    }
  }
  return count;
}

export function exportGame(gameDir, outDir, opts = {}) {
  const absGame = path.resolve(gameDir);
  const absOut = path.resolve(outDir);
  const target = opts.target || 'server-only';
  if (!['native', 'wasm', 'server-only'].includes(target)) {
    throw new Error(`Invalid --target '${target}' (expected native, wasm, or server-only)`);
  }

  const check = checkGame(absGame);
  if (!check.ok && !opts.force) {
    throw new Error(`Game check failed with ${check.errors.length} error(s):\n  - ${check.errors.join('\n  - ')}`);
  }

  if (fs.existsSync(absOut)) {
    fs.rmSync(absOut, { recursive: true, force: true });
  }
  fs.mkdirSync(absOut, { recursive: true });

  const outGameDir = path.join(absOut, 'game');
  fs.mkdirSync(outGameDir, { recursive: true });
  let copiedFiles = 0;
  if (fs.existsSync(path.join(absGame, 'game.json'))) {
    fs.copyFileSync(path.join(absGame, 'game.json'), path.join(outGameDir, 'game.json'));
    copiedFiles++;
  }
  for (const sub of ['data', 'assets', 'scripts']) {
    copiedFiles += copyDirFiltered(path.join(absGame, sub), path.join(outGameDir, sub));
  }

  const included = { server: false, serverKind: null, nativeClient: false, wasmClient: false };
  const engineRoot = opts.engineRoot ? path.resolve(opts.engineRoot) : ENGINE_ROOT;
  const isWin = process.platform === 'win32';
  const exeExt = isWin ? '.exe' : '';

  const findNativeServerBinary = (baseName) => {
    const fileName = baseName + exeExt;
    const candidates = [
      path.join(engineRoot, 'build', 'cpp', 'engine-server', fileName),
      path.join(engineRoot, 'build', 'cpp', 'engine-server', 'Release', fileName),
      path.join(engineRoot, 'build', 'cpp', 'engine-server', 'RelWithDebInfo', fileName),
    ];
    return candidates.find((p) => fs.existsSync(p)) || null;
  };

  // Prefer native C++20 server binary over legacy JVM distribution
  const nativeServer = findNativeServerBinary('morgana_server_app');
  const serverInstall = path.join(engineRoot, 'server-app', 'build', 'install', 'server-app');
  if (nativeServer) {
    const outBinDir = path.join(absOut, 'server', 'bin');
    fs.mkdirSync(outBinDir, { recursive: true });
    fs.copyFileSync(nativeServer, path.join(outBinDir, path.basename(nativeServer)));
    const nativeCli = findNativeServerBinary('morgana_cli');
    if (nativeCli) {
      fs.copyFileSync(nativeCli, path.join(outBinDir, path.basename(nativeCli)));
    }
    included.server = true;
    included.serverKind = 'native';
  } else if (fs.existsSync(serverInstall)) {
    copyDirFiltered(serverInstall, path.join(absOut, 'server'));
    included.server = true;
    included.serverKind = 'jvm';
  }

  if (target === 'native') {
    const clientBuild = path.join(engineRoot, 'client-cpp', 'build');
    const exe = path.join(clientBuild, 'morgana_client.exe');
    const bin = path.join(clientBuild, 'morgana_client');
    const clientOut = path.join(absOut, 'client');
    if (fs.existsSync(exe) || fs.existsSync(bin)) {
      fs.mkdirSync(clientOut, { recursive: true });
      if (fs.existsSync(exe)) fs.copyFileSync(exe, path.join(clientOut, 'morgana_client.exe'));
      if (fs.existsSync(bin)) fs.copyFileSync(bin, path.join(clientOut, 'morgana_client'));
      for (const f of fs.readdirSync(clientBuild)) {
        if (f.toLowerCase().endsWith('.dll') || f.toLowerCase().endsWith('.so')) {
          fs.copyFileSync(path.join(clientBuild, f), path.join(clientOut, f));
        }
      }
      included.nativeClient = true;
    }
  } else if (target === 'wasm') {
    for (const candidate of [path.join('dist', 'itch'), 'build-itch', 'build-web']) {
      const wasmDir = path.join(engineRoot, 'client-cpp', candidate);
      if (fs.existsSync(wasmDir)) {
        copyDirFiltered(wasmDir, path.join(absOut, 'web'));
        included.wasmClient = true;
        break;
      }
    }
  }

  const missing = [];
  if (!included.server) {
    missing.push('server runtime missing — build native with: cmake --build build/cpp --parallel (or JVM with: .\\gradlew.bat :server-app:installDist)');
  }
  if (target === 'native' && !included.nativeClient) {
    missing.push('native client missing — build with: cmake --build client-cpp/build');
  }
  if (target === 'wasm' && !included.wasmClient) {
    missing.push('WASM client missing — build with: client-cpp\\scripts\\build-itch.ps1');
  }
  if (missing.length > 0 && !opts.allowPartial) {
    throw new Error(`Export incomplete for target '${target}' (pass --allow-partial to bundle game data only):\n  - ${missing.join('\n  - ')}`);
  }

  // Write launcher helpers tailored to the bundled server runtime
  const nativeWebFlag = included.wasmClient ? ' --web web' : '';
  let batBody = '@echo off\r\necho Build native server with: cmake --build build/cpp --parallel (or JVM with: gradlew.bat :server-app:installDist)\r\n';
  let shBody = '#!/usr/bin/env bash\necho "Build native server with: cmake --build build/cpp --parallel (or JVM with: ./gradlew :server-app:installDist)"\n';
  if (included.serverKind === 'native') {
    batBody = `@echo off\r\ncd /d "%~dp0"\r\n"server\\bin\\morgana_server_app.exe" --game game --ws-port 7002${nativeWebFlag}\r\n`;
    shBody = `#!/usr/bin/env bash\ncd "$(dirname "$0")"\nexec ./server/bin/morgana_server_app --game game --ws-port 7002${nativeWebFlag}\n`;
  } else if (included.serverKind === 'jvm') {
    batBody = '@echo off\r\ncd /d "%~dp0"\r\n"server\\bin\\server-app.bat" --game game --web\r\n';
    shBody = '#!/usr/bin/env bash\ncd "$(dirname "$0")"\nexec ./server/bin/server-app --game game --web\n';
  }
  fs.writeFileSync(path.join(absOut, 'play-server.bat'), batBody, 'utf8');
  fs.writeFileSync(path.join(absOut, 'play-server.sh'), shBody, 'utf8');

  if (target === 'native') {
    fs.writeFileSync(
      path.join(absOut, 'play-local.bat'),
      '@echo off\r\ncd /d "%~dp0"\r\nstart "Morgana Server" cmd /c play-server.bat\r\ntimeout /t 3 /nobreak >nul\r\n"client\\morgana_client.exe" --connect 127.0.0.1:7002\r\n',
      'utf8'
    );
  }

  let gameMeta = {};
  try {
    gameMeta = JSON.parse(fs.readFileSync(path.join(outGameDir, 'game.json'), 'utf8'));
  } catch { /* ignore */ }

  const manifest = {
    schemaVersion: 1,
    exportedAt: new Date().toISOString(),
    gameId: gameMeta.id || path.basename(absGame),
    gameName: gameMeta.name || path.basename(absGame),
    target,
    copiedFiles,
    included,
    checkWarnings: check.warnings.length,
  };
  fs.writeFileSync(path.join(absOut, 'MANIFEST.json'), JSON.stringify(manifest, null, 2) + '\n', 'utf8');
  fs.writeFileSync(
    path.join(absOut, 'README.txt'),
    `${manifest.gameName} (${manifest.target})\n` +
    `Exported: ${manifest.exportedAt}\n` +
    `Files: ${copiedFiles}\n` +
    `Server bundled: ${included.server}\n` +
    `Native client bundled: ${included.nativeClient}\n` +
    `WASM client bundled: ${included.wasmClient}\n`,
    'utf8'
  );

  let zipPath = null;
  if (opts.zip) {
    zipPath = absOut + '.zip';
    if (fs.existsSync(zipPath)) fs.rmSync(zipPath, { force: true });
    if (process.platform === 'win32') {
      execFileSync('powershell.exe', [
        '-NoProfile', '-Command',
        `Compress-Archive -Path '${absOut}\\*' -DestinationPath '${zipPath}' -Force`,
      ], { stdio: 'pipe' });
    } else {
      execFileSync('zip', ['-r', zipPath, '.'], { cwd: absOut, stdio: 'pipe' });
    }
  }

  return { outDir: absOut, zipPath, manifest };
}
