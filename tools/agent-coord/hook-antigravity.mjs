import fs from 'node:fs';
import path from 'node:path';
import {
  addAutoTrackedPath,
  checkConflict,
  checkPrivateGameStaging,
  computeFingerprint,
  createOrUpdateSession,
  formatPeerContext,
  getBlockingPeers,
  getCoordDir,
  isAgentCoordCommand,
  isEngineCodePath,
  isMutatingGitCommand,
  isSharedProtocolPath,
  isWikiPath,
  listSessions,
  normalizePath,
  readMessages,
  readSession,
  resolveGitContext,
  toRelativeRepoPath,
  truncateTask,
  writeSession,
} from './lib/store.mjs';
import { isWorktreeDirty } from './lib/git.mjs';

function readStdinJson() {
  const raw = fs.readFileSync(0, 'utf8');
  if (!raw || !raw.trim()) return null;
  return JSON.parse(raw);
}

function handleSessionStart(payload, coordDir, ctx) {
  const sessionId = `agy:${payload.conversationId || 'unknown'}`;
  const task = truncateTask(payload.lastUserInput || '');
  const session = createOrUpdateSession(coordDir, {
    sessionId,
    agent: 'gemini',
    model: payload.modelName || '',
    worktree: ctx.worktree,
    branch: ctx.branch,
    status: 'active',
    task,
  });

  const peers = getBlockingPeers(coordDir, sessionId);
  const messages = readMessages(coordDir, {
    sinceTs: session.lastReadMessageTs || '',
    forAgent: 'gemini',
    excludeSessionId: sessionId,
  });

  const fingerprint = computeFingerprint({ peers });
  if (!fingerprint && messages.length === 0) {
    return {};
  }

  const latestMsgTs = messages.length > 0 ? messages[messages.length - 1].ts : session.lastReadMessageTs;
  writeSession(coordDir, {
    ...session,
    lastNotifiedFingerprint: fingerprint,
    lastReadMessageTs: latestMsgTs,
  });

  const text = formatPeerContext({
    peers,
    messages,
    selfWorktree: session.worktree,
    selfAgent: 'gemini',
  });
  return {
    injectSteps: [
      {
        systemMessage: {
          systemMessage: text,
        },
      },
    ],
  };
}

