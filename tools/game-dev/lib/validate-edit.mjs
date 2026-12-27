import fs from 'node:fs';
import path from 'node:path';
import { LUA_CAPABILITY_MAP, extractLuaInfo, findGameRoot } from './game-data.mjs';
import { loadEngineSchema, validateAgainstSchema } from './schema-validate.mjs';

/**
 * Fast (<20ms) single-file validator for PostToolUse hooks when editing inside a Morgana game folder.
 * Returns a concise reminder/error string, or null if targetPath is not a game file or has no issues.
 */
export function validateGameEdit(targetPath) {
  if (!targetPath) return null;
  const resolved = path.resolve(targetPath);
  const gameDir = findGameRoot(path.dirname(resolved));
  if (!gameDir) return null;

  const rel = path.relative(gameDir, resolved).replace(/\\/g, '/');
  const notices = [];

  if (rel === 'game.json') {
    try {
      const doc = JSON.parse(fs.readFileSync(resolved, 'utf8'));
      const schema = loadEngineSchema('game');
      const schemaErrors = schema ? validateAgainstSchema(doc, schema) : [];
      if (schemaErrors.length > 0) {
        notices.push(`[game-guard] game.json schema error(s): ${schemaErrors.slice(0, 3).join('; ')} (Note: structural changes require a server restart.)`);
      } else {
        notices.push('[game-guard] Validated game.json syntax and schema. Note: structural changes require a server restart (not hot-reloaded).');
      }
    } catch (err) {
      notices.push(`[game-guard] INVALID JSON in game.json: ${err.message}`);
    }
    return notices.join('\n');
  }

  if (rel.startsWith('data/') && rel.endsWith('.json')) {
    try {
      const doc = JSON.parse(fs.readFileSync(resolved, 'utf8'));
      const m = path.basename(resolved).match(/^[a-z_]+_(\d+)\.json$/);
      if (m && Number(doc?.id) !== Number(m[1])) {
        notices.push(`[game-guard] ${rel}: doc.id (${doc?.id}) does not match filename id (${Number(m[1])}).`);
      }
      const col = rel.split('/')[1];
      const schema = col ? loadEngineSchema(col) : null;
      if (schema) {
        const schemaErrors = validateAgainstSchema(doc, schema);
        if (schemaErrors.length > 0) {
          notices.push(`[game-guard] ${rel} schema error(s): ${schemaErrors.slice(0, 3).join('; ')}`);
        }
      }
    } catch (err) {
      notices.push(`[game-guard] INVALID JSON in ${rel}: ${err.message}`);
    }

    const reloadStatusPath = path.join(gameDir, '.reload-status.json');
    if (fs.existsSync(reloadStatusPath)) {
      try {
        const stat = fs.statSync(reloadStatusPath);
        if (Date.now() - stat.mtimeMs <= 10_000) {
          const reloadStatus = JSON.parse(fs.readFileSync(reloadStatusPath, 'utf8'));
          if (Array.isArray(reloadStatus.rejected) && reloadStatus.rejected.length > 0) {
            const first = reloadStatus.rejected.slice(0, 3).map((r) => `${r.file || r.path}: ${JSON.stringify(r.errors || r)}`).join('; ');
            notices.push(`[game-guard] Server .reload-status.json reported rejected files: ${first}`);
          }
        }
      } catch {
        // Ignore unreadable reload status
      }
    }

    return notices.length > 0 ? notices.join('\n') : null;
  }

  if (rel.startsWith('scripts/') && rel.endsWith('.lua')) {
    try {
      const gj = JSON.parse(fs.readFileSync(path.join(gameDir, 'game.json'), 'utf8'));
      if (Array.isArray(gj.capabilities)) {
        const caps = new Set(gj.capabilities);
        const content = fs.readFileSync(resolved, 'utf8');
        const lua = extractLuaInfo([{ file: rel, content }]);
        const missing = [];
        for (const fn of lua.worldCalls) {
          const req = LUA_CAPABILITY_MAP[fn];
          if (req && !caps.has(req)) {
            missing.push(`world.${fn}() -> "${req}"`);
          }
        }
        if (missing.length > 0) {
          notices.push(`[game-guard] ${rel} uses capabilities missing from game.json: ${missing.join(', ')}`);
        }
      }
    } catch {
      // Ignore
    }
    return notices.length > 0 ? notices.join('\n') : null;
  }

  return null;
}
