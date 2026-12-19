import test from 'node:test';
import assert from 'node:assert/strict';
import { PIXEL_TOOLS, studioPython } from '../pixel-studio.mjs';
import { handleUnifiedMcp, ALL_TOOLS } from '../mcp.mjs';

test('the unified MCP server lists the pixel studio tools with valid schemas', async () => {
  const names = ALL_TOOLS.map((t) => t.name);
  for (const n of ['pixel_status', 'pixel_caption_guide', 'pixel_draw', 'pixel_refine', 'pixel_pick', 'pixel_score', 'pixel_aseprite', 'pixel_turnaround', 'pixel_tile', 'pixel_extend', 'pixel_tall', 'pixel_paperdoll']) {
    assert.ok(names.includes(n), `${n} is listed`);
  }
  const reply = await handleUnifiedMcp({ id: 1, method: 'tools/list' });
  for (const t of reply.result.tools.filter((x) => x.name.startsWith('pixel_'))) {
    assert.equal(t.inputSchema.type, 'object');
    for (const r of t.inputSchema.required || []) assert.ok(t.inputSchema.properties[r], `${t.name}.${r} is described`);
    assert.ok(t.description.length > 40, `${t.name} explains itself`);
  }
});

test('a tool returning mcpContent is passed through as text plus image content', async () => {
  const fake = { name: 'pixel_fake_for_test', inputSchema: { type: 'object', properties: {} }, run: async () => ({ mcpContent: [{ type: 'text', text: 'ok' }, { type: 'image', mimeType: 'image/png', data: 'AAAA' }] }) };
  PIXEL_TOOLS.push(fake);
  try {
    // OFFLINE_TOOLS spreads PIXEL_TOOLS at load time, so call the tool through a fresh lookup of the module
    const mod = await import(`../mcp.mjs?fresh=${Date.now()}`);
    const reply = await mod.handleUnifiedMcp({ id: 2, method: 'tools/call', params: { name: 'pixel_fake_for_test', arguments: {} } });
    assert.equal(reply.result.isError, false);
    assert.deepEqual(reply.result.content.map((c) => c.type), ['text', 'image']);
  } finally {
    PIXEL_TOOLS.pop();
  }
});

test('pixel tools report a clear error when RD Flow is not set up', async () => {
  if (studioPython()) return; // set up on this machine: covered by the Python tests instead
  const reply = await handleUnifiedMcp({ id: 3, method: 'tools/call', params: { name: 'pixel_status', arguments: {} } });
  assert.equal(reply.result.isError, true);
  assert.match(reply.result.content[0].text, /setup/);
});
