#!/usr/bin/env node
// Zero-JVM Native SDK packager for Morgana Engine (ADR 0020 Phase 5B).
// Usage:
//   node tools/package-native-sdk.mjs [--version <ver>] [--out <dir>] [--with-client] [--zip]
import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const HERE = path.dirname(fileURLToPath(import.meta.url));
const DEFAULT_ENGINE_ROOT = path.resolve(HERE, '..');

const DOC_FILES = [
  'GETTING_STARTED.md',
  'CREATOR_GUIDE.md',
  'API_REFERENCE.md',
  'GAME_DEFINITION.md',
  'GENRES_AND_MODULES.md',
  'PLUGIN_ARCHITECTURE.md',
];

const EXCLUDE_NAMES = new Set(['tools', '.git', 'build', '.reload-status.json', '.DS_Store', 'Thumbs.db']);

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

function readSdkGames(engineRoot) {
  const cfgPath = path.join(engineRoot, 'config', 'sdk-games.json');
  if (!fs.existsSync(cfgPath)) return ['blank'];
  try {
    const parsed = JSON.parse(fs.readFileSync(cfgPath, 'utf8'));
    if (Array.isArray(parsed.sdkGames)) {
      const games = parsed.sdkGames.map((s) => String(s).trim()).filter(Boolean);
      if (games.length > 0) return games;
    }
  } catch { /* fall back to blank */ }
  return ['blank'];
}

function findEngineBinary(engineRoot, baseName, isWin) {
  const name = baseName + (isWin ? '.exe' : '');
  const candidates = [
    path.join(engineRoot, 'build', 'cpp', 'engine-server', name),
    path.join(engineRoot, 'build', 'cpp', 'engine-server', 'Release', name),
    path.join(engineRoot, 'build', 'cpp', 'engine-server', 'RelWithDebInfo', name),
  ];
  return candidates.find((c) => fs.existsSync(c)) || null;
}

function findClientBuildDir(engineRoot, isWin) {
  const name = 'morgana_client' + (isWin ? '.exe' : '');
  const candidates = [
    path.join(engineRoot, 'client-cpp', 'build'),
    path.join(engineRoot, 'client-cpp', 'build', 'Release'),
    path.join(engineRoot, 'client-cpp', 'build', 'RelWithDebInfo'),
  ];
  for (const dir of candidates) {
    const bin = path.join(dir, name);
    if (fs.existsSync(bin)) return { dir, bin };
  }
  return null;
}

function buildReadme({ version, isWin, hasClient, games }) {
  const srv = isWin ? 'bin\\morgana_server_app.exe' : 'bin/morgana_server_app';
  const cli = isWin ? 'bin\\morgana_cli.exe' : 'bin/morgana_cli';
  const clientLine = hasClient
    ? `| \`bin/morgana_client${isWin ? '.exe' : ''}\` | Native C++20 + SDL3 client (auto-discovers sibling \`morgana_server_app\`) |\n`
    : '';
  const gameList = games.length > 0 ? games.map((g) => `\`games/${g}/\``).join(', ') : '(none)';
  return `# Morgana Engine Native SDK (${version})

Zero-JVM standalone distribution: no Java installation required.

## Contents

| Path | Description |
| :--- | :--- |
| \`bin/morgana_server_app${isWin ? '.exe' : ''}\` | Dedicated authoritative C++20 server with built-in Admin Workbench |
| \`bin/morgana_cli${isWin ? '.exe' : ''}\` | Content, world, script, TLS, and Game Wiki CLI |
${clientLine}| \`games/\` | Public starter games (${gameList}) |
| \`docs/\` | Guides, Lua API reference, and JSON Schemas |
| \`licenses/\` | Bundled third-party licenses |
| \`worlds/\`, \`server-data/\` | Runtime data directories |

## Quick Start

Start a dedicated server with the Admin Workbench:

\`\`\`
${srv} --game games/${games[0] || 'blank'} --data server-data --ws-port 7002 --admin-port 7003
\`\`\`

Validate game content or build a Game Wiki:

\`\`\`
${cli} validate --game games/${games[0] || 'blank'}
${cli} game-wiki --game games/${games[0] || 'blank'}
\`\`\`
`;
}

