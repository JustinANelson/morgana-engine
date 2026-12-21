import { test } from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {
  extractCppStringsFromSource,
  extractGameStrings,
  extractPlaceholders,
  mergeCatalog,
  checkCatalog,
} from './extract.mjs';

test('extractPlaceholders finds named placeholders and ignores escaped braces', () => {
  assert.deepEqual(extractPlaceholders('Hello {name}, {count} items!'), ['count', 'name']);
  assert.deepEqual(extractPlaceholders('{{literal}} {a} {a}'), ['a']);
  assert.deepEqual(extractPlaceholders('No placeholders'), []);
});

test('extractCppStringsFromSource parses tr, trf, trc, trn, N_, escapes, concat, and skips comments', () => {
  const src = `
    // tr("Ignored line comment")
    /* tr("Ignored block comment") */
    const char* s1 = tr("Inventory");
    std::string s2 = trf("Hello, {name}!", {{"name", n}});
    const char* s3 = N_("Line 1\\n\\"quoted\\"");
    std::string s4 = trc("verb", "Open");
    std::string s5 = trn("{n} item", "{n} items", count);
    std::string s6 = tr("Joined " "string");
    const char* fake = my_tr("Nope");
    std::string inStr = "tr(\\"not a call\\")";
  `;
  const acc = extractCppStringsFromSource(src);
  assert.equal(acc.strings.get('Inventory'), '');
  assert.equal(acc.strings.get('Hello, {name}!'), '');
  assert.equal(acc.strings.get('Line 1\n"quoted"'), '');
  assert.deepEqual(acc.strings.get('{n} item'), ['', '']);
  assert.equal(acc.strings.get('Joined string'), '');
  assert.equal(acc.strings.has('Ignored line comment'), false);
  assert.equal(acc.strings.has('Ignored block comment'), false);
  assert.equal(acc.strings.has('Nope'), false);
  assert.equal(acc.strings.has('not a call'), false);
  assert.equal(acc.contexts.get('verb').get('Open'), '');
});

test('extractGameStrings pulls metadata, content, maps, and events from temp dir', () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-i18n-'));
  try {
    fs.mkdirSync(path.join(dir, 'data', 'items'), { recursive: true });
    fs.mkdirSync(path.join(dir, 'data', 'quests'), { recursive: true });
    fs.mkdirSync(path.join(dir, 'data', 'events'), { recursive: true });
    fs.mkdirSync(path.join(dir, 'data', 'maps'), { recursive: true });

    fs.writeFileSync(path.join(dir, 'game.json'), JSON.stringify({
      name: 'Sample Quest',
      attributes: [{ name: 'Strength', shortName: 'STR' }],
      hud: { buttons: [{ label: 'Bag', tooltip: 'Open bag' }] },
    }));
    fs.writeFileSync(path.join(dir, 'data', 'items', '1.json'), JSON.stringify({
      name: 'Iron Sword',
      description: 'Sturdy blade',
    }));
    fs.writeFileSync(path.join(dir, 'data', 'quests', '1.json'), JSON.stringify({
      name: 'First Steps',
      summary: 'Visit the elder',
      objectives: [{ description: 'Talk to Elder' }],
    }));
    fs.writeFileSync(path.join(dir, 'data', 'maps', '1.json'), JSON.stringify({ name: 'Town Square' }));
    fs.writeFileSync(path.join(dir, 'data', 'events', '1.json'), JSON.stringify({
      commands: [{ speakerName: 'Elder', text: 'Welcome!', choices: [{ label: 'Thanks' }] }],
    }));

    const tpl = extractGameStrings(dir);
    for (const expected of [
      'Sample Quest', 'Strength', 'STR', 'Bag', 'Open bag',
      'Iron Sword', 'Sturdy blade', 'First Steps', 'Visit the elder',
      'Talk to Elder', 'Town Square', 'Elder', 'Welcome!', 'Thanks',
    ]) {
      assert.equal(tpl.strings[expected], '', `missing key: ${expected}`);
    }
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
});

test('mergeCatalog preserves existing translations and adds new keys', () => {
  const tpl = {
    language: '',
    name: '',
    strings: { Play: '', Settings: '' },
    contexts: { verb: { Open: '', Close: '' } },
  };
  const existing = {
    language: 'fr',
    name: 'Français',
    strings: { Play: 'Jouer' },
    contexts: { verb: { Open: 'Ouvrir' } },
  };
  const merged = mergeCatalog(tpl, existing);
  assert.equal(merged.language, 'fr');
  assert.equal(merged.strings.Play, 'Jouer');
  assert.equal(merged.strings.Settings, '');
  assert.equal(merged.contexts.verb.Open, 'Ouvrir');
  assert.equal(merged.contexts.verb.Close, '');
});

test('checkCatalog catches missing language, invalid types, and placeholder mismatches', () => {
  const tpl = {
    strings: {
      'Hello {name}': '',
      '{n} coin': ['', ''],
      Play: '',
    },
  };
  const good = {
    language: 'es',
    strings: {
      'Hello {name}': 'Hola {name}',
      '{n} coin': ['{n} moneda', '{n} monedas'],
      Play: 'Jugar',
    },
  };
  const ok = checkCatalog(good, tpl, 'es.json');
  assert.equal(ok.errors.length, 0);
  assert.equal(ok.translated, 3);
  assert.equal(ok.total, 3);

  const bad = {
    language: '',
    strings: {
      'Hello {name}': 'Hola {nombre}',
      '{n} coin': ['1 moneda', '{n} monedas'],
      Play: 42,
    },
  };
  const fail = checkCatalog(bad, tpl, 'bad.json');
  assert.ok(fail.errors.length >= 4, JSON.stringify(fail.errors));
});
