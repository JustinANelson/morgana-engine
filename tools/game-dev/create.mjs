import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import readline from 'node:readline/promises';
import { fileURLToPath } from 'node:url';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const DEFAULT_ENGINE_ROOT = path.resolve(__dirname, '..', '..');

export const GENRE_PRESETS = {
  blank: {
    template: 'blank',
    title: 'Blank Starter',
    description: 'Minimal 20x20 town map, 1 class, 1 item, 1 NPC, 1 Lua script.',
  },
  rpg: {
    template: 'blank',
    title: 'Classic RPG',
    description: 'Minimal starter scaffold ready for towns, quests, shopkeepers, combat, and dungeons.',
  },
  mmorpg: {
    template: 'blank',
    title: 'Open-World MMORPG',
    description: 'Minimal starter scaffold ready for seamless multi-zone maps, classes, life skills, and shops.',
  },
  roguelike: {
    template: 'project-fragment',
    title: 'Action Roguelike',
    description: 'Co-op action roguelike showcase with keyword-gated generated dungeon floors and action combat.',
  },
  shooter: {
    template: 'morgana-scrimmage',
    title: 'Twin-Stick Shooter',
    description: '30 TPS neon sci-fi twin-stick shooter with RPG classes, procedural sectors, and PvP arena.',
  },
  farming: {
    template: 'blank',
    title: 'Cozy Farming / Life Sim',
    description: 'Peaceful world with day/night clock, tilling, watering, turnip crops, and starter tools.',
  },
  roleplay: {
    template: 'blank',
    title: 'Social / Roleplay World',
    description: 'Peaceful world with day/night clock, social systems, and zero combat clutter.',
  },
};

function normalizePath(p) {
  let resolved = path.resolve(p).replace(/\\/g, '/');
  if (/^[A-Z]:/.test(resolved)) resolved = resolved[0].toLowerCase() + resolved.slice(1);
  return resolved;
}

export function slugifyId(name) {
  return String(name || '')
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, '_')
    .replace(/^_+|_+$/g, '') || 'my_game';
}

export function toPascalFolder(name) {
  const words = String(name || 'MyGame')
    .replace(/[^a-zA-Z0-9\s]+/g, ' ')
    .trim()
    .split(/\s+/)
    .filter(Boolean);
  if (words.length === 0) return 'MyGame';
  return words.map((w) => w[0].toUpperCase() + w.slice(1)).join('');
}

function copyDirSync(src, dest) {
  fs.mkdirSync(dest, { recursive: true });
  for (const entry of fs.readdirSync(src, { withFileTypes: true })) {
    const srcPath = path.join(src, entry.name);
    const destPath = path.join(dest, entry.name);
    if (entry.isDirectory()) {
      copyDirSync(srcPath, destPath);
    } else if (entry.isFile()) {
      fs.copyFileSync(srcPath, destPath);
    }
  }
}

function applyFarmingPreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = JSON.parse(fs.readFileSync(gjPath, 'utf8'));

  gj.tags = ['farming', 'cozy', 'life-sim'];
  gj.combat = { ...(gj.combat || {}), module: 'noop' };
  gj.clock = {
    dayLengthTicks: 12000,
    daysPerSeason: 28,
    seasons: ['Spring', 'Summer', 'Autumn', 'Winter'],
    startTimePermille: 350,
    dayNight: true,
  };
  gj.worldObjects = {
    kinds: [
      {
        id: 'soil',
        name: 'Tilled Soil',
        blocksMovement: false,
        maxHp: 10,
      },
    ],
  };
  gj.farming = {
    soilKind: 'soil',
    tillToolItemIds: [2],
    waterToolItemIds: [3],
    tillableMapIds: [1],
    wateredForTicks: 2400,
    anyoneMayWater: true,
    crops: [
      {
        id: 'turnip',
        name: 'Turnip',
        seedItemId: 4,
        produceItemId: 5,
        minYield: 1,
        maxYield: 2,
        stages: [
          { name: 'Sprout', durationTicks: 600 },
          { name: 'Growing', durationTicks: 600 },
          { name: 'Ripe', durationTicks: 0 },
        ],
      },
    ],
  };

  fs.writeFileSync(gjPath, JSON.stringify(gj, null, 2) + '\n', 'utf8');

  const itemsDir = path.join(gameDir, 'data', 'items');
  fs.mkdirSync(itemsDir, { recursive: true });
  const writeItem = (id, doc) => {
    const file = `item_${String(id).padStart(3, '0')}.json`;
    fs.writeFileSync(path.join(itemsDir, file), JSON.stringify({ id, ...doc, schemaVersion: 2 }, null, 2) + '\n', 'utf8');
  };

  writeItem(2, { name: 'Rusty Hoe', description: 'Tills open ground into soil.', type: 'TOOL', iconId: 1, stackable: false, price: 25, levelReq: 1 });
  writeItem(3, { name: 'Watering Can', description: 'Waters tilled soil so crops grow.', type: 'TOOL', iconId: 1, stackable: false, price: 25, levelReq: 1 });
  writeItem(4, { name: 'Turnip Seeds', description: 'Plant in tilled soil. Grows in any season.', type: 'CONSUMABLE', iconId: 1, stackable: true, maxStack: 99, price: 10, levelReq: 1 });
  writeItem(5, { name: 'Fresh Turnip', description: 'A crisp homegrown turnip.', type: 'MATERIAL', iconId: 1, stackable: true, maxStack: 99, price: 35, levelReq: 1 });

  const classPath = path.join(gameDir, 'data', 'classes', 'class_001.json');
  if (fs.existsSync(classPath)) {
    const cls = JSON.parse(fs.readFileSync(classPath, 'utf8'));
    cls.name = 'Homesteader';
    cls.description = 'Starts with a hoe, watering can, and turnip seeds.';
    cls.startingItems = [
      { itemId: 2, amount: 1 },
      { itemId: 3, amount: 1 },
      { itemId: 4, amount: 6 },
    ];
    fs.writeFileSync(classPath, JSON.stringify(cls, null, 2) + '\n', 'utf8');
  }
}

function applyRoleplayPreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = JSON.parse(fs.readFileSync(gjPath, 'utf8'));
  gj.tags = ['roleplay', 'social'];
  gj.combat = { ...(gj.combat || {}), module: 'noop' };
  gj.clock = {
    dayLengthTicks: 12000,
    daysPerSeason: 28,
    seasons: ['Spring', 'Summer', 'Autumn', 'Winter'],
    startTimePermille: 400,
    dayNight: true,
  };
  fs.writeFileSync(gjPath, JSON.stringify(gj, null, 2) + '\n', 'utf8');
}

