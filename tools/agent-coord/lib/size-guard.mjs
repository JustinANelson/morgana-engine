import fs from 'node:fs';
import path from 'node:path';
import { isPrivateGamePath, toRelativeRepoPath } from './store.mjs';

export function measureSourceText(rawText) {
  const normalized = String(rawText ?? '').replace(/\r\n/g, '\n').replace(/\r/g, '\n');
  const bytes = Buffer.byteLength(normalized, 'utf8');
  let lines = 0;
  if (normalized.length > 0) {
    let newlines = 0;
    for (let i = 0; i < normalized.length; i++) {
      if (normalized.charCodeAt(i) === 10) newlines++;
    }
    lines = newlines + (normalized.endsWith('\n') ? 0 : 1);
  }
  return { lines, bytes };
}

export function checkSourceFileSize(repoRoot, targetPath) {
  if (!repoRoot || !targetPath) return null;
  const configPath = path.join(repoRoot, 'config', 'source-size-limits.json');
  if (!fs.existsSync(configPath)) return null;

  let config;
  try {
    config = JSON.parse(fs.readFileSync(configPath, 'utf8'));
  } catch {
    return null;
  }

  const relPath = toRelativeRepoPath(repoRoot, targetPath);
  if (!relPath || relPath === '.') return null;

  const ignoredPrefixes = Array.isArray(config.ignoredPrefixes) ? config.ignoredPrefixes : [];
  if (ignoredPrefixes.some((p) => relPath.startsWith(p))) return null;
  if (isPrivateGamePath(relPath)) return null;

  const extensions = new Set(Array.isArray(config.extensions) ? config.extensions : []);
  if (!extensions.has(path.extname(relPath))) return null;

  if (!fs.existsSync(targetPath)) return null;
  let stat;
  try {
    stat = fs.statSync(targetPath);
  } catch {
    return null;
  }
  if (!stat.isFile()) return null;

  let rawText;
  try {
    rawText = fs.readFileSync(targetPath, 'utf8');
  } catch {
    return null;
  }

  const metrics = measureSourceText(rawText);
  const baselineEntry = config.baseline && Object.prototype.hasOwnProperty.call(config.baseline, relPath)
    ? config.baseline[relPath]
    : null;
  const maxLines = baselineEntry ? Number(baselineEntry.maxLines) : Number(config.maxLines);
  const maxBytes = baselineEntry ? Number(baselineEntry.maxBytes) : Number(config.maxBytes);

  if (metrics.lines > maxLines || metrics.bytes > maxBytes) {
    const label = baselineEntry ? 'frozen baseline' : 'limit';
    return (
      `[source-size-guard] '${relPath}' is ${metrics.lines} lines / ${metrics.bytes} bytes, ` +
      `exceeding the ${label} (${maxLines} lines / ${maxBytes} bytes). ` +
      `\\.\\gradlew.bat check (SourceFileSizeTest) will fail — split or extract focused modules instead of growing this file.`
    );
  }

  return null;
}
