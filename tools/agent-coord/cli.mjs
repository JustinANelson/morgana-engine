#!/usr/bin/env node
import path from 'node:path';
import {
  acquireMergeLock,
  allocateWorktreePorts,
  appendMessage,
  classifySession,
  createOrUpdateSession,
  getCoordDir,
  listSessions,
  normalizePath,
  pruneSessions,
  readMessages,
  readSession,
  releaseMergeLock,
  resolveGitContext,
  writeSession,
} from './lib/store.mjs';
import {
  createWorktree,
  getDiffStat,
  isWorktreeDirty,
  listWorktrees,
  mergeWorktreeBranch,
  removeWorktree,
} from './lib/git.mjs';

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

function resolveSessionId(coordDir, ctx, flags) {
  if (flags.session && typeof flags.session === 'string') {
    return flags.session;
  }
  const agent = typeof flags.agent === 'string' ? flags.agent : '';
  const sessions = listSessions(coordDir);
  const normWt = normalizePath(ctx.worktree);
  const matching = sessions.find((s) => {
    const state = classifySession(s);
    if (state === 'done' || state === 'stale') return false;
    if (agent && s.agent !== agent) return false;
    return normalizePath(s.worktree) === normWt;
  });
  if (matching) return matching.sessionId;
  const fallbackAgent = agent || 'cli';
  return `cli:${fallbackAgent}:${path.basename(normWt)}`;
}

function printUsage() {
  console.log(`agent-coord: Multi-LLM coordination for Morgana Engine

Usage:
  node tools/agent-coord/cli.mjs status [--json]
  node tools/agent-coord/cli.mjs ports [--json]
  node tools/agent-coord/cli.mjs claim --task <text> [--paths p1,p2] [--session <id>] [--agent <name>] [--force]
  node tools/agent-coord/cli.mjs release [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs note --to <gemini|claude|all> [--kind info|handoff|warning] [--session <id>] [--agent <name>] <message>
  node tools/agent-coord/cli.mjs handoff --to <gemini|claude|all> [--next <text>] [--status <text>] [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs inbox [--all] [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs worktree create <slug> [--from <ref>] [--session <id>] [--agent <name>] [--task <text>]
  node tools/agent-coord/cli.mjs worktree list
  node tools/agent-coord/cli.mjs worktree merge <slug> [--remove] [--session <id>]
  node tools/agent-coord/cli.mjs worktree finish <slug> [--remove]
  node tools/agent-coord/cli.mjs prune [--all-stale]`);
}

function cmdPorts(ctx, flags) {
  const worktrees = listWorktrees(ctx.worktree);
  const ports = allocateWorktreePorts(ctx.worktree, worktrees);
  if (flags.json) {
    console.log(JSON.stringify(ports, null, 2));
    return;
  }
  console.log(`Worktree slot ${ports.slot} (${ports.worktree}):`);
  console.log(`  TCP:   ${ports.tcpPort}`);
  console.log(`  WS:    ${ports.wsPort}`);
  console.log(`  Admin: ${ports.adminPort}`);
  console.log(`  Web:   ${ports.webPort}`);
  console.log(`Server args: --ws-port ${ports.wsPort} --admin-port ${ports.adminPort} --agent`);
}

function cmdStatus(coordDir, ctx, flags) {
  const nowMs = Date.now();
  const sessions = listSessions(coordDir).map((s) => ({
    ...s,
    effectiveState: classifySession(s, nowMs),
  }));
  const messages = readMessages(coordDir).slice(-10);

  if (flags.json) {
    console.log(JSON.stringify({ worktree: ctx.worktree, branch: ctx.branch, coordDir, sessions, messages }, null, 2));
    return;
  }

  console.log(`Repo worktree: ${ctx.worktree} (branch: ${ctx.branch})`);
  console.log(`Coord dir:     ${coordDir}`);
  console.log('');
  if (sessions.length === 0) {
    console.log('Sessions: (none)');
  } else {
    console.log('Sessions:');
    for (const s of sessions) {
      const files = [...new Set([...(s.claimedPaths || []), ...(s.autoTrackedPaths || [])])];
      const filesPart = files.length > 0 ? ` files=[${files.slice(0, 5).join(', ')}${files.length > 5 ? ', ...' : ''}]` : '';
      const taskPart = s.task ? ` task="${s.task}"` : '';
      const dirtyPart = s.dirty ? ' dirty=true' : '';
      const forcePart = s.forceOverride ? ' force=true' : '';
      console.log(`  - ${s.sessionId} (${s.agent}) [${s.effectiveState}] wt=${s.worktree} branch=${s.branch}${dirtyPart}${forcePart}${taskPart}${filesPart}`);
    }
  }
  console.log('');
  if (messages.length === 0) {
    console.log('Recent notes: (none)');
  } else {
    console.log('Recent notes:');
    for (const m of messages) {
      console.log(`  - [${m.ts}] ${m.from} -> ${m.to} (${m.kind}): ${m.text}`);
    }
  }
}

