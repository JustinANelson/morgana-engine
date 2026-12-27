import { loadGame } from './lib/game-data.mjs';

function collectEventGivenItems(cmds, obtainableIds) {
  if (!Array.isArray(cmds)) return;
  for (const c of cmds) {
    if (!c || typeof c !== 'object') continue;
    const t = c._type || c.pkt;
    if (t === 'give_item' && Number(c.itemId || 0) > 0) {
      obtainableIds.add(Number(c.itemId));
    }
    if (Array.isArray(c.choices)) {
      for (const ch of c.choices) collectEventGivenItems(ch?.commands, obtainableIds);
    }
    if (Array.isArray(c.then)) collectEventGivenItems(c.then, obtainableIds);
    if (Array.isArray(c.otherwise)) collectEventGivenItems(c.otherwise, obtainableIds);
    if (Array.isArray(c.commands)) collectEventGivenItems(c.commands, obtainableIds);
  }
}

/**
 * Genre-neutral economy & progression auditor for any Morgana Engine game.
 * Checks shop buy/sell arbitrage, recipe profit inversions, and unobtainable items.
 */
export function auditEconomy(gameDir) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) {
    return { ok: false, errors: [game.gameJsonError], warnings: [], stats: {} };
  }

  const errors = [];
  const warnings = [];
  const itemsById = new Map();
  for (const entry of game.collections.items || []) {
    const id = Number(entry.doc?.id || 0);
    if (id > 0) itemsById.set(id, entry.doc);
  }

  const obtainableIds = new Set();
  const shopBuyPrice = new Map();
  const maxSellPriceByItem = new Map();
  let arbitrageCount = 0;
  let inversionCount = 0;

  // 1. Shops: check buy vs sell arbitrage using authoritative ShopDefinition fields
  // (buyRatePercent, sellRatePercent, priceOverride, entries) plus legacy items/price/sellPrice.
  for (const entry of game.collections.shops || []) {
    const shop = entry.doc || {};
    const rows = shop.entries || shop.items || [];
    const buyRate = Number(shop.buyRatePercent ?? 100);
    const sellRate = Number(shop.sellRatePercent ?? 50);
    const shopTag = `data/shops/${entry.file}`;
    for (const row of rows) {
      const itemId = Number(row?.itemId || 0);
      if (itemId <= 0) continue;
      obtainableIds.add(itemId);
      const item = itemsById.get(itemId);
      if (!item) continue;

      const basePrice = Number(item.price || 0);
      const buy = Number(row.priceOverride || 0) > 0
        ? Number(row.priceOverride)
        : (row.price !== undefined ? Number(row.price) : Math.floor((basePrice * buyRate) / 100));
      const sell = item.sellPrice !== undefined
        ? Number(item.sellPrice)
        : Math.floor((basePrice * sellRate) / 100);

      if (!shopBuyPrice.has(itemId) || buy < shopBuyPrice.get(itemId)) {
        shopBuyPrice.set(itemId, buy);
      }
      if (!maxSellPriceByItem.has(itemId) || sell > maxSellPriceByItem.get(itemId)) {
        maxSellPriceByItem.set(itemId, sell);
      }

      if (sell > 0 && buy <= sell) {
        arbitrageCount++;
        errors.push(`${shopTag}: item #${itemId} (${item.name || '?'}) buy=${buy} <= sell=${sell} (arbitrage loop)`);
      }
    }
  }

  // 2. NPC drops, Resources, Quests, Classes, Events, and Farming crops -> obtainability
  for (const entry of game.collections.npcs || []) {
    for (const drop of entry.doc?.drops || []) {
      const id = Number(drop?.itemId || 0);
      if (id > 0) obtainableIds.add(id);
    }
  }
  for (const entry of game.collections.resources || []) {
    const res = entry.doc || {};
    for (const drop of res.drops || []) {
      const id = Number(drop?.itemId || 0);
      if (id > 0) obtainableIds.add(id);
    }
    for (const drop of res.bonusDrops || []) {
      const id = Number(drop?.itemId || 0);
      if (id > 0) obtainableIds.add(id);
    }
    if (Number(res.rewardItemId || 0) > 0) obtainableIds.add(Number(res.rewardItemId));
  }
  for (const entry of game.collections.quests || []) {
    for (const rew of entry.doc?.reward?.items || []) {
      const id = Number(rew?.itemId || 0);
      if (id > 0) obtainableIds.add(id);
    }
  }
  for (const entry of game.collections.classes || []) {
    for (const st of entry.doc?.startingItems || []) {
      const id = Number(st?.itemId || st || 0);
      if (id > 0) obtainableIds.add(id);
    }
  }
  for (const entry of game.collections.events || []) {
    for (const page of entry.doc?.pages || []) {
      collectEventGivenItems(page?.commands, obtainableIds);
    }
  }
  for (const entry of game.collections.common_events || []) {
    collectEventGivenItems(entry.doc?.commands, obtainableIds);
  }
  for (const crop of game.gameJson?.farming?.crops || []) {
    for (const key of ['produceItemId', 'silverProduceItemId', 'goldProduceItemId']) {
      if (Number(crop?.[key] || 0) > 0) obtainableIds.add(Number(crop[key]));
    }
  }

  // 3. Recipes: check output value vs ingredient cost
  for (const entry of game.collections.recipes || []) {
    const rec = entry.doc || {};
    const outId = Number(rec.outputItemId ?? rec.resultItemId ?? 0);
    const outAmt = Math.max(1, Number(rec.outputAmount ?? rec.resultAmount ?? 1));
    if (outId > 0) obtainableIds.add(outId);

    const outItem = itemsById.get(outId);
    if (!outItem) continue;

    let ingCost = 0;
    let allPriced = true;
    for (const ing of rec.ingredients || []) {
      const ingId = Number(ing?.itemId || 0);
      const amt = Math.max(1, Number(ing?.amount ?? 1));
      const ingItem = itemsById.get(ingId);
      const unitCost = shopBuyPrice.has(ingId) ? shopBuyPrice.get(ingId) : Number(ingItem?.price ?? 0);
      if (unitCost <= 0) allPriced = false;
      ingCost += unitCost * amt;
    }

    const fallbackSell = Math.floor(Number(outItem.price || 0) / 2);
    const unitSell = outItem.sellPrice !== undefined
      ? Number(outItem.sellPrice)
      : (maxSellPriceByItem.get(outId) ?? fallbackSell);
    const outSell = unitSell * outAmt;
    if (allPriced && ingCost > 0 && outSell > ingCost) {
      inversionCount++;
      warnings.push(`data/recipes/${entry.file}: output sell value (${outSell}) > ingredient cost (${ingCost})`);
    }
  }

  // 4. Unobtainable items (excluding currencies or quest-less stubs with id=1/2 if flagged)
  let unobtainableCount = 0;
  for (const [id, item] of itemsById.entries()) {
    if (!obtainableIds.has(id)) {
      unobtainableCount++;
      warnings.push(`data/items: item #${id} (${item.name || '?'}) is not produced by any shop, recipe, drop, resource, quest, or class`);
    }
  }

  return {
    ok: errors.length === 0,
    errors,
    warnings,
    stats: {
      items: itemsById.size,
      shops: (game.collections.shops || []).length,
      recipes: (game.collections.recipes || []).length,
      arbitrageCount,
      inversionCount,
      unobtainableCount,
    },
  };
}
