import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';
import { execFileSync } from 'node:child_process';

export const PROTOCOL_BOUNDARY_PREFIXES = [
  'engine-protocol/',
  'shared-protocol/',
  'client-cpp/src/protocol/',
];

export const ENGINE_CODE_PREFIXES = [
  'engine-domain/',
  'engine-script/',
  'engine-protocol/',
  'engine-persistence/',
  'engine-server/',
  'core-domain/',
  'server-app/',
  'server-persistence/',
  'script-luak/',
  'shared-protocol/',
  'client-cpp/',
  'tools/',
];

export const ENGINE_COMMIT_PREFIXES = [
  ...ENGINE_CODE_PREFIXES,
  'dev-tools/',
  'game-tests/',
  'scripts/',
  'wiki/',
  'docs/',
  '.agents/',
  '.claude/',
  '.github/',
];

export const ENGINE_COMMIT_FILES = new Set([
  'AGENTS.md',
  'CLAUDE.md',
  'GEMINI.md',
  'CMakeLists.txt',
  'gradle.properties',
  'build.gradle.kts',
  'settings.gradle.kts',
  '.mcp.json',
]);

export const DEFAULT_TTL_SECONDS = 1800;
export const DEFAULT_IDLE_GRACE_SECONDS = 900;
export const DEFAULT_PRUNE_AGE_SECONDS = 86400;

/**
 * Normalize a filesystem path for cross-platform comparison:
 * resolve, forward slashes, lowercase Windows drive letter, no trailing slash (except root).
 */
export function normalizePath(p) {
  if (!p) return '';
  let resolved = path.resolve(p).replace(/\\/g, '/');
  if (/^[A-Z]:/.test(resolved)) {
    resolved = resolved[0].toLowerCase() + resolved.slice(1);
  }
  if (resolved.length > 1 && resolved.endsWith('/')) {
    if (!/^[a-z]:\/$/i.test(resolved)) {
      resolved = resolved.slice(0, -1);
    }
  }
  return resolved;
}

/**
 * Compute a normalized repo-relative path from worktreeRoot to targetPath.
 * Returns null if targetPath is outside worktreeRoot.
 */
export function toRelativeRepoPath(worktreeRoot, targetPath) {
  if (!worktreeRoot || !targetPath) return null;
  const normRoot = normalizePath(worktreeRoot);
  const normTarget = normalizePath(targetPath);
  if (normTarget === normRoot) return '.';
  const prefix = normRoot.endsWith('/') ? normRoot : `${normRoot}/`;
  if (!normTarget.startsWith(prefix)) return null;
  return normTarget.slice(prefix.length);
}

/**
 * Pure-FS git context resolution (no git.exe subprocess).
 * Walks up from startDir to locate `.git` (directory or gitdir file).
 */
export function resolveGitContext(startDir) {
  if (!startDir) return null;
  let current;
  try {
    current = path.resolve(startDir);
  } catch {
    return null;
  }

  // If startDir doesn't exist yet (e.g. creating a new file in a new subdir), walk up to an existing ancestor.
  while (!fs.existsSync(current)) {
    const parent = path.dirname(current);
    if (parent === current) return null;
    current = parent;
  }

  try {
    if (!fs.statSync(current).isDirectory()) {
      current = path.dirname(current);
    }
  } catch {
    return null;
  }

  while (true) {
    const dotGitPath = path.join(current, '.git');
    if (fs.existsSync(dotGitPath)) {
      const stat = fs.statSync(dotGitPath);
      const worktree = normalizePath(current);
      let gitDir;
      let gitCommonDir;

      if (stat.isDirectory()) {
        gitDir = dotGitPath;
        gitCommonDir = dotGitPath;
      } else if (stat.isFile()) {
        const raw = fs.readFileSync(dotGitPath, 'utf8');
        const match = raw.match(/^gitdir:\s*(.+)$/im);
        if (!match) return null;
        const rawGitDir = match[1].trim();
        gitDir = path.isAbsolute(rawGitDir)
          ? path.resolve(rawGitDir)
          : path.resolve(current, rawGitDir);

        const commondirFile = path.join(gitDir, 'commondir');
        if (fs.existsSync(commondirFile)) {
          const commonRel = fs.readFileSync(commondirFile, 'utf8').trim();
          gitCommonDir = path.isAbsolute(commonRel)
            ? path.resolve(commonRel)
            : path.resolve(gitDir, commonRel);
        } else {
          gitCommonDir = gitDir;
        }
      } else {
        return null;
      }

      const branch = readHeadBranch(gitDir);
      return {
        worktree,
        gitDir: normalizePath(gitDir),
        gitCommonDir: normalizePath(gitCommonDir),
        branch,
      };
    }

    const parent = path.dirname(current);
    if (parent === current) break;
    current = parent;
  }

  return null;
}

