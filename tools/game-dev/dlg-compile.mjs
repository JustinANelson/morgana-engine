import fs from 'node:fs';
import path from 'node:path';

const COMPARISON_MAP = {
  '==': 'EQUAL',
  '!=': 'NOT_EQUAL',
  '>=': 'AT_LEAST',
  '<=': 'AT_MOST',
  '>': 'GREATER',
  '<': 'LESS',
};

function parseBool(raw, fallback = true) {
  if (raw === undefined) return fallback;
  const s = String(raw).toLowerCase();
  if (s === 'true' || s === '1' || s === 'on') return true;
  if (s === 'false' || s === '0' || s === 'off') return false;
  throw new Error(`Invalid boolean "${raw}"`);
}

function parseScope(raw) {
  if (!raw) return 'PLAYER';
  const u = raw.toUpperCase();
  if (u === 'PLAYER' || u === 'WORLD') return u;
  throw new Error(`Invalid scope "${raw}" (expected PLAYER or WORLD)`);
}

function parseCondition(expr, lineNum) {
  const parts = expr.trim().split(/\s+/);
  const kind = (parts[0] || '').toLowerCase();

  if (kind === 'quest') {
    const targetId = Number(parts[1]);
    const quest = (parts[2] || 'COMPLETED').toUpperCase();
    if (!Number.isInteger(targetId) || targetId <= 0) {
      throw new Error(`Line ${lineNum}: quest condition requires a positive quest id`);
    }
    return { type: 'QUEST', targetId, quest };
  }

  if (kind === 'switch') {
    const key = parts[1];
    if (!key) throw new Error(`Line ${lineNum}: switch condition requires a key`);
    const valBool = parseBool(parts[2], true);
    const scope = parseScope(parts[3]);
    return { type: 'SWITCH', key, value: valBool ? 1 : 0, scope };
  }

  if (kind === 'has_item') {
    const targetId = Number(parts[1]);
    const value = parts[2] !== undefined ? Number(parts[2]) : 1;
    if (!Number.isInteger(targetId) || targetId <= 0) {
      throw new Error(`Line ${lineNum}: has_item condition requires a positive item id`);
    }
    return { type: 'HAS_ITEM', targetId, value };
  }

  if (kind === 'var') {
    const key = parts[1];
    const op = COMPARISON_MAP[parts[2]];
    const value = Number(parts[3]);
    if (!key || !op || Number.isNaN(value)) {
      throw new Error(`Line ${lineNum}: var condition syntax is "var <key> <op> <value> [PLAYER|WORLD]"`);
    }
    const scope = parseScope(parts[4]);
    return { type: 'VARIABLE', key, comparison: op, value, scope };
  }

  if (kind === 'level') {
    const op = COMPARISON_MAP[parts[1]];
    const value = Number(parts[2]);
    if (!op || Number.isNaN(value)) {
      throw new Error(`Line ${lineNum}: level condition syntax is "level <op> <value>"`);
    }
    return { type: 'LEVEL', comparison: op, value };
  }

  if (kind === 'chance') {
    const value = Number(parts[1]);
    if (Number.isNaN(value)) {
      throw new Error(`Line ${lineNum}: chance condition requires a number`);
    }
    return { type: 'CHANCE', value };
  }

  throw new Error(`Line ${lineNum}: unknown condition "${expr}"`);
}

