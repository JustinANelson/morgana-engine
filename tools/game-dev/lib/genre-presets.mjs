// Genre preset customizers applied to freshly scaffolded games in create.mjs.
// Every preset must stay 100% compliant with docs/schemas/*.schema.json and checkGame().
import fs from 'node:fs';
import path from 'node:path';

function readJson(p) {
  return JSON.parse(fs.readFileSync(p, 'utf8'));
}

function writeJson(p, obj) {
  fs.mkdirSync(path.dirname(p), { recursive: true });
  fs.writeFileSync(p, JSON.stringify(obj, null, 2) + '\n', 'utf8');
}

function writeCollectionDoc(gameDir, col, prefix, id, doc) {
  const file = `${prefix}_${String(id).padStart(3, '0')}.json`;
  writeJson(path.join(gameDir, 'data', col, file), { id, ...doc, schemaVersion: 2 });
}

export function applyRpgPreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = readJson(gjPath);
  gj.tags = ['rpg', 'fantasy', 'adventure'];
  gj.combat = { ...(gj.combat || {}), module: 'realtime' };
  writeJson(gjPath, gj);

  writeCollectionDoc(gameDir, 'items', 'item', 2, {
    name: 'Iron Sword', description: 'A sturdy blade for young adventurers.',
    type: 'WEAPON', iconId: 1, price: 60, levelReq: 1, attackDamage: 8, weaponStyle: 'MELEE',
  });
  writeCollectionDoc(gameDir, 'items', 'item', 3, {
    name: 'Health Potion', description: 'Restores 35 health.',
    type: 'CONSUMABLE', iconId: 1, stackable: true, maxStack: 20, price: 25, levelReq: 1, restore: { hp: 35 },
  });
  writeCollectionDoc(gameDir, 'npcs', 'npc', 2, {
    name: 'Goblin Scout', spriteId: 1, behavior: 'ATTACK_ON_SIGHT', level: 2,
    vitals: { hp: 35 }, attackDamage: 5, xpReward: 30,
    drops: [{ itemId: 1, minAmount: 2, maxAmount: 6, chanceBasisPoints: 8000 }],
  });

  const classPath = path.join(gameDir, 'data', 'classes', 'class_001.json');
  if (fs.existsSync(classPath)) {
    const cls = readJson(classPath);
    cls.name = 'Warrior';
    cls.description = 'A balanced melee fighter with iron blade and healing potion.';
    cls.startingItems = [{ itemId: 2, amount: 1 }, { itemId: 3, amount: 3 }];
    cls.autoEquipStartingItems = true;
    writeJson(classPath, cls);
  }
}

export function applyMmorpgPreset(gameDir) {
  applyRpgPreset(gameDir);
  const gjPath = path.join(gameDir, 'game.json');
  const gj = readJson(gjPath);
  gj.tags = ['mmorpg', 'open-world', 'rpg'];
  gj.inventorySlots = 40;
  gj.clock = {
    dayLengthTicks: 18000, daysPerSeason: 30,
    seasons: ['Spring', 'Summer', 'Autumn', 'Winter'],
    startTimePermille: 350, dayNight: true,
  };
  writeJson(gjPath, gj);

  writeCollectionDoc(gameDir, 'shops', 'shop', 1, {
    name: 'Village Supply', buyRatePercent: 100, sellRatePercent: 50, currencyItemId: 1,
    entries: [{ itemId: 2, amount: 1, currencyItemId: 1, priceOverride: 0 }, { itemId: 3, amount: 1, currencyItemId: 1, priceOverride: 0 }],
  });
  writeCollectionDoc(gameDir, 'resources', 'resource', 1, {
    name: 'Oak Tree', category: 'TREE', intactSpriteId: 1, depletedSpriteId: 2,
    requiredTool: 'HATCHET', rewardItemId: 1, minYield: 1, maxYield: 2, maxHealth: 3, respawnTicks: 200, xpReward: 15,
  });
}

export function applyRoguelikePreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = readJson(gjPath);
  gj.tags = ['roguelike', 'dungeon', 'co-op'];
  gj.combat = { ...(gj.combat || {}), module: 'action' };
  gj.loot = {
    rarities: [
      { id: 'common', name: 'Common', color: '#e5e7eb', weight: 70, affixesMin: 0, affixesMax: 0, statPercent: 0, priceMultiplierPercent: 100, unlabeled: true },
      { id: 'rare', name: 'Rare', color: '#60a5fa', weight: 25, affixesMin: 1, affixesMax: 1, statPercent: 20, priceMultiplierPercent: 180 },
      { id: 'epic', name: 'Epic', color: '#c084fc', weight: 5, affixesMin: 2, affixesMax: 2, statPercent: 45, priceMultiplierPercent: 300 },
    ],
    affixes: [],
  };
  writeJson(gjPath, gj);

  writeCollectionDoc(gameDir, 'action_skills', 'action_skill', 1, {
    name: 'Quick Slash', shortName: 'Slash', iconId: 1, levelReq: 1,
    startupTicks: 2, activeTicks: 2, recoveryTicks: 5, cooldownTicks: 6, aimLock: true,
    hitboxes: [{ fromTick: 2, toTick: 4, shape: 'ARC', radiusPixels: 48, arcDegrees: 110, hit: { damageKind: 'MELEE', damagePercent: 100 } }],
  });
  writeCollectionDoc(gameDir, 'weapon_sets', 'weapon_set', 1, {
    name: 'Starter Blade', slot: 'MAIN', levelReq: 1, inputBufferTicks: 6,
    skillIds: [1], entries: [{ input: 'LMB', skillId: 1 }], edges: [],
  });
}