function writeLauncherScripts(targetDir, normEngine, gameSubdir, gameName = path.basename(targetDir)) {
  const ps1 = `param(
    [ValidateSet("play", "edit", "server", "client", "check", "index", "wiki", "playtest")]
    [string]$Action = "play",
    [string]$Scenario = "playtests/smoke.json",
    [switch]$Gui
)

$ErrorActionPreference = "Stop"
$repoRoot = $PSScriptRoot
$engine = if ($env:MORGANA_ENGINE) { $env:MORGANA_ENGINE } else { "${normEngine}" }
if (-not (Test-Path $engine)) {
    throw "Morgana Engine not found at '$engine'. Set MORGANA_ENGINE to your Morgana Engine folder."
}

$gameDir = Join-Path $repoRoot "${gameSubdir}"
$dataDir = Join-Path $repoRoot "server-data"
$gradlew = Join-Path $engine "gradlew.bat"

switch ($Action) {
    "check" {
        & node (Join-Path $engine "tools/game-dev/cli.mjs") check $gameDir
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        Push-Location $engine
        try { & $gradlew :server-app:validateContent "-PcontentArgs=--game \`"$gameDir\`"" } finally { Pop-Location }
    }
    "index" {
        & node (Join-Path $engine "tools/game-dev/cli.mjs") index $gameDir --write
    }
    "wiki" {
        Push-Location $engine
        try { & $gradlew :server-app:gameWiki "-PcontentArgs=--game \`"$gameDir\`"" } finally { Pop-Location }
    }
    "server" {
        $serverArgs = "--game \`"$gameDir\`" --data \`"$dataDir\`" --web --agent"
        if ($Gui) { $serverArgs += " --gui" }
        Push-Location $engine
        try { & $gradlew :server-app:run --args="$serverArgs" } finally { Pop-Location }
    }
    "client" {
        $exe = Join-Path $engine "client-cpp\\build\\morgana_client.exe"
        if (-not (Test-Path $exe)) {
            throw "C++ client not built at '$exe'. Build it in Morgana Engine first."
        }
        & $exe --connect 127.0.0.1:7002
    }
    "playtest" {
        & node (Join-Path $engine "tools/morgana-ctl/playtest.mjs") (Join-Path $repoRoot $Scenario) --game $gameDir
    }
    default {
        Write-Host "Starting Morgana server for $gameDir ..." -ForegroundColor Cyan
        Start-Process powershell -ArgumentList "-NoExit", "-Command", "& '$PSCommandPath' -Action server"
        Start-Sleep -Seconds 3
        $exe = Join-Path $engine "client-cpp\\build\\morgana_client.exe"
        if (Test-Path $exe) {
            if ($Action -eq "edit") {
                Write-Host "Press F1 in-game to open the live World & Content Editors." -ForegroundColor Yellow
            }
            & $exe --connect 127.0.0.1:7002
        } else {
            Write-Host "Server starting on 127.0.0.1:7002 (C++ client binary not found at $exe)." -ForegroundColor Yellow
        }
    }
}
`;
  fs.writeFileSync(path.join(targetDir, 'play.ps1'), ps1, 'utf8');

  const sh = `#!/usr/bin/env bash
set -euo pipefail
REPO_ROOT="$(cd "$(dirname "$0")" && pwd)"
ENGINE="\${MORGANA_ENGINE:-${normEngine}}"
GAME_DIR="$REPO_ROOT/${gameSubdir}"
DATA_DIR="$REPO_ROOT/server-data"
ACTION="\${1:-play}"

case "$ACTION" in
  check)
    node "$ENGINE/tools/game-dev/cli.mjs" check "$GAME_DIR"
    (cd "$ENGINE" && ./gradlew :server-app:validateContent "-PcontentArgs=--game $GAME_DIR")
    ;;
  index)
    node "$ENGINE/tools/game-dev/cli.mjs" index "$GAME_DIR" --write
    ;;
  wiki)
    (cd "$ENGINE" && ./gradlew :server-app:gameWiki "-PcontentArgs=--game $GAME_DIR")
    ;;
  server)
    (cd "$ENGINE" && ./gradlew :server-app:run --args="--game $GAME_DIR --data $DATA_DIR --web --agent")
    ;;
  playtest)
    node "$ENGINE/tools/morgana-ctl/playtest.mjs" "\${2:-$REPO_ROOT/playtests/smoke.json}" --game "$GAME_DIR"
    ;;
  *)
    echo "Starting server for $GAME_DIR ..."
    (cd "$ENGINE" && ./gradlew :server-app:run --args="--game $GAME_DIR --data $DATA_DIR --web --agent")
    ;;
esac
`;
  fs.writeFileSync(path.join(targetDir, 'play.sh'), sh, 'utf8');

  const safeTitle = String(gameName).replace(/[\r\n&|<>^%]+/g, ' ').trim() || path.basename(targetDir);
  const batGui = [
    '@echo off',
    'setlocal',
    'cd /d "%~dp0"',
    `title ${safeTitle} Server (GUI)`,
    'powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0play.ps1" -Action server -Gui %*',
    'if errorlevel 1 pause',
    '',
  ].join('\r\n');
  const batHeadless = [
    '@echo off',
    'setlocal',
    'cd /d "%~dp0"',
    `title ${safeTitle} Server`,
    'powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0play.ps1" -Action server %*',
    'if errorlevel 1 pause',
    '',
  ].join('\r\n');
  fs.writeFileSync(path.join(targetDir, 'start-server-gui.bat'), batGui, 'utf8');
  fs.writeFileSync(path.join(targetDir, 'start-server.bat'), batHeadless, 'utf8');
}