function handlePreInvocation(payload, coordDir, ctx) {
  const sessionId = `agy:${payload.conversationId || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  const task = existing?.task || truncateTask(payload.lastUserInput || '');
  const session = createOrUpdateSession(coordDir, {
    sessionId,
    agent: 'gemini',
    model: payload.modelName || existing?.model || '',
    worktree: existing?.worktree || ctx.worktree,
    branch: existing?.branch || ctx.branch,
    status: 'active',
    task,
  });

  const peers = getBlockingPeers(coordDir, sessionId);
  const messages = readMessages(coordDir, {
    sinceTs: session.lastReadMessageTs || '',
    forAgent: 'gemini',
    excludeSessionId: sessionId,
  });

  const reminders = Array.isArray(session.pendingReminders) ? session.pendingReminders : [];
  const fingerprint = computeFingerprint({ peers });
  if (!fingerprint && messages.length === 0 && reminders.length === 0) {
    if (session.lastNotifiedFingerprint) {
      writeSession(coordDir, { ...session, lastNotifiedFingerprint: '' });
    }
    return {};
  }

  const invocationNum = Number(payload.invocationNum ?? 0);
  const changed = fingerprint !== session.lastNotifiedFingerprint;
  if (invocationNum !== 0 && !changed && messages.length === 0 && reminders.length === 0) {
    return {};
  }

  const latestMsgTs = messages.length > 0 ? messages[messages.length - 1].ts : session.lastReadMessageTs;
  writeSession(coordDir, {
    ...session,
    lastNotifiedFingerprint: fingerprint,
    lastReadMessageTs: latestMsgTs,
    pendingReminders: [],
  });

  const peerText = formatPeerContext({
    peers,
    messages,
    selfWorktree: session.worktree,
    selfAgent: 'gemini',
  });
  const combined = [peerText, ...reminders].filter(Boolean).join('\n\n');
  return {
    injectSteps: [
      {
        systemMessage: {
          systemMessage: combined,
        },
      },
    ],
  };
}

function handlePreToolUse(payload, coordDir, ctx) {
  const sessionId = `agy:${payload.conversationId || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  let session = createOrUpdateSession(coordDir, {
    sessionId,
    agent: 'gemini',
    model: payload.modelName || existing?.model || '',
    worktree: existing?.worktree || ctx.worktree,
    branch: existing?.branch || ctx.branch,
    status: 'active',
  });

  const toolName = payload.toolCall?.name || '';
  const args = payload.toolCall?.args || {};

  if (toolName === 'edit_file' || toolName === 'write_file') {
    const targetPath = args.Path || args.path || '';
    if (!targetPath) return { decision: 'allow' };

    const targetCtx = resolveGitContext(path.dirname(targetPath)) || ctx;
    const targetWorktree = targetCtx.worktree;
    const relPath = toRelativeRepoPath(targetWorktree, targetPath);
    if (relPath) {
      session = addAutoTrackedPath(session, relPath);
      writeSession(coordDir, session);
    }

    const sessions = listSessions(coordDir);
    const conflict = checkConflict({
      selfSession: session,
      targetWorktree,
      targetRelPath: relPath,
      sessions,
    });

    if (conflict.blocked) {
      return {
        decision: 'deny',
        reason: conflict.reason,
      };
    }
    return { decision: 'allow' };
  }

  if (toolName === 'run_command') {
    const cmd = args.CommandLine || '';
    if (isAgentCoordCommand(cmd)) {
      return { decision: 'allow' };
    }
    const targetWorktree = normalizePath(payload.cwd || session.worktree || ctx.worktree);
    const privateCheck = checkPrivateGameStaging(targetWorktree, cmd);
    if (privateCheck.blocked) {
      return {
        decision: 'deny',
        reason: privateCheck.reason,
      };
    }
    if (isMutatingGitCommand(cmd)) {
      const sessions = listSessions(coordDir);
      const conflict = checkConflict({
        selfSession: session,
        targetWorktree,
        targetRelPath: null,
        sessions,
      });
      if (conflict.blocked) {
        return {
          decision: 'deny',
          reason: conflict.reason,
        };
      }
    }
    return { decision: 'allow' };
  }

  return { decision: 'allow' };
}

function handlePostToolUse(payload, coordDir, ctx) {
  const sessionId = `agy:${payload.conversationId || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  if (!existing) return {};

  const toolName = payload.toolCall?.name || '';
  const args = payload.toolCall?.args || {};
  if (toolName !== 'edit_file' && toolName !== 'write_file') {
    return {};
  }

  const targetPath = args.Path || args.path || '';
  if (!targetPath) return {};
  const targetCtx = resolveGitContext(path.dirname(targetPath)) || ctx;
  const relPath = toRelativeRepoPath(targetCtx.worktree, targetPath);
  if (!relPath) return {};

  let engineCodeTouched = Boolean(existing.engineCodeTouched);
  let wikiTouched = Boolean(existing.wikiTouched);
  const reminders = Array.isArray(existing.pendingReminders) ? [...existing.pendingReminders] : [];

  if (isEngineCodePath(relPath)) engineCodeTouched = true;
  if (isWikiPath(relPath)) wikiTouched = true;
  if (isSharedProtocolPath(relPath)) {
    const msg = '[protocol-guard] You edited shared-protocol/. Mirror wire changes in client-cpp/src/protocol/ and run ctest.';
    if (!reminders.includes(msg)) reminders.push(msg);
  }

  writeSession(coordDir, {
    ...existing,
    engineCodeTouched,
    wikiTouched,
    pendingReminders: reminders,
    updatedAt: new Date().toISOString(),
  });
  return {};
}

function handleStop(payload, coordDir, ctx) {
  const sessionId = `agy:${payload.conversationId || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  if (!existing) return { decision: 'allow' };

  const wt = existing.worktree || ctx.worktree;
  const dirty = isWorktreeDirty(wt);
  const hasClaims = Array.isArray(existing.claimedPaths) && existing.claimedPaths.length > 0;
  const status = !dirty && !hasClaims ? 'done' : 'idle';

  createOrUpdateSession(coordDir, {
    ...existing,
    dirty,
    status,
  });

  return { decision: 'allow' };
}

function main() {
  let payload;
  try {
    payload = readStdinJson();
  } catch {
    process.stdout.write('{}\n');
    return;
  }

  if (!payload || typeof payload !== 'object') {
    process.stdout.write('{}\n');
    return;
  }

  const event = payload.hookEventName || '';
  const startDir = payload.cwd || (Array.isArray(payload.workspacePaths) && payload.workspacePaths[0]) || process.cwd();
  const ctx = resolveGitContext(startDir);
  if (!ctx) {
    process.stdout.write(event === 'PreToolUse' || event === 'Stop' ? '{"decision":"allow"}\n' : '{}\n');
    return;
  }

  const coordDir = getCoordDir(ctx.gitCommonDir);
  let result = {};

  switch (event) {
    case 'SessionStart':
      result = handleSessionStart(payload, coordDir, ctx);
      break;
    case 'PreInvocation':
      result = handlePreInvocation(payload, coordDir, ctx);
      break;
    case 'PreToolUse':
      result = handlePreToolUse(payload, coordDir, ctx);
      break;
    case 'PostToolUse':
      result = handlePostToolUse(payload, coordDir, ctx);
      break;
    case 'Stop':
      result = handleStop(payload, coordDir, ctx);
      break;
    default:
      result = {};
      break;
  }

  process.stdout.write(JSON.stringify(result) + '\n');
}

try {
  main();
} catch {
  // Fail open so hook issues never block the agent
  process.stdout.write('{}\n');
}