function readHeadBranch(gitDir) {
  try {
    const headPath = path.join(gitDir, 'HEAD');
    if (!fs.existsSync(headPath)) return 'HEAD';
    const content = fs.readFileSync(headPath, 'utf8').trim();
    const refMatch = content.match(/^ref:\s*refs\/heads\/(.+)$/);
    if (refMatch) return refMatch[1].trim();
    return content.slice(0, 8) || 'HEAD';
  } catch {
    return 'HEAD';
  }
}

export function getCoordDir(gitCommonDir) {
  return path.join(gitCommonDir, 'agent-coord');
}

export function getSessionsDir(coordDir) {
  return path.join(coordDir, 'sessions');
}

export function getMessagesPath(coordDir) {
  return path.join(coordDir, 'messages.jsonl');
}

export function ensureCoordDirs(coordDir) {
  fs.mkdirSync(getSessionsDir(coordDir), { recursive: true });
}

export function safeSessionFile(sessionId) {
  const safe = String(sessionId || 'unknown').replace(/[^a-zA-Z0-9._-]/g, '_');
  return `${safe}.json`;
}

export function readSession(coordDir, sessionId) {
  const filePath = path.join(getSessionsDir(coordDir), safeSessionFile(sessionId));
  if (!fs.existsSync(filePath)) return null;
  try {
    return JSON.parse(fs.readFileSync(filePath, 'utf8'));
  } catch {
    return null;
  }
}

export function writeSession(coordDir, session) {
  ensureCoordDirs(coordDir);
  const filePath = path.join(getSessionsDir(coordDir), safeSessionFile(session.sessionId));
  const tmpPath = `${filePath}.${process.pid}.${crypto.randomBytes(4).toString('hex')}.tmp`;
  fs.writeFileSync(tmpPath, JSON.stringify(session, null, 2) + '\n', 'utf8');
  fs.renameSync(tmpPath, filePath);
}

export function deleteSession(coordDir, sessionId) {
  const filePath = path.join(getSessionsDir(coordDir), safeSessionFile(sessionId));
  if (fs.existsSync(filePath)) {
    fs.unlinkSync(filePath);
    return true;
  }
  return false;
}

export function listSessions(coordDir) {
  const sessionsDir = getSessionsDir(coordDir);
  if (!fs.existsSync(sessionsDir)) return [];
  const entries = fs.readdirSync(sessionsDir);
  const result = [];
  for (const name of entries) {
    if (!name.endsWith('.json')) continue;
    try {
      const data = JSON.parse(fs.readFileSync(path.join(sessionsDir, name), 'utf8'));
      if (data && data.sessionId) {
        result.push(data);
      }
    } catch {
      // Ignore corrupt or partially written non-atomic files
    }
  }
  result.sort((a, b) => String(b.updatedAt || '').localeCompare(String(a.updatedAt || '')));
  return result;
}

export function getIdleGraceMs() {
  const env = Number(process.env.MORGANA_COORD_IDLE_GRACE_SEC);
  if (Number.isFinite(env) && env >= 0) return env * 1000;
  return DEFAULT_IDLE_GRACE_SECONDS * 1000;
}

export function classifySession(session, nowMs = Date.now()) {
  if (!session) return 'done';
  if (session.status === 'done') return 'done';

  const updatedMs = Date.parse(session.updatedAt || session.startedAt || '') || 0;
  const ageMs = Math.max(0, nowMs - updatedMs);
  const ttlMs = (Number(session.ttlSeconds) || DEFAULT_TTL_SECONDS) * 1000;

  if (session.status === 'active') {
    return ageMs <= ttlMs ? 'active' : 'stale';
  }

  if (session.status === 'idle') {
    const hasPendingWork = Boolean(session.dirty) || (Array.isArray(session.claimedPaths) && session.claimedPaths.length > 0);
    if (hasPendingWork && ageMs <= getIdleGraceMs()) {
      return 'idle-dirty';
    }
    return 'idle';
  }

  return ageMs <= ttlMs ? 'active' : 'stale';
}