function writeAgentIntegration(targetDir, normEngine, gameSubdir) {
  const agyHook = `${normEngine}/tools/agent-coord/hook-antigravity.mjs`;
  const claudeHook = `${normEngine}/tools/agent-coord/hook-claude.mjs`;
  const gameArg = gameSubdir === '.' ? '.' : gameSubdir;

  const agentsMd = `# ${path.basename(targetDir)} — Agent Guidelines

<!-- morgana-engine-link -->
## Morgana Engine Rules

This game runs on **Morgana Engine** at \`${normEngine}\`. Read \`${normEngine}/AGENTS.md\` before modifying engine code.

- **Always Verify, Commit, and Push Engine Changes (Mandate #8)**: If a task requires changing Morgana Engine code (\`client-cpp/\`, \`server-app/\`, \`core-domain/\`, \`shared-protocol/\`, \`script-luak/\`, \`tools/\`), you **must** verify (\`.\\\\gradlew.bat check\` and \`ctest\` for \`client-cpp/\`), update \`wiki/log.md\` if behavior changed, and **commit and push** the engine repo to \`origin\` before finishing.
- **Keep Game Files Out of Engine Commits (Mandate #11)**: Never commit game-specific files into \`Morgana Engine\`.

## Game Authoring Tools (No-Code Workflow)

- Refresh \`${gameArg === '.' ? 'GAME_INDEX.md' : `${gameArg}/GAME_INDEX.md`}\` before adding items/NPCs/maps/quests:
  \`node "${normEngine}/tools/game-dev/cli.mjs" index ${gameArg} --write\`
- Fast semantic check (IDs, warps, cross-refs, Lua capabilities):
  \`node "${normEngine}/tools/game-dev/cli.mjs" check ${gameArg}\`
- Render a map PNG for visual inspection:
  \`python "${normEngine}/tools/map-tools/render_map.py" ${gameArg === '.' ? 'data/maps/map_001.json' : `${gameArg}/data/maps/map_001.json`} --blocked --spawns --grid --out build/map_001.png\`
- Run declarative playtests:
  \`node "${normEngine}/tools/morgana-ctl/playtest.mjs" playtests/smoke.json --game ${gameArg}\`
- Launch / validate via \`./play.ps1 check|index|server|client|play|edit\` (or \`-Action server -Gui\`). On Windows, run \`start-server-gui.bat\` or \`start-server.bat\` directly so the server runs independently in its own window.
`;
  fs.writeFileSync(path.join(targetDir, 'AGENTS.md'), agentsMd, 'utf8');
  fs.writeFileSync(path.join(targetDir, 'CLAUDE.md'), '@AGENTS.md\n', 'utf8');
  fs.writeFileSync(path.join(targetDir, 'GEMINI.md'), '@AGENTS.md\n', 'utf8');

  const agyDir = path.join(targetDir, '.agents');
  fs.mkdirSync(agyDir, { recursive: true });
  const agyCmd = `node "${agyHook}"`;
  fs.writeFileSync(path.join(agyDir, 'hooks.json'), JSON.stringify({
    'agent-coord': {
      SessionStart: [{ type: 'command', command: agyCmd, timeout: 10 }],
      PreInvocation: [{ type: 'command', command: agyCmd, timeout: 10 }],
      PreToolUse: [{ matcher: 'edit_file|write_file|run_command', hooks: [{ type: 'command', command: agyCmd, timeout: 10 }] }],
      PostToolUse: [{ matcher: 'edit_file|write_file', hooks: [{ type: 'command', command: agyCmd, timeout: 10 }] }],
      Stop: [{ type: 'command', command: agyCmd, timeout: 10 }],
    },
  }, null, 2) + '\n', 'utf8');

  const mcpServers = {
    mcpServers: {
      'agent-coord': {
        command: 'node',
        args: [`${normEngine}/tools/agent-coord/mcp.mjs`],
      },
      'morgana-ctl': {
        command: 'node',
        args: [`${normEngine}/tools/morgana-ctl/mcp.mjs`],
        env: { MORGANA_DATA_DIR: 'server-data' },
      },
    },
  };
  fs.writeFileSync(path.join(agyDir, 'mcp_config.json'), JSON.stringify(mcpServers, null, 2) + '\n', 'utf8');
  fs.writeFileSync(path.join(targetDir, '.mcp.json'), JSON.stringify(mcpServers, null, 2) + '\n', 'utf8');

  const claudeDir = path.join(targetDir, '.claude');
  fs.mkdirSync(claudeDir, { recursive: true });
  const claudeCmd = `node "${claudeHook}"`;
  fs.writeFileSync(path.join(claudeDir, 'settings.json'), JSON.stringify({
    hooks: {
      SessionStart: [{ hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }],
      UserPromptSubmit: [{ hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }],
      PreToolUse: [{ matcher: 'Edit|Write|MultiEdit|NotebookEdit|Bash', hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }],
      PostToolUse: [{ matcher: 'Edit|Write|MultiEdit|NotebookEdit', hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }],
      Stop: [{ hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }],
      SessionEnd: [{ hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }],
    },
  }, null, 2) + '\n', 'utf8');
}

