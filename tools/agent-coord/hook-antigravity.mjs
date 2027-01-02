import fs from 'node:fs';
import path from 'node:path';
import {
  addAutoTrackedPath,
  checkConflict,
  checkOutsideMainAction,
  checkPrivateGameStaging,
  computeFingerprint,
  createOrUpdateSession,
  formatEngineRulesNotice,
  formatPeerContext,
  getBlockingPeers,
  getCoordDir,
  getMainWorktreePath,
  isAgentCoordCommand,
  isEngineCodePath,
  isEngineCommitPath,
  isMorganaEngineRoot,
  isMutatingGitCommand,
  isSharedProtocolPath,
  isWikiPath,
  listSessions,
  normalizePath,
  readMessages,
  readSession,
  recordTouchedEngineWorktree,
  resolveGitContext,
  toRelativeRepoPath,
  truncateTask,
  writeSession,
} from './lib/store.mjs';
import { getDirtyEngineFiles, isWorktreeDirty } from './lib/git.mjs';
import { validateGameEdit } from '../game-dev/lib/validate-edit.mjs';
import { checkSourceFileSize } from './lib/size-guard.mjs';
import { checkClientLocalization } from './lib/i18n-guard.mjs';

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

    const targetMainWorktree = getMainWorktreePath(targetCtx.gitCommonDir);
    const offMain = checkOutsideMainAction({
      targetWorktree,
      targetBranch: targetCtx.branch,
      mainWorktree: targetMainWorktree,
      selfSession: session,
    });
    if (offMain.ask) {
      return {
        decision: 'deny',
        reason: offMain.reason,
      };
    }

    return { decision: 'allow' };
  }

  if (toolName === 'run_command') {
    const cmd = args.CommandLine || '';
    const offMain = checkOutsideMainAction({ cmd, selfSession: session });
    if (offMain.ask) {
      return {
        decision: 'deny',
        reason: offMain.reason,
      };
    }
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
  let existing = readSession(coordDir, sessionId);
  if (!existing) {
    existing = createOrUpdateSession(coordDir, {
      sessionId,
      agent: 'gemini',
      model: payload.modelName || '',
      worktree: ctx.worktree,
      branch: ctx.branch,
      status: 'active',
    });
  }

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
  let touchedEngineWorktrees = Array.isArray(existing.touchedEngineWorktrees) ? [...existing.touchedEngineWorktrees] : [];
  let engineRulesInjected = Boolean(existing.engineRulesInjected);
  const reminders = Array.isArray(existing.pendingReminders) ? [...existing.pendingReminders] : [];

  const isEngineRepo = isMorganaEngineRoot(targetCtx.worktree);
  if (isEngineCodePath(relPath) || (isEngineRepo && isEngineCommitPath(relPath))) {
    engineCodeTouched = true;
    if (isEngineRepo) {
      const updatedTemp = recordTouchedEngineWorktree({ ...existing, touchedEngineWorktrees }, targetCtx.worktree);
      touchedEngineWorktrees = updatedTemp.touchedEngineWorktrees;
    }
  }
  if (isWikiPath(relPath)) wikiTouched = true;
  if (isSharedProtocolPath(relPath)) {
    const msg = '[protocol-guard] You edited engine-protocol/ (or shared-protocol/). Mirror wire changes in client-cpp/src/protocol/ and run ctest.';
    if (!reminders.includes(msg)) reminders.push(msg);
  }
  if (isEngineRepo && isEngineCommitPath(relPath) && normalizePath(ctx.worktree) !== targetCtx.worktree && !engineRulesInjected) {
    engineRulesInjected = true;
    reminders.push(formatEngineRulesNotice(targetCtx.worktree));
  }
  const gameNotice = validateGameEdit(targetPath);
  if (gameNotice && !reminders.includes(gameNotice)) {
    reminders.push(gameNotice);
  }
  const sizeNotice = checkSourceFileSize(targetCtx.worktree, targetPath);
  if (sizeNotice && !reminders.includes(sizeNotice)) {
    reminders.push(sizeNotice);
  }
  const i18nNotice = checkClientLocalization(targetCtx.worktree, targetPath);
  if (i18nNotice && !reminders.includes(i18nNotice)) {
    reminders.push(i18nNotice);
  }

  writeSession(coordDir, {
    ...existing,
    engineCodeTouched,
    wikiTouched,
    touchedEngineWorktrees,
    engineRulesInjected,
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

  const normalStop = !payload.terminationReason || payload.terminationReason === 'NO_TOOL_CALL';
  if (normalStop && !payload.continuationActive && existing.engineCodeTouched) {
    const engineRoots = new Set(Array.isArray(existing.touchedEngineWorktrees) ? existing.touchedEngineWorktrees : []);
    if (isMorganaEngineRoot(wt)) engineRoots.add(normalizePath(wt));
    for (const root of engineRoots) {
      const dirtyEngine = getDirtyEngineFiles(root);
      if (dirtyEngine.length > 0) {
        const preview = dirtyEngine.slice(0, 6).join(', ') + (dirtyEngine.length > 6 ? ', ...' : '');
        return {
          decision: 'continue',
          reason:
            `[engine-commit-guard] You modified Morgana Engine files in ${root} (${preview}). ` +
            `Per Morgana Engine AGENTS.md Mandate #8, run verification (ctest for build/cpp and client-cpp/build, tools/repo-check/, and .\\gradlew.bat check if present), ` +
            `update wiki/log.md if engine behavior changed, then commit and push to origin before finishing.`,
        };
      }
    }
  }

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
  let ctx = resolveGitContext(startDir);
  if (!ctx && process.env.MORGANA_ENGINE_ROOT) {
    ctx = resolveGitContext(process.env.MORGANA_ENGINE_ROOT);
  }
  if (!ctx && (event === 'PreToolUse' || event === 'PostToolUse')) {
    const targetPath = payload.toolCall?.args?.Path || payload.toolCall?.args?.path || '';
    if (targetPath) ctx = resolveGitContext(path.dirname(targetPath));
  }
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
