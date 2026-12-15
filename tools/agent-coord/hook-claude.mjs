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
  const sessionId = `claude:${payload.session_id || 'unknown'}`;
  const session = createOrUpdateSession(coordDir, {
    sessionId,
    agent: 'claude',
    worktree: ctx.worktree,
    branch: ctx.branch,
    status: 'active',
  });

  const peers = getBlockingPeers(coordDir, sessionId);
  const messages = readMessages(coordDir, {
    sinceTs: session.lastReadMessageTs || '',
    forAgent: 'claude',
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

  return {
    hookSpecificOutput: {
      hookEventName: 'SessionStart',
      additionalContext: formatPeerContext({
        peers,
        messages,
        selfWorktree: session.worktree,
        selfAgent: 'claude',
      }),
    },
  };
}

function handleUserPromptSubmit(payload, coordDir, ctx) {
  const sessionId = `claude:${payload.session_id || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  const task = existing?.task || truncateTask(payload.prompt || '');
  const session = createOrUpdateSession(coordDir, {
    sessionId,
    agent: 'claude',
    worktree: existing?.worktree || ctx.worktree,
    branch: existing?.branch || ctx.branch,
    status: 'active',
    task,
  });

  const peers = getBlockingPeers(coordDir, sessionId);
  const messages = readMessages(coordDir, {
    sinceTs: session.lastReadMessageTs || '',
    forAgent: 'claude',
    excludeSessionId: sessionId,
  });

  const fingerprint = computeFingerprint({ peers });
  if (!fingerprint && messages.length === 0) {
    if (session.lastNotifiedFingerprint) {
      writeSession(coordDir, { ...session, lastNotifiedFingerprint: '' });
    }
    return {};
  }

  const changed = fingerprint !== session.lastNotifiedFingerprint;
  if (!changed && messages.length === 0) {
    return {};
  }

  const latestMsgTs = messages.length > 0 ? messages[messages.length - 1].ts : session.lastReadMessageTs;
  writeSession(coordDir, {
    ...session,
    lastNotifiedFingerprint: fingerprint,
    lastReadMessageTs: latestMsgTs,
  });

  return {
    hookSpecificOutput: {
      hookEventName: 'UserPromptSubmit',
      additionalContext: formatPeerContext({
        peers,
        messages,
        selfWorktree: session.worktree,
        selfAgent: 'claude',
      }),
    },
  };
}

function handlePreToolUse(payload, coordDir, ctx) {
  const sessionId = `claude:${payload.session_id || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  let session = createOrUpdateSession(coordDir, {
    sessionId,
    agent: 'claude',
    worktree: existing?.worktree || ctx.worktree,
    branch: existing?.branch || ctx.branch,
    status: 'active',
  });

  const toolName = payload.tool_name || '';
  const input = payload.tool_input || {};

  if (toolName === 'Edit' || toolName === 'Write' || toolName === 'MultiEdit' || toolName === 'NotebookEdit') {
    const targetPath = input.file_path || input.notebook_path || '';
    if (!targetPath) return {};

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
        hookSpecificOutput: {
          hookEventName: 'PreToolUse',
          permissionDecision: 'deny',
          permissionDecisionReason: conflict.reason,
        },
      };
    }

    if (conflict.warning) {
      return {
        hookSpecificOutput: {
          hookEventName: 'PreToolUse',
          permissionDecision: 'allow',
          additionalContext: conflict.warning,
        },
      };
    }

    return {};
  }

  if (toolName === 'Bash') {
    const cmd = input.command || '';
    if (isAgentCoordCommand(cmd)) {
      return {};
    }
    const targetWorktree = normalizePath(payload.cwd || session.worktree || ctx.worktree);
    const privateCheck = checkPrivateGameStaging(targetWorktree, cmd);
    if (privateCheck.blocked) {
      return {
        hookSpecificOutput: {
          hookEventName: 'PreToolUse',
          permissionDecision: 'deny',
          permissionDecisionReason: privateCheck.reason,
        },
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
          hookSpecificOutput: {
            hookEventName: 'PreToolUse',
            permissionDecision: 'deny',
            permissionDecisionReason: conflict.reason,
          },
        };
      }
    }
    return {};
  }

  return {};
}

function handlePostToolUse(payload, coordDir, ctx) {
  const sessionId = `claude:${payload.session_id || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  const toolName = payload.tool_name || '';
  const input = payload.tool_input || {};

  if (toolName !== 'Edit' && toolName !== 'Write' && toolName !== 'MultiEdit' && toolName !== 'NotebookEdit') {
    return {};
  }

  const targetPath = input.file_path || input.notebook_path || '';
  if (!targetPath) return {};
  const targetCtx = resolveGitContext(path.dirname(targetPath)) || ctx;
  const relPath = toRelativeRepoPath(targetCtx.worktree, targetPath);
  if (!relPath) return {};

  if (existing) {
    let engineCodeTouched = Boolean(existing.engineCodeTouched);
    let wikiTouched = Boolean(existing.wikiTouched);
    if (isEngineCodePath(relPath)) engineCodeTouched = true;
    if (isWikiPath(relPath)) wikiTouched = true;
    writeSession(coordDir, {
      ...existing,
      engineCodeTouched,
      wikiTouched,
      updatedAt: new Date().toISOString(),
    });
  }

  if (isSharedProtocolPath(relPath)) {
    return {
      hookSpecificOutput: {
        hookEventName: 'PostToolUse',
        additionalContext: '[protocol-guard] You edited shared-protocol/. Mirror wire changes in client-cpp/src/protocol/ and run ctest.',
      },
    };
  }

  return {};
}

function handleStop(payload, coordDir, ctx) {
  const sessionId = `claude:${payload.session_id || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  if (!existing) return {};

  const wt = existing.worktree || ctx.worktree;
  const dirty = isWorktreeDirty(wt);
  const hasClaims = Array.isArray(existing.claimedPaths) && existing.claimedPaths.length > 0;
  const status = !dirty && !hasClaims ? 'done' : 'idle';

  createOrUpdateSession(coordDir, {
    ...existing,
    dirty,
    status,
  });

  return {};
}

function handleSessionEnd(payload, coordDir, ctx) {
  const sessionId = `claude:${payload.session_id || 'unknown'}`;
  const existing = readSession(coordDir, sessionId);
  if (!existing) return {};

  const wt = existing.worktree || ctx.worktree;
  createOrUpdateSession(coordDir, {
    ...existing,
    dirty: isWorktreeDirty(wt),
    status: 'done',
  });

  return {};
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

  const event = payload.hook_event_name || '';
  const startDir = payload.cwd || process.cwd();
  const ctx = resolveGitContext(startDir);
  if (!ctx) {
    process.stdout.write('{}\n');
    return;
  }

  const coordDir = getCoordDir(ctx.gitCommonDir);
  let result = {};

  switch (event) {
    case 'SessionStart':
      result = handleSessionStart(payload, coordDir, ctx);
      break;
    case 'UserPromptSubmit':
      result = handleUserPromptSubmit(payload, coordDir, ctx);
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
    case 'SessionEnd':
      result = handleSessionEnd(payload, coordDir, ctx);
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
