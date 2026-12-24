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
import { auditCppSource, findMissingTemplateKeys, isClientUiPath } from './audit.mjs';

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
      ui: {
        townLabel: 'Haven', buttonLabels: { attack: 'HIT' }, menu: { labels: { items: 'Satchel' } },
        commandWheel: { label: 'ORD', badges: ['Calm'], commands: [{ label: 'Wait here', short: 'Wait', command: '/wait' }] },
        desktop: {
          objectives: ['Find the key'], news: [{ title: 'Headline', body: 'Story' }], replies: [{ sender: 'Bo', topic: 'bo_1', label: 'Answer' }],
          threads: [{ id: 't1', title: 'Topic', category: 'TALK', posts: [{ author: 'Bo', text: 'Hello all' }] }],
        },
      },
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
      'Haven', 'HIT', 'Satchel', 'ORD', 'Calm', 'Wait here', 'Wait', 'Find the key', 'Headline', 'Story', 'Answer', 'Topic', 'TALK', 'Hello all',
    ]) {
      assert.equal(tpl.strings[expected], '', `missing key: ${expected}`);
    }
    for (const id of ['/wait', 'bo_1', 't1']) assert.equal(tpl.strings[id], undefined, `not text: ${id}`);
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

test('auditCppSource flags bare visible literals and ignores wrapped/ignored/technical strings', () => {
  const src = `
    // drawScaledDebugText(r, 0, 0, 1.0f, "Commented out");
    drawScaledDebugText(r, 0, 0, 1.0f, "Hardcoded label");
    drawScaledDebugText(r, 0, 0, 1.0f, tr("Localized label"));
    drawScaledDebugText(r, 0, 0, 1.0f, "OK");
    drawScaledDebugText(r, 0, 0, 1.0f, "Ignored literal"); // i18n-ignore
    drawScaledDebugText(r, 0, 0, 1.0f, "HP: " + std::to_string(hp) + " / " + std::to_string(maxHp));
    drawModalHeader(r, winR, "Raw Header", closeR);
    statusBanner = "Connecting soon...";
    zoneBannerName = tr("Town Square");
    addChatLine(tr("System"), "Direct chat", "#ffffff", nowMs);
    pushToast(toasts, ToastEntry{"Loot Drop", tr("Found item"), "GOOD", 0.0f, 4.0f});
    if (kind == "INFO") return;
  `;
  const findings = auditCppSource(src, 'client-cpp/src/app/Sample.cpp');
  const texts = findings.map((f) => f.text);
  assert.deepEqual(texts, [
    'Hardcoded label',
    'Raw Header',
    'Connecting soon...',
    'Direct chat',
    'Loot Drop',
  ]);
  assert.equal(isClientUiPath('client-cpp/src/app/Sample.cpp'), true);
  assert.equal(isClientUiPath('client-cpp/src/editor/MapEditorUi.cpp'), false);
  assert.equal(isClientUiPath('server-app/src/main/kotlin/Foo.kt'), false);
});

test('findMissingTemplateKeys detects unextracted tr/trf/trc keys', () => {
  const src = `
    const char* a = tr("Known");
    const char* b = tr("Brand New");
    const char* c = trf("Hello {who}", {{"who", w}});
    const char* d = trc("verb", "Equip");
  `;
  const tpl = {
    strings: { Known: '' },
    contexts: { verb: {} },
  };
  const missing = findMissingTemplateKeys(src, tpl);
  assert.deepEqual(missing, ['[verb] Equip', 'Brand New', 'Hello {who}']);
});
