import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import { fileURLToPath } from 'node:url';
import { generateWikiIndex, listConcepts, parseConcept } from '../okf.mjs';
import { extractLinkTargets, lintWiki, pagesAffectedBy } from '../wiki-tool.mjs';

const REPO_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');

function withTempRepo(fn) {
  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-wiki-test-'));
  try {
    fs.mkdirSync(path.join(tmp, 'wiki'), { recursive: true });
    fn(tmp, path.join(tmp, 'wiki'));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
}

function write(filePath, content) {
  fs.mkdirSync(path.dirname(filePath), { recursive: true });
  fs.writeFileSync(filePath, content, 'utf8');
}

function validPage(title, body = 'See [overview](/overview.md).', extra = '') {
  return `---\ntype: Concept\ntitle: "${title}"\ndescription: "Short description."\ntags: [test]\ngenerated: { by: test, at: 2027-01-01T12:00:00Z }\n${extra}---\n\n${body}\n`;
}

test('well-formed temporary wiki produces zero errors', () => {
  withTempRepo((root, wiki) => {
    write(path.join(root, 'docs', 'WIKI_GUIDE.md'), '# Guide\n');
    write(path.join(root, 'src', 'a.cpp'), 'struct Alpha {};\n');
    write(path.join(wiki, 'overview.md'), validPage('Overview', 'Covers [alpha](/alpha.md).', 'type: Overview\n').replace('type: Concept\n', ''));
    write(path.join(wiki, 'alpha.md'), validPage('Alpha', 'See [overview](/overview.md).', 'code: ["src/a.cpp"]\nsymbols: ["Alpha"]\n'));
    write(path.join(wiki, 'log.md'), '# Log\n\n## 2027-01-02\n\n* Added alpha.\n');
    write(path.join(wiki, 'index.md'), generateWikiIndex(listConcepts(wiki)));
    const issues = lintWiki(wiki, root, '2027-01-02');
    const errors = issues.filter((i) => i.severity === 'ERROR');
    assert.deepEqual(errors, []);
  });
});

test('missing frontmatter, broken links, timestamps, status, and symbol drift are caught', () => {
  withTempRepo((root, wiki) => {
    write(path.join(root, 'src', 'a.cpp'), 'struct Real {};\n');
    write(path.join(wiki, 'nofm.md'), '# No frontmatter\n');
    write(path.join(wiki, 'bad.md'), `---\ntype: Concept\ntitle: "Bad"\ndescription: "Desc."\nstatus: bogus\ngenerated: { by: test, at: 2027-01-01 }\ncode: ["src/a.cpp", "src/missing.cpp"]\nsymbols: ["Gone"]\n---\n\n[broken](nope.md) and \`[ignored](code.md)\`.\n`);
    write(path.join(wiki, 'log.md'), '# Log\n\n## 2026-01-01\n\n## 2027-01-01\n');
    const issues = lintWiki(wiki, root, '2027-01-02').map((i) => i.toString());
    assert.ok(issues.some((s) => s.includes('missing YAML frontmatter')));
    assert.ok(issues.some((s) => s.includes('bogus')));
    assert.ok(issues.some((s) => s.includes('ISO 8601 with an explicit offset')));
    assert.ok(issues.some((s) => s.includes('src/missing.cpp')));
    assert.ok(issues.some((s) => s.includes("symbol 'Gone'")));
    assert.ok(issues.some((s) => s.includes("broken link 'nope.md'")));
    assert.ok(!issues.some((s) => s.includes('code.md')));
    assert.ok(issues.some((s) => s.includes('newest first')));
  });
});

test('extractLinkTargets ignores fenced and inline code', () => {
  const md = 'Real [a](a.md) `fake [b](b.md)`\n```\n[c](c.md)\n```\nReal [d](d.md)';
  assert.deepEqual(extractLinkTargets(md), ['a.md', 'd.md']);
});

test('pagesAffectedBy maps changed files to covering pages', () => {
  const c = parseConcept('/w/x.md', 'x.md', validPage('X', '', 'code: ["engine-server/admin", "src/foo.cpp"]\n'));
  const hits = pagesAffectedBy([c], ['engine-server/admin/app.js', 'other.txt']);
  assert.equal(hits.length, 1);
  assert.deepEqual(hits[0].hits, ['engine-server/admin/app.js']);
});

test('live repository wiki passes zero-JVM lint with zero errors and exact index match', () => {
  const issues = lintWiki(path.join(REPO_ROOT, 'wiki'), REPO_ROOT);
  const errors = issues.filter((i) => i.severity === 'ERROR').map((i) => i.toString());
  assert.deepEqual(errors, []);
});