export function isBlockingPeer(state) {
  return state === 'active' || state === 'idle-dirty';
}

export function createOrUpdateSession(coordDir, params, nowIso = new Date().toISOString()) {
  const existing = readSession(coordDir, params.sessionId);
  const merged = {
    sessionId: params.sessionId,
    agent: params.agent ?? existing?.agent ?? 'custom',
    model: params.model ?? existing?.model ?? '',
    worktree: normalizePath(params.worktree ?? existing?.worktree ?? ''),
    branch: params.branch ?? existing?.branch ?? '',
    status: params.status ?? existing?.status ?? 'active',
    dirty: params.dirty ?? existing?.dirty ?? false,
    forceOverride: params.forceOverride ?? existing?.forceOverride ?? false,
    allowOffMain: Boolean(params.allowOffMain ?? existing?.allowOffMain ?? false),
    task: params.task ?? existing?.task ?? '',
    claimedPaths: params.claimedPaths ?? existing?.claimedPaths ?? [],
    autoTrackedPaths: params.autoTrackedPaths ?? existing?.autoTrackedPaths ?? [],
    startedAt: existing?.startedAt ?? nowIso,
    updatedAt: nowIso,
    ttlSeconds: params.ttlSeconds ?? existing?.ttlSeconds ?? DEFAULT_TTL_SECONDS,
    lastNotifiedFingerprint: params.lastNotifiedFingerprint ?? existing?.lastNotifiedFingerprint ?? '',
    lastReadMessageTs: params.lastReadMessageTs ?? existing?.lastReadMessageTs ?? '',
    engineCodeTouched: params.engineCodeTouched ?? existing?.engineCodeTouched ?? false,
    wikiTouched: params.wikiTouched ?? existing?.wikiTouched ?? false,
    pendingReminders: params.pendingReminders ?? existing?.pendingReminders ?? [],
    touchedEngineWorktrees: params.touchedEngineWorktrees ?? existing?.touchedEngineWorktrees ?? [],
    engineRulesInjected: params.engineRulesInjected ?? existing?.engineRulesInjected ?? false,
  };
  writeSession(coordDir, merged);
  return merged;
}

export function isMorganaEngineRoot(dir) {
  if (!dir) return false;
  try {
    const hasAgents = fs.existsSync(path.join(dir, 'AGENTS.md'));
    const hasCpp =
      fs.existsSync(path.join(dir, 'engine-domain')) &&
      fs.existsSync(path.join(dir, 'engine-server'));
    const hasJvm =
      fs.existsSync(path.join(dir, 'core-domain')) &&
      fs.existsSync(path.join(dir, 'server-app'));
    return hasAgents && (hasCpp || hasJvm);
  } catch {
    return false;
  }
}

