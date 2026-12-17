import fs from 'node:fs';
import path from 'node:path';

function listRelativeFiles(rootDir, cur = rootDir, out = []) {
  if (!fs.existsSync(cur)) return out;
  for (const entry of fs.readdirSync(cur, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
    const full = path.join(cur, entry.name);
    if (entry.isDirectory()) listRelativeFiles(rootDir, full, out);
    else if (entry.isFile()) {
      const rel = path.relative(rootDir, full).replace(/\\/g, '/');
      const st = fs.statSync(full);
      out.push({ rel, full, bytes: st.size });
    }
  }
  return out;
}

/**
 * Inspects a `server-data/` directory (JSON stores, SQLite DBs, world state)
 * and optionally diffs it against another snapshot directory.
 */
export function inspectSaveData(dataDir, opts = {}) {
  const absDir = path.resolve(dataDir);
  if (!fs.existsSync(absDir)) {
    throw new Error(`server-data directory not found: ${absDir}`);
  }
  const files = listRelativeFiles(absDir);
  const summary = {
    dataDir: absDir,
    totalFiles: files.length,
    totalBytes: files.reduce((s, f) => s + f.bytes, 0),
    sqliteFiles: files.filter((f) => /\.(db|sqlite|sqlite3)$/i.test(f.rel)).map((f) => ({ file: f.rel, bytes: f.bytes })),
    jsonFiles: files.filter((f) => f.rel.endsWith('.json')).length,
    accounts: files.filter((f) => f.rel.startsWith('accounts/')).length,
    characters: files.filter((f) => f.rel.startsWith('characters/')).length,
    diff: null,
  };

  if (opts.diffDir) {
    const absOther = path.resolve(opts.diffDir);
    const otherFiles = listRelativeFiles(absOther);
    const mapA = new Map(files.map((f) => [f.rel, f]));
    const mapB = new Map(otherFiles.map((f) => [f.rel, f]));
    const added = [];
    const removed = [];
    const changed = [];

    for (const [rel, fB] of mapB.entries()) {
      if (!mapA.has(rel)) added.push(rel);
      else {
        const bufA = fs.readFileSync(mapA.get(rel).full);
        const bufB = fs.readFileSync(fB.full);
        if (Buffer.compare(bufA, bufB) !== 0) changed.push(rel);
      }
    }
    for (const rel of mapA.keys()) {
      if (!mapB.has(rel)) removed.push(rel);
    }
    summary.diff = { otherDir: absOther, added, removed, changed };
  }

  return summary;
}
