#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';
import { createGame, runInteractiveCreate } from './create.mjs';
import { inspectGameAssets } from './assets.mjs';
import { exportGame } from './export.mjs';
import { compileDialoguePath, decompileDialogue } from './dlg-compile.mjs';
import { generateLuaTypes } from './lua-tools.mjs';
import { patchMapFile } from './patch-map.mjs';
import { applyContentBundle } from './apply-bundle.mjs';
import { prepareSandbox } from './sandbox.mjs';
import { handleUnifiedMcp } from './mcp.mjs';
import { renderView } from './render-view.mjs';
import { runEventScenario } from './scenario-test.mjs';
import { makeApi, resolveConfig } from '../morgana-ctl/tools.mjs';
import { startWatcher } from './watch.mjs';
import { auditEconomy } from './economy.mjs';
import { startNetSim } from './net-sim.mjs';
import { analyzeDependencies, buildWorldMapHtml, formatMermaidGraph } from './dep-graph.mjs';
import { applyAutotileRules } from './autotile.mjs';
import { importLdtkWorld } from './ldtk-import.mjs';
import { checkI18nLocale, extractI18nStrings, writeI18nOutput } from './i18n.mjs';
import { inspectSaveData } from './save-inspect.mjs';
import { launchMultiClient } from './multi-client.mjs';
import { findOrphanAssets, findReferences } from './refs.mjs';
import { simulateBalanceCurves } from './balance-sim.mjs';
import { buildPatchManifest, diffPatchManifests } from './patch-manifest.mjs';

import { parseArgs, printUsage } from './lib/cli-usage.mjs';