function parseAction(text, lineNum) {
  const body = text.slice(1).trim();
  const spaceIdx = body.search(/\s/);
  const cmd = (spaceIdx === -1 ? body : body.slice(0, spaceIdx)).toLowerCase();
  const rest = spaceIdx === -1 ? '' : body.slice(spaceIdx + 1).trim();
  const args = rest ? rest.split(/\s+/) : [];

  switch (cmd) {
    case 'start_quest':
      return { _type: 'start_quest', questId: Number(args[0]) };
    case 'complete_quest':
      return { _type: 'complete_quest', questId: Number(args[0]) };
    case 'give_item':
      return { _type: 'give_item', itemId: Number(args[0]), amount: args[1] !== undefined ? Number(args[1]) : 1 };
    case 'take_item':
      return { _type: 'take_item', itemId: Number(args[0]), amount: args[1] !== undefined ? Number(args[1]) : 1 };
    case 'give_xp':
      return { _type: 'give_xp', amount: Number(args[0]) };
    case 'set_switch':
      return {
        _type: 'set_switch',
        switchId: args[0],
        value: parseBool(args[1], true),
        scope: parseScope(args[2]),
      };
    case 'set_variable':
      return {
        _type: 'set_variable',
        variableId: args[0],
        value: Number(args[1]),
        scope: parseScope(args[2]),
      };
    case 'add_variable':
      return {
        _type: 'add_variable',
        variableId: args[0],
        delta: Number(args[1]),
        scope: parseScope(args[2]),
      };
    case 'open_shop':
      return { _type: 'open_shop', shopId: Number(args[0]) };
    case 'open_bank':
      return { _type: 'open_bank' };
    case 'open_crafting':
      return { _type: 'open_crafting', stationType: (args[0] || 'ANYWHERE').toUpperCase() };
    case 'heal':
      return { _type: 'heal_player' };
    case 'warp':
      return { _type: 'warp_player', mapId: Number(args[0]), tileX: Number(args[1]), tileY: Number(args[2]) };
    case 'move_npc':
      return { _type: 'move_npc', npcId: Number(args[0]), direction: (args[1] || 'DOWN').toUpperCase(), steps: args[2] !== undefined ? Number(args[2]) : 1, faceOnly: false };
    case 'play_sound':
      return { _type: 'play_sound', soundId: args[0] };
    case 'play_music':
      return { _type: 'play_music', trackId: args[0], fadeMs: args[1] !== undefined ? Number(args[1]) : 1200, restoreDefault: false };
    case 'play_ambient':
      return { _type: 'play_ambient', trackId: args[0], fadeMs: args[1] !== undefined ? Number(args[1]) : 1200, restoreDefault: false };
    case 'play_animation':
      return { _type: 'play_animation', animationId: Number(args[0]) };
    case 'wait':
      return { _type: 'wait', ticks: Number(args[0] ?? 20) };
    case 'run_common_event':
      return { _type: 'run_common_event', commonEventId: Number(args[0]) };
    case 'teach_spell':
      return { _type: 'teach_spell', spellId: Number(args[0]) };
    case 'show_picture':
      return { _type: 'show_picture', pictureId: args[0], title: '', durationTicks: args[1] !== undefined ? Number(args[1]) : 0 };
    case 'text_input':
      return { _type: 'text_input', variableId: args[0], prompt: args.slice(1).join(' ') || 'Enter text:', scope: 'PLAYER', isNumeric: false, defaultValue: '', maxLength: 64 };
    case 'message':
      return { _type: 'message', text: rest };
    case 'hook':
      return { _type: 'kotlin_hook', hookId: args[0] };
    case 'stop':
      return { _type: 'stop' };
    default:
      throw new Error(`Line ${lineNum}: unknown action "!${cmd}"`);
  }
}

/**
 * Parses a `.dlg` branching dialogue script into a Morgana Engine `EventDefinition` JSON object.
 */