export function createGame({
  name,
  genre = 'rpg',
  skin = 'classic',
  targetDir,
  id,
  flat = false,
  agents = true,
  initGit = false,
  engineRoot = DEFAULT_ENGINE_ROOT,
}) {
  if (!name || !String(name).trim()) {
    throw new Error('Game name is required.');
  }
  const cleanName = String(name).trim();
  const preset = GENRE_PRESETS[genre];
  if (!preset) {
    throw new Error(`Unknown genre '${genre}'. Valid: ${Object.keys(GENRE_PRESETS).join(', ')}`);
  }
  if (skin !== 'classic' && skin !== 'terminal') {
    throw new Error(`Unknown skin '${skin}'. Valid: classic, terminal`);
  }

  const resolvedEngine = path.resolve(engineRoot);
  const templateDir = path.join(resolvedEngine, 'games', preset.template);
  if (!fs.existsSync(path.join(templateDir, 'game.json'))) {
    throw new Error(`Template game not found at ${templateDir}`);
  }

  const resolvedTarget = path.resolve(targetDir || path.join(path.dirname(resolvedEngine), toPascalFolder(cleanName)));
  const gameDir = flat ? resolvedTarget : path.join(resolvedTarget, 'game');

  if (fs.existsSync(path.join(resolvedTarget, 'game.json')) || fs.existsSync(path.join(gameDir, 'game.json'))) {
    throw new Error(`Refusing to overwrite existing game at ${resolvedTarget} (Mandate #9).`);
  }

  fs.mkdirSync(gameDir, { recursive: true });
  copyDirSync(templateDir, gameDir);

  // Update game.json metadata + skin
  const gameId = id ? slugifyId(id) : slugifyId(cleanName);
  const gjPath = path.join(gameDir, 'game.json');
  const gj = JSON.parse(fs.readFileSync(gjPath, 'utf8'));
  gj.id = gameId;
  gj.name = cleanName;
  if (skin === 'terminal') {
    gj.ui = { ...(gj.ui || {}), skin: 'terminal' };
  }
  fs.writeFileSync(gjPath, JSON.stringify(gj, null, 2) + '\n', 'utf8');

  if (genre === 'farming') applyFarmingPreset(gameDir);
  if (genre === 'roleplay') applyRoleplayPreset(gameDir);

  // CHANGELOG.md inside gameDir
  const changelogPath = path.join(gameDir, 'CHANGELOG.md');
  if (!fs.existsSync(changelogPath)) {
    fs.writeFileSync(changelogPath, `# ${cleanName} Changelog\n\n- Initialized from \`${genre}\` preset (${skin} UI).\n`, 'utf8');
  }

  // Generate GAME_INDEX.md
  const indexMd = generateGameIndex(gameDir);
  fs.writeFileSync(path.join(gameDir, 'GAME_INDEX.md'), indexMd, 'utf8');

  if (!flat) {
    const normEngine = normalizePath(resolvedEngine);
    fs.mkdirSync(path.join(resolvedTarget, 'docs'), { recursive: true });
    fs.writeFileSync(path.join(resolvedTarget, 'docs', 'DESIGN.md'), `# ${cleanName} — Game Design\n\n- **Genre**: ${preset.title}\n- **UI Skin**: ${skin}\n- **Source of truth**: \`game/\` (edit JSON files directly or press \`F1\` in-game).\n\n## Next Steps\n1. Run \`./play.ps1 edit\` to open the world and press \`F1\` to paint maps and edit items/NPCs.\n2. Ask Gemini or Claude to add quests, items, maps, or Lua hooks using \`game/GAME_INDEX.md\`.\n`, 'utf8');

    fs.mkdirSync(path.join(resolvedTarget, 'playtests'), { recursive: true });
    fs.writeFileSync(path.join(resolvedTarget, 'playtests', 'smoke.json'), JSON.stringify({
      name: `${cleanName} Smoke Playtest`,
      game: 'game',
      steps: [
        { label: 'Provision tester', action: 'provision_tester', args: { username: 'SmokeTester' }, assert: { exists: ['loginUrl', 'username'] } },
        { label: 'Inspect map 1', action: 'inspect_map', args: { mapId: 1 }, assert: { equals: { mapId: 1 }, exists: ['name', 'width', 'height'] } },
        { label: 'Verify zero errors', action: 'recent_errors', args: { limit: 50 }, assert: { maxCount: 0 } },
      ],
    }, null, 2) + '\n', 'utf8');

    fs.writeFileSync(path.join(resolvedTarget, '.gitignore'), `server-data/\nbuild/\n**/.reload-status.json\nadmin-token.txt\ndev-tickets/\n`, 'utf8');
    writeLauncherScripts(resolvedTarget, normEngine, 'game', cleanName);
    if (agents) {
      writeAgentIntegration(resolvedTarget, normEngine, 'game');
    }
  } else if (agents) {
    writeAgentIntegration(resolvedTarget, normalizePath(resolvedEngine), '.');
  }

  if (initGit && !fs.existsSync(path.join(resolvedTarget, '.git'))) {
    execFileSync('git', ['init', '-b', 'main'], { cwd: resolvedTarget, stdio: 'ignore' });
  }

  const check = checkGame(gameDir);
  return { targetDir: resolvedTarget, gameDir, gameId, genre, skin, check };
}

