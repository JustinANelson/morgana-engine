#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';
import { createGame, runInteractiveCreate } from './create.mjs';
import { inspectGameAssets } from './assets.mjs';
import { exportGame } from './export.mjs';

function parseArgs(argv) {
  const positionals = [];
  const flags = {};
  for (let i = 0; i < argv.length; i++) {
    const arg = argv[i];
    if (arg.startsWith('--')) {
      const key = arg.slice(2);
      const next = argv[i + 1];
      if (next !== undefined && !next.startsWith('--')) {
        flags[key] = next;
        i++;
      } else {
        flags[key] = true;
      }
    } else {
      positionals.push(arg);
    }
  }
  return { positionals, flags };
}

function printUsage() {
  console.log(`morgana-game: Fast game manifest, generator & sanity checker for Morgana Engine games

Usage:
  node tools/game-dev/cli.mjs create [--name <name>] [--genre blank|rpg|mmorpg|roguelike|farming|roleplay] [--skin classic|terminal] [--dir <path>] [--id <slug>] [--flat] [--no-agents] [--git]
  node tools/game-dev/cli.mjs index <game-dir> [--write] [--out <file>]
  node tools/game-dev/cli.mjs check <game-dir> [--json]
  node tools/game-dev/cli.mjs assets <game-dir> [--write-ui-heights] [--sheet <out.html>] [--json]
  node tools/game-dev/cli.mjs export <game-dir> --out <dir> [--target native|wasm|server-only] [--zip] [--force]`);
}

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

  const gameDir = path.resolve(positionals[1] || '.');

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

  if (cmd === 'export') {
    if (typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Missing --out <dir> for export');
    }
    const res = exportGame(gameDir, flags.out, {
      target: typeof flags.target === 'string' ? flags.target : 'server-only',
      zip: Boolean(flags.zip),
      force: Boolean(flags.force),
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
