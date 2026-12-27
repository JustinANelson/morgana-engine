// Declarative registry of offline morgana-dev MCP tools.
import { generateGameIndex } from '../index.mjs';
import { checkGame } from '../check.mjs';
import { patchMapFile } from '../patch-map.mjs';
import { applyContentBundle, applyBundleAndTest, undoContentBundle } from '../apply-bundle.mjs';
import { renderView } from '../render-view.mjs';
import { runEventScenario, runGameScenarios } from '../scenario-test.mjs';
import { analyzeGameReachability } from '../../morgana-ctl/fuzz-playtest.mjs';
import { auditEconomy } from '../economy.mjs';
import { analyzeDependencies } from '../dep-graph.mjs';
import { findOrphanAssets, findReferences } from '../refs.mjs';
import { simulateBalanceCurves } from '../balance-sim.mjs';
import { compileDialoguePath, decompileDialogue } from '../dlg-compile.mjs';
import { generateLuaTypes } from '../lua-tools.mjs';
import { inspectGameAssets } from '../assets.mjs';
import { checkI18nLocale, extractI18nStrings } from '../i18n.mjs';
import { createGame } from '../create.mjs';
import { exportGame } from '../export.mjs';
import { applyAutotileRules } from '../autotile.mjs';
import { importLdtkWorld } from '../ldtk-import.mjs';
import fs from 'node:fs';
import path from 'node:path';

