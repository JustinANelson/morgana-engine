// Headless Agentic Player SDK for Morgana ORPG.
// Connects over WebSocket as a real player, maintains a compact local state model, provides deterministic
// 4-directional A* pathfinding, and returns token-compact observations (~250-400 tokens) for LLM playtesting.
import fs from 'node:fs';
import path from 'node:path';

const PROTOCOL_VERSION = 4;
const MAX_LOG_LINES = 20;
const DIRS = [
  { name: 'UP', dx: 0, dy: -1 },
  { name: 'DOWN', dx: 0, dy: 1 },
  { name: 'LEFT', dx: -1, dy: 0 },
  { name: 'RIGHT', dx: 1, dy: 0 },
];

/**
 * Deterministic 4-directional A* pathfinder on a boolean blocked grid (grid[y][x] === true means blocked).
 * Returns an array of direction strings ('UP'|'DOWN'|'LEFT'|'RIGHT'), or null if unreachable.
 */
export function findPath(blockedGrid, start, goal, maxNodes = 2500) {
  const h = blockedGrid.length;
  const w = h > 0 ? blockedGrid[0].length : 0;
  if (!w || !h) return null;
  if (goal.x < 0 || goal.y < 0 || goal.x >= w || goal.y >= h) return null;
  if (blockedGrid[goal.y][goal.x]) return null;
  if (start.x === goal.x && start.y === goal.y) return [];

  const key = (x, y) => `${x},${y}`;
  const manhattan = (x, y) => Math.abs(x - goal.x) + Math.abs(y - goal.y);

  const open = [{ x: start.x, y: start.y, g: 0, f: manhattan(start.x, start.y) }];
  const gScore = new Map([[key(start.x, start.y), 0]]);
  const cameFrom = new Map();
  const closed = new Set();
  let expanded = 0;

  while (open.length > 0 && expanded < maxNodes) {
    let bestIdx = 0;
    for (let i = 1; i < open.length; i++) {
      if (open[i].f < open[bestIdx].f || (open[i].f === open[bestIdx].f && open[i].g < open[bestIdx].g)) {
        bestIdx = i;
      }
    }
    const cur = open.splice(bestIdx, 1)[0];
    const ck = key(cur.x, cur.y);
    if (closed.has(ck)) continue;
    closed.add(ck);
    expanded++;

    if (cur.x === goal.x && cur.y === goal.y) {
      const dirs = [];
      let k = ck;
      while (cameFrom.has(k)) {
        const prev = cameFrom.get(k);
        dirs.push(prev.dir);
        k = prev.from;
      }
      return dirs.reverse();
    }

    for (const d of DIRS) {
      const nx = cur.x + d.dx;
      const ny = cur.y + d.dy;
      if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
      if (blockedGrid[ny][nx]) continue;
      const nk = key(nx, ny);
      if (closed.has(nk)) continue;
      const ng = cur.g + 1;
      if (ng < (gScore.get(nk) ?? Infinity)) {
        gScore.set(nk, ng);
        cameFrom.set(nk, { from: ck, dir: d.name });
        open.push({ x: nx, y: ny, g: ng, f: ng + manhattan(nx, ny) });
      }
    }
  }
  return null;
}

/** Loads a map's blocked grid from disk (Morgana schemaVersion 2 attributeRows/attributes). */
export function loadBlockedGridFromGame(gameDir, mapId) {
  if (!gameDir || !mapId) return null;
  const file = path.join(gameDir, 'data', 'maps', `map_${String(mapId).padStart(3, '0')}.json`);
  if (!fs.existsSync(file)) return null;
  const doc = JSON.parse(fs.readFileSync(file, 'utf8'));
  const w = Number(doc.width || 0);
  const h = Number(doc.height || 0);
  const attrs = doc.tiles?.attributes || [];
  const rows = doc.tiles?.attributeRows || [];
  const grid = Array.from({ length: h }, () => Array(w).fill(false));
  for (let y = 0; y < Math.min(h, rows.length); y++) {
    const cols = String(rows[y]).split(',');
    for (let x = 0; x < Math.min(w, cols.length); x++) {
      const idx = Number(cols[x] || 0);
      if (idx > 0 && attrs[idx - 1]?._type === 'blocked') grid[y][x] = true;
    }
  }
  return { width: w, height: h, name: doc.name || '', blocked: grid };
}

export class AgentPlayer {
  constructor({ wsUrl, name = 'AgentPlayer', gameDir = null, wsImpl = globalThis.WebSocket } = {}) {
    this.wsUrl = wsUrl;
    this.name = name;
    this.gameDir = gameDir;
    this.wsImpl = wsImpl;
    this.ws = null;
    this.connected = false;
    this.seq = 1;
    this.self = { id: '', name, mapId: 0, x: 0, y: 0, dir: 'DOWN', level: 1, vitals: {}, inventory: [], quests: {} };
    this.mapInfo = { id: 0, width: 0, height: 0, name: '', blocked: null };
    this.npcs = new Map();
    this.players = new Map();
    this.objects = new Map();
    this.drops = new Map();
    this.activeDialog = null;
    this.recentLog = [];
  }