function cmdClaim(coordDir, ctx, flags) {
  const sessionId = resolveSessionId(coordDir, ctx, flags);
  const existing = readSession(coordDir, sessionId);
  const agent = typeof flags.agent === 'string' ? flags.agent : (existing?.agent || 'cli');
  const task = typeof flags.task === 'string' ? flags.task : (existing?.task || '');
  const claimedPaths = typeof flags.paths === 'string'
    ? flags.paths.split(',').map((p) => p.trim()).filter(Boolean)
    : (existing?.claimedPaths || []);
  const forceOverride = Boolean(flags.force) || Boolean(existing?.forceOverride);

  const updated = createOrUpdateSession(coordDir, {
    sessionId,
    agent,
    worktree: ctx.worktree,
    branch: ctx.branch,
    status: 'active',
    dirty: isWorktreeDirty(ctx.worktree),
    task,
    claimedPaths,
    forceOverride,
  });
  console.log(JSON.stringify(updated, null, 2));
}

function cmdRelease(coordDir, ctx, flags) {
  const sessionId = resolveSessionId(coordDir, ctx, flags);
  const existing = readSession(coordDir, sessionId);
  if (!existing) {
    console.log(`No session found for ${sessionId}`);
    return;
  }
  const updated = {
    ...existing,
    status: 'done',
    dirty: isWorktreeDirty(existing.worktree || ctx.worktree),
    updatedAt: new Date().toISOString(),
  };
  writeSession(coordDir, updated);
  console.log(`Released session ${sessionId}`);
}

function cmdNote(coordDir, ctx, positionals, flags) {
  const text = positionals.slice(1).join(' ').trim();
  if (!text) {
    throw new Error('Note message text is required.');
  }
  const sessionId = resolveSessionId(coordDir, ctx, flags);
  const existing = readSession(coordDir, sessionId);
  const from = typeof flags.agent === 'string' ? flags.agent : (existing?.agent || 'cli');
  const to = typeof flags.to === 'string' ? flags.to : 'all';
  const kind = typeof flags.kind === 'string' ? flags.kind : 'info';

  const msg = appendMessage(coordDir, {
    from,
    sessionId,
    to,
    kind,
    text,
    worktree: ctx.worktree,
    branch: ctx.branch,
  });
  console.log(`Recorded note [${msg.kind}] ${msg.from} -> ${msg.to}: ${msg.text}`);
}

function cmdHandoff(coordDir, ctx, flags) {
  const sessionId = resolveSessionId(coordDir, ctx, flags);
  const existing = readSession(coordDir, sessionId);
  const from = typeof flags.agent === 'string' ? flags.agent : (existing?.agent || 'cli');
  const to = typeof flags.to === 'string' ? flags.to : 'all';
  const dirty = isWorktreeDirty(ctx.worktree);
  const diffStat = getDiffStat(ctx.worktree);
  const touched = [...new Set([...(existing?.claimedPaths || []), ...(existing?.autoTrackedPaths || [])])];

  const parts = [`branch=${ctx.branch}`, `worktree=${ctx.worktree}`, `dirty=${dirty}`];
  if (existing?.task) parts.push(`task="${existing.task}"`);
  if (flags.status) parts.push(`status="${flags.status}"`);
  if (touched.length > 0) parts.push(`files=[${touched.slice(0, 8).join(', ')}${touched.length > 8 ? ', ...' : ''}]`);
  if (flags.next) parts.push(`next="${flags.next}"`);
  if (diffStat) parts.push(`diff:\n${diffStat}`);

  const msg = appendMessage(coordDir, {
    from,
    sessionId,
    to,
    kind: 'handoff',
    text: parts.join(' | '),
    worktree: ctx.worktree,
    branch: ctx.branch,
  });
  console.log(`Recorded handoff ${msg.from} -> ${msg.to}:`);
  console.log(msg.text);
}

