import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';

import { extractEngineLuaApi, generateLuaTypes, lintLuaScript } from '../lua-tools.mjs';
import { compileDialoguePath, parseDialogue } from '../dlg-compile.mjs';

function makeTempDir(prefix) {
  return fs.mkdtempSync(path.join(os.tmpdir(), prefix));
}


test('lua-tools: extracts engine Lua API, generates LuaLS stubs, and lints scripts', () => {
  const api = extractEngineLuaApi();
  assert.equal(api.source, 'engine-sources');
  assert.ok(api.registerHooks.includes('command'));
  assert.ok(api.registerHooks.includes('tick'));
  assert.ok(api.registerHooks.includes('npc_talk'));
  assert.ok(api.worldMembers.includes('get_player'));
  assert.ok(api.worldMembers.includes('broadcast'));
  assert.ok(api.worldMembers.includes('water_soil'));

  const tmp = makeTempDir('morgana-lua-');
  try {
    const gen = generateLuaTypes(tmp, { write: true, api });
    assert.ok(fs.existsSync(gen.typesPath));
    assert.ok(fs.existsSync(gen.luarcPath));
    const meta = fs.readFileSync(gen.typesPath, 'utf8');
    assert.match(meta, /---@meta/);
    assert.match(meta, /---@class MorganaWorld/);
    assert.match(meta, /---@field water_soil fun/);

    const badScript = `
      -- comment with os.execute("ignored") and world.nope()
      local s = "require('ignored')"
      os.execute("rm -rf /")
      local r = math.random(1, 10)
      world.nope()
      register.fake_hook(function() end)
    `;
    const lint = lintLuaScript('bad.lua', badScript, api);
    assert.equal(lint.errors.length, 2);
    assert.ok(lint.errors.some((e) => e.includes('"os"')));
    assert.ok(lint.errors.some((e) => e.includes('math.random')));
    assert.equal(lint.warnings.length, 2);
    assert.ok(lint.warnings.some((w) => w.includes('world.nope')));
    assert.ok(lint.warnings.some((w) => w.includes('register.fake_hook')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});




test('dlg-compile: compiles branching dialogue to EventDefinition, detects cycles, respects no-overwrite', () => {
  const dlg = `
@id 12
@name Welcome Maud
@speaker Elder Maud
@trigger ACTION_INTERACT

== start ==
? quest 1 READY_TO_COMPLETE
  Good work on the turnips!
  !complete_quest 1
  !give_item 2 50
  !stop
:else
  Need any help around the valley?
  * Yes -> offer_quest
  * Just saying hello
    !message Maud smiles warmly.
:end

== offer_quest ==
Could you water the parsnips?
* Sure
  !start_quest 1
* Later
`;

  const ev = parseDialogue(dlg, 'maud.dlg');
  assert.equal(ev.id, 12);
  assert.equal(ev.name, 'Welcome Maud');
  assert.equal(ev.schemaVersion, 2);
  assert.equal(ev.pages.length, 1);
  const rootIf = ev.pages[0].commands[0];
  assert.equal(rootIf._type, 'if');
  assert.equal(rootIf.condition.type, 'QUEST');
  assert.equal(rootIf.then.length, 4);
  assert.equal(rootIf.then[1]._type, 'complete_quest');
  assert.equal(rootIf.then[3]._type, 'stop');
  const ask = rootIf.otherwise[0];
  assert.equal(ask._type, 'dialogue');
  assert.equal(ask.choices.length, 2);
  assert.equal(ask.choices[0].commands[0]._type, 'dialogue');
  assert.equal(ask.choices[0].commands[0].choices[0].commands[0]._type, 'start_quest');
  assert.equal(ask.choices[1].commands[0]._type, 'message');

  // Cycle detection
  assert.throws(() => parseDialogue(`
@id 1
== a ==
-> b
== b ==
-> a
`, 'cycle.dlg'), /cycle detected/i);

  // File compile no-overwrite check
  const tmp = makeTempDir('morgana-dlg-');
  try {
    const srcFile = path.join(tmp, 'maud.dlg');
    const outDir = path.join(tmp, 'events');
    fs.writeFileSync(srcFile, dlg, 'utf8');
    const first = compileDialoguePath(srcFile, outDir);
  assert.equal(first.compiled.length, 1);
    assert.equal(first.skipped.length, 0);
    const outFile = path.join(outDir, 'event_012.json');
    fs.writeFileSync(outFile, '{"custom":true}', 'utf8');
    const second = compileDialoguePath(srcFile, outDir);
    assert.equal(second.compiled.length, 0);
    assert.equal(second.skipped.length, 1);
    assert.equal(fs.readFileSync(outFile, 'utf8'), '{"custom":true}');
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});

test('dlg-compile & balance-sim: new actions round-trip and integer formula truncates', async () => {
  const { decompileDialogue } = await import('../dlg-compile.mjs');
  const { evalIntegerFormula } = await import('../balance-sim.mjs');

  const src = `@id 33
@name Bard
== start ==
!play_music tavern_theme 800
!play_sound lute
!wait 15
!open_crafting ANVIL
!run_common_event 2
!teach_spell 4
!move_npc 1 RIGHT 2
!show_picture icon:1 40
!text_input hero_nick Enter a nickname:
`;
  const ev = parseDialogue(src, 'bard.dlg');
  const dec = decompileDialogue(ev);
  assert.match(dec, /!play_music tavern_theme 800/);
  assert.match(dec, /!play_sound lute/);
  assert.match(dec, /!open_crafting ANVIL/);
  assert.match(dec, /!text_input hero_nick Enter a nickname:/);

  assert.equal(evalIntegerFormula('10 / 3'), 3);
  assert.equal(evalIntegerFormula('clamp(15, 0, 10)'), 10);
  assert.equal(evalIntegerFormula('mulDiv(7, 5, 2)'), 17);
  assert.equal(evalIntegerFormula('isqrt(26)'), 5);
  assert.equal(evalIntegerFormula('base = 10 + str * 2; crit ? base * 3 / 2 : base', { str: 5, crit: 1 }), 30);
  assert.throws(() => evalIntegerFormula('process.exit(1)'));
});
