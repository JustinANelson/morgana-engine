import { loadGame } from './lib/game-data.mjs';

const SAFE_EXPR_RX = /^[0-9a-zA-Z_+\-*/().,\s?:<>!=]+$/;

function evalSafeFormula(expr, vars) {
  const s = String(expr || '').trim();
  if (!s) return 0;
  if (!SAFE_EXPR_RX.test(s)) {
    throw new Error(`Unsafe formula expression: "${s}"`);
  }
  const max = Math.max;
  const min = Math.min;
  const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));
  const keys = Object.keys(vars);
  const vals = keys.map((k) => vars[k]);
  const fn = new Function('max', 'min', 'clamp', ...keys, `return (${s});`);
  const out = Number(fn(max, min, clamp, ...vals));
  return Number.isFinite(out) ? Math.round(out) : 0;
}

/**
 * Simulates level progression (`xpExpr`, `vitals[].max`) from `game.json` up to `maxLevel`.
 */
export function simulateBalanceCurves(gameDir, opts = {}) {
  const game = loadGame(gameDir);
  if (game.gameJsonError) throw new Error(game.gameJsonError);

  const gj = game.gameJson || {};
  const cap = Math.min(100, Math.max(1, Number(opts.maxLevel ?? gj.progression?.maxLevel ?? 20)));
  const xpExpr = gj.progression?.xpExpr || '100 * level * level';
  const vitals = Array.isArray(gj.vitals) ? gj.vitals : [];
  const attrs = {};
  for (const a of gj.attributes || []) {
    if (a?.id) attrs[a.id] = Number(a.base ?? 10);
  }

  const levels = [];
  for (let level = 1; level <= cap; level++) {
    const vars = { level, bonus: 0, ...attrs };
    const xpRequired = evalSafeFormula(xpExpr, vars);
    const vitalMax = {};
    for (const v of vitals) {
      if (v?.id && v?.max) {
        vitalMax[v.id] = evalSafeFormula(v.max, vars);
      }
    }
    levels.push({ level, xpRequired, vitals: vitalMax });
  }

  return {
    gameId: gj.id || '',
    gameName: gj.name || '',
    maxLevel: cap,
    xpExpr,
    levels,
  };
}
