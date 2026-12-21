import fs from 'node:fs';
import path from 'node:path';
import { isPrivateGamePath, toRelativeRepoPath } from './store.mjs';
import { auditCppSource, findMissingTemplateKeys, isClientUiPath } from '../../i18n/audit.mjs';

const MAX_LISTED = 5;

export function checkClientLocalization(repoRoot, targetPath) {
  if (!repoRoot || !targetPath) return null;

  const relPath = toRelativeRepoPath(repoRoot, targetPath);
  if (!relPath || relPath === '.') return null;
  if (isPrivateGamePath(relPath)) return null;
  if (!isClientUiPath(relPath)) return null;

  if (!fs.existsSync(targetPath)) return null;
  let rawText;
  try {
    const stat = fs.statSync(targetPath);
    if (!stat.isFile()) return null;
    rawText = fs.readFileSync(targetPath, 'utf8');
  } catch {
    return null;
  }

  const findings = auditCppSource(rawText, relPath);

  let missingKeys = [];
  const tplPath = path.join(repoRoot, 'client-cpp', 'assets', 'lang', 'template.json');
  if (fs.existsSync(tplPath)) {
    try {
      const tpl = JSON.parse(fs.readFileSync(tplPath, 'utf8'));
      missingKeys = findMissingTemplateKeys(rawText, tpl);
    } catch {
      // Ignore malformed template while user is mid-edit.
    }
  }

  if (findings.length === 0 && missingKeys.length === 0) return null;

  const parts = [];
  if (findings.length > 0) {
    const sample = findings
      .slice(0, MAX_LISTED)
      .map((f) => `line ${f.line} [${f.sink}] "${f.text}"`)
      .join('; ');
    const more = findings.length > MAX_LISTED ? ` (+${findings.length - MAX_LISTED} more)` : '';
    parts.push(
      `found ${findings.length} bare visible literal(s) in '${relPath}': ${sample}${more}. ` +
      `Wrap player-facing text in tr()/trf()/trn()/trc() (or append // i18n-ignore if intentionally untranslated).`
    );
  }
  if (missingKeys.length > 0) {
    const sample = missingKeys.slice(0, MAX_LISTED).map((k) => `"${k}"`).join(', ');
    const more = missingKeys.length > MAX_LISTED ? ` (+${missingKeys.length - MAX_LISTED} more)` : '';
    parts.push(
      `${missingKeys.length} key(s) in '${relPath}' are not yet in client-cpp/assets/lang/template.json: ${sample}${more}. ` +
      `Run 'node tools/i18n/extract.mjs' and '--merge' into es.json/fr.json.`
    );
  }

  return `[i18n-guard] ${parts.join(' ')} Verify visually with '--lang qps' or 'node tools/i18n/extract.mjs --audit'.`;
}
