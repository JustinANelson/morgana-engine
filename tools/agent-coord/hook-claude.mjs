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

    const targetMainWorktree = getMainWorktreePath(targetCtx.gitCommonDir);
    const offMain = checkOutsideMainAction({
      targetWorktree,
      targetBranch: targetCtx.branch,
      mainWorktree: targetMainWorktree,
      selfSession: session,
    });
    if (offMain.ask) {
      return {
        hookSpecificOutput: {
          hookEventName: 'PreToolUse',
          permissionDecision: 'ask',
          permissionDecisionReason: offMain.reason,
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
    const offMain = checkOutsideMainAction({ cmd, selfSession: session });
    if (offMain.ask) {
      return {
        hookSpecificOutput: {
          hookEventName: 'PreToolUse',
          permissionDecision: 'ask',
          permissionDecisionReason: offMain.reason,
        },
      };
    }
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
  let existing = readSession(coordDir, sessionId);
  if (!existing) {
    existing = createOrUpdateSession(coordDir, {
      sessionId,
      agent: 'claude',
      worktree: ctx.worktree,
      branch: ctx.branch,
      status: 'active',
    });
  }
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

  let engineCodeTouched = Boolean(existing.engineCodeTouched);
  let wikiTouched = Boolean(existing.wikiTouched);
  let touchedEngineWorktrees = Array.isArray(existing.touchedEngineWorktrees) ? [...existing.touchedEngineWorktrees] : [];
  let engineRulesInjected = Boolean(existing.engineRulesInjected);
  const extraNotices = [];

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
    extraNotices.push('[protocol-guard] You edited engine-protocol/ (or shared-protocol/). Mirror wire changes in client-cpp/src/protocol/ and run ctest.');
  }
  if (isEngineRepo && isEngineCommitPath(relPath) && normalizePath(ctx.worktree) !== targetCtx.worktree && !engineRulesInjected) {
    engineRulesInjected = true;
    extraNotices.push(formatEngineRulesNotice(targetCtx.worktree));
  }
  const gameNotice = validateGameEdit(targetPath);
  if (gameNotice) {
    extraNotices.push(gameNotice);
  }
  const sizeNotice = checkSourceFileSize(targetCtx.worktree, targetPath);
  if (sizeNotice) {
    extraNotices.push(sizeNotice);
  }
  const i18nNotice = checkClientLocalization(targetCtx.worktree, targetPath);
  if (i18nNotice) {
    extraNotices.push(i18nNotice);
  }

  writeSession(coordDir, {
    ...existing,
    engineCodeTouched,
    wikiTouched,
    touchedEngineWorktrees,
    engineRulesInjected,
    updatedAt: new Date().toISOString(),
  });

  if (extraNotices.length > 0) {
    return {
      hookSpecificOutput: {
        hookEventName: 'PostToolUse',
        additionalContext: extraNotices.join('\n\n'),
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

  if (!payload.stop_hook_active && existing.engineCodeTouched) {
    const engineRoots = new Set(Array.isArray(existing.touchedEngineWorktrees) ? existing.touchedEngineWorktrees : []);
    if (isMorganaEngineRoot(wt)) engineRoots.add(normalizePath(wt));
    for (const root of engineRoots) {
      const dirtyEngine = getDirtyEngineFiles(root);
      if (dirtyEngine.length > 0) {
        const preview = dirtyEngine.slice(0, 6).join(', ') + (dirtyEngine.length > 6 ? ', ...' : '');
        return {
          decision: 'block',
          reason:
            `[engine-commit-guard] You modified Morgana Engine files in ${root} (${preview}). ` +
            `Per Morgana Engine AGENTS.md Mandate #8, run verification (ctest for build/cpp and client-cpp/build, tools/repo-check/, and .\\gradlew.bat check if present), ` +
            `update wiki/log.md if engine behavior changed, then commit and push to origin before finishing.`,
        };
      }
    }
  }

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
  let ctx = resolveGitContext(startDir);
  if (!ctx && process.env.MORGANA_ENGINE_ROOT) {
    ctx = resolveGitContext(process.env.MORGANA_ENGINE_ROOT);
  }
  if (!ctx && (event === 'PreToolUse' || event === 'PostToolUse')) {
    const targetPath = payload.tool_input?.file_path || payload.tool_input?.notebook_path || '';
    if (targetPath) ctx = resolveGitContext(path.dirname(targetPath));
  }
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