export function parseDialogue(source, fileName = 'dialogue.dlg') {
  const meta = {
    id: 0,
    name: path.basename(fileName, path.extname(fileName)),
    mapId: 0,
    tileX: 0,
    tileY: 0,
    trigger: 'ACTION_INTERACT',
    spriteId: 0,
    speaker: 'NPC',
    portrait: 0,
  };

  const knots = new Map();
  let currentKnot = 'start';
  knots.set(currentKnot, []);

  const rawLines = String(source).split(/\r?\n/);
  for (let i = 0; i < rawLines.length; i++) {
    const lineNum = i + 1;
    const raw = rawLines[i];
    const trimmed = raw.trim();
    if (!trimmed || trimmed.startsWith('#') || trimmed.startsWith('//')) continue;

    if (trimmed.startsWith('@')) {
      const m = trimmed.match(/^@([a-zA-Z0-9_]+)\s+(.+)$/);
      if (!m) throw new Error(`${fileName}:${lineNum}: invalid header directive "${trimmed}"`);
      const [, key, val] = m;
      if (key === 'id' || key === 'mapId' || key === 'tileX' || key === 'tileY' || key === 'spriteId' || key === 'portrait') {
        meta[key] = Number(val.trim());
      } else if (key === 'name' || key === 'trigger' || key === 'speaker') {
        meta[key] = val.trim();
      } else {
        throw new Error(`${fileName}:${lineNum}: unknown directive "@${key}"`);
      }
      continue;
    }

    const knotMatch = trimmed.match(/^==\s*([a-zA-Z0-9_]+)\s*==$/);
    if (knotMatch) {
      currentKnot = knotMatch[1];
      if (!knots.has(currentKnot)) knots.set(currentKnot, []);
      continue;
    }

    const indent = raw.match(/^\s*/)[0].length;
    knots.get(currentKnot).push({ lineNum, indent, trimmed });
  }

  if (!Number.isInteger(meta.id) || meta.id <= 0) {
    throw new Error(`${fileName}: missing positive @id directive`);
  }

  function compileBlock(lines, startIdx, stopTokens, activeKnots) {
    const commands = [];
    let i = startIdx;

    while (i < lines.length) {
      const { lineNum, indent, trimmed } = lines[i];

      if (stopTokens.includes(trimmed)) {
        return { commands, nextIdx: i, stoppedOn: trimmed };
      }

      if (trimmed.startsWith('?')) {
        const condition = parseCondition(trimmed.slice(1), lineNum);
        const thenRes = compileBlock(lines, i + 1, [':else', ':end'], activeKnots);
        let otherwise = [];
        let endIdx = thenRes.nextIdx;
        if (thenRes.stoppedOn === ':else') {
          const elseRes = compileBlock(lines, thenRes.nextIdx + 1, [':end'], activeKnots);
          if (elseRes.stoppedOn !== ':end') {
            throw new Error(`${fileName}:${lineNum}: missing ":end" for conditional`);
          }
          otherwise = elseRes.commands;
          endIdx = elseRes.nextIdx;
        } else if (thenRes.stoppedOn !== ':end') {
          throw new Error(`${fileName}:${lineNum}: missing ":end" for conditional`);
        }
        commands.push({
          _type: 'if',
          condition,
          then: thenRes.commands,
          otherwise,
        });
        i = endIdx + 1;
        continue;
      }

      if (trimmed.startsWith('->')) {
        const target = trimmed.slice(2).trim();
        commands.push(...inlineKnot(target, lineNum, activeKnots));
        i++;
        continue;
      }

      if (trimmed.startsWith('!')) {
        commands.push(parseAction(trimmed, lineNum));
        i++;
        continue;
      }

      if (trimmed.startsWith('*')) {
        throw new Error(`${fileName}:${lineNum}: choice "*" must immediately follow a dialogue line`);
      }

      // Dialogue line: "Speaker: text" or plain "text"
      let speakerName = meta.speaker;
      let text = trimmed;
      const colonIdx = trimmed.indexOf(':');
      if (colonIdx > 0 && colonIdx < 40 && !trimmed.slice(0, colonIdx).includes(' ')) {
        speakerName = trimmed.slice(0, colonIdx).trim();
        text = trimmed.slice(colonIdx + 1).trim();
      } else {
        const multiWordSpeaker = trimmed.match(/^([A-Z][a-zA-Z0-9' .-]{0,32}):\s+(.+)$/);
        if (multiWordSpeaker) {
          speakerName = multiWordSpeaker[1].trim();
          text = multiWordSpeaker[2].trim();
        }
      }

      const choices = [];
      i++;
      while (i < lines.length && lines[i].trimmed.startsWith('*')) {
        const cLine = lines[i];
        const choiceIndent = cLine.indent;
        const body = cLine.trimmed.slice(1).trim();
        const arrowIdx = body.indexOf('->');
        let label = body;
        const choiceCommands = [];
        if (arrowIdx !== -1) {
          label = body.slice(0, arrowIdx).trim();
          const target = body.slice(arrowIdx + 2).trim();
          choiceCommands.push(...inlineKnot(target, cLine.lineNum, activeKnots));
        }
        i++;
        // Collect any indented lines belonging to this choice
        const nested = [];
        while (
          i < lines.length &&
          lines[i].indent > choiceIndent &&
          !lines[i].trimmed.startsWith('*') &&
          !stopTokens.includes(lines[i].trimmed)
        ) {
          nested.push(lines[i]);
          i++;
        }
        if (nested.length > 0) {
          const nestedRes = compileBlock(nested, 0, [], activeKnots);
          choiceCommands.push(...nestedRes.commands);
        }
        choices.push({ label, commands: choiceCommands });
      }

      commands.push({
        _type: 'dialogue',
        speakerName,
        text,
        portraitId: meta.portrait,
        choices,
      });
    }

    return { commands, nextIdx: i, stoppedOn: null };
  }

  function inlineKnot(knotName, lineNum, activeKnots) {
    if (!knots.has(knotName)) {
      throw new Error(`${fileName}:${lineNum}: unknown knot "${knotName}"`);
    }
    if (activeKnots.has(knotName)) {
      throw new Error(`${fileName}:${lineNum}: cycle detected jumping to knot "${knotName}"`);
    }
    const nextActive = new Set(activeKnots);
    nextActive.add(knotName);
    return compileBlock(knots.get(knotName), 0, [], nextActive).commands;
  }

  const startKnot = knots.get('start').length > 0
    ? 'start'
    : ([...knots.entries()].find(([, v]) => v.length > 0)?.[0] || 'start');
  const rootCommands = inlineKnot(startKnot, 1, new Set());

  return {
    id: meta.id,
    name: meta.name,
    mapId: meta.mapId,
    tileX: meta.tileX,
    tileY: meta.tileY,
    schemaVersion: 2,
    pages: [
      {
        pageIndex: 0,
        condition: {},
        trigger: meta.trigger,
        spriteId: meta.spriteId,
        commands: rootCommands,
      },
    ],
  };
}

/**
 * Compiles a `.dlg` file or directory of `.dlg` files into `<outDir>/event_<id>.json`.
 * Preserves existing files unless `opts.force` is true.
 */
export function compileDialoguePath(inputPath, outDir, opts = {}) {
  const absIn = path.resolve(inputPath);
  const absOut = path.resolve(outDir);
  if (!fs.existsSync(absIn)) {
    throw new Error(`Input path not found: ${absIn}`);
  }

  const files = fs.statSync(absIn).isDirectory()
    ? fs.readdirSync(absIn).filter((f) => f.endsWith('.dlg')).sort().map((f) => path.join(absIn, f))
    : [absIn];

  fs.mkdirSync(absOut, { recursive: true });
  const compiled = [];
  const skipped = [];

  for (const file of files) {
    const src = fs.readFileSync(file, 'utf8');
    const eventDoc = parseDialogue(src, path.basename(file));
    const padded = String(eventDoc.id).padStart(3, '0');
    const outFile = path.join(absOut, `event_${padded}.json`);
    if (fs.existsSync(outFile) && !opts.force) {
      skipped.push(outFile);
      continue;
    }
    fs.writeFileSync(outFile, JSON.stringify(eventDoc, null, 2) + '\n', 'utf8');
    compiled.push(outFile);
  }

  return { outDir: absOut, compiled, skipped };
}

const REV_CMP = {
  EQUAL: '==',
  NOT_EQUAL: '!=',
  AT_LEAST: '>=',
  AT_MOST: '<=',
  GREATER: '>',
  LESS: '<',
};

function formatCondition(c) {
  if (!c || !c.type) return 'switch unknown true';
  switch (c.type) {
    case 'QUEST': return `quest ${c.targetId} ${c.quest || 'COMPLETED'}`;
    case 'SWITCH': return `switch ${c.key} ${c.value ? 'true' : 'false'} ${c.scope || 'PLAYER'}`;
    case 'HAS_ITEM': return `has_item ${c.targetId} ${c.value ?? 1}`;
    case 'VARIABLE': return `var ${c.key} ${REV_CMP[c.comparison] || '>='} ${c.value ?? 0} ${c.scope || 'PLAYER'}`;
    case 'LEVEL': return `level ${REV_CMP[c.comparison] || '>='} ${c.value ?? 1}`;
    case 'CHANCE': return `chance ${c.value ?? 50}`;
    default: return `switch ${c.key || 'unknown'} true`;
  }
}

function decompileCommands(cmds, indent, lines) {
  const pad = ' '.repeat(indent);
  for (const cmd of cmds || []) {
    if (!cmd || typeof cmd !== 'object') continue;
    switch (cmd._type) {
      case 'dialogue': {
        const sp = cmd.speakerName || 'NPC';
        lines.push(`${pad}${sp}: ${cmd.text || ''}`);
        for (const ch of cmd.choices || []) {
          lines.push(`${pad}* ${ch.label || 'Continue'}`);
          decompileCommands(ch.commands, indent + 2, lines);
        }
        break;
      }
      case 'if':
        lines.push(`${pad}? ${formatCondition(cmd.condition)}`);
        decompileCommands(cmd.then, indent + 2, lines);
        if (Array.isArray(cmd.otherwise) && cmd.otherwise.length > 0) {
          lines.push(`${pad}:else`);
          decompileCommands(cmd.otherwise, indent + 2, lines);
        }
        lines.push(`${pad}:end`);
        break;
      case 'start_quest': lines.push(`${pad}!start_quest ${cmd.questId}`); break;
      case 'complete_quest': lines.push(`${pad}!complete_quest ${cmd.questId}`); break;
      case 'give_item': lines.push(`${pad}!give_item ${cmd.itemId} ${cmd.amount ?? 1}`); break;
      case 'take_item': lines.push(`${pad}!take_item ${cmd.itemId} ${cmd.amount ?? 1}`); break;
      case 'give_xp': lines.push(`${pad}!give_xp ${cmd.amount}`); break;
      case 'set_switch': lines.push(`${pad}!set_switch ${cmd.switchId} ${cmd.value ? 'true' : 'false'} ${cmd.scope || 'PLAYER'}`); break;
      case 'set_variable': lines.push(`${pad}!set_variable ${cmd.variableId} ${cmd.value} ${cmd.scope || 'PLAYER'}`); break;
      case 'add_variable': lines.push(`${pad}!add_variable ${cmd.variableId} ${cmd.delta} ${cmd.scope || 'PLAYER'}`); break;
      case 'open_shop': lines.push(`${pad}!open_shop ${cmd.shopId}`); break;
      case 'open_bank': lines.push(`${pad}!open_bank`); break;
      case 'open_crafting': lines.push(`${pad}!open_crafting ${cmd.stationType || 'ANYWHERE'}`); break;
      case 'heal_player': lines.push(`${pad}!heal`); break;
      case 'warp_player': lines.push(`${pad}!warp ${cmd.mapId} ${cmd.tileX} ${cmd.tileY}`); break;
      case 'move_npc': lines.push(`${pad}!move_npc ${cmd.npcId} ${cmd.direction || 'DOWN'} ${cmd.steps ?? 1}`); break;
      case 'play_sound': lines.push(`${pad}!play_sound ${cmd.soundId}`); break;
      case 'play_music': lines.push(`${pad}!play_music ${cmd.trackId} ${cmd.fadeMs ?? 1200}`); break;
      case 'play_ambient': lines.push(`${pad}!play_ambient ${cmd.trackId} ${cmd.fadeMs ?? 1200}`); break;
      case 'play_animation': lines.push(`${pad}!play_animation ${cmd.animationId}`); break;
      case 'wait': lines.push(`${pad}!wait ${cmd.ticks ?? 20}`); break;
      case 'run_common_event': lines.push(`${pad}!run_common_event ${cmd.commonEventId}`); break;
      case 'teach_spell': lines.push(`${pad}!teach_spell ${cmd.spellId}`); break;
      case 'show_picture': lines.push(`${pad}!show_picture ${cmd.pictureId} ${cmd.durationTicks ?? 0}`); break;
      case 'text_input': lines.push(`${pad}!text_input ${cmd.variableId} ${cmd.prompt || 'Enter text:'}`); break;
      case 'message': lines.push(`${pad}!message ${cmd.text || ''}`); break;
      case 'kotlin_hook': lines.push(`${pad}!hook ${cmd.hookId}`); break;
      case 'stop': lines.push(`${pad}!stop`); break;
      default: break;
    }
  }
}

/**
 * Decompiles a schema v2 `EventDefinition` JSON object back into `.dlg` script text.
 */
export function decompileDialogue(eventDoc) {
  const page = eventDoc?.pages?.[0] || {};
  const lines = [
    `@id ${eventDoc?.id ?? 1}`,
    `@name ${eventDoc?.name || 'Event'}`,
    `@mapId ${eventDoc?.mapId ?? 0}`,
    `@tileX ${eventDoc?.tileX ?? 0}`,
    `@tileY ${eventDoc?.tileY ?? 0}`,
    `@trigger ${page.trigger || 'ACTION_INTERACT'}`,
    `@spriteId ${page.spriteId ?? 0}`,
    '',
    '== start ==',
  ];
  decompileCommands(page.commands || [], 0, lines);
  return lines.join('\n') + '\n';
}
