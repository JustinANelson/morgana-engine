import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { loadEngineSchema, validateAgainstSchema } from '../lib/schema-validate.mjs';
import { checkGame } from '../check.mjs';
import { validateGameEdit } from '../lib/validate-edit.mjs';

const ENGINE_ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..');

test('schema-validate validates real engine schemas and catches invalid enums/types/unknown keys', () => {
  const npcSchema = loadEngineSchema('npcs', ENGINE_ROOT);
  assert.ok(npcSchema, 'npcs.schema.json should exist');
  assert.deepEqual(validateAgainstSchema({ id: 1, name: 'Slime', behavior: 'PASSIVE' }, npcSchema), []);
  const badNpc = validateAgainstSchema({ id: 1, name: 'Slime', behavior: 'HOSTILE', bogusField: 1 }, npcSchema);
  assert.ok(badNpc.some((e) => e.includes('/behavior')));
  assert.ok(badNpc.some((e) => e.includes('/bogusField')));

  const itemSchema = loadEngineSchema('items', ENGINE_ROOT);
  assert.ok(itemSchema, 'items.schema.json should exist');
  assert.deepEqual(validateAgainstSchema({ id: 1, name: 'Sword', type: 'WEAPON' }, itemSchema), []);
  assert.ok(validateAgainstSchema({ id: 1, name: 'Bad', type: 'KEY_ITEM' }, itemSchema).some((e) => e.includes('/type')));

  const spellSchema = loadEngineSchema('spells', ENGINE_ROOT);
  assert.ok(spellSchema, 'spells.schema.json should exist');
  assert.ok(validateAgainstSchema({ id: 1, name: 'Bolt', targetType: 'ENEMY' }, spellSchema).some((e) => e.includes('/targetType')));
  assert.deepEqual(validateAgainstSchema({ id: 1, name: 'Bolt', targetType: 'SINGLE_TARGET' }, spellSchema), []);
});

test('checkGame passes games/blank with full JSON Schema validation and catches bad cross-refs', () => {
  const blankDir = path.join(ENGINE_ROOT, 'games', 'blank');
  const res = checkGame(blankDir);
  assert.equal(res.ok, true, `games/blank check failed: ${res.errors.join('; ')}`);

  const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'morgana-schema-check-'));
  try {
    fs.cpSync(blankDir, tmp, { recursive: true });
    fs.mkdirSync(path.join(tmp, 'data', 'npcs'), { recursive: true });
    const badNpcFile = path.join(tmp, 'data', 'npcs', 'npc_099.json');
    fs.writeFileSync(badNpcFile, JSON.stringify({ id: 99, name: 'Bad', behavior: 'INVALID_BEHAVIOR', schemaVersion: 2 }));
    const badRes = checkGame(tmp);
    assert.equal(badRes.ok, false);
    assert.ok(badRes.errors.some((e) => e.includes('/behavior')));

    const editNotice = validateGameEdit(badNpcFile);
    assert.ok(editNotice && editNotice.includes('schema error'));

    fs.mkdirSync(path.join(tmp, 'data', 'quests'), { recursive: true });
    fs.writeFileSync(path.join(tmp, 'data', 'quests', 'quest_050.json'), JSON.stringify({
      id: 50,
      name: 'Broken Quest',
      objectives: [{ type: 'KILL_NPC', targetId: 9999, requiredCount: 1 }],
      schemaVersion: 2,
    }));
    const qRes = checkGame(tmp);
    assert.ok(qRes.errors.some((e) => e.includes('unknown npcId 9999')));
  } finally {
    fs.rmSync(tmp, { recursive: true, force: true });
  }
});
