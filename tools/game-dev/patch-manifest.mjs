import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';

function collectFiles(rootDir, cur = rootDir, out = []) {
  if (!fs.existsSync(cur)) return out;
  for (const entry of fs.readdirSync(cur, { withFileTypes: true }).sort((a, b) => a.name.localeCompare(b.name))) {
    const full = path.join(cur, entry.name);
    if (entry.isDirectory()) collectFiles(rootDir, full, out);
    else if (entry.isFile()) out.push(full);
  }
  return out;
}

/**
 * Computes a SHA-256 + byte-size patch manifest for all files under `targetDir`.
 */
export function buildPatchManifest(targetDir, opts = {}) {
  const absDir = path.resolve(targetDir);
  if (!fs.existsSync(absDir)) throw new Error(`Directory not found: ${absDir}`);
  const files = {};
  let totalBytes = 0;

  for (const full of collectFiles(absDir)) {
    const rel = path.relative(absDir, full).replace(/\\/g, '/');
    const buf = fs.readFileSync(full);
    const sha256 = crypto.createHash('sha256').update(buf).digest('hex');
    files[rel] = { bytes: buf.length, sha256 };
    totalBytes += buf.length;
  }

  const manifest = {
    schemaVersion: 1,
    fileCount: Object.keys(files).length,
    totalBytes,
    files,
  };

  if (opts.outPath) {
    const absOut = path.resolve(opts.outPath);
    fs.mkdirSync(path.dirname(absOut), { recursive: true });
    fs.writeFileSync(absOut, JSON.stringify(manifest, null, 2) + '\n', 'utf8');
  }

  return manifest;
}

/**
 * Diffs a `newManifest` against an `oldManifest`, returning added, changed, removed, and downloadBytes.
 */
export function diffPatchManifests(oldManifest, newManifest) {
  const oldFiles = oldManifest?.files || {};
  const newFiles = newManifest?.files || {};
  const added = [];
  const changed = [];
  const removed = [];
  let downloadBytes = 0;

  for (const [rel, meta] of Object.entries(newFiles)) {
    if (!oldFiles[rel]) {
      added.push(rel);
      downloadBytes += meta.bytes;
    } else if (oldFiles[rel].sha256 !== meta.sha256) {
      changed.push(rel);
      downloadBytes += meta.bytes;
    }
  }
  for (const rel of Object.keys(oldFiles)) {
    if (!newFiles[rel]) removed.push(rel);
  }

  return { added, changed, removed, downloadBytes };
}
