#!/usr/bin/env node
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  acquireMergeLock,
  allocateWorktreePorts,
  appendMessage,
  classifySession,
  createOrUpdateSession,
  getCoordDir,
  isMorganaEngineRoot,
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
  node tools/agent-coord/cli.mjs allow-off-main [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs release [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs note --to <gemini|claude|all> [--kind info|handoff|warning] [--session <id>] [--agent <name>] <message>
  node tools/agent-coord/cli.mjs handoff --to <gemini|claude|all> [--next <text>] [--status <text>] [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs inbox [--all] [--session <id>] [--agent <name>]
  node tools/agent-coord/cli.mjs worktree create <slug> [--from <ref>] [--session <id>] [--agent <name>] [--task <text>]
  node tools/agent-coord/cli.mjs worktree list
  node tools/agent-coord/cli.mjs worktree merge <slug> [--remove] [--session <id>]
  node tools/agent-coord/cli.mjs worktree finish <slug> [--remove]
  node tools/agent-coord/cli.mjs link-game <game-dir> [--engine <engine-root>]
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
      const offMainPart = s.allowOffMain ? ' allowOffMain=true' : '';
      console.log(`  - ${s.sessionId} (${s.agent}) [${s.effectiveState}] wt=${s.worktree} branch=${s.branch}${dirtyPart}${forcePart}${offMainPart}${taskPart}${filesPart}`);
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

function cmdAllowOffMain(coordDir, ctx, flags) {
  const sessionId = resolveSessionId(coordDir, ctx, flags);
  const existing = readSession(coordDir, sessionId);
  const agent = typeof flags.agent === 'string' ? flags.agent : (existing?.agent || 'cli');
  createOrUpdateSession(coordDir, {
    sessionId,
    agent,
    worktree: existing?.worktree || ctx.worktree,
    branch: existing?.branch || ctx.branch,
    status: existing?.status || 'active',
    allowOffMain: true,
  });
  console.log(`Allowed off-main work for session ${sessionId}`);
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

function cmdLinkGame(positionals, flags, fallbackEngineRoot) {
  const rawGameDir = positionals[1];
  if (!rawGameDir) {
    throw new Error('link-game requires <game-dir>');
  }
  const gameDir = path.resolve(rawGameDir);
  if (!fs.existsSync(gameDir)) {
    throw new Error(`Game directory does not exist: ${gameDir}`);
  }
  const engineRoot = path.resolve(typeof flags.engine === 'string' ? flags.engine : fallbackEngineRoot);
  if (!isMorganaEngineRoot(engineRoot)) {
    throw new Error(`Not a Morgana Engine root: ${engineRoot}`);
  }

  const normEngine = normalizePath(engineRoot);
  const agyHookPath = normalizePath(path.join(engineRoot, 'tools', 'agent-coord', 'hook-antigravity.mjs'));
  const claudeHookPath = normalizePath(path.join(engineRoot, 'tools', 'agent-coord', 'hook-claude.mjs'));

  // 1. AGENTS.md + CLAUDE.md + GEMINI.md
  const marker = '<!-- morgana-engine-link -->';
  const agentsPath = path.join(gameDir, 'AGENTS.md');
  const linkBlock =
    `${marker}\n` +
    `## Morgana Engine Rules\n\n` +
    `This game runs on **Morgana Engine** at \`${normEngine}\`. Read \`${normEngine}/AGENTS.md\` before modifying engine code.\n\n` +
    `- **Always Verify, Commit, and Push Engine Changes (Mandate #8)**: If a task requires changing Morgana Engine code (\`engine-*/\`, \`client-cpp/\`, \`tools/\`), you **must** verify (\`ctest\` for \`build/cpp\` and \`client-cpp/build\`, \`node tools/repo-check/repo-guards.mjs\`, and \`node tools/repo-check/wiki-tool.mjs lint\`), update \`wiki/log.md\` if behavior changed, and **commit and push** the engine repo to \`origin\` before finishing.\n` +
    `- **Keep Private Game Files Local (Mandate #11)**: Never commit private game files (\`games/trevana-realms/\`, \`Trevana*\`, \`Trevena*\`, \`Fragment*\`) to the engine repository.\n\n` +
    `## Game Authoring Tools\n\n` +
    `- Generate/refresh \`GAME_INDEX.md\` (next free IDs, entity tables, Lua hooks/vars): \`node "${normEngine}/tools/game-dev/cli.mjs" index . --write\`\n` +
    `- Fast semantic check (IDs, warps, cross-refs, Lua capabilities): \`node "${normEngine}/tools/game-dev/cli.mjs" check .\`\n` +
    `- Render a map PNG for visual inspection: \`node "${normEngine}/tools/game-dev/cli.mjs" render-view . --map 1 --out build/map_001.png\`\n` +
    `- Run declarative playtests: \`node "${normEngine}/tools/morgana-ctl/playtest.mjs" playtests/<scenario>.json\`\n`;

  const starterConventions =
    `\n## Game Conventions (Customize for Your Game)\n\n` +
    `- **ID Reservations**: Document ID ranges for \`items\`, \`npcs\`, \`maps\`, and \`quests\` here to avoid collisions.\n` +
    `- **Player Variables & World Text**: Record \`world.set_variable\` and \`world.set_world_text\` keys here (or run \`morgana-game index . --write\`).\n` +
    `- **Game Changelog**: Record game-only balance, map, and quest changes in \`CHANGELOG.md\`.\n`;

  let agentsAction = 'unchanged';
  if (!fs.existsSync(agentsPath)) {
    fs.writeFileSync(agentsPath, `# Game Workspace Rules\n\n${linkBlock}${starterConventions}`, 'utf8');
    agentsAction = 'created';
  } else {
    const existingAgents = fs.readFileSync(agentsPath, 'utf8');
    if (!existingAgents.includes(marker)) {
      fs.writeFileSync(agentsPath, existingAgents.trimEnd() + '\n\n' + linkBlock, 'utf8');
      agentsAction = 'updated';
    }
  }

  for (const ptrFile of ['CLAUDE.md', 'GEMINI.md']) {
    const ptrPath = path.join(gameDir, ptrFile);
    if (!fs.existsSync(ptrPath)) {
      fs.writeFileSync(ptrPath, '@AGENTS.md\n', 'utf8');
    }
  }

  // 2. .agents/hooks.json (preserve existing hooks)
  const agyDir = path.join(gameDir, '.agents');
  fs.mkdirSync(agyDir, { recursive: true });
  const agyHooksPath = path.join(agyDir, 'hooks.json');
  let agyHooks = {};
  if (fs.existsSync(agyHooksPath)) {
    try {
      agyHooks = JSON.parse(fs.readFileSync(agyHooksPath, 'utf8')) || {};
    } catch {
      agyHooks = {};
    }
  }
  const agyCmd = `node "${agyHookPath}"`;
  agyHooks['agent-coord'] = {
    SessionStart: [{ type: 'command', command: agyCmd, timeout: 10 }],
    PreInvocation: [{ type: 'command', command: agyCmd, timeout: 10 }],
    PreToolUse: [{ matcher: 'edit_file|write_file|run_command', hooks: [{ type: 'command', command: agyCmd, timeout: 10 }] }],
    PostToolUse: [{ matcher: 'edit_file|write_file', hooks: [{ type: 'command', command: agyCmd, timeout: 10 }] }],
    Stop: [{ type: 'command', command: agyCmd, timeout: 10 }],
  };
  fs.writeFileSync(agyHooksPath, JSON.stringify(agyHooks, null, 2) + '\n', 'utf8');

  // 3. .claude/settings.json (preserve existing settings & hooks)
  const claudeDir = path.join(gameDir, '.claude');
  fs.mkdirSync(claudeDir, { recursive: true });
  const claudeSettingsPath = path.join(claudeDir, 'settings.json');
  let claudeSettings = {};
  if (fs.existsSync(claudeSettingsPath)) {
    try {
      claudeSettings = JSON.parse(fs.readFileSync(claudeSettingsPath, 'utf8')) || {};
    } catch {
      claudeSettings = {};
    }
  }
  const claudeCmd = `node "${claudeHookPath}"`;
  const existingHooks = claudeSettings.hooks && typeof claudeSettings.hooks === 'object' ? claudeSettings.hooks : {};
  const upsertHookEvent = (eventName, matcher) => {
    const list = Array.isArray(existingHooks[eventName]) ? [...existingHooks[eventName]] : [];
    const filtered = list.filter((entry) => !JSON.stringify(entry).includes('hook-claude.mjs'));
    const entry = matcher
      ? { matcher, hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] }
      : { hooks: [{ type: 'command', command: claudeCmd, timeout: 10 }] };
    filtered.push(entry);
    existingHooks[eventName] = filtered;
  };
  upsertHookEvent('SessionStart', null);
  upsertHookEvent('UserPromptSubmit', null);
  upsertHookEvent('PreToolUse', 'Edit|Write|MultiEdit|NotebookEdit|Bash');
  upsertHookEvent('PostToolUse', 'Edit|Write|MultiEdit|NotebookEdit');
  upsertHookEvent('Stop', null);
  upsertHookEvent('SessionEnd', null);
  claudeSettings.hooks = existingHooks;
  fs.writeFileSync(claudeSettingsPath, JSON.stringify(claudeSettings, null, 2) + '\n', 'utf8');

  console.log(`Linked game folder ${normalizePath(gameDir)} -> Morgana Engine (${normEngine}):`);
  console.log(`  AGENTS.md:            ${agentsAction} (+ CLAUDE.md / GEMINI.md)`);
  console.log(`  .agents/hooks.json:   updated`);
  console.log(`  .claude/settings.json: updated`);
}

function main() {
  const { positionals, flags } = parseArgs(process.argv.slice(2));
  const cmd = positionals[0];
  if (!cmd || cmd === '--help' || cmd === 'help') {
    printUsage();
    return;
  }

  const pkgEngineRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
  if (cmd === 'link-game') {
    const ctx = resolveGitContext(process.cwd());
    const fallback = ctx && isMorganaEngineRoot(ctx.worktree) ? ctx.worktree : pkgEngineRoot;
    cmdLinkGame(positionals, flags, fallback);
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
    case 'allow-off-main':
      cmdAllowOffMain(coordDir, ctx, flags);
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
