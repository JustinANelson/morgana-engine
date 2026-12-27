import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { createGame } from '../create.mjs';
import { exportGame } from '../export.mjs';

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
    assert.ok(res.manifest.copiedFiles > 0);
    assert.ok(fs.existsSync(path.join(outDir, 'game', 'game.json')));
    assert.ok(fs.existsSync(path.join(outDir, 'MANIFEST.json')));
    assert.ok(fs.existsSync(path.join(outDir, 'play-server.bat')));
    assert.ok(fs.existsSync(path.join(outDir, 'play-server.sh')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
