import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { normalizePath } from './store.mjs';

const PRIVATE_GAME_PATTERNS = [
  /^games\/trevana-realms(?:\/|$)/i,
  /trevana/i,
  /trevena/i,
  /(?:^|\/)Fragment[^/]*\.kt$/i,
  /^TREVANA_/i,
  /^smoke-test\/trailer/i,
];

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

export function isAgentCoordCommand(cmd) {
  if (!cmd) return false;
  return /\btools[\\/]agent-coord[\\/]cli\.mjs\b/i.test(cmd) || /\bagent-coord\b/i.test(cmd);
}

export function getMainWorktreePath(gitCommonDir) {
  const norm = normalizePath(gitCommonDir);
  if (!norm) return '';
  if (norm.toLowerCase().endsWith('/.git')) {
    return normalizePath(path.dirname(norm));
  }
  return '';
}

function splitShellSegments(cmd) {
  return String(cmd || '').split(/(?:&&|\|\||[;|&])/);
}

function parseGitCommand(segment) {
  const trimmed = segment.trim();
  if (!trimmed) return null;
  const tokens = trimmed.match(/(?:[^\s"']+|"[^"]*"|'[^']*')+/g);
  if (!tokens || tokens.length < 2) return null;
  const exe = tokens[0].replace(/^["']|["']$/g, '').toLowerCase();
  if (exe !== 'git' && !exe.endsWith('/git') && !exe.endsWith('\\git') && exe !== 'git.exe') {
    return null;
  }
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
    return {
      subcommand: tok.toLowerCase(),
      args: tokens.slice(idx + 1).map((t) => t.replace(/^["']|["']$/g, '')),
    };
  }
  return null;
}

export function isWorktreeCreateCommand(cmd) {
  if (!cmd) return false;
  for (const seg of splitShellSegments(cmd)) {
    const trimmed = seg.trim();
    if (!trimmed) continue;
    if (isAgentCoordCommand(trimmed) && /\bworktree\s+create\b/i.test(trimmed)) {
      return true;
    }
    const gitCmd = parseGitCommand(trimmed);
    if (gitCmd && gitCmd.subcommand === 'worktree' && (gitCmd.args[0] || '').toLowerCase() === 'add') {
      return true;
    }
  }
  return false;
}

export function isLeaveMainBranchCommand(cmd) {
  if (!cmd) return false;
  for (const seg of splitShellSegments(cmd)) {
    const gitCmd = parseGitCommand(seg);
    if (!gitCmd) continue;
    const { subcommand, args } = gitCmd;
    if (subcommand === 'switch') {
      for (const arg of args) {
        if (arg === '--') break;
        if (arg === '-c' || arg === '-C' || arg === '--create' || arg === '--force-create' || arg === '-d' || arg === '--detach') {
          return true;
        }
        if (arg.startsWith('-')) continue;
        if (arg !== 'main') return true;
        break;
      }
    } else if (subcommand === 'checkout') {
      for (const arg of args) {
        if (arg === '--') break;
        if (arg === '-b' || arg === '-B' || arg === '--orphan' || arg === '--detach') {
          return true;
        }
        if (arg.startsWith('-')) continue;
        if (arg !== 'main') return true;
        break;
      }
    }
  }
  return false;
}

export function checkOutsideMainAction({ cmd = '', targetWorktree = '', targetBranch = '', mainWorktree = '', selfSession } = {}) {
  if (selfSession?.allowOffMain) {
    return { ask: false, reason: '' };
  }
  const sessionArg = selfSession?.sessionId ? ` --session ${selfSession.sessionId}` : '';
  const approveHint =
    `Ask the user first whether to work outside 'main' (or release a finished peer / stay on 'main' instead). ` +
    `Only after the user approves, run:\n` +
    `  node tools/agent-coord/cli.mjs allow-off-main${sessionArg}`;

  if (cmd && isWorktreeCreateCommand(cmd)) {
    return {
      ask: true,
      reason: `Off-main guard: creating a temporary git worktree works outside 'main'. ${approveHint}`,
    };
  }
  if (cmd && isLeaveMainBranchCommand(cmd)) {
    return {
      ask: true,
      reason: `Off-main guard: switching to or creating a branch off 'main' works outside 'main'. ${approveHint}`,
    };
  }

  const normMain = normalizePath(mainWorktree);
  const normTarget = normalizePath(targetWorktree);
  if (normMain && normTarget && normTarget !== normMain) {
    return {
      ask: true,
      reason: `Off-main guard: editing in linked worktree (${normTarget}) is outside 'main' (${normMain}). ${approveHint}`,
    };
  }
  if (targetBranch && targetBranch !== 'main' && targetBranch !== 'HEAD') {
    return {
      ask: true,
      reason: `Off-main guard: editing on branch '${targetBranch}' is outside 'main'. ${approveHint}`,
    };
  }
  return { ask: false, reason: '' };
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

export function isPrivateGamePath(relPath) {
  if (!relPath) return false;
  const norm = String(relPath).replace(/\\/g, '/').replace(/^\.\//, '');
  return PRIVATE_GAME_PATTERNS.some((re) => re.test(norm));
}

export function checkPrivateGameStaging(repoDir, cmd) {
  if (!cmd) return { blocked: false, matches: [], reason: '' };
  const hasGitAdd = /\bgit(?:\.exe)?\b[^;&|]*\badd\b/i.test(cmd);
  const hasGitCommit = /\bgit(?:\.exe)?\b[^;&|]*\bcommit\b/i.test(cmd);
  if (!hasGitAdd && !hasGitCommit) {
    return { blocked: false, matches: [], reason: '' };
  }

  const candidates = new Set();

  // Check explicit path arguments in `git add ...`
  if (hasGitAdd) {
    const addMatch = String(cmd).match(/\bgit(?:\.exe)?\b[^;&|]*\badd\b([^;&|]*)/i);
    if (addMatch && addMatch[1]) {
      const tokens = addMatch[1].match(/(?:[^\s"']+|"[^"]*"|'[^']*')+/g) || [];
      for (const rawTok of tokens) {
        const tok = rawTok.replace(/^["']|["']$/g, '');
        if (!tok || tok.startsWith('-') || tok === '.' || tok === 'all') continue;
        candidates.add(tok);
      }
    }
  }

  // Check currently staged files in git index
  try {
    const staged = execFileSync('git', ['-C', repoDir, 'diff', '--cached', '--name-only'], {
      encoding: 'utf8',
      stdio: ['ignore', 'pipe', 'pipe'],
    });
    for (const line of staged.split(/\r?\n/)) {
      if (line.trim()) candidates.add(line.trim());
    }
  } catch {
    // Best effort if git fails
  }

  // If `git add -A` or `git add .` or `git commit -a`, also inspect untracked/modified files
  if (/\bgit(?:\.exe)?\b[^;&|]*(?:\badd\s+(?:-A|--all|\.)\b|\bcommit\s+-[a-zA-Z]*a)/i.test(cmd)) {
    try {
      const statusOut = execFileSync('git', ['-C', repoDir, 'status', '--porcelain'], {
        encoding: 'utf8',
        stdio: ['ignore', 'pipe', 'pipe'],
      });
      for (const line of statusOut.split(/\r?\n/)) {
        if (line.length > 3) {
          const filePart = line.slice(3).trim().split(' -> ').pop();
          if (filePart) candidates.add(filePart);
        }
      }
    } catch {
      // Ignore
    }
  }

  const matches = [...candidates].filter((p) => isPrivateGamePath(p));
  if (matches.length > 0) {
    return {
      blocked: true,
      matches,
      reason:
        `Private-game leak guard (Mandate #11): refused to stage/commit private game files: ${matches.join(', ')}. ` +
        `Private games (e.g. games/trevana-realms/, Trevana*, Trevena*, Fragment*) must remain local and gitignored.`,
    };
  }
  return { blocked: false, matches: [], reason: '' };
}
