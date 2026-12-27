import { loadGame } from './lib/game-data.mjs';

function tokenizeFormula(src) {
  const tokens = [];
  let i = 0;
  while (i < src.length) {
    const ch = src[i];
    if (/\s/.test(ch)) { i++; continue; }
    if (/[0-9]/.test(ch)) {
      let j = i;
      while (j < src.length && /[0-9]/.test(src[j])) j++;
      tokens.push({ t: 'num', v: BigInt(src.slice(i, j)) });
      i = j; continue;
    }
    if (/[a-zA-Z_]/.test(ch)) {
      let j = i;
      while (j < src.length && /[a-zA-Z0-9_.]/.test(src[j])) j++;
      tokens.push({ t: 'id', v: src.slice(i, j) });
      i = j; continue;
    }
    const two = src.slice(i, i + 2);
    if (['<=', '>=', '==', '!=', '&&', '||'].includes(two)) {
      tokens.push({ t: 'op', v: two }); i += 2; continue;
    }
    if ('+-*/%()?,:;!<>='.includes(ch)) {
      tokens.push({ t: 'op', v: ch }); i++; continue;
    }
    throw new Error(`Unexpected character '${ch}' in formula "${src}"`);
  }
  return tokens;
}

function isqrtBigInt(n) {
  if (n < 0n) throw new Error('isqrt of negative integer');
  if (n < 2n) return n;
  let x = n;
  let y = (x + 1n) >> 1n;
  while (y < x) { x = y; y = (x + n / x) >> 1n; }
  return x;
}

/**
 * Pure integer-only recursive-descent formula evaluator matching core-domain's `Formula.kt`.
 * Truncates `/` and `%` toward zero, supports `name = expr; result`, ternary `?:`,
 * `&&`/`||`, comparisons, and `min`, `max`, `clamp`, `abs`, `mulDiv`, `pow`, `isqrt`.
 */
export function evalIntegerFormula(expr, vars = {}) {
  const src = String(expr || '').trim();
  if (!src) return 0;
  const tokens = tokenizeFormula(src);
  const env = new Map(Object.entries(vars).map(([k, v]) => [k, BigInt(Math.trunc(Number(v) || 0))]));
  let pos = 0;

  const peek = () => tokens[pos] || null;
  const consume = () => tokens[pos++];
  const expectOp = (op) => {
    const tok = consume();
    if (!tok || tok.t !== 'op' || tok.v !== op) throw new Error(`Expected '${op}' in formula "${src}"`);
  };

  function parseTernary() {
    const test = parseOr();
    if (peek()?.t === 'op' && peek().v === '?') {
      consume();
      const yes = parseTernary();
      expectOp(':');
      const no = parseTernary();
      return test !== 0n ? yes : no;
    }
    return test;
  }

  function parseOr() {
    let l = parseAnd();
    while (peek()?.t === 'op' && peek().v === '||') {
      consume();
      const r = parseAnd();
      l = (l !== 0n || r !== 0n) ? 1n : 0n;
    }
    return l;
  }

  function parseAnd() {
    let l = parseEq();
    while (peek()?.t === 'op' && peek().v === '&&') {
      consume();
      const r = parseEq();
      l = (l !== 0n && r !== 0n) ? 1n : 0n;
    }
    return l;
  }

  function parseEq() {
    let l = parseCmp();
    while (peek()?.t === 'op' && (peek().v === '==' || peek().v === '!=')) {
      const op = consume().v;
      const r = parseCmp();
      l = (op === '==' ? l === r : l !== r) ? 1n : 0n;
    }
    return l;
  }

  function parseCmp() {
    let l = parseAdd();
    while (peek()?.t === 'op' && ['<', '<=', '>', '>='].includes(peek().v)) {
      const op = consume().v;
      const r = parseAdd();
      const ok = op === '<' ? l < r : op === '<=' ? l <= r : op === '>' ? l > r : l >= r;
      l = ok ? 1n : 0n;
    }
    return l;
  }

  function parseAdd() {
    let l = parseMul();
    while (peek()?.t === 'op' && (peek().v === '+' || peek().v === '-')) {
      const op = consume().v;
      const r = parseMul();
      l = op === '+' ? l + r : l - r;
    }
    return l;
  }

  function parseMul() {
    let l = parseUnary();
    while (peek()?.t === 'op' && ['*', '/', '%'].includes(peek().v)) {
      const op = consume().v;
      const r = parseUnary();
      if ((op === '/' || op === '%') && r === 0n) throw new Error(`Division by zero in formula "${src}"`);
      l = op === '*' ? l * r : op === '/' ? l / r : l % r;
    }
    return l;
  }

  function parseUnary() {
    if (peek()?.t === 'op' && peek().v === '-') { consume(); return -parseUnary(); }
    if (peek()?.t === 'op' && peek().v === '!') { consume(); return parseUnary() === 0n ? 1n : 0n; }
    return parsePrimary();
  }

  function parsePrimary() {
    const tok = peek();
    if (!tok) throw new Error(`Unexpected end of formula "${src}"`);
    if (tok.t === 'num') { consume(); return tok.v; }
    if (tok.t === 'op' && tok.v === '(') {
      consume();
      const v = parseTernary();
      expectOp(')');
      return v;
    }
    if (tok.t === 'id') {
      consume();
      if (peek()?.t === 'op' && peek().v === '(') {
        consume();
        const args = [];
        if (!(peek()?.t === 'op' && peek().v === ')')) {
          args.push(parseTernary());
          while (peek()?.t === 'op' && peek().v === ',') { consume(); args.push(parseTernary()); }
        }
        expectOp(')');
        switch (tok.v) {
          case 'min': return args.reduce((a, b) => (a < b ? a : b));
          case 'max': return args.reduce((a, b) => (a > b ? a : b));
          case 'clamp': return args[0] < args[1] ? args[1] : args[0] > args[2] ? args[2] : args[0];
          case 'abs': return args[0] < 0n ? -args[0] : args[0];
          case 'mulDiv':
            if (args[2] === 0n) throw new Error(`Division by zero in mulDiv in "${src}"`);
            return (args[0] * args[1]) / args[2];
          case 'pow': {
            const exp = Number(args[1]);
            if (exp < 0 || exp > 16) throw new Error(`pow exponent out of range (0..16) in "${src}"`);
            return args[0] ** BigInt(exp);
          }
          case 'isqrt': return isqrtBigInt(args[0]);
          default: throw new Error(`Unknown function '${tok.v}' in formula "${src}"`);
        }
      }
      if (!env.has(tok.v)) return 0n;
      return env.get(tok.v);
    }
    throw new Error(`Unexpected token '${tok.v}' in formula "${src}"`);
  }

  // Optional step bindings: `name = expr; ...; result`
  while (pos + 1 < tokens.length && tokens[pos].t === 'id' && tokens[pos + 1].t === 'op' && tokens[pos + 1].v === '=') {
    const name = consume().v;
    consume();
    env.set(name, parseTernary());
    expectOp(';');
  }

  const out = parseTernary();
  if (pos !== tokens.length) throw new Error(`Trailing token '${tokens[pos].v}' in formula "${src}"`);
  return Number(out);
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
    const xpRequired = evalIntegerFormula(xpExpr, vars);
    const vitalMax = {};
    for (const v of vitals) {
      if (v?.id && v?.max) {
        vitalMax[v.id] = evalIntegerFormula(v.max, vars);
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