export function applyShooterPreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = readJson(gjPath);
  gj.tags = ['shooter', 'twin-stick', 'action'];
  gj.combat = { ...(gj.combat || {}), module: 'action' };
  gj.ui = { ...(gj.ui || {}), skin: 'terminal', twinStickAim: true };
  writeJson(gjPath, gj);

  writeCollectionDoc(gameDir, 'action_skills', 'action_skill', 1, {
    name: 'Pulse Shot', shortName: 'Shot', iconId: 1, levelReq: 1,
    startupTicks: 1, activeTicks: 2, recoveryTicks: 3, cooldownTicks: 4, aimLock: false,
    hitboxes: [{ fromTick: 1, toTick: 2, shape: 'CIRCLE', radiusPixels: 8, projectile: { speedPixelsPerTick: 14, rangePixels: 280, freeAngle: true }, hit: { damageKind: 'RANGED', damagePercent: 100 } }],
  });
  writeCollectionDoc(gameDir, 'weapon_sets', 'weapon_set', 1, {
    name: 'Pulse Carbine', slot: 'MAIN', levelReq: 1, inputBufferTicks: 4,
    skillIds: [1], entries: [{ input: 'LMB', skillId: 1 }], edges: [],
  });
}

export function applyFarmingPreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = readJson(gjPath);
  gj.tags = ['farming', 'cozy', 'life-sim'];
  gj.combat = { ...(gj.combat || {}), module: 'noop' };
  gj.clock = {
    dayLengthTicks: 12000, daysPerSeason: 28,
    seasons: ['Spring', 'Summer', 'Autumn', 'Winter'],
    startTimePermille: 350, dayNight: true,
  };
  gj.worldObjects = { kinds: [{ id: 'soil', name: 'Tilled Soil', blocksMovement: false, maxHp: 10 }] };
  gj.farming = {
    soilKind: 'soil', tillToolItemIds: [2], waterToolItemIds: [3], tillableMapIds: [1],
    wateredForTicks: 2400, anyoneMayWater: true,
    crops: [{
      id: 'turnip', name: 'Turnip', seedItemId: 4, produceItemId: 5, minYield: 1, maxYield: 2,
      stages: [{ name: 'Sprout', durationTicks: 600 }, { name: 'Growing', durationTicks: 600 }, { name: 'Ripe', durationTicks: 0 }],
    }],
  };
  writeJson(gjPath, gj);

  writeCollectionDoc(gameDir, 'items', 'item', 2, { name: 'Rusty Hoe', description: 'Tills open ground into soil.', type: 'TOOL', iconId: 1, stackable: false, price: 25, levelReq: 1 });
  writeCollectionDoc(gameDir, 'items', 'item', 3, { name: 'Watering Can', description: 'Waters tilled soil so crops grow.', type: 'TOOL', iconId: 1, stackable: false, price: 25, levelReq: 1 });
  writeCollectionDoc(gameDir, 'items', 'item', 4, { name: 'Turnip Seeds', description: 'Plant in tilled soil. Grows in any season.', type: 'CONSUMABLE', iconId: 1, stackable: true, maxStack: 99, price: 10, levelReq: 1 });
  writeCollectionDoc(gameDir, 'items', 'item', 5, { name: 'Fresh Turnip', description: 'A crisp homegrown turnip.', type: 'MATERIAL', iconId: 1, stackable: true, maxStack: 99, price: 35, levelReq: 1 });

  const classPath = path.join(gameDir, 'data', 'classes', 'class_001.json');
  if (fs.existsSync(classPath)) {
    const cls = readJson(classPath);
    cls.name = 'Homesteader';
    cls.description = 'Starts with a hoe, watering can, and turnip seeds.';
    cls.startingItems = [{ itemId: 2, amount: 1 }, { itemId: 3, amount: 1 }, { itemId: 4, amount: 6 }];
    writeJson(classPath, cls);
  }
}

export function applyRoleplayPreset(gameDir) {
  const gjPath = path.join(gameDir, 'game.json');
  const gj = readJson(gjPath);
  gj.tags = ['roleplay', 'social'];
  gj.combat = { ...(gj.combat || {}), module: 'noop' };
  gj.clock = {
    dayLengthTicks: 12000, daysPerSeason: 28,
    seasons: ['Spring', 'Summer', 'Autumn', 'Winter'],
    startTimePermille: 400, dayNight: true,
  };
  writeJson(gjPath, gj);
}

export const PRESET_APPLIERS = {
  rpg: applyRpgPreset,
  mmorpg: applyMmorpgPreset,
  roguelike: applyRoguelikePreset,
  shooter: applyShooterPreset,
  farming: applyFarmingPreset,
  roleplay: applyRoleplayPreset,
};
