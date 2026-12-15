import fs from 'node:fs';
import path from 'node:path';
import crypto from 'node:crypto';

export const DEFAULT_TTL_SECONDS = 1800;
export const DEFAULT_IDLE_GRACE_SECONDS = 900;
export const DEFAULT_PRUNE_AGE_SECONDS = 86400;

const MUTATING_GIT_SUBCOMMANDS = new Set([
  'add',
  'am',
  'apply',
  'checkout',
  'cherry-pick',
  'clean',
  'commit',
  'merge',
  'mv',
  'pull',
  'push',
  'rebase',
  'reset',
  'revert',
  'rm',
  'stash',
  'switch',
]);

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
    task: params.task ?? existing?.task ?? '',
    claimedPaths: params.claimedPaths ?? existing?.claimedPaths ?? [],
    autoTrackedPaths: params.autoTrackedPaths ?? existing?.autoTrackedPaths ?? [],
    startedAt: existing?.startedAt ?? nowIso,
    updatedAt: nowIso,
    ttlSeconds: params.ttlSeconds ?? existing?.ttlSeconds ?? DEFAULT_TTL_SECONDS,
    lastNotifiedFingerprint: params.lastNotifiedFingerprint ?? existing?.lastNotifiedFingerprint ?? '',
    lastReadMessageTs: params.lastReadMessageTs ?? existing?.lastReadMessageTs ?? '',
  };
  writeSession(coordDir, merged);
  return merged;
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
      `To work concurrently without colliding on the same working tree, create an isolated worktree:\n` +
      `  node tools/agent-coord/cli.mjs worktree create ${suggestedSlug}\n` +
      `Then perform your edits in the new sibling directory. ` +
      `(If the user explicitly wants you to share this worktree anyway, run: ` +
      `node tools/agent-coord/cli.mjs claim --force --session ${selfSession.sessionId} --task "...")`;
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
        `Action required before editing files or running mutating git commands: create an isolated worktree with:` +
        `\n  node tools/agent-coord/cli.mjs worktree create ${slug}` +
        `\nThen work inside the new sibling directory.`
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

export function isAgentCoordCommand(cmd) {
  if (!cmd) return false;
  return /\btools[\\/]agent-coord[\\/]cli\.mjs\b/i.test(cmd) || /\bagent-coord\b/i.test(cmd);
}

export function isMutatingGitCommand(cmd) {
  if (!cmd) return false;
  // Split compound shell commands on ; && || | &
  const segments = String(cmd).split(/(?:&&|\|\||[;|&])/);
  for (const seg of segments) {
    const trimmed = seg.trim();
    if (!trimmed) continue;
    // Match `git [global flags...] <subcommand>`
    const tokens = trimmed.match(/(?:[^\s"']+|"[^"]*"|'[^']*')+/g);
    if (!tokens || tokens.length < 2) continue;
    const exe = tokens[0].replace(/^["']|["']$/g, '').toLowerCase();
    if (exe !== 'git' && !exe.endsWith('/git') && !exe.endsWith('\\git') && exe !== 'git.exe') {
      continue;
    }
    // Skip global git flags like -C <dir>, -c <k=v>, --git-dir=...
    let idx = 1;
    while (idx < tokens.length) {
      const tok = tokens[idx];
      if (tok === '-C' || tok === '-c' || tok === '--git-dir' || tok === '--work-tree') {
        idx += 2;
        continue;
      }
      if (tok.startsWith('-')) {
        idx += 1;
        continue;
      }
      const sub = tok.toLowerCase();
      if (MUTATING_GIT_SUBCOMMANDS.has(sub)) {
        return true;
      }
      if (sub === 'branch') {
        // `git branch -d/-D/-m/-M/-c` is mutating; plain `git branch` or `-a`/`-v`/`--list` is read-only
        const rest = tokens.slice(idx + 1).join(' ');
        if (/(?:^|\s)-(?:[dDmMc]|-delete|-move|-copy)\b/.test(rest)) {
          return true;
        }
      }
      break;
    }
  }
  return false;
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
