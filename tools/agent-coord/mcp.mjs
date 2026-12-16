#!/usr/bin/env node
// Zero-dependency MCP stdio server for multi-LLM coordination (agent-coord).
// Stdout carries only JSON-RPC 2.0 messages; diagnostics go to stderr.
import path from 'node:path';
import readline from 'node:readline';
import { fileURLToPath } from 'node:url';
import {
  allocateWorktreePorts,
  appendMessage,
  classifySession,
  createOrUpdateSession,
  getCoordDir,
  listSessions,
  normalizePath,
  readMessages,
  readSession,
  resolveGitContext,
  writeSession,
} from './lib/store.mjs';
import {
  createWorktree,
  getDiffStat,
  isWorktreeDirty,
  listWorktrees,
  removeWorktree,
} from './lib/git.mjs';

const SUPPORTED = ['2025-06-18', '2025-03-26', '2024-11-05'];

const TOOLS = [
  {
    name: 'coord_status',
    description: 'List active/idle multi-LLM sessions, worktrees, branches, touched files, and recent inter-agent notes.',
    properties: {
      cwd: { type: 'string', description: 'Optional working directory inside the repository.' },
    },
  },
  {
    name: 'coord_ports',
    description: 'Get deterministic non-conflicting server ports (TCP, WS, Admin, Web) for the current git worktree.',
    properties: {
      cwd: { type: 'string', description: 'Optional working directory inside the target worktree.' },
    },
  },
  {
    name: 'coord_claim',
    description: 'Register or update a session task and optional claimed file paths.',
    properties: {
      sessionId: { type: 'string', description: 'Session ID (e.g., agy:<id> or claude:<id>).' },
      agent: { type: 'string', description: 'Agent name (gemini or claude).' },
      task: { type: 'string', description: 'Short description of the task being worked on.' },
      paths: { type: 'array', items: { type: 'string' }, description: 'Optional repo-relative paths claimed.' },
      force: { type: 'boolean', description: 'Override same-worktree lock (only if user explicitly requested sharing).' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
    required: ['task'],
  },
  {
    name: 'coord_release',
    description: 'Mark a coordination session as done.',
    properties: {
      sessionId: { type: 'string', description: 'Session ID to release.' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
    required: ['sessionId'],
  },
  {
    name: 'coord_note',
    description: 'Send a handoff/info/warning note to the other LLM agent.',
    properties: {
      to: { type: 'string', description: 'Recipient: gemini, claude, or all.' },
      kind: { type: 'string', description: 'Message kind: info, handoff, or warning.' },
      text: { type: 'string', description: 'Note content.' },
      from: { type: 'string', description: 'Sender agent name.' },
      sessionId: { type: 'string', description: 'Optional sender session ID.' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
    required: ['text'],
  },
  {
    name: 'coord_inbox',
    description: 'Read unread (or all) inter-agent notes.',
    properties: {
      all: { type: 'boolean', description: 'Include already-read messages.' },
      forAgent: { type: 'string', description: 'Filter recipient (gemini or claude).' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
  },
  {
    name: 'coord_worktree_list',
    description: 'List all git worktrees with their branches, clean/dirty status, and owning sessions.',
    properties: {
      cwd: { type: 'string', description: 'Working directory.' },
    },
  },
  {
    name: 'coord_worktree_create',
    description: 'Create an isolated sibling git worktree on branch agent/<slug> and bind the session to it.',
    properties: {
      slug: { type: 'string', description: 'Short lowercase slug (e.g., fix-hud).' },
      fromRef: { type: 'string', description: 'Optional base git ref.' },
      sessionId: { type: 'string', description: 'Optional session ID to bind to the new worktree.' },
      agent: { type: 'string', description: 'Agent name (gemini or claude).' },
      task: { type: 'string', description: 'Optional task description.' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
    required: ['slug'],
  },
  {
    name: 'coord_worktree_finish',
    description: 'Check a worktree is clean and optionally remove it after merging.',
    properties: {
      slug: { type: 'string', description: 'Worktree slug.' },
      remove: { type: 'boolean', description: 'Remove the clean worktree and mark its sessions done.' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
    required: ['slug'],
  },
  {
    name: 'coord_handoff',
    description: 'Package current branch, worktree, diff stat, touched files, and next steps into a structured handoff note.',
    properties: {
      to: { type: 'string', description: 'Recipient: gemini, claude, or all.' },
      next: { type: 'string', description: 'Remaining steps for the receiving LLM.' },
      status: { type: 'string', description: 'Current verification/completion status.' },
      from: { type: 'string', description: 'Sender agent name.' },
      sessionId: { type: 'string', description: 'Optional sender session ID.' },
      cwd: { type: 'string', description: 'Working directory.' },
    },
  },
];

function inputSchema(tool) {
  return {
    type: 'object',
    properties: tool.properties || {},
    required: tool.required || [],
    additionalProperties: false,
  };
}

function getContext(args) {
  const cwd = args?.cwd || process.cwd();
  const ctx = resolveGitContext(cwd);
  if (!ctx) throw new Error(`Not inside a git repository: ${cwd}`);
  return { ctx, coordDir: getCoordDir(ctx.gitCommonDir) };
}

export async function runCoordTool(name, args = {}) {
  const { ctx, coordDir } = getContext(args);
  switch (name) {
    case 'coord_status': {
      const nowMs = Date.now();
      const sessions = listSessions(coordDir).map((s) => ({
        ...s,
        effectiveState: classifySession(s, nowMs),
      }));
      const messages = readMessages(coordDir).slice(-10);
      return { worktree: ctx.worktree, branch: ctx.branch, coordDir, sessions, messages };
    }
    case 'coord_ports': {
      const worktrees = listWorktrees(ctx.worktree);
      return allocateWorktreePorts(ctx.worktree, worktrees);
    }
    case 'coord_claim': {
      const agent = args.agent || 'mcp';
      const sessionId = args.sessionId || `cli:${agent}:${path.basename(ctx.worktree)}`;
      return createOrUpdateSession(coordDir, {
        sessionId,
        agent,
        worktree: ctx.worktree,
        branch: ctx.branch,
        status: 'active',
        dirty: isWorktreeDirty(ctx.worktree),
        task: args.task,
        claimedPaths: Array.isArray(args.paths) ? args.paths : undefined,
        forceOverride: Boolean(args.force),
      });
    }
    case 'coord_release': {
      const existing = readSession(coordDir, args.sessionId);
      if (!existing) return { released: false, reason: `No session ${args.sessionId}` };
      const updated = {
        ...existing,
        status: 'done',
        dirty: isWorktreeDirty(existing.worktree || ctx.worktree),
        updatedAt: new Date().toISOString(),
      };
      writeSession(coordDir, updated);
      return { released: true, sessionId: args.sessionId };
    }
    case 'coord_note': {
      return appendMessage(coordDir, {
        from: args.from || 'mcp',
        sessionId: args.sessionId || '',
        to: args.to || 'all',
        kind: args.kind || 'info',
        text: args.text,
        worktree: ctx.worktree,
        branch: ctx.branch,
      });
    }
    case 'coord_inbox': {
      return readMessages(coordDir, {
        forAgent: args.all ? '' : (args.forAgent || ''),
      });
    }
    case 'coord_worktree_list': {
      const worktrees = listWorktrees(ctx.worktree);
      const sessions = listSessions(coordDir);
      const nowMs = Date.now();
      return worktrees.map((wt) => ({
        ...wt,
        dirty: isWorktreeDirty(wt.path),
        owners: sessions
          .filter((s) => normalizePath(s.worktree) === wt.path)
          .map((s) => ({ sessionId: s.sessionId, agent: s.agent, state: classifySession(s, nowMs) })),
      }));
    }
    case 'coord_worktree_create': {
      const created = createWorktree(ctx.worktree, args.slug, args.fromRef || '');
      const agent = args.agent || 'mcp';
      const sessionId = args.sessionId || `cli:${agent}:${path.basename(created.path)}`;
      createOrUpdateSession(coordDir, {
        sessionId,
        agent,
        worktree: created.path,
        branch: created.branch,
        status: 'active',
        dirty: false,
        forceOverride: false,
        task: args.task || '',
      });
      return { ...created, sessionId };
    }
    case 'coord_worktree_finish': {
      const worktrees = listWorktrees(ctx.worktree);
      const mainRoot = worktrees[0].path;
      const targetPath = normalizePath(path.join(path.dirname(mainRoot), `${path.basename(mainRoot)}-${args.slug}`));
      const wt = worktrees.find((w) => w.path === targetPath);
      if (!wt) throw new Error(`Worktree not found: ${targetPath}`);
      if (isWorktreeDirty(wt.path)) throw new Error(`Worktree ${wt.path} is dirty.`);
      if (args.remove) {
        removeWorktree(mainRoot, wt.path);
        for (const s of listSessions(coordDir)) {
          if (normalizePath(s.worktree) === wt.path) {
            writeSession(coordDir, { ...s, status: 'done', dirty: false, updatedAt: new Date().toISOString() });
          }
        }
      }
      return { path: wt.path, branch: wt.branch, removed: Boolean(args.remove) };
    }
    case 'coord_handoff': {
      const existing = args.sessionId ? readSession(coordDir, args.sessionId) : null;
      const dirty = isWorktreeDirty(ctx.worktree);
      const diffStat = getDiffStat(ctx.worktree);
      const touched = [...new Set([...(existing?.claimedPaths || []), ...(existing?.autoTrackedPaths || [])])];
      const parts = [`branch=${ctx.branch}`, `worktree=${ctx.worktree}`, `dirty=${dirty}`];
      if (existing?.task) parts.push(`task="${existing.task}"`);
      if (args.status) parts.push(`status="${args.status}"`);
      if (touched.length > 0) parts.push(`files=[${touched.slice(0, 8).join(', ')}${touched.length > 8 ? ', ...' : ''}]`);
      if (args.next) parts.push(`next="${args.next}"`);
      if (diffStat) parts.push(`diff:\n${diffStat}`);
      return appendMessage(coordDir, {
        from: args.from || existing?.agent || 'mcp',
        sessionId: args.sessionId || '',
        to: args.to || 'all',
        kind: 'handoff',
        text: parts.join(' | '),
        worktree: ctx.worktree,
        branch: ctx.branch,
      });
    }
    default:
      throw new Error(`Unknown tool: ${name}`);
  }
}

export async function handle(msg) {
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
            serverInfo: { name: 'agent-coord', version: '1.0.0' },
            instructions: 'Coordinates concurrent Antigravity (Gemini) and Claude Code sessions, worktrees, ports, and handoff notes.',
          },
        };
      }
      case 'ping':
        return { id, result: {} };
      case 'tools/list':
        return {
          id,
          result: {
            tools: TOOLS.map((t) => ({
              name: t.name,
              description: t.description,
              inputSchema: inputSchema(t),
            })),
          },
        };
      case 'tools/call': {
        try {
          const out = await runCoordTool(params?.name, params?.arguments || {});
          return { id, result: { content: [{ type: 'text', text: JSON.stringify(out, null, 2) }], isError: false } };
        } catch (e) {
          return { id, result: { content: [{ type: 'text', text: String(e.message || e) }], isError: true } };
        }
      }
      default:
        if (!isRequest) return null;
        return { id, error: { code: -32601, message: `Method not found: ${method}` } };
    }
  } catch (e) {
    if (!isRequest) return null;
    return { id, error: { code: -32603, message: String(e?.message || e) } };
  }
}

function send(message) {
  process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...message }) + '\n');
}

const isEntrypoint = process.argv[1] && path.resolve(process.argv[1]) === path.resolve(fileURLToPath(import.meta.url));
if (isEntrypoint) {
  const rl = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
  rl.on('line', async (line) => {
    const trimmed = line.trim();
    if (!trimmed) return;
    let msg;
    try {
      msg = JSON.parse(trimmed);
    } catch {
      send({ id: null, error: { code: -32700, message: 'Parse error' } });
      return;
    }
    const response = await handle(msg);
    if (response) send(response);
  });
}
