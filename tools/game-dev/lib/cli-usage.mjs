export function parseArgs(argv) {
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

export function printUsage() {
  console.log(`morgana-game: Fast game manifest, generator & sanity checker for Morgana Engine games

Usage:
  node tools/game-dev/cli.mjs create [--name <name>] [--genre blank|rpg|mmorpg|roguelike|farming|roleplay] [--skin classic|terminal] [--dir <path>] [--id <slug>] [--flat] [--no-agents] [--git]
  node tools/game-dev/cli.mjs index <game-dir> [--write] [--out <file>]
  node tools/game-dev/cli.mjs check <game-dir> [--json]
  node tools/game-dev/cli.mjs lua-types <game-dir> [--write] [--force]
  node tools/game-dev/cli.mjs assets <game-dir> [--write-ui-heights] [--sheet <out.html>] [--json]
  node tools/game-dev/cli.mjs patch-map <map.json> --ops <ops.json> [--out <file.json>] [--dry-run]
  node tools/game-dev/cli.mjs apply-bundle <game-dir> --bundle <bundle.json> [--dry-run]
  node tools/game-dev/cli.mjs sandbox <game-dir> [--dry-run] [--out <sandbox.json>]
  node tools/game-dev/cli.mjs render-view <game-dir> --map <id> --out <file.png> [--weather <type>] [--time-permille <0..999>] [--camera-x <x>] [--camera-y <y>] [--tilt <deg>] [--frames <n>] [--dry-run]
  node tools/game-dev/cli.mjs scenario <scenario.json> [--url <adminUrl>] [--data <server-data>] [--token <tok>]
  node tools/game-dev/cli.mjs mcp
  node tools/game-dev/cli.mjs dialogue <file-or-dir> --out <events-dir> [--force]
  node tools/game-dev/cli.mjs watch <game-dir> [--admin <url>] [--token <tok>] [--data <server-data>] [--dialogues <dir>]
  node tools/game-dev/cli.mjs economy <game-dir> [--json]
  node tools/game-dev/cli.mjs net-sim --listen <port> --target <host:port> [--latency <ms>] [--jitter <ms>] [--drop <0..1>]
  node tools/game-dev/cli.mjs graph <game-dir> [--out <file.mmd>] [--json]
  node tools/game-dev/cli.mjs world-map <game-dir> --out <file.html>
  node tools/game-dev/cli.mjs autotile <map.json> --rules <autotiles.json> [--layer <n>] [--write]
  node tools/game-dev/cli.mjs import-ldtk <world.ldtk> --out <maps-dir> [--first-id <n>] [--force]
  node tools/game-dev/cli.mjs i18n (extract <game-dir> [--out <file.json|file.csv>] | check <game-dir> --locale <file.json>)
  node tools/game-dev/cli.mjs save-inspect <server-data-dir> [--diff <other-dir>] [--json]
  node tools/game-dev/cli.mjs multi-client --count <n> [--admin <url>] [--data <server-data>] [--client <exe>] [--connect <host:port>] [--dry-run]
  node tools/game-dev/cli.mjs refs <game-dir> (--type <item|npc|map|tileset> --id <n> | --orphans) [--json]
  node tools/game-dev/cli.mjs balance-sim <game-dir> [--max-level <n>] [--json]
  node tools/game-dev/cli.mjs dialogue-decompile <event.json> [--out <file.dlg>]
  node tools/game-dev/cli.mjs patch-manifest <dir> --out <manifest.json> [--diff <old-manifest.json>]
  node tools/game-dev/cli.mjs export <game-dir> --out <dir> [--target native|wasm|server-only] [--zip] [--force]
Note: procedural art, audio, and asset-processing tools live in the standalone AssetForge toolkit.`);
}