export const OFFLINE_TOOLS = [
  {
    name: 'game_index',
    description: 'Generate compact GAME_INDEX.md manifest (next free IDs, entities, maps, Lua hooks/vars).',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, write: { type: 'boolean' } }, required: ['gameDir'] },
    run: async (a) => generateGameIndex(a.gameDir, { write: Boolean(a.write) }),
  },
  {
    name: 'game_check',
    description: 'Run sub-second semantic and JSON Schema checks across game.json, content collections, maps, Lua, and assets.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => checkGame(a.gameDir),
  },
  {
    name: 'patch_map_file',
    description: 'Apply non-destructive offline spatial ops (paint_region, carve_path, place_prop, link_warp_pair, place_npc, clear_rect) directly to a map JSON file.',
    inputSchema: { type: 'object', properties: { mapPath: { type: 'string' }, ops: { type: 'array' }, dryRun: { type: 'boolean' } }, required: ['mapPath', 'ops'] },
    run: async (a) => patchMapFile(a.mapPath, a.ops, { dryRun: Boolean(a.dryRun) }),
  },
  {
    name: 'apply_bundle',
    description: 'Transactionally apply a content bundle with symbolic "$collection:slug" IDs, rollback on check failure, optional live scenario tests, and an undo record.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, bundle: { type: 'object' }, dryRun: { type: 'boolean' }, runTests: { type: 'boolean' }, undoOut: { type: 'string' } }, required: ['gameDir', 'bundle'] },
    run: async (a, api) => (a.runTests && !a.dryRun
      ? applyBundleAndTest(a.gameDir, a.bundle, api, runEventScenario, { undoOut: a.undoOut || null })
      : applyContentBundle(a.gameDir, a.bundle, { dryRun: Boolean(a.dryRun), undoOut: a.undoOut || null })),
  },
  {
    name: 'undo_bundle',
    description: 'Undo an applied content bundle from the undoPath apply_bundle returned.',
    inputSchema: { type: 'object', properties: { undoPath: { type: 'string' } }, required: ['undoPath'] },
    run: async (a) => undoContentBundle(a.undoPath),
  },
  {
    name: 'fuzz_game',
    description: 'Analyze map/warp reachability, blocked warp landings, item obtainability, and broken event labels.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => analyzeGameReachability(a.gameDir),
  },
  {
    name: 'render_view',
    description: 'Render the real C++20/SDL3 client view of a map headlessly to PNG.',
    inputSchema: {
      type: 'object',
      properties: {
        gameDir: { type: 'string' }, mapId: { type: 'integer' }, outPath: { type: 'string' },
        weather: { type: 'string' }, timePermille: { type: 'integer' }, cameraX: { type: 'integer' },
        cameraY: { type: 'integer' }, tilt: { type: 'number' }, frames: { type: 'integer' }, dryRun: { type: 'boolean' },
      },
      required: ['gameDir'],
    },
    run: async (a) => renderView(a),
  },
  {
    name: 'run_scenario',
    description: 'Execute a declarative event/quest scenario test with automatic snapshot rollback and event_trace assertions.',
    inputSchema: { type: 'object', properties: { scenario: { type: 'object' } }, required: ['scenario'] },
    run: async (a, api) => runEventScenario(a.scenario, api),
  },
  {
    name: 'run_game_scenarios',
    description: 'Run every scenario test in a game\'s tests/scenarios directory against the live server.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, only: { type: 'string' } }, required: ['gameDir'] },
    run: async (a, api) => runGameScenarios(a.gameDir, api, { only: a.only || '' }),
  },
  {
    name: 'economy_audit',
    description: 'Audit shop buy/sell arbitrage, recipe profit inversions, and unobtainable items.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => auditEconomy(a.gameDir),
  },
  {
    name: 'dep_graph',
    description: 'Analyze switch/variable/world_text writers and readers to find orphaned dependencies.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => analyzeDependencies(a.gameDir),
  },
  {
    name: 'find_refs',
    description: 'Find references to an entity id across content, or list unused orphan PNG assets.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, type: { type: 'string' }, id: { type: 'integer' }, orphans: { type: 'boolean' } }, required: ['gameDir'] },
    run: async (a) => (a.orphans ? findOrphanAssets(a.gameDir) : findReferences(a.gameDir, a.type || 'item', a.id || 0)),
  },
  {
    name: 'balance_sim',
    description: 'Simulate level progression (XP and vital curves) using Morgana\'s integer formula semantics.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, maxLevel: { type: 'integer' } }, required: ['gameDir'] },
    run: async (a) => simulateBalanceCurves(a.gameDir, { maxLevel: a.maxLevel }),
  },
  {
    name: 'dialogue_compile',
    description: 'Compile branching .dlg dialogue scripts into EventDefinition JSON files.',
    inputSchema: { type: 'object', properties: { inputPath: { type: 'string' }, outDir: { type: 'string' }, force: { type: 'boolean' } }, required: ['inputPath', 'outDir'] },
    run: async (a) => compileDialoguePath(a.inputPath, a.outDir, { force: Boolean(a.force) }),
  },
  {
    name: 'dialogue_decompile',
    description: 'Decompile an EventDefinition JSON file into readable .dlg dialogue script text.',
    inputSchema: { type: 'object', properties: { eventPath: { type: 'string' } }, required: ['eventPath'] },
    run: async (a) => ({ dlg: decompileDialogue(JSON.parse(fs.readFileSync(path.resolve(a.eventPath), 'utf8'))) }),
  },
  {
    name: 'lua_types',
    description: 'Generate LuaLS ---@meta type stubs (types/morgana.lua + .luarc.json) from script-luak sources.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, write: { type: 'boolean' }, force: { type: 'boolean' } }, required: ['gameDir'] },
    run: async (a) => generateLuaTypes(a.gameDir, { write: Boolean(a.write), force: Boolean(a.force) }),
  },
  {
    name: 'inspect_assets',
    description: 'Inspect PNG assets, validate tile/cell dimensions, optionally write sprites.uiHeights or HTML contact sheet.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, writeUiHeights: { type: 'boolean' }, sheet: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => inspectGameAssets(a.gameDir, { writeUiHeights: Boolean(a.writeUiHeights), sheet: a.sheet }),
  },
  {
    name: 'i18n_extract',
    description: 'Extract localizable game content strings from a Morgana game directory.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => extractI18nStrings(a.gameDir),
  },
  {
    name: 'i18n_check',
    description: 'Check a game locale JSON file for missing or extra translation keys.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, localePath: { type: 'string' } }, required: ['gameDir', 'localePath'] },
    run: async (a) => checkI18nLocale(a.gameDir, a.localePath),
  },
  {
    name: 'create_game',
    description: 'Scaffold a new Morgana game project from a genre preset (blank, rpg, mmorpg, roguelike, shooter, farming, roleplay).',
    inputSchema: { type: 'object', properties: { name: { type: 'string' }, genre: { type: 'string' }, skin: { type: 'string' }, targetDir: { type: 'string' }, id: { type: 'string' }, flat: { type: 'boolean' } }, required: ['name'] },
    run: async (a) => createGame({ ...a, agents: false }),
  },
  {
    name: 'export_game',
    description: 'Export a validated game bundle (server-only, native, or wasm). Fails fast if requested binaries are missing unless allowPartial is true.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, outDir: { type: 'string' }, target: { type: 'string' }, zip: { type: 'boolean' }, force: { type: 'boolean' }, allowPartial: { type: 'boolean' } }, required: ['gameDir', 'outDir'] },
    run: async (a) => exportGame(a.gameDir, a.outDir, { target: a.target, zip: a.zip, force: a.force, allowPartial: a.allowPartial }),
  },
  {
    name: 'autotile_map',
    description: 'Apply 4-bit neighbor bitmask autotile rules to a map JSON file.',
    inputSchema: { type: 'object', properties: { mapPath: { type: 'string' }, rulesPath: { type: 'string' }, layer: { type: 'integer' }, write: { type: 'boolean' } }, required: ['mapPath', 'rulesPath'] },
    run: async (a) => applyAutotileRules(a.mapPath, a.rulesPath, { layer: a.layer, write: Boolean(a.write) }),
  },
  {
    name: 'import_ldtk',
    description: 'Convert LDtk levels into Morgana map JSON files without overwriting existing files.',
    inputSchema: { type: 'object', properties: { ldtkPath: { type: 'string' }, outDir: { type: 'string' }, firstId: { type: 'integer' }, force: { type: 'boolean' } }, required: ['ldtkPath', 'outDir'] },
    run: async (a) => importLdtkWorld(a.ldtkPath, a.outDir, { firstId: a.firstId, force: Boolean(a.force) }),
  },
];
