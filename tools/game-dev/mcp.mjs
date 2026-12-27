#!/usr/bin/env node
// Unified zero-dependency morgana-dev MCP server over stdio.
// Combines offline authoring/QA tools with live morgana-ctl server control & bot player tools.
import readline from 'node:readline';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';
import { patchMapFile } from './patch-map.mjs';
import { applyContentBundle, applyBundleAndTest, undoContentBundle } from './apply-bundle.mjs';
import { renderView } from './render-view.mjs';
import { runEventScenario, runGameScenarios } from './scenario-test.mjs';
import { TOOLS as LIVE_TOOLS, inputSchema as liveInputSchema, makeApi, resolveConfig, runTool as runLiveTool } from '../morgana-ctl/tools.mjs';
import { analyzeGameReachability } from '../morgana-ctl/fuzz-playtest.mjs';

const SUPPORTED = ['2025-06-18', '2025-03-26', '2024-11-05'];

const OFFLINE_TOOLS = [
  {
    name: 'game_index',
    description: 'Generate compact GAME_INDEX.md manifest (next free IDs, entities, maps, Lua hooks/vars).',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, write: { type: 'boolean' } }, required: ['gameDir'] },
    run: async (a) => generateGameIndex(a.gameDir, { write: Boolean(a.write) }),
  },
  {
    name: 'game_check',
    description: 'Run sub-second semantic checks across JSON content, cross-refs, maps, Lua, and assets.',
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
    description: 'Transactionally apply a content bundle (maps, classes, items, npcs, events, common_events, quests, shops, recipes, spells, resources, animations, and tests: {slug: scenario}) with symbolic "$item:slug" ids, rollback when the game check fails, and an undo record (undoPath). With runTests the live server reloads and runs every bundled scenario test; any failure rolls the bundle back.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, bundle: { type: 'object' }, dryRun: { type: 'boolean' }, runTests: { type: 'boolean' }, undoOut: { type: 'string' } }, required: ['gameDir', 'bundle'] },
    run: async (a, api) => (a.runTests && !a.dryRun
      ? applyBundleAndTest(a.gameDir, a.bundle, api, runEventScenario, { undoOut: a.undoOut || null })
      : applyContentBundle(a.gameDir, a.bundle, { dryRun: Boolean(a.dryRun), undoOut: a.undoOut || null })),
  },
  {
    name: 'undo_bundle',
    description: 'Undo an applied content bundle from the undoPath apply_bundle returned: restores changed files and deletes created ones.',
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
    description: 'Render the real C++20/SDL3 client view of a map (lighting, roofs, fringe, weather, tilt) headlessly to PNG (G1).',
    inputSchema: {
      type: 'object',
      properties: {
        gameDir: { type: 'string' },
        mapId: { type: 'integer' },
        outPath: { type: 'string' },
        weather: { type: 'string' },
        timePermille: { type: 'integer' },
        cameraX: { type: 'integer' },
        cameraY: { type: 'integer' },
        tilt: { type: 'number' },
        frames: { type: 'integer' },
        dryRun: { type: 'boolean' },
      },
      required: ['gameDir'],
    },
    run: async (a) => renderView(a),
  },
  {
    name: 'run_scenario',
    description: 'Execute a declarative event/quest scenario test with automatic snapshot rollback and event_trace assertions (E8).',
    inputSchema: { type: 'object', properties: { scenario: { type: 'object' } }, required: ['scenario'] },
    run: async (a, api) => runEventScenario(a.scenario, api),
  },
  {
    name: 'run_game_scenarios',
    description: 'Run every scenario test a game keeps in tests/scenarios (written by content bundles) against the live server; only = filter by file name.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, only: { type: 'string' } }, required: ['gameDir'] },
    run: async (a, api) => runGameScenarios(a.gameDir, api, { only: a.only || '' }),
  },
];

export const ALL_TOOLS = [
  ...OFFLINE_TOOLS,
  ...LIVE_TOOLS.map((t) => ({
    name: t.name,
    description: t.description,
    inputSchema: liveInputSchema(t),
    isLive: true,
  })),
];

export async function handleUnifiedMcp(msg, api = makeApi(resolveConfig())) {
  const { id, method, params } = msg;
  const isRequest = id !== undefined && id !== null;
  try {
    switch (method) {
      case 'initialize': {
        const asked = params?.protocolVersion;
        return {
          id,
          result: {
            protocolVersion: SUPPORTED.includes(asked) ? asked : SUPPORTED[0],
            capabilities: { tools: { listChanged: false } },
            serverInfo: { name: 'morgana-dev', version: '1.0.0' },
            instructions: 'Unified Morgana Engine MCP server: offline authoring, offline file map patching (patch_map_file), live validated M7 map patching (patch_map), transactional bundles, static softlock fuzzing, headless rendering, live admin/time-travel control, and headless bot playtesting.',
          },
        };
      }
      case 'ping': return { id, result: {} };
      case 'tools/list':
        return { id, result: { tools: ALL_TOOLS.map(({ name, description, inputSchema }) => ({ name, description, inputSchema })) } };
      case 'tools/call': {
        const name = params?.name;
        const args = params?.arguments || {};
        try {
          const offline = OFFLINE_TOOLS.find((t) => t.name === name);
          const out = offline ? await offline.run(args, api) : await runLiveTool(name, args, api);
          // A tool may return ready MCP content (text plus images), as the pixel studio does with its contact sheet.
          const content = out && Array.isArray(out.mcpContent) ? out.mcpContent : [{ type: 'text', text: JSON.stringify(out, null, 2) }];
          return { id, result: { content, isError: false } };
        } catch (e) {
          return { id, result: { content: [{ type: 'text', text: String(e.message || e) }], isError: true } };
        }
      }
      default:
        if (!isRequest) return null;
        return { id, error: { code: -32601, message: `Method not found: ${method}` } };
    }
  } catch (e) {
    return isRequest ? { id, error: { code: -32603, message: String(e.message || e) } } : null;
  }
}

if (process.argv[1]?.endsWith('mcp.mjs')) {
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
}