function cmdInbox(coordDir, ctx, flags) {
  const sessionId = resolveSessionId(coordDir, ctx, flags);
  const existing = readSession(coordDir, sessionId);
  const sinceTs = flags.all ? '' : (existing?.lastReadMessageTs || '');
  const forAgent = typeof flags.agent === 'string' ? flags.agent : (existing?.agent || '');
  const messages = readMessages(coordDir, {
    sinceTs,
    forAgent: flags.all ? '' : forAgent,
    excludeSessionId: flags.all ? '' : sessionId,
  });

  if (flags.json) {
    console.log(JSON.stringify(messages, null, 2));
  } else if (messages.length === 0) {
    console.log('No unread notes.');
  } else {
    for (const m of messages) {
      console.log(`[${m.ts}] (${m.kind}) ${m.from} -> ${m.to}: ${m.text}`);
    }
  }

  if (existing && messages.length > 0 && !flags.all) {
    const latestTs = messages[messages.length - 1].ts;
    writeSession(coordDir, { ...existing, lastReadMessageTs: latestTs });
  }
}

function cmdWorktree(coordDir, ctx, positionals, flags) {
  const sub = positionals[1];
  if (sub === 'create') {
    const slug = positionals[2];
    const fromRef = typeof flags.from === 'string' ? flags.from : '';
    const created = createWorktree(ctx.worktree, slug, fromRef);

    const sessionId = resolveSessionId(coordDir, ctx, flags);
    const existing = readSession(coordDir, sessionId);
    const agent = typeof flags.agent === 'string' ? flags.agent : (existing?.agent || 'cli');
    const task = typeof flags.task === 'string' ? flags.task : (existing?.task || '');

    createOrUpdateSession(coordDir, {
      sessionId,
      agent,
      worktree: created.path,
      branch: created.branch,
      status: 'active',
      dirty: false,
      forceOverride: false,
      task,
    });

    console.log(`Created isolated worktree:`);
    console.log(`  Path:   ${created.path}`);
    console.log(`  Branch: ${created.branch}`);
    console.log(`  Session ${sessionId} is now bound to ${created.path}.`);
    console.log(`Run edits and commands inside '${created.path}'.`);
    return;
  }

  if (sub === 'list') {
    const worktrees = listWorktrees(ctx.worktree);
    const sessions = listSessions(coordDir);
    const nowMs = Date.now();
    for (const wt of worktrees) {
      const dirty = isWorktreeDirty(wt.path);
      const owners = sessions
        .filter((s) => normalizePath(s.worktree) === wt.path)
        .map((s) => `${s.sessionId}(${classifySession(s, nowMs)})`);
      console.log(`${wt.path} [${wt.branch || (wt.detached ? 'detached' : 'bare')}] ${dirty ? 'DIRTY' : 'clean'} owners=[${owners.join(', ')}]`);
    }
    return;
  }

  if (sub === 'finish') {
    const slug = positionals[2];
    if (!slug) throw new Error('worktree finish requires <slug>');
    const worktrees = listWorktrees(ctx.worktree);
    const mainRoot = worktrees[0].path;
    const targetPath = normalizePath(path.join(path.dirname(mainRoot), `${path.basename(mainRoot)}-${slug}`));
    const wt = worktrees.find((w) => w.path === targetPath);
    if (!wt) {
      throw new Error(`Worktree not found: ${targetPath}`);
    }
    const dirty = isWorktreeDirty(wt.path);
    if (dirty) {
      console.log(`Worktree ${wt.path} (${wt.branch}) has uncommitted changes. Commit or stash them first.`);
      process.exitCode = 1;
      return;
    }

    const sessions = listSessions(coordDir);
    const nowMs = Date.now();
    const mainBusy = sessions.some((s) => {
      const state = classifySession(s, nowMs);
      return (state === 'active' || state === 'idle-dirty') && normalizePath(s.worktree) === mainRoot;
    });

    if (flags.remove) {
      removeWorktree(mainRoot, wt.path);
      for (const s of sessions) {
        if (normalizePath(s.worktree) === wt.path) {
          writeSession(coordDir, { ...s, status: 'done', dirty: false, updatedAt: new Date().toISOString() });
        }
      }
      console.log(`Removed clean worktree ${wt.path} (branch ${wt.branch} preserved).`);
      if (mainBusy) {
        console.log(`Note: another agent is active in ${mainRoot}; leave a handoff note or wait before merging ${wt.branch} into main.`);
      }
    } else {
      console.log(`Worktree ${wt.path} (${wt.branch}) is clean.`);
      if (mainBusy) {
        console.log(`Main worktree (${mainRoot}) currently has an active peer. Leave a handoff note with:`);
        console.log(`  node tools/agent-coord/cli.mjs note --to all --kind handoff "Branch ${wt.branch} is ready to merge"`);
      } else {
        console.log(`To integrate into main and clean up:`);
        console.log(`  git -C "${mainRoot}" merge --no-ff ${wt.branch}`);
        console.log(`  node tools/agent-coord/cli.mjs worktree finish ${slug} --remove`);
      }
    }
    return;
  }

  if (sub === 'merge') {
    const slug = positionals[2];
    if (!slug) throw new Error('worktree merge requires <slug>');
    const worktrees = listWorktrees(ctx.worktree);
    const mainRoot = worktrees[0].path;
    const targetPath = normalizePath(path.join(path.dirname(mainRoot), `${path.basename(mainRoot)}-${slug}`));
    const wt = worktrees.find((w) => w.path === targetPath);
    if (!wt) {
      throw new Error(`Worktree not found: ${targetPath}`);
    }
    if (isWorktreeDirty(wt.path)) {
      throw new Error(`Worktree ${wt.path} (${wt.branch}) has uncommitted changes. Commit or stash them first.`);
    }

    const sessionId = resolveSessionId(coordDir, ctx, flags);
    acquireMergeLock(coordDir, sessionId);
    try {
      const sessions = listSessions(coordDir);
      const nowMs = Date.now();
      const mainPeers = sessions.filter((s) => {
        if (s.sessionId === sessionId) return false;
        const state = classifySession(s, nowMs);
        return (state === 'active' || state === 'idle-dirty') && normalizePath(s.worktree) === mainRoot;
      });
      if (mainPeers.length > 0) {
        const who = mainPeers.map((s) => `${s.agent} [${s.sessionId}]`).join(', ');
        throw new Error(`Main worktree (${mainRoot}) is currently owned by ${who}. Wait or leave a handoff note.`);
      }

      const merged = mergeWorktreeBranch(mainRoot, wt.branch);
      console.log(`Merged ${merged.branch} into main at ${mainRoot}.`);

      if (flags.remove) {
        removeWorktree(mainRoot, wt.path);
        for (const s of sessions) {
          if (normalizePath(s.worktree) === wt.path) {
            writeSession(coordDir, { ...s, status: 'done', dirty: false, updatedAt: new Date().toISOString() });
          }
        }
        console.log(`Removed clean worktree ${wt.path}.`);
      }
    } finally {
      releaseMergeLock(coordDir, sessionId);
    }
    return;
  }

  throw new Error(`Unknown worktree subcommand '${sub}'`);
}