export async function runInteractiveCreate(engineRoot = DEFAULT_ENGINE_ROOT) {
  const rl = readline.createInterface({ input: process.stdin, output: process.stdout });
  try {
    console.log('\n=== Morgana Engine — No-Code Game Generator ===\n');
    const name = (await rl.question('1. Game Name (e.g. Starlight Valley): ')).trim() || 'My Morgana Game';

    const genres = Object.entries(GENRE_PRESETS);
    console.log('\n2. Choose a Genre Preset:');
    genres.forEach(([key, g], i) => {
      console.log(`   ${i + 1}) ${key.padEnd(10)} — ${g.title}: ${g.description}`);
    });
    const genrePick = (await rl.question('Enter number or name [2 = rpg]: ')).trim().toLowerCase();
    let genre = 'rpg';
    if (genrePick) {
      const num = Number(genrePick);
      if (Number.isInteger(num) && num >= 1 && num <= genres.length) {
        genre = genres[num - 1][0];
      } else if (GENRE_PRESETS[genrePick]) {
        genre = genrePick;
      }
    }

    console.log('\n3. Choose UI Skin:');
    console.log('   1) classic  — Warm fantasy RPG panels');
    console.log('   2) terminal — Translucent navy/cyan/amber Terminal HUD');
    const skinPick = (await rl.question('Enter number or name [1 = classic]: ')).trim().toLowerCase();
    const skin = skinPick === '2' || skinPick === 'terminal' ? 'terminal' : 'classic';

    const defaultDir = path.join(path.dirname(engineRoot), toPascalFolder(name));
    const dirPick = (await rl.question(`\n4. Target Folder [${defaultDir}]: `)).trim();
    const targetDir = dirPick || defaultDir;

    const agentsPick = (await rl.question('5. Enable Gemini & Claude Code AI integration? [Y/n]: ')).trim().toLowerCase();
    const agents = agentsPick !== 'n' && agentsPick !== 'no';

    const gitPick = (await rl.question('6. Initialize a git repository? [Y/n]: ')).trim().toLowerCase();
    const initGit = gitPick !== 'n' && gitPick !== 'no';

    const res = createGame({ name, genre, skin, targetDir, agents, initGit, engineRoot });
    console.log(`\nCreated "${name}" (${res.genre}, ${res.skin}) at: ${res.targetDir}`);
    console.log(`Game check: ${res.check.errors.length} error(s), ${res.check.warnings.length} warning(s)`);
    console.log(`\nNext steps:`);
    console.log(`  cd "${res.targetDir}"`);
    console.log(`  .\\start-server-gui.bat  # launch standalone server with GUI`);
    console.log(`  .\\start-server.bat      # launch standalone server without GUI`);
    console.log(`  .\\play.ps1 edit         # launch server + client, then press F1 in-game`);
    console.log(`  .\\play.ps1 check        # validate content & scripts`);
    return res;
  } finally {
    rl.close();
  }
}
