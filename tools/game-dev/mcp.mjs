#!/usr/bin/env node
// Unified zero-dependency morgana-dev MCP server over stdio.
// Combines offline authoring/QA/asset tools with live morgana-ctl server control & bot player tools.
import readline from 'node:readline';
import { generateGameIndex } from './index.mjs';
import { checkGame } from './check.mjs';
import { patchMapFile } from './patch-map.mjs';
import { applyContentBundle } from './apply-bundle.mjs';
import { auditArt } from './art-audit.mjs';
import { checkGameAudio } from './audio-check.mjs';
import { buildQaGallery } from './qa-gallery.mjs';
import { renderView } from './render-view.mjs';
import { runEventScenario } from './scenario-test.mjs';
import { TOOLS as LIVE_TOOLS, inputSchema as liveInputSchema, makeApi, resolveConfig, runTool as runLiveTool } from '../morgana-ctl/tools.mjs';
import { analyzeGameReachability } from '../morgana-ctl/fuzz-playtest.mjs';
import { PIXEL_TOOLS } from './pixel-studio.mjs';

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
    name: 'patch_map',
    description: 'Apply non-destructive spatial ops (paint_region, carve_path, place_prop, link_warp_pair, place_npc, clear_rect) to a map JSON.',
    inputSchema: { type: 'object', properties: { mapPath: { type: 'string' }, ops: { type: 'array' }, dryRun: { type: 'boolean' } }, required: ['mapPath', 'ops'] },
    run: async (a) => patchMapFile(a.mapPath, a.ops, { dryRun: Boolean(a.dryRun) }),
  },
  {
    name: 'apply_bundle',
    description: 'Transactionally apply a multi-file content bundle with symbolic "$item:slug" ID allocation and automatic rollback on failure.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, bundle: { type: 'object' }, dryRun: { type: 'boolean' } }, required: ['gameDir', 'bundle'] },
    run: async (a) => applyContentBundle(a.gameDir, a.bundle, { dryRun: Boolean(a.dryRun) }),
  },
  {
    name: 'art_audit',
    description: 'Audit game PNGs and audio against optional art-bible.json (palette drift, grid sizes, missing footstep audio).',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => auditArt(a.gameDir),
  },
  {
    name: 'audio_check',
    description: 'Audit audio file budgets, loop-seam clicks, peak/RMS levels, and optionally normalize/trim silence.',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, normalize: { type: 'boolean' }, trimSilence: { type: 'boolean' } }, required: ['gameDir'] },
    run: async (a) => checkGameAudio(a.gameDir, { normalize: Boolean(a.normalize), trimSilence: Boolean(a.trimSilence) }),
  },
  {
    name: 'qa_gallery',
    description: 'Generate an interactive HTML visual QA gallery (Paperdoll v2 combinator, crops, tilesets, maps).',
    inputSchema: { type: 'object', properties: { gameDir: { type: 'string' }, outPath: { type: 'string' } }, required: ['gameDir'] },
    run: async (a) => buildQaGallery(a.gameDir, a.outPath || 'build/qa-gallery.html'),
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
  ...PIXEL_TOOLS,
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
            instructions: 'Unified Morgana Engine MCP server: offline authoring, spatial map patching, transactional bundles, art/audio QA, local RD Flow 64 pixel art generation with an Aseprite hand-off (pixel_*), static softlock fuzzing, live admin/time-travel control, and headless bot playtesting.',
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