function cmdPrune(coordDir, flags) {
  const removed = pruneSessions(coordDir, { includeStale: Boolean(flags['all-stale']) });
  console.log(`Pruned ${removed.length} session(s).`);
}

function main() {
  const { positionals, flags } = parseArgs(process.argv.slice(2));
  const cmd = positionals[0];
  if (!cmd || cmd === '--help' || cmd === 'help') {
    printUsage();
    return;
  }

  const ctx = resolveGitContext(process.cwd());
  if (!ctx) {
    throw new Error(`Not inside a git repository: ${process.cwd()}`);
  }
  const coordDir = getCoordDir(ctx.gitCommonDir);

  switch (cmd) {
    case 'status':
      cmdStatus(coordDir, ctx, flags);
      break;
    case 'ports':
      cmdPorts(ctx, flags);
      break;
    case 'claim':
      cmdClaim(coordDir, ctx, flags);
      break;
    case 'release':
      cmdRelease(coordDir, ctx, flags);
      break;
    case 'note':
      cmdNote(coordDir, ctx, positionals, flags);
      break;
    case 'handoff':
      cmdHandoff(coordDir, ctx, flags);
      break;
    case 'inbox':
      cmdInbox(coordDir, ctx, flags);
      break;
    case 'worktree':
      cmdWorktree(coordDir, ctx, positionals, flags);
      break;
    case 'prune':
      cmdPrune(coordDir, flags);
      break;
    default:
      throw new Error(`Unknown command '${cmd}'. Run with --help for usage.`);
  }
}

try {
  main();
} catch (err) {
  console.error(`agent-coord error: ${err.message}`);
  process.exit(1);
}