async function main() {
  const { positionals, flags } = parseArgs(process.argv.slice(2));
  const cmd = positionals[0];
  if (!cmd || cmd === '--help' || cmd === 'help') {
    printUsage();
    return;
  }

  if (cmd === 'create') {
    if (typeof flags.name === 'string' && flags.name.trim()) {
      const res = createGame({
        name: flags.name,
        genre: typeof flags.genre === 'string' ? flags.genre : 'rpg',
        skin: typeof flags.skin === 'string' ? flags.skin : 'classic',
        targetDir: typeof flags.dir === 'string' ? flags.dir : undefined,
        id: typeof flags.id === 'string' ? flags.id : undefined,
        flat: Boolean(flags.flat),
        agents: !Boolean(flags['no-agents']),
        initGit: Boolean(flags.git),
      });
      console.log(`Created "${flags.name}" (${res.genre}, ${res.skin}) at ${res.targetDir}`);
      console.log(`Game check: ${res.check.errors.length} error(s), ${res.check.warnings.length} warning(s)`);
      if (!res.check.ok) process.exit(1);
    } else {
      await runInteractiveCreate();
    }
    return;
  }

  if (cmd === 'dialogue') {
    const inputPath = positionals[1];
    if (!inputPath || typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: dialogue <file-or-dir> --out <events-dir> [--force]');
    }
    const res = compileDialoguePath(inputPath, flags.out, { force: Boolean(flags.force) });
    console.log(`Dialogue -> ${res.outDir}: ${res.compiled.length} compiled, ${res.skipped.length} skipped`);
    return;
  }

  if (cmd === 'net-sim') {
    const target = String(flags.target || '');
    const [tHost, tPortStr] = target.includes(':') ? target.split(':') : ['127.0.0.1', target];
    const sim = await startNetSim({
      listenPort: Number(flags.listen || 7199),
      targetHost: tHost || '127.0.0.1',
      targetPort: Number(tPortStr),
      latencyMs: Number(flags.latency || 80),
      jitterMs: Number(flags.jitter || 20),
      dropRate: Number(flags.drop || 0),
    });
    console.log(`net-sim listening on ${sim.host}:${sim.port} -> ${tHost}:${tPortStr} (latency=${flags.latency || 80}ms, jitter=${flags.jitter || 20}ms, drop=${flags.drop || 0})`);
    await new Promise(() => {}); // Keep running until Ctrl+C
  }

  if (cmd === 'autotile') {
    const mapPath = positionals[1];
    if (!mapPath || typeof flags.rules !== 'string') throw new Error('Usage: autotile <map.json> --rules <autotiles.json> [--layer <n>] [--write]');
    const res = applyAutotileRules(mapPath, flags.rules, { layer: flags.layer, write: Boolean(flags.write) });
    console.log(`autotile (${res.mapPath}): ${res.changedTiles} tile(s) updated${res.wrote ? ' (written)' : ' (dry-run, pass --write to save)'}`);
    return;
  }

  if (cmd === 'import-ldtk') {
    const ldtkPath = positionals[1];
    if (!ldtkPath || typeof flags.out !== 'string') throw new Error('Usage: import-ldtk <world.ldtk> --out <maps-dir> [--first-id <n>] [--force]');
    const res = importLdtkWorld(ldtkPath, flags.out, { firstId: flags['first-id'], force: Boolean(flags.force) });
    console.log(`import-ldtk -> ${res.outDir}: ${res.imported.length} imported, ${res.skipped.length} skipped`);
    return;
  }

  if (cmd === 'save-inspect') {
    const dataDir = positionals[1];
    if (!dataDir) throw new Error('Usage: save-inspect <server-data-dir> [--diff <other-dir>] [--json]');
    const res = inspectSaveData(dataDir, { diffDir: flags.diff });
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`save-inspect (${res.dataDir}): ${res.totalFiles} file(s), ${res.totalBytes} B, ${res.accounts} account(s), ${res.characters} character(s), ${res.sqliteFiles.length} sqlite db(s)`);
      if (res.diff) console.log(`  diff vs ${res.diff.otherDir}: +${res.diff.added.length} -${res.diff.removed.length} ~${res.diff.changed.length}`);
    }
    return;
  }

  if (cmd === 'i18n') {
    const sub = positionals[1];
    const gDir = path.resolve(positionals[2] || '.');
    if (sub === 'extract') {
      const strings = extractI18nStrings(gDir);
      if (typeof flags.out === 'string') {
        const outP = writeI18nOutput(strings, flags.out);
        console.log(`i18n extract: ${Object.keys(strings).length} string(s) -> ${outP}`);
      } else {
        process.stdout.write(JSON.stringify(strings, null, 2) + '\n');
      }
      return;
    }
    if (sub === 'check') {
      if (typeof flags.locale !== 'string') throw new Error('Usage: i18n check <game-dir> --locale <file.json>');
      const res = checkI18nLocale(gDir, flags.locale);
      console.log(`i18n check: ${res.totalKeys} key(s), ${res.missing.length} missing, ${res.extra.length} extra`);
      if (!res.ok) process.exit(1);
      return;
    }
    throw new Error('Usage: i18n (extract <game-dir> [--out <file>] | check <game-dir> --locale <file.json>)');
  }

  if (cmd === 'dialogue-decompile') {
    const evPath = positionals[1];
    if (!evPath) throw new Error('Usage: dialogue-decompile <event.json> [--out <file.dlg>]');
    const doc = JSON.parse(fs.readFileSync(path.resolve(evPath), 'utf8'));
    const dlg = decompileDialogue(doc);
    if (typeof flags.out === 'string') {
      const absOut = path.resolve(flags.out);
      fs.mkdirSync(path.dirname(absOut), { recursive: true });
      fs.writeFileSync(absOut, dlg, 'utf8');
      console.log(`Decompiled ${evPath} -> ${absOut}`);
    } else {
      process.stdout.write(dlg);
    }
    return;
  }

  if (cmd === 'patch-manifest') {
    const dir = positionals[1];
    if (!dir) throw new Error('Usage: patch-manifest <dir> --out <manifest.json> [--diff <old-manifest.json>]');
    const manifest = buildPatchManifest(dir, { outPath: typeof flags.out === 'string' ? flags.out : undefined });
    if (typeof flags.diff === 'string') {
      const oldM = JSON.parse(fs.readFileSync(path.resolve(flags.diff), 'utf8'));
      const d = diffPatchManifests(oldM, manifest);
      console.log(`patch-manifest diff: +${d.added.length} ~${d.changed.length} -${d.removed.length} (${d.downloadBytes} B to download)`);
    } else {
      console.log(`patch-manifest: ${manifest.fileCount} file(s), ${manifest.totalBytes} B`);
    }
    return;
  }

  if (cmd === 'multi-client') {
    const res = await launchMultiClient(flags.count || 2, {
      adminUrl: typeof flags.admin === 'string' ? flags.admin : undefined,
      token: typeof flags.token === 'string' ? flags.token : undefined,
      dataDir: typeof flags.data === 'string' ? flags.data : undefined,
      clientExe: typeof flags.client === 'string' ? flags.client : undefined,
      connect: typeof flags.connect === 'string' ? flags.connect : undefined,
      dryRun: Boolean(flags['dry-run']),
    });
    console.log(`multi-client${res.dryRun ? ' (dry-run)' : ''}: ${res.launched.length} client(s)`);
    for (const c of res.launched) console.log(`  ${c.username} -> ${c.connect}${c.pid ? ` (pid=${c.pid})` : ''}`);
    return;
  }

  const gameDir = path.resolve(positionals[1] || '.');

  if (cmd === 'refs') {
    const res = flags.orphans
      ? findOrphanAssets(gameDir)
      : findReferences(gameDir, flags.type || 'item', flags.id || 0);
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else if (flags.orphans) {
      console.log(`Orphan assets (${gameDir}): ${res.orphans.length} unused PNG(s)`);
      for (const o of res.orphans) console.log(`  ${o}`);
    } else {
      console.log(`References to ${res.type} #${res.id}: ${res.refs.length}`);
      for (const r of res.refs) console.log(`  ${r}`);
    }
    return;
  }

  if (cmd === 'balance-sim') {
    const res = simulateBalanceCurves(gameDir, { maxLevel: flags['max-level'] });
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`Balance simulation (${res.gameName || gameDir}, maxLevel=${res.maxLevel}, xpExpr="${res.xpExpr}"):`);
      for (const row of res.levels) {
        const vTxt = Object.entries(row.vitals).map(([k, v]) => `${k}=${v}`).join(' ');
        console.log(`  Lv ${String(row.level).padStart(2)}: xp=${row.xpRequired}${vTxt ? ' ' + vTxt : ''}`);
      }
    }
    return;
  }

  if (cmd === 'watch') {
    startWatcher(gameDir, {
      adminUrl: typeof flags.admin === 'string' ? flags.admin : undefined,
      token: typeof flags.token === 'string' ? flags.token : undefined,
      dataDir: typeof flags.data === 'string' ? flags.data : undefined,
      dialoguesDir: typeof flags.dialogues === 'string' ? flags.dialogues : undefined,
    });
    console.log(`Watching ${gameDir} (Ctrl+C to stop)...`);
    await new Promise(() => {});
  }

  if (cmd === 'economy') {
    const res = auditEconomy(gameDir);
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else {
      console.log(`Economy audit (${gameDir}): ${res.errors.length} error(s), ${res.warnings.length} warning(s)`);
      for (const e of res.errors) console.log(`  ERROR: ${e}`);
      for (const w of res.warnings) console.log(`  WARN:  ${w}`);
    }
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'graph') {
    const res = analyzeDependencies(gameDir);
    if (!res.ok) throw new Error(res.error);
    if (flags.json) console.log(JSON.stringify(res, null, 2));
    else if (typeof flags.out === 'string') {
      const mmd = formatMermaidGraph(res);
      fs.mkdirSync(path.dirname(path.resolve(flags.out)), { recursive: true });
      fs.writeFileSync(path.resolve(flags.out), mmd, 'utf8');
      console.log(`Wrote Mermaid dependency graph (${res.keys.length} key(s)) -> ${path.resolve(flags.out)}`);
    } else {
      console.log(`Dependency graph (${gameDir}): ${res.keys.length} key(s), ${res.orphanedReaders.length} orphaned reader(s), ${res.orphanedWriters.length} orphaned writer(s)`);
      for (const k of res.orphanedReaders) console.log(`  ORPHAN READ:  [${k.kind}] ${k.key} <- ${k.readers.join(', ')}`);
      for (const k of res.orphanedWriters) console.log(`  ORPHAN WRITE: [${k.kind}] ${k.key} -> ${k.writers.join(', ')}`);
    }
    return;
  }

  if (cmd === 'world-map') {
    const out = typeof flags.out === 'string' ? flags.out : path.join(gameDir, 'world-map.html');
    const res = buildWorldMapHtml(gameDir, out);
    console.log(`World map (${res.mapCount} map(s)) -> ${res.outPath}`);
    return;
  }

  if (cmd === 'lua-types') {
    const res = generateLuaTypes(gameDir, { write: Boolean(flags.write), force: Boolean(flags.force) });
    if (res.wrote) {
      console.log(`Wrote ${res.typesPath} and ${res.luarcPath} (${res.api.registerHooks.length} hooks, ${res.api.worldMembers.length} world members, source=${res.api.source})`);
    } else {
      process.stdout.write(res.metaContent);
    }
    return;
  }

  if (cmd === 'index') {
    const md = generateGameIndex(gameDir);
    if (flags.write || flags.out) {
      const outPath = path.resolve(typeof flags.out === 'string' ? flags.out : path.join(gameDir, 'GAME_INDEX.md'));
      fs.writeFileSync(outPath, md, 'utf8');
      console.log(`Wrote ${outPath}`);
    } else {
      process.stdout.write(md);
    }
    return;
  }

  if (cmd === 'check') {
    const res = checkGame(gameDir);
    if (flags.json) {
      console.log(JSON.stringify(res, null, 2));
    } else {
      console.log(`Game check (${gameDir}): ${res.errors.length} error(s), ${res.warnings.length} warning(s)`);
      for (const e of res.errors) console.log(`  ERROR: ${e}`);
      for (const w of res.warnings) console.log(`  WARN:  ${w}`);
    }
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'assets') {
    const res = inspectGameAssets(gameDir, {
      writeUiHeights: Boolean(flags['write-ui-heights']),
      sheet: typeof flags.sheet === 'string' ? flags.sheet : undefined,
    });
    if (flags.json) {
      console.log(JSON.stringify(res, null, 2));
    } else {
      console.log(`Asset scan (${res.gameDir}): ${res.count} PNG(s), ${res.warnings.length} warning(s)`);
      for (const w of res.warnings) console.log(`  WARN: ${w}`);
      if (res.wroteUiHeights) console.log(`Updated sprites.uiHeights in game.json (${Object.keys(res.uiHeights).length} sprite(s)).`);
      if (res.sheetPath) console.log(`Wrote contact sheet: ${res.sheetPath}`);
    }
    return;
  }

  if (cmd === 'patch-map') {
    const mapPath = positionals[1];
    if (!mapPath || typeof flags.ops !== 'string') throw new Error('Usage: patch-map <map.json> --ops <ops.json> [--out <file>] [--dry-run]');
    const ops = JSON.parse(fs.readFileSync(path.resolve(flags.ops), 'utf8'));
    const res = patchMapFile(mapPath, Array.isArray(ops) ? ops : (ops.ops || []), { outPath: typeof flags.out === 'string' ? flags.out : null, dryRun: Boolean(flags['dry-run']) });
    console.log(JSON.stringify(res, null, 2));
    return;
  }

  if (cmd === 'apply-bundle') {
    const gDir = positionals[1] || gameDir;
    if (typeof flags.bundle !== 'string') throw new Error('Usage: apply-bundle <game-dir> --bundle <bundle.json> [--dry-run]');
    const bundle = JSON.parse(fs.readFileSync(path.resolve(flags.bundle), 'utf8'));
    const res = applyContentBundle(gDir, bundle, { dryRun: Boolean(flags['dry-run']) });
    console.log(JSON.stringify(res, null, 2));
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'sandbox') {
    const res = await prepareSandbox(positionals[1] || gameDir, { dryRun: Boolean(flags['dry-run']), manifestOut: typeof flags.out === 'string' ? flags.out : null });
    console.log(JSON.stringify(res, null, 2));
    return;
  }

  if (cmd === 'render-view') {
    const res = renderView({
      gameDir: positionals[1] || gameDir,
      mapId: Number(flags.map ?? 1),
      outPath: typeof flags.out === 'string' ? flags.out : 'build/render_view.png',
      weather: typeof flags.weather === 'string' ? flags.weather : '',
      timePermille: flags['time-permille'] !== undefined ? Number(flags['time-permille']) : null,
      cameraX: flags['camera-x'] !== undefined ? Number(flags['camera-x']) : null,
      cameraY: flags['camera-y'] !== undefined ? Number(flags['camera-y']) : null,
      tilt: flags.tilt !== undefined ? Number(flags.tilt) : null,
      frames: Number(flags.frames ?? 3),
      dumpTelemetry: typeof flags['dump-telemetry'] === 'string' ? flags['dump-telemetry'] : '',
      dryRun: Boolean(flags['dry-run']),
    });
    console.log(JSON.stringify(res, null, 2));
    return;
  }

  if (cmd === 'scenario') {
    const scenPath = positionals[1];
    if (!scenPath) throw new Error('Usage: scenario <scenario.json> [--url <adminUrl>] [--data <server-data>]');
    const fsData = JSON.parse(fs.readFileSync(path.resolve(scenPath), 'utf8'));
    const api = makeApi(resolveConfig({
      url: typeof flags.url === 'string' ? flags.url : undefined,
      dataDir: typeof flags.data === 'string' ? flags.data : undefined,
      token: typeof flags.token === 'string' ? flags.token : undefined,
    }));
    const res = await runEventScenario(fsData, api);
    console.log(JSON.stringify(res, null, 2));
    if (!res.ok) process.exit(1);
    return;
  }

  if (cmd === 'mcp') {
    const readline = await import('node:readline');
    const rl = readline.createInterface({ input: process.stdin });
    rl.on('line', async (line) => {
      if (!line.trim()) return;
      let msg;
      try { msg = JSON.parse(line); } catch {
        process.stdout.write(JSON.stringify({ jsonrpc: '2.0', id: null, error: { code: -32700, message: 'Parse error' } }) + '\n');
        return;
      }
      const reply = await handleUnifiedMcp(msg);
      if (reply) process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...reply }) + '\n');
    });
    rl.on('close', () => process.exit(0));
    process.stderr.write('morgana-dev unified MCP server ready\n');
    return;
  }

  if (cmd === 'export') {
    if (typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Missing --out <dir> for export');
    }
    const res = exportGame(gameDir, flags.out, {
      target: typeof flags.target === 'string' ? flags.target : 'server-only',
      zip: Boolean(flags.zip),
      force: Boolean(flags.force),
      allowPartial: Boolean(flags['allow-partial']),
    });
    console.log(`Exported ${res.manifest.gameName} (${res.manifest.target}) -> ${res.outDir}`);
    if (res.zipPath) console.log(`Archive: ${res.zipPath}`);
    return;
  }

  throw new Error(`Unknown command '${cmd}'. Run with --help for usage.`);
}

main().catch((err) => {
  console.error(`game-dev error: ${err.message}`);
  process.exit(1);
});
