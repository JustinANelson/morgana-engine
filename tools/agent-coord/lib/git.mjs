import { execFileSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { isEngineCommitPath, normalizePath } from './store.mjs';

function runGit(cwd, args) {
  return execFileSync('git', ['-C', cwd, ...args], {
    encoding: 'utf8',
    stdio: ['ignore', 'pipe', 'pipe'],
  });
}

export function isWorktreeDirty(worktreePath) {
  try {
    const out = runGit(worktreePath, ['status', '--porcelain']);
    return out.trim().length > 0;
  } catch {
    return false;
  }
}

export function listWorktrees(repoDir) {
  const out = runGit(repoDir, ['worktree', 'list', '--porcelain']);
  const blocks = out.trim().split(/\r?\n\r?\n/).filter(Boolean);
  return blocks.map((block) => {
    const entry = { path: '', head: '', branch: '', bare: false, detached: false };
    for (const line of block.split(/\r?\n/)) {
      if (line.startsWith('worktree ')) {
        entry.path = normalizePath(line.slice('worktree '.length).trim());
      } else if (line.startsWith('HEAD ')) {
        entry.head = line.slice('HEAD '.length).trim();
      } else if (line.startsWith('branch ')) {
        const ref = line.slice('branch '.length).trim();
        entry.branch = ref.replace(/^refs\/heads\//, '');
      } else if (line === 'bare') {
        entry.bare = true;
      } else if (line === 'detached') {
        entry.detached = true;
      }
    }
    return entry;
  });
}

function branchExists(repoDir, branchName) {
  try {
    runGit(repoDir, ['show-ref', '--verify', '--quiet', `refs/heads/${branchName}`]);
    return true;
  } catch {
    return false;
  }
}

export function createWorktree(repoDir, slug, fromRef = '') {
  if (!slug || !/^[a-z0-9][a-z0-9-_]*$/i.test(slug)) {
    throw new Error(`Invalid worktree slug '${slug}'. Use lowercase letters, digits, '-' or '_'.`);
  }

  const worktrees = listWorktrees(repoDir);
  if (worktrees.length === 0) {
    throw new Error(`No git worktrees found from ${repoDir}`);
  }
  const mainRoot = worktrees[0].path;
  const targetPath = normalizePath(
    path.join(path.dirname(mainRoot), `${path.basename(mainRoot)}-${slug}`)
  );
  const branchName = `agent/${slug}`;

  const existingAtPath = worktrees.find((w) => w.path === targetPath);
  if (existingAtPath || fs.existsSync(targetPath)) {
    throw new Error(`Target worktree path already exists: ${targetPath}`);
  }

  if (branchExists(mainRoot, branchName)) {
    runGit(mainRoot, ['worktree', 'add', targetPath, branchName]);
  } else {
    const args = ['worktree', 'add', '-b', branchName, targetPath];
    if (fromRef) args.push(fromRef);
    runGit(mainRoot, args);
  }

  return {
    path: targetPath,
    branch: branchName,
    mainRoot,
  };
}

export function removeWorktree(repoDir, worktreePath) {
  runGit(repoDir, ['worktree', 'remove', worktreePath]);
}

export function mergeWorktreeBranch(mainRoot, branchName) {
  if (isWorktreeDirty(mainRoot)) {
    throw new Error(`Main worktree (${mainRoot}) has uncommitted changes; cannot merge.`);
  }
  const currentBranch = runGit(mainRoot, ['rev-parse', '--abbrev-ref', 'HEAD']).trim();
  if (currentBranch !== 'main') {
    throw new Error(`Main worktree (${mainRoot}) is on '${currentBranch}', expected 'main'.`);
  }
  runGit(mainRoot, ['merge', '--no-ff', branchName, '-m', `Merge branch '${branchName}' into main`]);
  return { merged: true, branch: branchName };
}

export function getDiffStat(worktreePath, maxLines = 15) {
  try {
    const out = runGit(worktreePath, ['diff', '--stat', 'HEAD']).trim();
    if (!out) return '';
    const lines = out.split(/\r?\n/);
    if (lines.length <= maxLines) return out;
    return [...lines.slice(0, maxLines), `... (${lines.length - maxLines} more lines)`].join('\n');
  } catch {
    return '';
  }
}

export function getDirtyEngineFiles(worktreePath) {
  try {
    const out = runGit(worktreePath, ['status', '--porcelain']);
    const files = [];
    for (const line of out.split(/\r?\n/)) {
      if (line.length <= 3) continue;
      let filePart = line.slice(3).trim();
      if (filePart.includes(' -> ')) {
        filePart = filePart.split(' -> ').pop().trim();
      }
      filePart = filePart.replace(/^"|"$/g, '');
      if (isEngineCommitPath(filePart)) {
        files.push(filePart);
      }
    }
    return files;
  } catch {
    return [];
  }
}