  _pushLog(line) {
    this.recentLog.push(String(line).slice(0, 140));
    if (this.recentLog.length > MAX_LOG_LINES) this.recentLog.shift();
  }

  _syncMapGrid(mapId) {
    if (!mapId || mapId === this.mapInfo.id) return;
    const loaded = loadBlockedGridFromGame(this.gameDir, mapId);
    this.mapInfo = loaded
      ? { id: mapId, width: loaded.width, height: loaded.height, name: loaded.name, blocked: loaded.blocked }
      : { id: mapId, width: 0, height: 0, name: '', blocked: null };
  }

  _handleMessage(msg) {
    const type = msg?.pkt;
    if (type === 's_auth_res' && msg.character) {
      const c = msg.character;
      this.self.id = c.id || '';
      this.self.name = c.name || this.name;
      this.self.level = c.level ?? 1;
      if (c.position) {
        this.self.mapId = c.position.mapId ?? this.self.mapId;
        this.self.x = c.position.tileX ?? this.self.x;
        this.self.y = c.position.tileY ?? this.self.y;
        this.self.dir = c.position.direction || this.self.dir;
        this._syncMapGrid(this.self.mapId);
      }
      if (c.vitals) this.self.vitals = c.vitals;
      if (Array.isArray(c.inventory)) this.self.inventory = c.inventory;
      if (c.quests) this.self.quests = c.quests;
    } else if (type === 's_char_sync' && msg.character) {
      const c = msg.character;
      this.self.level = c.level ?? this.self.level;
      if (c.position) {
        this.self.mapId = c.position.mapId ?? this.self.mapId;
        this.self.x = c.position.tileX ?? this.self.x;
        this.self.y = c.position.tileY ?? this.self.y;
        this.self.dir = c.position.direction || this.self.dir;
        this._syncMapGrid(this.self.mapId);
      }
      if (c.vitals) this.self.vitals = c.vitals;
      if (Array.isArray(c.inventory)) this.self.inventory = c.inventory;
      if (c.quests) this.self.quests = c.quests;
    } else if (type === 's_chat' || type === 's_system_msg') {
      this._pushLog(`${msg.sender ? msg.sender + ': ' : ''}${msg.message || msg.text || ''}`);
    } else if (type === 's_event_dialog') {
      this.activeDialog = { text: msg.text || '', choices: msg.choices || [] };
    } else if (type === 's_event_close') {
      this.activeDialog = null;
    } else if (type === 's_map_npcs' && Array.isArray(msg.npcs)) {
      this.npcs.clear();
      for (const n of msg.npcs) this.npcs.set(n.instanceId || n.id, n);
    } else if (type === 's_world_objects' && Array.isArray(msg.objects)) {
      this.objects.clear();
      for (const o of msg.objects) this.objects.set(o.id, o);
    }
  }

  connect(ticket, timeoutMs = 15000) {
    return new Promise((resolve, reject) => {
      if (!this.wsImpl) return reject(new Error('WebSocket implementation unavailable.'));
      const ws = new this.wsImpl(this.wsUrl);
      this.ws = ws;
      const timer = setTimeout(() => reject(new Error(`Bot login timed out (${this.wsUrl})`)), timeoutMs);
      ws.onopen = () => this.send({ pkt: 'c_resume', token: ticket, protocolVersion: PROTOCOL_VERSION });
      ws.onerror = () => { clearTimeout(timer); reject(new Error(`WebSocket error connecting to ${this.wsUrl}`)); };
      ws.onclose = () => { this.connected = false; };
      ws.onmessage = (ev) => {
        const text = typeof ev.data === 'string' ? ev.data : Buffer.from(ev.data).toString('utf8');
        let msg; try { msg = JSON.parse(text); } catch { return; }
        this._handleMessage(msg);
        if (msg.pkt === 's_auth_res') {
          clearTimeout(timer);
          if (!msg.success) return reject(new Error(msg.message || 'Auth rejected'));
          this.connected = true;
          resolve(this.observe());
        }
      };
    });
  }

  send(pkt) {
    if (this.ws && this.ws.readyState === 1) this.ws.send(JSON.stringify(pkt));
  }

