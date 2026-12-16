#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';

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
  console.log(`morgana-game: Fast game manifest & sanity checker for Morgana Engine games

Usage:
  node tools/game-dev/cli.mjs index <game-dir> [--write] [--out <file>]
  node tools/game-dev/cli.mjs check <game-dir> [--json]`);
}

function main() {
  const { positionals, flags } = parseArgs(process.argv.slice(2));
  const cmd = positionals[0];
  if (!cmd || cmd === '--help' || cmd === 'help') {
    printUsage();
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

  throw new Error(`Unknown command '${cmd}'. Run with --help for usage.`);
}

try {
  main();
} catch (err) {
  console.error(`game-dev error: ${err.message}`);
  process.exit(1);
}