export function isEngineCommitPath(relPath) {
  if (!relPath) return false;
  const norm = String(relPath).replace(/\\/g, '/').replace(/^\.\//, '');
  if (norm.startsWith('games/')) return false;
  if (ENGINE_COMMIT_FILES.has(norm)) return true;
  return ENGINE_COMMIT_PREFIXES.some((p) => norm.startsWith(p));
}

export function recordTouchedEngineWorktree(session, worktreePath) {
  const norm = normalizePath(worktreePath);
  if (!norm) return session;
  const list = Array.isArray(session.touchedEngineWorktrees) ? [...session.touchedEngineWorktrees] : [];
  if (!list.includes(norm)) list.push(norm);
  return { ...session, engineCodeTouched: true, touchedEngineWorktrees: list };
}

export function formatEngineRulesNotice(engineRoot) {
  return (
    `[morgana-engine-rules] You are editing Morgana Engine (${normalizePath(engineRoot)}) from outside the engine workspace.\n` +
    `Key Morgana Engine mandates (see ${normalizePath(engineRoot)}/AGENTS.md):\n` +
    `- Always Verify, Commit, and Push (Mandate #8): run ctest (build/cpp and client-cpp/build), tools/repo-check/, and/or scripts/verify.ps1 -Scope changed, update wiki/log.md if engine behavior changed, then commit and push to origin before finishing.\n` +
    `- Mirror wire changes between engine-protocol/ (and legacy shared-protocol/) and client-cpp/src/protocol/.\n` +
    `- Never commit private game files (Mandate #11: games/trevana-realms/, Trevana*, Trevena*, Fragment*).`
  );
}

export function isProtocolBoundaryPath(relPath) {
  if (!relPath) return false;
  const norm = String(relPath).replace(/\\/g, '/');
  return PROTOCOL_BOUNDARY_PREFIXES.some((p) => norm.startsWith(p));
}

export function isSharedProtocolPath(relPath) {
  if (!relPath) return false;
  const norm = String(relPath).replace(/\\/g, '/');
  return norm.startsWith('engine-protocol/') || norm.startsWith('shared-protocol/');
}

export function isEngineCodePath(relPath) {
  if (!relPath) return false;
  const norm = String(relPath).replace(/\\/g, '/');
  return ENGINE_CODE_PREFIXES.some((p) => norm.startsWith(p));
}

export function isWikiPath(relPath) {
  if (!relPath) return false;
  return String(relPath).replace(/\\/g, '/').startsWith('wiki/');
}

export function addAutoTrackedPath(session, relPath) {
  if (!relPath) return session;
  const list = Array.isArray(session.autoTrackedPaths) ? [...session.autoTrackedPaths] : [];
  if (!list.includes(relPath)) {
    list.push(relPath);
    if (list.length > 100) list.shift();
  }
  return { ...session, autoTrackedPaths: list };
}

export function checkConflict({ selfSession, targetWorktree, targetRelPath, sessions, nowMs = Date.now() }) {
  const normTarget = normalizePath(targetWorktree);
  const blockingPeers = [];
  for (const peer of sessions) {
    if (!peer || peer.sessionId === selfSession.sessionId) continue;
    const state = classifySession(peer, nowMs);
    if (isBlockingPeer(state)) {
      blockingPeers.push({ session: peer, state });
    }
  }

  const sameWorktreePeers = blockingPeers.filter(
    ({ session }) => normalizePath(session.worktree) === normTarget
  );

  if (sameWorktreePeers.length > 0 && !selfSession.forceOverride) {
    const peerList = sameWorktreePeers
      .map(({ session, state }) => {
        const taskPart = session.task ? ` ("${session.task}")` : '';
        return `${session.agent} [${session.sessionId}, ${state}] on branch '${session.branch}'${taskPart}`;
      })
      .join('; ');
    const suggestedSlug = `${selfSession.agent || 'agent'}-work`;
    const reason =
      `Coordination lock: ${peerList} is active in this worktree (${normTarget}). ` +
      `Ask the user first before creating a temporary worktree or modifying files here:\n` +
      `  1. Release a finished peer session: node tools/agent-coord/cli.mjs release --session <peer-session-id>\n` +
      `  2. Share this worktree anyway: node tools/agent-coord/cli.mjs claim --force --session ${selfSession.sessionId} --task "..."\n` +
      `  3. Create an isolated sibling worktree (only after user approval): node tools/agent-coord/cli.mjs allow-off-main --session ${selfSession.sessionId} && node tools/agent-coord/cli.mjs worktree create ${suggestedSlug}`;
    return {
      blocked: true,
      sameWorktreePeers,
      overlapPeers: [],
      reason,
      warning: '',
    };
  }

  const overlapPeers = [];
  if (targetRelPath) {
    for (const entry of blockingPeers) {
      if (normalizePath(entry.session.worktree) === normTarget) continue;
      const touched = new Set([
        ...(entry.session.claimedPaths || []),
        ...(entry.session.autoTrackedPaths || []),
      ]);
      if (touched.has(targetRelPath)) {
        overlapPeers.push(entry);
      }
    }
  }

  let warning = '';
  if (overlapPeers.length > 0) {
    const who = overlapPeers
      .map(({ session }) => `${session.agent} (${session.branch} in ${session.worktree})`)
      .join(', ');
    warning =
      `[agent-coord] Heads up: '${targetRelPath}' is also claimed/touched by ${who}. ` +
      `You are in an isolated worktree so editing is allowed, but coordinate before merging.`;
  }

  if (targetRelPath && isProtocolBoundaryPath(targetRelPath)) {
    const otherPeers = blockingPeers.filter(
      ({ session }) => normalizePath(session.worktree) !== normTarget
    );
    if (otherPeers.length > 0) {
      const peerDesc = otherPeers
        .map(({ session }) => `${session.agent} (${session.branch})`)
        .join(', ');
      const protoWarn =
        `[agent-coord][PROTOCOL BOUNDARY] '${targetRelPath}' is a shared wire-protocol boundary while ${peerDesc} is active in another worktree. ` +
        `Mirror changes between shared-protocol/ and client-cpp/src/protocol/, run ctest, and leave a handoff note (cli.mjs note) before merging.`;
      warning = warning ? `${warning}\n${protoWarn}` : protoWarn;
    }
  }

  return {
    blocked: false,
    sameWorktreePeers: [],
    overlapPeers,
    reason: '',
    warning,
  };
}

export function appendMessage(coordDir, { from, sessionId, to = 'all', kind = 'info', text, worktree = '', branch = '' }, nowIso = new Date().toISOString()) {
  ensureCoordDirs(coordDir);
  const msg = {
    ts: nowIso,
    from: from || 'unknown',
    sessionId: sessionId || '',
    to: to || 'all',
    kind: kind || 'info',
    worktree: normalizePath(worktree),
    branch: branch || '',
    text: String(text || '').trim(),
  };
  fs.appendFileSync(getMessagesPath(coordDir), JSON.stringify(msg) + '\n', 'utf8');
  return msg;
}

export function readMessages(coordDir, { sinceTs = '', forAgent = '', excludeSessionId = '' } = {}) {
  const msgPath = getMessagesPath(coordDir);
  if (!fs.existsSync(msgPath)) return [];
  const lines = fs.readFileSync(msgPath, 'utf8').split(/\r?\n/).filter(Boolean);
  const out = [];
  for (const line of lines) {
    try {
      const msg = JSON.parse(line);
      if (sinceTs && msg.ts <= sinceTs) continue;
      if (excludeSessionId && msg.sessionId === excludeSessionId) continue;
      if (forAgent && msg.to && msg.to !== 'all' && msg.to !== forAgent) continue;
      out.push(msg);
    } catch {
      // Ignore malformed line
    }
  }
  return out;
}

export function getBlockingPeers(coordDir, selfSessionId, nowMs = Date.now()) {
  const sessions = listSessions(coordDir);
  const peers = [];
  for (const s of sessions) {
    if (s.sessionId === selfSessionId) continue;
    const state = classifySession(s, nowMs);
    if (isBlockingPeer(state)) {
      peers.push({ session: s, state });
    }
  }
  return peers;
}

export function computeFingerprint({ peers }) {
  const peerPart = (peers || [])
    .map(({ session, state }) => `${session.sessionId}:${state}:${session.worktree}:${session.branch}:${session.task || ''}`)
    .sort()
    .join('|');
  return peerPart;
}

export function formatPeerContext({ peers, messages, selfWorktree, selfAgent = 'agent' }) {
  const normSelf = normalizePath(selfWorktree);
  const lines = [];
  const hasSameWorktree = (peers || []).some(({ session }) => normalizePath(session.worktree) === normSelf);

  if (peers && peers.length > 0) {
    lines.push('[Multi-LLM Coordination Notice]');
    for (const { session, state } of peers) {
      const sameWt = normalizePath(session.worktree) === normSelf;
      const loc = sameWt ? 'THIS SAME WORKTREE' : `worktree ${session.worktree}`;
      const task = session.task ? ` — task: "${session.task}"` : '';
      const files = [...new Set([...(session.claimedPaths || []), ...(session.autoTrackedPaths || [])])];
      const filesStr = files.length > 0 ? ` (files: ${files.slice(0, 6).join(', ')}${files.length > 6 ? ', ...' : ''})` : '';
      lines.push(`- Active peer: ${session.agent} [${state}] on branch '${session.branch}' in ${loc}${task}${filesStr}`);
    }
    if (hasSameWorktree) {
      const slug = `${selfAgent}-task`;
      lines.push(
        `Action required before editing files or running mutating git commands: ask the user first whether to ` +
        `release the peer session (if finished), share this worktree, or create an isolated worktree ` +
        `(only after approval: node tools/agent-coord/cli.mjs allow-off-main, then node tools/agent-coord/cli.mjs worktree create ${slug}).`
      );
    }
  }

  if (messages && messages.length > 0) {
    lines.push('[Unread Inter-Agent Notes]');
    for (const m of messages) {
      lines.push(`- [${m.kind}] from ${m.from} (${m.ts}): ${m.text}`);
    }
  }

  return lines.join('\n');
}

export function pruneSessions(coordDir, { nowMs = Date.now(), includeStale = false, maxAgeSeconds = DEFAULT_PRUNE_AGE_SECONDS } = {}) {
  const sessions = listSessions(coordDir);
  const removed = [];
  const maxAgeMs = maxAgeSeconds * 1000;
  for (const s of sessions) {
    const state = classifySession(s, nowMs);
    const updatedMs = Date.parse(s.updatedAt || s.startedAt || '') || 0;
    const ageMs = Math.max(0, nowMs - updatedMs);
    const shouldRemove =
      (state === 'done' && ageMs > maxAgeMs) ||
      (state === 'stale' && (includeStale || ageMs > maxAgeMs)) ||
      (state === 'idle' && ageMs > maxAgeMs);
    if (shouldRemove) {
      if (deleteSession(coordDir, s.sessionId)) {
        removed.push(s.sessionId);
      }
    }
  }
  return removed;
}

export function truncateTask(text, maxLen = 160) {
  if (!text) return '';
  const singleLine = String(text).replace(/\s+/g, ' ').trim();
  if (singleLine.length <= maxLen) return singleLine;
  return singleLine.slice(0, maxLen - 3) + '...';
}

export function allocateWorktreePorts(worktreePath, worktrees = []) {
  const norm = normalizePath(worktreePath);
  let slot = 0;
  if (Array.isArray(worktrees) && worktrees.length > 0) {
    const idx = worktrees.findIndex((w) => normalizePath(w.path || w) === norm);
    if (idx >= 0) {
      slot = idx;
    } else {
      // Deterministic non-zero slot fallback (1..20)
      const hash = crypto.createHash('sha1').update(norm).digest()[0];
      slot = (hash % 20) + 1;
    }
  }
  const offset = slot * 100;
  return {
    slot,
    worktree: norm,
    tcpPort: 7001 + offset,
    wsPort: 7002 + offset,
    adminPort: 7003 + offset,
    webPort: 8088 + offset,
  };
}

export function acquireMergeLock(coordDir, sessionId, ttlSeconds = 120, nowMs = Date.now()) {
  ensureCoordDirs(coordDir);
  const lockPath = path.join(coordDir, 'merge.lock.json');

  const tryCreate = () => {
    const fd = fs.openSync(lockPath, 'wx');
    try {
      const payload = {
        sessionId,
        acquiredAt: new Date(nowMs).toISOString(),
        ttlSeconds,
      };
      fs.writeFileSync(fd, JSON.stringify(payload, null, 2) + '\n', 'utf8');
    } finally {
      fs.closeSync(fd);
    }
  };

  try {
    tryCreate();
    return { acquired: true, lockPath };
  } catch (err) {
    if (err && err.code === 'EEXIST') {
      try {
        const existing = JSON.parse(fs.readFileSync(lockPath, 'utf8'));
        const acquiredMs = Date.parse(existing.acquiredAt || '') || 0;
        const ageMs = Math.max(0, nowMs - acquiredMs);
        const maxMs = (Number(existing.ttlSeconds) || ttlSeconds) * 1000;
        if (ageMs > maxMs) {
          fs.unlinkSync(lockPath);
          tryCreate();
          return { acquired: true, lockPath };
        }
        throw new Error(`Merge lock held by ${existing.sessionId} since ${existing.acquiredAt}. Wait and retry.`);
      } catch (inner) {
        if (inner.message.startsWith('Merge lock held')) throw inner;
        throw new Error('Merge lock file exists and could not be acquired.');
      }
    }
    throw err;
  }
}

export function releaseMergeLock(coordDir, sessionId) {
  const lockPath = path.join(coordDir, 'merge.lock.json');
  if (!fs.existsSync(lockPath)) return false;
  try {
    const existing = JSON.parse(fs.readFileSync(lockPath, 'utf8'));
    if (!sessionId || existing.sessionId === sessionId) {
      fs.unlinkSync(lockPath);
      return true;
    }
  } catch {
    // Ignore
  }
  return false;
}

export { isAgentCoordCommand, getMainWorktreePath, isWorktreeCreateCommand, isLeaveMainBranchCommand, checkOutsideMainAction, isMutatingGitCommand, isPrivateGamePath, checkPrivateGameStaging } from './guards.mjs';