  observe({ radius = 6 } = {}) {
    const r = Math.max(1, Math.min(16, Number(radius) || 6));
    const gridLines = [];
    for (let dy = -r; dy <= r; dy++) {
      let row = '';
      for (let dx = -r; dx <= r; dx++) {
        const tx = this.self.x + dx;
        const ty = this.self.y + dy;
        if (dx === 0 && dy === 0) {
          row += '@';
        } else if (this.mapInfo.blocked) {
          if (tx < 0 || ty < 0 || tx >= this.mapInfo.width || ty >= this.mapInfo.height) row += ' ';
          else row += this.mapInfo.blocked[ty][tx] ? '#' : '.';
        } else {
          row += '?';
        }
      }
      gridLines.push(row);
    }

    const within = (x, y) => Math.abs(x - this.self.x) <= r && Math.abs(y - this.self.y) <= r;
    const nearbyNpcs = [...this.npcs.values()]
      .filter((n) => within(n.tileX ?? n.x ?? 0, n.tileY ?? n.y ?? 0))
      .map((n) => ({ id: n.instanceId || n.id, npcId: n.npcId, name: n.name || '', x: n.tileX ?? n.x ?? 0, y: n.tileY ?? n.y ?? 0 }));
    const nearbyObjects = [...this.objects.values()]
      .filter((o) => within(o.tileX ?? o.x ?? 0, o.tileY ?? o.y ?? 0))
      .map((o) => ({ id: o.id, kind: o.kind, x: o.tileX ?? o.x ?? 0, y: o.tileY ?? o.y ?? 0 }));

    return {
      self: {
        name: this.self.name,
        mapId: this.self.mapId,
        mapName: this.mapInfo.name,
        x: this.self.x,
        y: this.self.y,
        dir: this.self.dir,
        level: this.self.level,
        vitals: this.self.vitals,
        bagCount: this.self.inventory.filter(Boolean).length,
      },
      view: gridLines,
      nearbyNpcs,
      nearbyObjects,
      dialog: this.activeDialog,
      recentLog: this.recentLog.slice(-6),
    };
  }

  async act(action, args = {}) {
    switch (action) {
      case 'step': {
        const dir = String(args.dir || 'DOWN').toUpperCase();
        this.send({ pkt: 'c_move', direction: dir, seq: this.seq++ });
        return { sent: 'step', dir };
      }
      case 'move_to': {
        const tx = Number(args.x);
        const ty = Number(args.y);
        if (!this.mapInfo.blocked) return { ok: false, error: 'No map blocked grid loaded (pass gameDir to bot_connect).' };
        const steps = findPath(this.mapInfo.blocked, { x: this.self.x, y: this.self.y }, { x: tx, y: ty });
        if (steps === null) return { ok: false, error: `No walkable path from (${this.self.x},${this.self.y}) to (${tx},${ty}).` };
        for (const dir of steps) this.send({ pkt: 'c_move', direction: dir, seq: this.seq++ });
        return { ok: true, steps: steps.length, path: steps };
      }
      case 'interact':
        this.send({ pkt: 'c_interact' });
        return { sent: 'interact' };
      case 'attack':
        this.send({ pkt: 'c_attack' });
        return { sent: 'attack' };
      case 'cast':
        this.send({ pkt: 'c_use_hotbar', slot: Number(args.slot || 0) });
        return { sent: 'cast', slot: Number(args.slot || 0) };
      case 'use_item':
        this.send({ pkt: 'c_use_item', slot: Number(args.slot || 0) });
        return { sent: 'use_item', slot: Number(args.slot || 0) };
      case 'choose_dialogue':
        this.send({ pkt: 'c_event_choice', choiceIndex: Number(args.index || 0) });
        return { sent: 'choose_dialogue', index: Number(args.index || 0) };
      case 'chat':
        this.send({ pkt: 'c_chat', message: String(args.message || '') });
        return { sent: 'chat' };
      default:
        throw new Error(`Unknown bot action: ${action}`);
    }
  }

  disconnect() {
    if (this.ws) {
      try { this.ws.close(); } catch { /* ignore */ }
      this.ws = null;
    }
    this.connected = false;
  }
}

// In-process session registry for MCP bot_* tools.
const sessions = new Map();

export async function connectBot({ id = 'default', wsUrl, ticket, name, gameDir }) {
  if (sessions.has(id)) sessions.get(id).disconnect();
  const bot = new AgentPlayer({ wsUrl, name: name || id, gameDir });
  const obs = await bot.connect(ticket);
  sessions.set(id, bot);
  return { id, connected: true, observation: obs };
}

export function observeBot({ id = 'default', radius = 6 } = {}) {
  const bot = sessions.get(id);
  if (!bot) throw new Error(`No bot session '${id}'. Call bot_connect first.`);
  return bot.observe({ radius });
}

export async function actBot({ id = 'default', action, args = {} }) {
  const bot = sessions.get(id);
  if (!bot) throw new Error(`No bot session '${id}'. Call bot_connect first.`);
  return bot.act(action, args);
}

export function disconnectBot({ id = 'default' } = {}) {
  const bot = sessions.get(id);
  if (!bot) return { id, disconnected: false };
  bot.disconnect();
  sessions.delete(id);
  return { id, disconnected: true };
}
