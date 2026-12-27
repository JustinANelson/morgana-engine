#!/usr/bin/env node
// Unified zero-dependency morgana-dev MCP server over stdio.
// Combines declarative offline authoring/QA tools with live morgana-ctl server control & bot player tools.
import readline from 'node:readline';
import { OFFLINE_TOOLS } from './lib/tool-registry.mjs';
import { TOOLS as LIVE_TOOLS, inputSchema as liveInputSchema, makeApi, resolveConfig, runTool as runLiveTool } from '../morgana-ctl/tools.mjs';

const SUPPORTED = ['2025-06-18', '2025-03-26', '2024-11-05'];

export const ALL_TOOLS = [
  ...OFFLINE_TOOLS,
  ...LIVE_TOOLS.map((t) => ({
    name: t.name,
    description: t.description,
    inputSchema: liveInputSchema(t),
    isLive: true,
  })),
];

// Guard against duplicate tool names across offline and live registries.
{
  const seen = new Set();
  for (const t of ALL_TOOLS) {
    if (seen.has(t.name)) throw new Error(`Duplicate MCP tool name: ${t.name}`);
    seen.add(t.name);
  }
}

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
            serverInfo: { name: 'morgana-dev', version: '1.1.0' },
            instructions: 'Unified Morgana Engine MCP server: offline authoring, schema checks, economy/balance/graph analysis, offline file map patching (patch_map_file), live validated M7 map patching (patch_map), transactional bundles, static softlock fuzzing, headless rendering, live admin/time-travel control, and headless bot playtesting.',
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
