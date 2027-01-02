import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createGame } from '../create.mjs';
import { exportGame } from '../export.mjs';
import { packageNativeSdk } from '../../package-native-sdk.mjs';

test('exportGame validates, copies game files, and writes MANIFEST.json', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-export-'));
  try {
    const gameDir = path.join(tmp, 'my-game');
    const outDir = path.join(tmp, 'dist');
    createGame({
      name: 'Export Demo',
      genre: 'rpg',
      targetDir: gameDir,
      flat: true,
      agents: false,
    });

    // Fails fast when requested server runtime is missing
    const emptyEngine = path.join(tmp, 'empty-engine');
    fs.mkdirSync(emptyEngine, { recursive: true });
    assert.throws(
      () => exportGame(gameDir, outDir, { target: 'server-only', engineRoot: emptyEngine }),
      /installDist/
    );

    // Succeeds when allowPartial is explicitly enabled
    const res = exportGame(gameDir, outDir, { target: 'server-only', engineRoot: emptyEngine, allowPartial: true });
    assert.equal(res.manifest.gameName, 'Export Demo');
    assert.equal(res.manifest.target, 'server-only');
    assert.equal(res.manifest.included.server, false);
    assert.equal(res.manifest.included.serverKind, null);
    assert.ok(res.manifest.copiedFiles > 0);
    assert.ok(fs.existsSync(path.join(outDir, 'game', 'game.json')));
    assert.ok(fs.existsSync(path.join(outDir, 'MANIFEST.json')));
    assert.ok(fs.existsSync(path.join(outDir, 'play-server.bat')));
    assert.ok(fs.existsSync(path.join(outDir, 'play-server.sh')));

    // JVM fallback when only server-app installDist exists
    const jvmEngine = path.join(tmp, 'jvm-engine');
    const jvmBin = path.join(jvmEngine, 'server-app', 'build', 'install', 'server-app', 'bin');
    fs.mkdirSync(jvmBin, { recursive: true });
    fs.writeFileSync(path.join(jvmBin, 'server-app.bat'), '@echo off\r\n');
    const jvmOut = path.join(tmp, 'dist-jvm');
    const jvmRes = exportGame(gameDir, jvmOut, { target: 'server-only', engineRoot: jvmEngine });
    assert.equal(jvmRes.manifest.included.server, true);
    assert.equal(jvmRes.manifest.included.serverKind, 'jvm');
    assert.ok(fs.readFileSync(path.join(jvmOut, 'play-server.bat'), 'utf8').includes('server-app.bat'));

    // Native C++20 server binary takes precedence over JVM fallback
    const exeExt = process.platform === 'win32' ? '.exe' : '';
    const nativeDir = path.join(jvmEngine, 'build', 'cpp', 'engine-server');
    fs.mkdirSync(nativeDir, { recursive: true });
    fs.writeFileSync(path.join(nativeDir, `morgana_server_app${exeExt}`), 'native-srv');
    fs.writeFileSync(path.join(nativeDir, `morgana_cli${exeExt}`), 'native-cli');
    const natOut = path.join(tmp, 'dist-native');
    const natRes = exportGame(gameDir, natOut, { target: 'server-only', engineRoot: jvmEngine });
    assert.equal(natRes.manifest.included.server, true);
    assert.equal(natRes.manifest.included.serverKind, 'native');
    assert.ok(fs.existsSync(path.join(natOut, 'server', 'bin', `morgana_server_app${exeExt}`)));
    assert.ok(fs.existsSync(path.join(natOut, 'server', 'bin', `morgana_cli${exeExt}`)));
    assert.ok(fs.readFileSync(path.join(natOut, 'play-server.bat'), 'utf8').includes('morgana_server_app.exe'));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('packageNativeSdk stages a zero-JVM SDK bundle and optional sibling client', () => {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-native-sdk-test-'));
  try {
    const fakeEngine = path.join(tmp, 'engine');
    fs.mkdirSync(fakeEngine, { recursive: true });
    assert.throws(
      () => packageNativeSdk({ engineRoot: fakeEngine, outDir: path.join(tmp, 'out'), platform: 'win32' }),
      /Missing native engine binary/
    );

    fs.writeFileSync(path.join(fakeEngine, 'gradle.properties'), 'sdkGames=blank\n', 'utf8');
    const srvDir = path.join(fakeEngine, 'build', 'cpp', 'engine-server');
    fs.mkdirSync(srvDir, { recursive: true });
    fs.writeFileSync(path.join(srvDir, 'morgana_server_app.exe'), 'srv');
    fs.writeFileSync(path.join(srvDir, 'morgana_cli.exe'), 'cli');
    const cliDir = path.join(fakeEngine, 'client-cpp', 'build');
    fs.mkdirSync(path.join(cliDir, 'assets'), { recursive: true });
    fs.writeFileSync(path.join(cliDir, 'morgana_client.exe'), 'client');
    fs.writeFileSync(path.join(cliDir, 'SDL3.dll'), 'dll');
    fs.writeFileSync(path.join(cliDir, 'assets', 'test.txt'), 'asset');
    fs.mkdirSync(path.join(fakeEngine, 'games', 'blank'), { recursive: true });
    fs.writeFileSync(path.join(fakeEngine, 'games', 'blank', 'game.json'), '{"id":"blank"}');
    fs.mkdirSync(path.join(fakeEngine, 'docs', 'schemas'), { recursive: true });
    fs.writeFileSync(path.join(fakeEngine, 'docs', 'GETTING_STARTED.md'), '# Start\n');
    fs.writeFileSync(path.join(fakeEngine, 'docs', 'schemas', 'item.schema.json'), '{}');

    const outDir = path.join(tmp, 'sdk-out');
    const res = packageNativeSdk({
      engineRoot: fakeEngine,
      version: 'test1',
      outDir,
      withClient: true,
      platform: 'win32',
    });
    assert.equal(res.manifest.zeroJvm, true);
    assert.equal(res.manifest.hasClient, true);
    assert.deepEqual(res.manifest.games, ['blank']);
    assert.ok(fs.existsSync(path.join(outDir, 'bin', 'morgana_server_app.exe')));
    assert.ok(fs.existsSync(path.join(outDir, 'bin', 'morgana_cli.exe')));
    assert.ok(fs.existsSync(path.join(outDir, 'bin', 'morgana_client.exe')));
    assert.ok(fs.existsSync(path.join(outDir, 'bin', 'SDL3.dll')));
    assert.ok(fs.existsSync(path.join(outDir, 'bin', 'assets', 'test.txt')));
    assert.ok(fs.existsSync(path.join(outDir, 'games', 'blank', 'game.json')));
    assert.ok(fs.existsSync(path.join(outDir, 'docs', 'GETTING_STARTED.md')));
    assert.ok(fs.existsSync(path.join(outDir, 'README.md')));
    assert.ok(fs.existsSync(path.join(outDir, 'SDK_MANIFEST.json')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
