#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';
import { createGame, runInteractiveCreate } from './create.mjs';
import { inspectGameAssets } from './assets.mjs';
import { exportGame } from './export.mjs';
import { packAtlas } from './atlas-pack.mjs';
import { compileDialoguePath } from './dlg-compile.mjs';
import { generateLuaTypes } from './lua-tools.mjs';
import { optimizeGameAssets } from './png-optimize.mjs';
import { SFX_PRESETS, generateSfxFromSpec, synthesizeWav } from './sfx-gen.mjs';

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
  node tools/game-dev/cli.mjs lua-types <game-dir> [--write] [--force]
  node tools/game-dev/cli.mjs assets <game-dir> [--write-ui-heights] [--sheet <out.html>] [--optimize] [--dry-run] [--json]
  node tools/game-dev/cli.mjs sfx (--list-presets | --preset <name> --out <file.wav> [--seed <n>] | --spec <spec.json> --out <dir>) [--force]
  node tools/game-dev/cli.mjs atlas <input-dir> --out <basepath> [--padding <n>] [--max-width <n>] [--pot]
  node tools/game-dev/cli.mjs dialogue <file-or-dir> --out <events-dir> [--force]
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

  if (cmd === 'sfx') {
    if (flags['list-presets']) {
      console.log('Available SFX presets:', Object.keys(SFX_PRESETS).join(', '));
      return;
    }
    if (typeof flags.preset === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <file.wav> for sfx --preset');
      }
      const outPath = path.resolve(flags.out);
      if (fs.existsSync(outPath) && !flags.force) {
        console.log(`Skipped existing ${outPath} (pass --force to overwrite)`);
        return;
      }
      const seed = flags.seed !== undefined ? Number(flags.seed) : 1337;
      const wav = synthesizeWav({ preset: flags.preset, seed });
      fs.mkdirSync(path.dirname(outPath), { recursive: true });
      fs.writeFileSync(outPath, wav);
      console.log(`Generated ${outPath} (${wav.length} bytes, preset=${flags.preset})`);
      return;
    }
    if (typeof flags.spec === 'string') {
      if (typeof flags.out !== 'string' || !flags.out.trim()) {
        throw new Error('Missing --out <dir> for sfx --spec');
      }
      const res = generateSfxFromSpec(flags.spec, flags.out, { force: Boolean(flags.force) });
      console.log(`SFX spec -> ${res.outDir}: ${res.generated.length} generated, ${res.skipped.length} skipped`);
      return;
    }
    throw new Error('sfx requires --list-presets, --preset <name>, or --spec <spec.json>');
  }

  if (cmd === 'atlas') {
    const inputDir = positionals[1];
    if (!inputDir || typeof flags.out !== 'string' || !flags.out.trim()) {
      throw new Error('Usage: atlas <input-dir> --out <basepath> [--padding <n>] [--max-width <n>] [--pot]');
    }
    const res = packAtlas(inputDir, flags.out, {
      padding: flags.padding !== undefined ? Number(flags.padding) : 1,
      maxWidth: flags['max-width'] !== undefined ? Number(flags['max-width']) : 2048,
      powerOfTwo: Boolean(flags.pot),
    });
    console.log(`Packed ${res.frameCount} frame(s) into ${res.pngPath} (${res.width}x${res.height}, ${res.bytes} B) + ${res.jsonPath}`);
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

  const gameDir = path.resolve(positionals[1] || '.');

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
    if (flags.optimize) {
      const optRes = optimizeGameAssets(gameDir, { dryRun: Boolean(flags['dry-run']) });
      if (flags.json) {
        console.log(JSON.stringify(optRes, null, 2));
      } else {
        const tag = optRes.dryRun ? ' (dry-run)' : '';
        console.log(`PNG optimize${tag} (${optRes.gameDir}): ${optRes.filesOptimized}/${optRes.filesScanned} file(s) shrunk, saved ${optRes.bytesSaved} byte(s)`);
        for (const d of optRes.details) {
          console.log(`  ${d.file}: ${d.originalBytes} -> ${d.optimizedBytes} (-${d.bytesSaved} B)`);
        }
      }
      return;
    }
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