export function packageNativeSdk({
  engineRoot = DEFAULT_ENGINE_ROOT,
  version = 'native',
  outDir,
  withClient = false,
  zip = false,
  platform = process.platform,
} = {}) {
  const absRoot = path.resolve(engineRoot);
  const isWin = platform === 'win32';
  const serverBin = findEngineBinary(absRoot, 'morgana_server_app', isWin);
  const cliBin = findEngineBinary(absRoot, 'morgana_cli', isWin);
  if (!serverBin || !cliBin) {
    const missing = [
      !serverBin ? 'morgana_server_app' : null,
      !cliBin ? 'morgana_cli' : null,
    ].filter(Boolean).join(', ');
    throw new Error(
      `Missing native engine binary (${missing}) under ${path.join(absRoot, 'build', 'cpp', 'engine-server')}. ` +
      `Build first with: cmake --build build/cpp --parallel`
    );
  }

  const sdkName = `morgana-native-sdk-${version}`;
  const absOut = path.resolve(outDir || path.join(absRoot, 'build', 'native-sdk', sdkName));
  if (fs.existsSync(absOut)) {
    fs.rmSync(absOut, { recursive: true, force: true });
  }
  const binOut = path.join(absOut, 'bin');
  fs.mkdirSync(binOut, { recursive: true });
  fs.mkdirSync(path.join(absOut, 'worlds'), { recursive: true });
  fs.mkdirSync(path.join(absOut, 'server-data'), { recursive: true });

  const bundledBinaries = [];
  let fileCount = 0;

  for (const src of [serverBin, cliBin]) {
    const dest = path.join(binOut, path.basename(src));
    fs.copyFileSync(src, dest);
    if (!isWin) fs.chmodSync(dest, 0o755);
    bundledBinaries.push(`bin/${path.basename(src)}`);
    fileCount++;
  }

  let hasClient = false;
  if (withClient) {
    const client = findClientBuildDir(absRoot, isWin);
    if (client) {
      const clientDest = path.join(binOut, path.basename(client.bin));
      fs.copyFileSync(client.bin, clientDest);
      if (!isWin) fs.chmodSync(clientDest, 0o755);
      bundledBinaries.push(`bin/${path.basename(client.bin)}`);
      fileCount++;
      for (const f of fs.readdirSync(client.dir)) {
        if (f.toLowerCase().endsWith('.dll') || f.toLowerCase().endsWith('.so')) {
          fs.copyFileSync(path.join(client.dir, f), path.join(binOut, f));
          fileCount++;
        }
      }
      const clientAssets = path.join(client.dir, 'assets');
      if (fs.existsSync(clientAssets)) {
        fileCount += copyDirFiltered(clientAssets, path.join(binOut, 'assets'));
      }
      hasClient = true;
    }
  }

  const sdkGames = readSdkGames(absRoot);
  const gamesIncluded = [];
  for (const gameId of sdkGames) {
    const gameSrc = path.join(absRoot, 'games', gameId);
    if (fs.existsSync(gameSrc)) {
      fileCount += copyDirFiltered(gameSrc, path.join(absOut, 'games', gameId));
      gamesIncluded.push(gameId);
    }
  }

  const docsSrc = path.join(absRoot, 'docs');
  const docsOut = path.join(absOut, 'docs');
  for (const docName of DOC_FILES) {
    const src = path.join(docsSrc, docName);
    if (fs.existsSync(src)) {
      fs.mkdirSync(docsOut, { recursive: true });
      fs.copyFileSync(src, path.join(docsOut, docName));
      fileCount++;
    }
  }
  const schemasSrc = path.join(docsSrc, 'schemas');
  if (fs.existsSync(schemasSrc)) {
    fileCount += copyDirFiltered(schemasSrc, path.join(docsOut, 'schemas'));
  }

  const licensesSrc = path.join(absRoot, 'third-party', 'licenses');
  if (fs.existsSync(licensesSrc)) {
    fileCount += copyDirFiltered(licensesSrc, path.join(absOut, 'licenses'));
  }

  fs.writeFileSync(
    path.join(absOut, 'README.md'),
    buildReadme({ version, isWin, hasClient, games: gamesIncluded }),
    'utf8'
  );
  fileCount++;

  const manifest = {
    schemaVersion: 1,
    version,
    platform,
    zeroJvm: true,
    createdAt: new Date().toISOString(),
    binaries: bundledBinaries,
    games: gamesIncluded,
    hasClient,
    fileCount,
  };
  fs.writeFileSync(path.join(absOut, 'SDK_MANIFEST.json'), JSON.stringify(manifest, null, 2) + '\n', 'utf8');

  let zipPath = null;
  if (zip) {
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

function main() {
  const args = process.argv.slice(2);
  const flagVal = (f) => {
    const i = args.indexOf(f);
    return i >= 0 && i + 1 < args.length ? args[i + 1] : undefined;
  };
  if (args.includes('--help')) {
    console.log('Usage: node tools/package-native-sdk.mjs [--version <ver>] [--out <dir>] [--with-client] [--zip]');
    return;
  }
  const res = packageNativeSdk({
    version: flagVal('--version') || 'native',
    outDir: flagVal('--out'),
    withClient: args.includes('--with-client'),
    zip: args.includes('--zip'),
  });
  console.log(`[native-sdk] Packaged ${res.outDir} (${res.manifest.fileCount} files, client=${res.manifest.hasClient})`);
  if (res.zipPath) console.log(`[native-sdk] Zip: ${res.zipPath}`);
}

const isEntrypoint = process.argv[1] && path.resolve(process.argv[1]) === path.resolve(fileURLToPath(import.meta.url));
if (isEntrypoint) {
  try {
    main();
  } catch (err) {
    console.error(`[native-sdk] FAIL: ${err.message}`);
    process.exit(1);
  }
}
