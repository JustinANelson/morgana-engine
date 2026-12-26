# Morgana ORPG Engine API Reference

This document is the authoritative API reference for custom game projects running on the **Morgana ORPG Engine** (Engine API Version `1`).

---

## 1. `game.json` Specification

Every game project must contain a `game.json` file in its root directory. This document defines the mathematical foundation, stats, vitals, leveling curves, combat algorithms, and script permissions for the game.

### Top-Level Fields

| Field | Type | Description |
|---|---|---|
| `schemaVersion` | `Int` | Document format version. Currently `1`. |
| `engineApi` | `String` | Engine API compatibility contract. E.g. `"1"`, `"1.0"`, or `"^1.0"`. |
| `id` | `String` | Unique lowercase identifier (e.g. `"aethelgard"`). Matches `^[a-z][a-z0-9_]*$`. |
| `name` | `String` | Display title of the game (1 to 60 characters). |
| `capabilities` | `List<String>?` | Optional whitelist of permitted script mutations (see [Script Capabilities](#script-capabilities)). If omitted, all effects are allowed. |
| `attributes` | `List<Attribute>` | Stats declared by the game (e.g. strength, agility). Up to 32 attributes. |
| `vitals` | `List<Vital>` | Resource pools (HP, MP, Stamina). Up to 8 vitals. Exactly one must have `role: "life"`. |
| `progression` | `Progression` | Level cap and experience progression curve. |
| `combat` | `Combat` | Mathematical formulas for physical, ranged, and magical combat. |
| `tileArtSize` | `Int` | Pixel size of one tile in the game's tileset PNGs, 8 to 128 (default 32). The world stays 32 units per tile; tiles are drawn scaled to fit, so 16 px art shows at 2x. |
| `hud` | `Hud?` | The game's own HUD: any number of readouts and buttons, and which built-in pieces to hide. See [GAME_DEFINITION.md](GAME_DEFINITION.md#12-the-games-own-hud-hud). |

---

### Script Capabilities

When `capabilities` is specified in `game.json`, any script that attempts an ungranted mutation is rejected by the authoritative simulation without altering world state.

| Capability | Permitted `ScriptEffect` Types |
|---|---|
| `"damage"` | `DamagePlayer`, `DamageNpc` |
| `"heal"` | `HealPlayer`, `HealNpc` |
| `"inventory"` | `GiveItem`, `RemoveItem` |
| `"teleport"` | `WarpPlayer` |
| `"status"` | `ApplyStatus`, `RemoveStatus` |
| `"message"` | `BroadcastMessage`, `SendPlayerMessage` |
| `"visual"` | `EmitFloatingText`, `TriggerAnimation` |
| `"projectile"` | `SpawnProjectile` |
| `"progression"` | `AwardExperience`, `SetPlayerVariable` |
| `"vital"` | `ConsumeVital` |
| `"state"` | `SetState`, `ScheduleOnce`, `CancelSchedule`, `PlaceObject`, `RemoveObject`, `DamageObject`, `HealObject`, `SetObjectData`, `DespawnNpcs`, `ResetMap` |
| `"tiles"` | `SetTileLayer`, `SetTileAttribute`, `RestoreTile` (`world.set_tile`, `set_tile_attribute`, `restore_tile`) |
| `"events"` | `RunEventCommands` (`world.run_command` and the event-command shorthands below); an event command can give items, warp and start quests, so a game that lists capabilities grants this one on purpose |

---

### Attributes (`attributes`)

Each attribute defines a stat on characters:

```json
{
  "id": "str",
  "name": "Strength",
  "short": "STR",
  "base": 10,
  "floor": 1,
  "cap": 1000,
  "allocatable": true
}
```

- `id`: Lowercase identifier. Cannot collide with vital IDs or reserved words.
- `name`: Display name shown in UI and character sheets.
- `short`: Short 2-4 letter abbreviation for HUD.
- `base`: Starting base value for classes that do not override it.
- `floor`: Minimum effective value after equipment and debuffs (cannot drop below this).
- `cap`: Optional maximum effective value (defaults to engine hard cap `1,000,000`).
- `allocatable`: Boolean indicating whether players can spend unallocated stat points on this stat upon leveling up.

---

### Vitals (`vitals`)

Vitals represent depletable pools with maximums and optional regeneration:

```json
{
  "id": "hp",
  "name": "Health",
  "short": "HP",
  "color": "#dc2626",
  "role": "life",
  "max": "max(10, 80 + level * 15 + vit * 10 + str * 2 + bonus)",
  "regen": {
    "everyTicks": 40,
    "amount": "max(1, vit / 4)"
  }
}
```

- `role`: Exactly one vital must specify `"role": "life"`. When this vital reaches zero, the character dies and triggers death penalties / respawn.
- `color`: Hex color string (`#rrggbb`) used to render the bar on the HUD.
- `max`: Formula evaluated to calculate the character's maximum pool capacity. Receives `level`, `bonus` (equipment bonuses), and every declared attribute ID.
- `regen`: Optional regeneration configuration. `everyTicks` specifies frequency (20 ticks = 1 second). `amount` specifies formula to restore per interval.

---

### Progression (`progression`)

Defines max level and experience required:

```json
{
  "maxLevel": 50,
  "xpExpr": "100 * level * level"
}
```

Or an explicit table of experience requirements:

```json
{
  "maxLevel": 10,
  "xpTable": [100, 250, 500, 1000, 2000, 4000, 8000, 16000, 32000]
}
```

---

### Combat Formulas (`combat`)

Combat algorithms are integer arithmetic formulas evaluated dynamically during combat resolution:

- `melee`: Evaluated on melee attacks. Variables: `a.<stat>`, `d.<stat>`, `weapon`, `armor`, `crit`.
- `ranged`: Evaluated on bow/ranged attacks. Variables: `a.<stat>`, `d.<stat>`, `weapon`, `ammo`, `armor`, `crit`.
- `spell`: Evaluated on spells. Variables: `a.<stat>`, `d.<stat>`, `basePower`, `scales`, `heals`.
- `critChanceBp`: Basis points (10000 = 100%, 100 = 1%) for critical strike chance. Variables: `a.<stat>`.
- `dodgeChanceBp`: Basis points for defender's dodge / evasion chance. Variables: `d.<stat>`.

---

## 2. Expression Language Reference

All formulas in `game.json` are written in Morgana's pure, deterministic integer expression language. Floating point math is strictly forbidden to preserve golden replay determinism across all platforms.

### Supported Operators
- Binary arithmetic: `+`, `-`, `*`, `/`, `%` (integer division truncates towards zero)
- Comparisons: `<`, `<=`, `>`, `>=`, `==`, `!=` (evaluate to `1` for true, `0` for false)
- Logical operators: `&&`, `||`, `!`
- Conditional: `cond ? exprIfTrue : exprIfFalse`

### Built-in Functions
- `min(a, b)`: Minimum of two integers.
- `max(a, b)`: Maximum of two integers.
- `clamp(val, min, max)`: Clamps `val` between `min` and `max`.
- `abs(x)`: Absolute value.
- `mulDiv(a, b, c)`: Computes `(a * b) / c` using 128-bit intermediate precision without intermediate overflow.
- `pow(base, exp)`: Integer exponentiation (`exp >= 0`).
- `isqrt(x)`: Integer square root (`floor(sqrt(x))`).

---

## 3. Lua Scripting Host API Reference

Scripts are located in the `scripts/` directory of the active game. Morgana embeds a sandboxed Luak Lua 5.2 runtime with a 10,000 instruction budget per invocation and no OS or filesystem access.

**String pattern limits.** `string.find`, `string.match`, `string.gmatch` and `string.gsub` (and the `s:match(...)` method forms) refuse a pattern with more than **3 quantifiers** (every `*`, `+` or `-` character counts, escaped or not), a pattern longer than 256 characters, or a subject longer than 4096 characters; a `string.find` with `plain = true` is exempt. A refused call raises a Lua error, so `"(%d+):(%d+):(%d+):%d+"` fails while `"(%d+):(%d+):(%d+)"` works; split longer formats into several matches or parse with `string.find(s, ":", i, true)`. `validateScripts` reports over-limit patterns written as string literals with file and line; patterns built at run time are only caught when they run.

### Global Registries

#### `register.command(name, description, minAccessLevel, handler)`
Registers a custom slash command:
```lua
register.command("spawn_slime", "Summons a slime helper", 0, function(player, args, world)
    world.floating_text(player.map_id, player.x, player.y, "*slime summoned*", "info", "#22C55E")
    return true
end)
```
- `minAccessLevel`: Integer access rank (`0` = Player, `1` = Monitor, `2` = Mapper, `3` = Developer, `4` = Admin, `5` = Owner).
- `player`: Snapshot table of the invoking character (`{ id, name, map_id, x, y, level, attributes, vitals }`).
- `args`: List of command arguments split on whitespace.
- `world`: World snapshot and effect dispatch functions.

#### `register.action(actionId, handler)`
Registers a client custom action (bound to hotbars, buttons, or keybinds):
```lua
register.action("scout", function(characterId, params, world)
    local player = world.get_player(characterId)
    if player then
        world.floating_text(player.map_id, player.x, player.y, "*scouting*", "action", "#FACC15")
    end
    world.send_message(characterId, "You scout your surroundings.", "#94A3B8")
end)
```

#### `register.combat(table)`
Overrides combat resolution routines directly from Lua:
```lua
register.combat({
    melee = function(attacker, defender, weapon, armor, crit)
        local base = attacker.stats.str * 2 + weapon - armor
        return crit and math.floor(base * 1.5) or math.max(1, base)
    end
})
```

---

### Plugins: taking part in the engine's systems

A **plugin** is a Lua module in the game's `scripts/` folder that changes how one of the engine's systems works in this game: who may use a spell, who may fight whom, how monsters behave. Plugins are sandboxed, can ship inside a template or a world pack, and name the systems they need. The engine's own systems (promotion, rebirth, threat, boss encounters and so on) give their opinion first; a plugin's hooks come after them. Every hook below is optional, and a hook that errors, runs out of budget or returns the wrong type counts as "no opinion" (five failures in a row switch the whole module off, and the server log says which).

#### `register.plugin{ id, name, version, description, requires, replaces }`
Declares the plugin. `id` is required (2 to 32 characters: lowercase letters, digits, `-` and `_`, starting with a letter). `requires` is a list of system names (the keys of `modules` in `server.json`, such as `"parties"`, `"instancing"`, `"market"`); while any of them is switched off, **all of this module's hooks below are quiet**. `replaces` is a list of **engine systems** (the same names, but only the engine's own: `promotion`, `rebirth`, `arena`, `guildWar`, `guildBank`, `pets`, `stalls`, `durability`, `gearUpgrades`, `respec`, `threat`, `bossEncounters`) that the plugin takes over: while the plugin runs, the engine treats them as switched off, so your hooks are the only rule. The system comes back by itself if the plugin stops running (a system it `requires` is off, or the module was switched off after repeated errors). A module that never calls `register.plugin` simply has no requirements and replaces nothing. A malformed declaration, or a `requires` name that is not a system, stops the module loading with a message.
```lua
register.plugin{ id = "ogre-rage", name = "Ogre Rage", requires = { "instancing" } }

-- or take over a whole system: no engine threat table, the plugin's own monster rules instead
register.plugin{ id = "my-threat", replaces = { "threat" } }
```

#### `register.requirement(function(subject, player, world))`
Can refuse a character a spell or item. Return the reason as a string to refuse (the player sees it), or nothing. `subject` is `{ kind = "spell" | "item", id, name, level_req }`; `player` is the usual snapshot. It is asked when a spell is cast, an item is used or worn, a spell scroll is read, a gear upgrade leads to a higher item, and when an event teaches a spell, after the engine's own checks. Pure query, formula budget.
```lua
register.requirement(function(subject, player, world)
    if subject.kind == "spell" and subject.id == 7 and player.level < 20 then
        return subject.name .. " needs level 20."
    end
end)
```

#### `register.may_fight(function(attacker, defender, world))`
Decides who may hurt whom between players. Return `true` or `false`, or nothing to let the normal PK and map rules decide. The engine's arena and Guild War give their ruling first; the first ruling wins. Pure query, formula budget.
```lua
register.may_fight(function(attacker, defender, world)
    if defender.level < 5 then return false end   -- no hunting beginners
end)
```

#### `register.monster{ npcs, holds_still, variant, retarget, step, may_be_elite, kill_lockout }`
Changes how monsters think and fight. Give at least one function. `npcs` is a list of monster definition ids the hook applies to; leave it out and the hook applies to every monster, which costs a Lua call per monster per tick, so name the monsters you change. The `npc` snapshot has `instance_id, npc_id, name, map_id, x, y, direction, is_alive, vitals, attributes`, plus `target_id` (who it fights now, or `nil`), `threat` (threat by character id) and `variant` (the `combat.enemyVariants` id it spawned as, or `nil` for a plain monster). `world.npcs_on_map` and `world.get_npc` return the same snapshot.

| Function | Returns | Meaning |
| :--- | :--- | :--- |
| `holds_still(npc, world)` | boolean | `true` and the monster does nothing this tick |
| `variant(npc, world)` | `{ attack_percent = 150, move_speed_percent = 80 }` or nothing | multipliers folded into the monster's strength (each field defaults to 100, kept between 0 and 1000) |
| `retarget(npc, world)` | a player id or nothing | who the monster should fight now; ignored unless that player is alive on its map |
| `step(npc, world)` | nothing (it causes effects) | a scripted turn each tick, before the monster thinks; may call the `world.*` effect functions (damage, heal, messages, projectiles, state), applied inline and limited by the game's script capabilities; action budget |
| `may_be_elite(npc_id, world)` | boolean | `false` and this monster never becomes an elite variant (one `false` is enough) |
| `kill_lockout(npc_id, world)` | ticks or nothing | how long a kill locks its killers out of its rewards (the longest asked wins) |

The functions other than `step` are pure queries under the formula budget: anything they try to cause is dropped. Hooks run in the order the modules loaded.
```lua
register.plugin{ id = "ogre-rage" }
register.monster{
    npcs = { 10 },
    variant = function(npc, world)
        local hp = npc.vitals.hp
        if hp.cur * 2 < hp.max then return { attack_percent = 150, move_speed_percent = 130 } end
    end,
    step = function(npc, world)
        if npc.target_id and world.tick % 100 == 0 then
            world.floating_text(npc.map_id, npc.x, npc.y, "GRRR", "script", "#F87171")
        end
    end,
}
```

#### `register.tick(function(world))` or `register.tick{ stage, every, run }`
Does something on a schedule. The table form takes `stage` (`"after_npcs"`, or `"after_events"` which is the default and the shorthand's stage), `every` (a period in ticks from 1 to 72000, default 1) and `run`. It runs on ticks that are a multiple of `every`, and may call the `world.*` effect functions (applied inline, limited by the game's script capabilities, action budget). Use `world.get_state` and `world.set_state` to remember things between runs; a Lua call has no memory of its own.
```lua
register.tick{ every = 200, run = function(world)
    world.broadcast("The lanterns flicker.")
end }
```

#### `register.item_use{ items, use }`
Gives items a use of their own. `items` is a list of item ids (leave it out to be asked about every item). `use(item, player, slot, world)` gets `item` as `{ id, name, type, level_req }`, the player snapshot and the bag `slot` (counting from 1). Return `true` to take the item over: the effects you caused are applied and the engine does not use the item (so remove it yourself with `world.remove_item` if it should be used up). Return nothing or `false` and the item is used as usual, and the effects are dropped. Action budget.
```lua
register.item_use{ items = { 9 }, use = function(item, player, slot, world)
    world.heal_player(player.id, 25)
    world.remove_item(player.id, item.id, 1)
    return true
end }
```

#### `register.action_gate{ activities, blocks }`
Stops a character doing something for now. `activities` is a list from `"move"`, `"attack"`, `"cast"`, `"use_item"`, `"trade"` (leave it out for all of them, which asks Lua on every step, so name the ones you need). `blocks(player, activity, world)` returns `true` to stop them. Pure query, formula budget. The engine's own gates (an open stall) are asked first.
```lua
register.action_gate{ activities = { "cast" }, blocks = function(player, activity, world)
    return world.clock ~= nil and world.clock.phase == "night" and player.level < 10
end }
```

#### `register.on_interrupt(function(player, world))`
Told when a character is pulled away from what they were doing: they die, or an arena match starts. Use it to wind down your own state. It may cause effects, but any that would change **that character** (damage, healing, items, warp, status, experience, vitals) are dropped, because the engine is part-way through changing them; messages to them, state, and effects on other characters and monsters are applied. Action budget.

#### `register.combat_observer{ after_attack, after_struck, after_skill_hit }`
Reacts to the blows of a fight; give either or both. `after_attack(attacker, world)` runs when a player lands a hit with a weapon (an unarmed hit does not count). `after_struck(victim, world)` runs when a player has taken a hit. Both may cause effects; as with `on_interrupt`, effects that would change the struck character are dropped from `after_struck` (react on others, on messages and on state). Action budget.

`after_skill_hit(attacker, hit, world)` runs when an action-combat skill (or its projectile) lands on a monster, after the hit's damage, reaction and knockback are applied. `hit` has `skill_id`, `reaction` (`NONE`, `STAGGER`, `KNOCKDOWN`, `AIRBORNE` or `GRAB`; projectiles give `NONE`), `map_id`, `instance_id`, `npc_id`, `x`, `y`, `damage`, `crit` and `killed`. Use it for follow-ups such as link or combo bonuses (`world.damage_npc` does not call it again).

#### `register.boss{ npcs, on_phase, on_enrage }`
Follows boss fights (NPCs with an `encounter`). `on_phase(boss, phase, world)` runs when a boss reaches a phase (`phase` 1-based; the opening phase is not reported), `on_enrage(boss, world)` when its `enrageAfterTicks` runs out. `npcs` limits it to those npc ids (all bosses when left out); at least one of the two functions is required. `boss` is the NPC table of `world.get_npc`; effects apply at once.
```lua
register.boss{ npcs = { 20 },
  on_phase = function(boss, phase, world) if phase == 2 then world.spawn_npc(boss.map_id, 21, boss.x + 2, boss.y) end end,
  on_enrage = function(boss, world) world.broadcast("The floor cracks!") end }
```

#### `register.on_kill(function(killer, xp, world))`
Told when a player kills a monster and how much experience it earned them. Effects may change the killer (give an item, award experience, heal). Action budget.
```lua
register.on_kill(function(killer, xp, world)
    if xp >= 100 then world.send_message(killer.id, "A worthy foe.") end
end)
```

#### `register.schedule{ id, ids, on_warning, on_fire }`
Reacts to the scheduler (`schedules` in `game.json`, or one-offs booked with `world.schedule_once`). `id` (or a list `ids`) limits it to those schedules; omit both to hear every schedule. Give `on_warning`, `on_fire` or both; each is `function(info, world)`, may cause effects (action budget) and runs once per warning or start. `info` is `{ id, name, phase ("warning" or "fire"), seconds_before, occurrence_ms, recurring, data }`; `data` holds what a one-off was booked with.
```lua
register.schedule{ id = "cleansing",
  on_fire = function(info, world)
    world.broadcast("The Cleansing sweeps the Wildlands.")
    world.schedule_once("aftermath", world.now_ms + 3600 * 1000, { name = "Aftermath", warnings = { 60 }, data = { arc = "7" } })
  end }
```

#### `register.object_gate(function(info, world))` or `register.object_gate{ kinds, check }`
Rules on what may be built (needs the `worldState` system and `worldObjects` kinds in `game.json`). Asked for every placement after the engine's own checks (a free tile, a known kind, room on the map). `info` is `{ kind, map_id, x, y, owner_id }` (`owner_id` is absent when the game places it). Return `false` to refuse, optionally `false, "Why."` (shown to the player; the default is "You cannot build that here."); return nothing to allow. `kinds` limits it to those kinds. A pure query with the formula budget: it reads the world (`world.objects_near`, `world.get_map`) but causes no effects.
```lua
register.object_gate{ kinds = { "wall" }, check = function(info, world)
  for _, o in ipairs(world.objects_near(info.map_id, info.x, info.y, 6)) do
    if o.owner_id ~= info.owner_id then return false, "Too close to another base." end
  end
end }
```

#### `register.object_tick{ kinds, interval, on_tick }`
Ticks placed world objects every `interval` ticks (1 to 72000, default 20; fires when `(currentTick - createdAtTick) % interval == 0`). `kinds` limits it to those kind ids (all kinds when omitted). `on_tick(obj, world)` receives the object snapshot (including `width` and `height`) and may emit effects (`world.set_object_data`, `world.damage_object`, `world.remove_object`...).

#### `register.object_use{ kinds, gate, use }`
Rules for using a placed object: what happens when a character faces it and interacts (needs `worldState`). `gate(player, obj, world)` is a pure query (formula budget): return `false, "Why."` to refuse (shown to the player; default "You cannot use that."). `use(player, obj, world)` may cause effects (`world.set_object_data`, `give_item`...) and, when present, settles the use so the tile's own interaction does not run. Give a gate, a use or both; `kinds` limits it to those kinds. `obj` is the same table as `world.get_object` returns.
```lua
register.object_use{ kinds = { "chest" },
  gate = function(player, obj, world) if obj.data.damaged == "yes" then return false, "It is too damaged to use." end end,
  use = function(player, obj, world) world.set_object_data(obj.id, { last_user = player.id }) end }
```

#### `register.npc_talk{ npcs, talk }`
Runs when a character talks to an NPC (the facing interaction reached a person) whose definition id is in `npcs` (every NPC when left out). `talk(player, npc, world)` may cause effects (action budget): open a window, have the NPC speak with `world.npc_say`, give a gift with `world.give_gift`, open its shop with `world.open_shop`. The talk then counts as handled, so the NPC's own greeting, shop, bank and event do not follow. Engine systems take part first: with `relationships` on, the day's talk with a villager is already counted when the hook runs. `npc` is the table `world.get_npc` returns.
```lua
register.npc_talk{ npcs = { 2 }, talk = function(player, npc, world)
    local f = world.friendship(player.id, npc.npc_id)
    world.npc_say(npc.map_id, npc.instance_id, "Good to see you! (" .. f.hearts .. " hearts)")
end }
```

#### `register.warp(function(player, warp, world))`
Rules on warps: every way a player is moved to a map (warp tiles, warp spells and scrolls, the event warp step, a script warp) asks this first. `warp` is `{ map_id, name, x, y, instanced }`. Return `false` to refuse the warp (optionally `false, "Why."` to tell the player), return a map id to send the player to **that map instead** (same tile; the new target is routed again, so a redirect to an instanced map gets its private copy), or return nothing to leave the warp alone. Pure query, formula budget. A warp hook is asked before the engine's own instancing, so it sees the warp as it was made. A plugin that wants a different rule for instanced maps replaces the system: `register.plugin{ id = "shared-crypts", replaces = { "instancing" } }` makes an instanced map one shared map.
```lua
register.warp(function(player, warp, world)
    if warp.map_id == 12 and player.level < 10 then
        return false, "The Deep Crypt needs level 10."
    end
end)
```

#### `register.on_enter_tile(function(player, tile, world))` or `register.on_enter_tile{ maps, tags, run }`
Runs when a character steps from one tile onto another of the same map: after the step, after a slide tile has moved them on and after the tile's touch event, but not for warps or crossings onto another map (use `register.warp` for those). Walking into a wall enters nothing. `tile` is the table `world.get_tile` returns. `maps` limits it to those maps (a dungeon copy counts as its template); `tags` to tiles carrying at least one of those [tileset document](../wiki/content/tilesets.md) tags. It may cause effects (action budget), so a trap, a pressure plate or a crumbling floor is a few lines:
```lua
register.on_enter_tile{ tags = { "spikes" }, run = function(player, tile, world)
    world.damage_player(player.id, 10)
    world.set_tile(tile.map_id, tile.x, tile.y, "mask_1", { tileset = 5, x = 2, y = 2 }) -- the sprung trap
end }
```
It is asked on every step, so keep it cheap and narrow it with `maps` or `tags`.

#### Which Lua call reaches which engine seam
| Seam | Lua |
| :--- | :--- |
| requirement gates | `register.requirement` |
| combat arbiter (who may fight) | `register.may_fight` |
| monster behaviour | `register.monster` |
| tick participants | `register.tick` |
| item use | `register.item_use` |
| action gates | `register.action_gate` |
| activity interrupters | `register.on_interrupt` |
| combat observers | `register.combat_observer` |
| kill observers | `register.on_kill` |
| schedule handlers | `register.schedule` |
| world object gates | `register.object_gate` |
| world object interaction | `register.object_use` |
| world object ticks | `register.object_tick` |
| warp routers | `register.warp` |
| tile entry observers | `register.on_enter_tile` |
| NPC interaction (talking to an NPC) | `register.npc_talk` |
| chat commands | `register.command` |
| event commands | `register.event_command` (and `register.event_condition`) |

Other registrations that already took part in the engine before plugins: `register.command` (slash commands), `register.event_command` and `register.event_condition` (event pages), `register.action` (client actions), `register.formula` (override a game formula) and `register.combat` (replace the combat module). Together with the three above they cover chat, events, rules and combat from Lua. Every seam is now open to Lua (see the table above). Every engine system can be switched off from `server.json`, a template or the F1 Systems panel, and a plugin can replace it with `replaces`.

---

### World Query Functions

- `world.get_player(characterId)`: Returns snapshot table `{ id, name, map_id, x, y, vitals, stats, level, variables }` (`x`/`y` are tiles) or `nil`.
- `world.get_npc(mapId, instanceId)`: Returns snapshot table `{ instance_id, npc_id, name, map_id, x, y, direction, is_alive, vitals }` (`x`/`y` are tiles) or `nil`.
- `world.get_map(mapId)`: Returns snapshot table `{ id, name, width, height, moral, template_id, instance_tick, tier }` or `nil`. For a copy of an instanced map (a dungeon, a generated floor) `template_id` is the map it was copied from and `instance_tick` the tick the copy was made, so a new copy on the same map id (a new run, a fresh layout) can be told apart; both are 0 for other maps. `tier` is the difficulty tier the copy was opened at (an index into the game's tiers, 0 for the first and for other maps).
- `world.get_entities_in_range(mapId, x, y, [radius])`: Returns an array of nearby player/NPC entity tables within `radius` tiles (default `5`).
- `world.equipped_gear(playerId)`: Returns a table of equipped gear slots and upgrade levels for `playerId`, or `nil`.
- `world.random(min, max)`: Returns a deterministic pseudo-random integer between `min` and `max` (inclusive) using the simulation's tick seed.

---

### World Mutation Functions

These functions emit declarative `ScriptEffect` mutations that are validated against the game's `capabilities` and applied deterministically:

| Function | Parameters | Description |
|---|---|---|
| `world.damage_player` | `(targetId, amount, [vitalId], [sourceId])` | Inflicts damage on a player. |
| `world.damage_npc` | `(mapId, npcInstanceId, amount, [vitalId], [sourcePlayerId])` | Inflicts damage on an NPC. |
| `world.heal_player` | `(targetId, amount, [vitalId])` | Restores vital points to a player. |
| `world.heal_npc` | `(mapId, npcInstanceId, amount, [vitalId])` | Restores vital points to an NPC. |
| `world.stun_npc` | `(mapId, npcInstanceId, durationTicks)` | Stuns a live NPC for `durationTicks` (clamped `1..600`). |
| `world.give_item` | `(playerId, itemId, [amount])` | Adds item(s) to a player's inventory. |
| `world.remove_item` | `(playerId, itemId, [amount], [slot])` | Removes item(s) from a player's inventory. With `slot` (from 1, as `world.bag` gives it) only that bag slot is touched, and nothing is taken when it holds another item, so a script can take one exact piece of gear. |
| `world.warp_player` | `(playerId, mapId, x, y)` | Teleports player to destination coordinate. |
| `world.broadcast` | `(message, [mapId], [colorHex])` | Broadcasts chat message (to entire game or map). |
| `world.send_message` | `(playerId, message, [colorHex])` | Sends private chat message to a player. |
| `world.open_window` | `(playerId, window)` | Opens (or replaces, by `name`) a window for the player: `{ name, title, layout = "modal" \| "wide" \| "compact" \| "fullscreen", closable = true, backdrop = "window" \| "transparent", canvas_width = 1000, canvas_height = 600, canvas_nodes = {{id, kind, x, y, w, h, z_index, alpha, rotation_deg, text, subtitle, color, bg_color, picture, icon_id, sprite_id, bar_value, bar_max, badge, badge_color, action, draggable, drag_group, drop_target, accept_group, drop_action, tween_ms, easing, hover_scale, enabled, selected}}, card_columns = 0, tabs = {{id, label, active}}, bars = {{label, value, max, color, text}}, cards = {{id, title, subtitle, badge, badge_color, icon_id, sprite_id, bar_value, bar_max, bar_color, color, action, selected, enabled}}, lines = {...}, rows = {{label, value, action, icon_id, sprite_id, bar_value, bar_max, bar_color, badge, badge_color, color}}, buttons = {{id, label, enabled, color, icon_id}}, inputs = {{id, label, hint, initial, max}}, hook }`. A `compact` window is only as tall as what it holds and stands its `cards` upright (art on top, then title and text), or lists them where the screen is narrow: use it for a short choice. The client draws pinned tabs, bars, a responsive card grid, word-wrapped `lines`, rich/tappable rows, inputs, tinted/icon buttons, and retained `canvas_nodes` (`panel`, `rect`, `text`, `picture`, `icon`, `sprite`, `card`, `bar`, `drop_zone`) with eased tweens (`linear`, `ease_out`, `ease_in_out`), hover scaling, and drag-and-drop. Pressing a tab, card, canvas node (`action`), tappable row or button runs `hook` with `window`, `button` and input values (`node_id` for canvas clicks); dropping a draggable node on a matching `drop_target` sends `drop_action` with server-verified `drag_id`, `drop_id` and `drag_group`. Cut to 64 canvas nodes, 8 tabs, 6 bars, 24 cards, 30 lines of 300 characters, 60 rows (cells 80), 12 buttons, 6 inputs, a 60-character title; `#rrggbb` colours only; safe relative `picture` paths only; a name keeps letters, digits, `_` and `-`. Needs the `message` capability and a client with `plugin_ui`. |
| `world.close_window` | `(playerId, name)` | Closes the player's window `name`, if it is open. `message` capability. |
| `world.npc_say` | `(mapId, npcInstanceId, message, [colorHex])` | The NPC (an `instance_id` from `world.npcs_on_map`) says a line in map chat under its own name, with a speech bubble over it; at most 200 characters. Needs the `message` capability. |
| `world.floating_text` | `(mapId, x, y, text, [category], [colorHex])` | Spawns animated floating combat/info text. |
| `world.trigger_animation` | `(mapId, x, y, animId, [soundId])` | Spawns visual animation effect on a tile. |
| `world.animation` | `(mapId, x, y, animId, [soundId])` | Alias for `world.trigger_animation`. |
| `world.skill_effect` | `(mapId, effect, fromX, fromY, toX, toY, [radius], [spanTicks])` | Emits a directional visual skill effect between tile coordinates. |
| `world.grapple` | `(playerId, [maxRange])` | Pulls the player toward a targeted anchor/entity up to `maxRange` tiles. |
| `world.upgrade_gear` | `(playerId, slotOrItemId, materialKey)` | Attempts a gear upgrade using the specified material/method. |
| `world.spawn_projectile` | `(mapId, sourceId, isPlayer, x, y, dir, range, spriteId, dmg, speed, spellId)` | Launches physical or magical projectile. |
| `world.award_xp` | `(playerId, amount)` | Grants experience points to a player. |
| `world.set_variable` | `(playerId, name, value)` | Sets one of the player's integer variables (the ones events use, and a `var:name` HUD source shows). Needs the `progression` capability. |
| `world.send_mail` | `(playerId, sender, subject, body, [itemId], [amount])` | Mails the player a letter from `sender` (a story character, a system name), with an optional item attachment (`amount` defaults to 1 when an item is given). Dropped if the subject is empty or over 60 characters, the body over 500, the item unknown, or the `mail` system is off. Ignores the mailbox cap, like market mail. Needs the `message` capability. |
| `world.set_companions` | `(playerId, { npcId, ... })` | Sets the companions travelling with the player: NPCs with a `companion` section, in order. Ids that are not companions and repeats are dropped, and the list is cut to `game.json` `maxCompanions` (default 2); an empty table sends them all home. They follow the player across maps and instances and fight beside them (see `wiki/systems/companions.md`). The player table's `companions` lists the current ids. Needs the `state` capability. |
| `world.set_run_seed` | `(playerId, seed)` | Sets the seed of the next generated floor this player opens, exactly like `/seed <number>`; `0` clears it. Same seed, same layout. Only takes effect when `game.json` has `runs` enabled with `allowCustomSeed`. Needs the `progression` capability. |
| `world.consume_vital` | `(playerId, vitalId, amount)` | Deducts points from a player's vital pool. |
| `world.schedule_once` | `(id, atMs, [{ name, warnings = {seconds...}, data = {k = v}, warning_message, fire_message }])` | Books a one-off with the scheduler, `atMs` in epoch milliseconds (use `world.now_ms + ...`). Ignored if the scheduler is off, the time is not in the future, or `id` belongs to a `game.json` schedule. Needs the `state` capability. |
| `world.cancel_schedule` | `(id)` | Cancels a one-off booked with `world.schedule_once`. Needs the `state` capability. |
| `world.population_percent` | `(mapId)` | How fully the map is supplied by its player count: 25 to 100 with `populationScaling` in `game.json`, else 100. A query. |
| `world.players_on_map` | `(mapId)` | Every player on the map, each as `world.get_player` returns, by id. A query (works in any hook). |
| `world.item_count` | `(playerId, itemId)` | How many of the item the player carries in the bag (equipped items are not counted); 0 for an unknown player. A query: lets a plugin check a player can pay before it calls `world.remove_item` (which is skipped when the player has too few, with no signal back to Lua). |
| `world.get_item` | `(itemId)` | The item's definition as `{ id, name, description, type, price, stackable, max_stack, level_req, icon_id, seed_of, harvest_of }` (`type` is the item type name, such as `MATERIAL`; `seed_of` / `harvest_of` are the `farming.crops` id the item plants / is harvested from, absent otherwise), or `nil` for an unknown id. A query: lets a plugin price, name or describe items (a shipping bin, a custom shop window). |
| `world.bag` | `(playerId)` | The player's filled bag slots in slot order, each `{ slot, item_id, amount, plus, rarity }` with `slot` counting from 1, `plus` the upgrade level and `rarity` the rarity id (`""` for a plain piece) (equipped items are not in the bag); empty for an unknown player. A query. |
| `world.npcs_on_map` | `(mapId)` | Every monster instance on the map (dead ones too: check `is_alive`), each as `world.get_npc` returns, by instance id. A query. |
| `world.despawn_npcs` | `(mapId, [npcId])` | Removes the monsters of that kind (all when omitted) from the map, with no loot or experience; nothing respawns them until `world.reset_map` or the map is swapped. Clients get a fresh snapshot. Needs the `state` capability. |
| `world.spawn_npc` | `(mapId, npcId, x, y, [{ id, variant }])` | Places one NPC at the tile, or the nearest free tile within 3, and returns its instance id `spawn-<mapId>-<id>` (`id` defaults to a fresh one; a second spawn with an id already on the map is dropped). It never respawns. A monster takes the scale of its kind already on the map (else of any scaled monster) and rolls an enemy variant as usual; `variant = "none"` keeps it plain, another variant id forces it. Needs the `state` capability. |
| `world.remove_npc` | `(mapId, instanceId)` | Takes that NPC off the map at once: no loot, experience or respawn. Needs the `state` capability. |
| `world.reset_map` | `(mapId)` | Puts the map's monsters (at their spawn slots, full vitals), resource nodes, ground loot and projectiles back to a fresh start, and every tile a script changed back as the map file has it; players and world objects are untouched. Needs the `state` capability. |
| `world.get_object` | `(id)` | The world object with that id as `{ id, kind, map_id, x, y, owner_id, guild_id, hp, data }`, or `nil`. |
| `world.objects_on_map` | `(mapId)` | Every world object on the map, by id, each as above (`max_hp` is the most hit points its kind has). A query. |
| `world.objects_near` | `(mapId, x, y, [radius])` | World objects within `radius` tiles (default 1, at most 64), nearest first, each as above. |
| `world.place_object` | `(kind, mapId, x, y, [ownerId], [data])` | Places a world object; ignored if refused. Needs the `state` capability. |
| `world.remove_object` | `(id, [reason])` | Takes a world object away (`reason` goes to observers). Needs the `state` capability. |
| `world.damage_object` | `(id, amount)` | Hurts a world object; it is destroyed at 0 HP. Needs the `state` capability. |
| `world.heal_object` | `(id, amount)` | Restores hit points to a world object (up to `max_hp`). Needs the `state` capability. |
| `world.set_object_data` | `(id, table)` | Replaces what is kept on a world object (string, number and boolean values, kept as strings). Needs the `state` capability. |
| `world.friendship` | `(playerId, npcId)` | A query: the character's friendship with a villager of `game.json` `relationships` as `{ npc_id, points, hearts, max_hearts, points_per_heart, talked_today, gifts_today, gifts_this_week, can_gift, gift_refusal, birthday_today }`, or `nil` when the NPC is not a villager or the system is off. |
| `world.gift_preview` | `(playerId, npcId, itemId)` | A query: what giving one of the item would do now, `{ allowed, reason, taste, points, birthday, hearts_before, hearts_after }` (`taste` is `loved`, `liked`, `neutral`, `disliked` or `hated`). Effects are applied after the hook, so use this to word a reaction before `world.give_gift`. |
| `world.give_gift` | `(playerId, npcId, itemId)` | Gives one of the item from the bag to the villager under the `relationships` rules (taste points, birthday bonus, gifts per day and week); a refused gift tells the player why. Needs the `inventory` capability. |
| `world.add_friendship` | `(playerId, npcId, delta)` | Adds friendship points (negative takes away) with a villager, kept between 0 and the hearts' maximum; for quests and events. Needs the `progression` capability. |
| `world.npc_schedule` | `(npcId)` | A query: where an NPC of `game.json` `npcSchedules` is heading and where its one copy stands, `{ npc_id, at, stop_map_id, stop_x, stop_y, instance_id, map_id, x, y }` (the last four absent while it is not in the world), or `nil` when it keeps no routine today. |
| `world.flag` | `(flagId)` | A query: whether the world flag declared in `game.json` `worldFlags` is set (`true`/`false`), or `nil` for an id that is not declared. A flag is the world switch of the same id. |
| `world.set_flag` | `(flagId, [on])` | Sets (`on` true or left out) or clears a declared world flag; the map areas waiting for it open or close for everyone at once ([world flags](../wiki/systems/world_flags.md)). Needs the `state` capability. |
| `world.run_command` | `(playerId, command)` | Runs an event command, or a list of them, for a player exactly as an event would (roadmap E11). `command` is a table in the event-file JSON shape: `{ _type = "start_quest", questId = 3 }`, `{ _type = "dialogue", speakerName = "Ann", text = "Hi", choices = { { label = "Yes", commands = { ... } } } }`. Dialogue and text input pause and continue as in an event; an invalid command is a script error. Needs the `events` capability. |
| `world.show_dialogue`, `set_switch`, `add_variable`, `start_quest`, `complete_quest`, `open_bank`, `open_crafting`, `rebirth`, `guild_donate`, `guild_contributions`, `promote`, `repair_gear`, `respec_attributes`, `change_class`, `arena_queue`, `teach_spell`, `run_common_event`, `show_picture`, `screen_effect`, `camera_control`, `move_npc`, `text_input`, `show_message`, `wait_ticks` | `(playerId, ...)` | Shorthands for `world.run_command` with one command; the arguments after the player id are the command's fields in order (for example `world.start_quest(p, questId)`, `world.show_dialogue(p, speaker, text, portraitId, choices)`, `world.change_class(p, classId, currencyItemId, cost)`, `world.screen_effect(p, kind, colorHex, alpha, durationTicks, intensity, hold)`, `world.camera_control(p, mode, tileX, tileY, targetNpcId, zoom, durationTicks, rail)`). `EventLuaParityTest` keeps every event command reachable from Lua. Needs the `events` capability. |
| `world.play_sound` | `(playerId, soundId)` | Plays a sound effect by id (`assets/sounds/<soundId>.ogg` or numbered variations `_1.._8`) for one player. Needs the `message` capability. |
| `world.play_music` | `(playerId, trackId, [fadeMs])` | Crossfades background music for one player (`""` restores the map/region default; `fadeMs` 0..10000, default 1200). Needs the `message` capability. |
| `world.play_ambient` | `(playerId, trackId, [fadeMs])` | Crossfades looping ambient audio for one player (`""` restores the map/region/weather default; `fadeMs` 0..10000, default 1200). Needs the `message` capability. |
| `world.get_home` | `(ownerId)` | Returns `{ owner_id, tier, access, invited, object_count, max_objects }` for a character's persisted home interior, or `nil` ([housing](../wiki/systems/housing.md)). |
| `world.home_owner` | `(mapId)` | Returns the owner character id if `mapId` is an open home interior instance, or `nil`. |
| `world.ensure_home` | `(ownerId, [tier])` | Creates a persisted home record for `ownerId` at `tier` (default 1) if none exists. Needs the `state` capability. |
| `world.enter_home` | `(playerId, ownerId)` | Warps `playerId` into `ownerId`'s persisted home interior if their access policy allows it. Needs the `teleport` capability. |
| `world.leave_home` | `(playerId)` | Returns `playerId` from a home interior back to where they entered from. Needs the `teleport` capability. |
| `world.set_home_access` | `(ownerId, policy)` | Sets home access policy (`OWNER_ONLY`, `FRIENDS`, or `PUBLIC`) and ejects unauthorized visitors. Needs the `state` capability. |
| `world.invite_to_home` | `(ownerId, targetId)` | Adds `targetId` to `ownerId`'s explicit home invite list. Needs the `state` capability. |
| `world.uninvite_from_home` | `(ownerId, targetId)` | Removes `targetId` from `ownerId`'s home invite list and ejects them if no longer permitted. Needs the `state` capability. |
| `world.upgrade_home` | `(ownerId, newTier)` | Upgrades `ownerId`'s home to `newTier`, keeping valid placed furniture and migrating any occupants inside. Needs the `state` capability. |
| `world.claim_allows` | `(ownerId, targetId)` | Returns `true` when `targetId` is `ownerId` or is allowed via `/claim allow` on any claim owned by `ownerId`. |
| `world.weather` | `(mapId)` | Returns `{ type, intensity }` for the effective weather on `mapId` right now (respecting `isIndoors` and weather zones). |
| `world.regions_at` | `(mapId, x, y)` | Returns a 1-based array of named map region IDs containing tile `(x, y)` on `mapId`. |
| `world.in_region` | `(playerId, regionId)` | Returns `true` when player `playerId` is currently standing inside named region `regionId`. |
| `world.open_shop` | `(playerId, shopId)` | Opens the shop for the player as talking to its shopkeeper does (for a villager whose talk a script takes over). Needs the `message` capability. |
| `world.water_soil` | `(mapId, x, y, [ticks])` | Waters the soil world object at `(x, y)` on `mapId` (using `farming.wateredForTicks` when `ticks` is omitted or `<= 0`). Needs the `state` capability. |
| `world.set_world_text` | `(key, value)` | Sets world text: a world string variable, the kind events read as `{world:key}`, **kept in the server's save** (unlike `set_state`), so it is how a script keeps something across restarts (forum posts, a record board). Keys up to 64 characters; values cut to 2000; `nil` or `""` deletes. Needs the `state` capability. |
| `world.set_state` | `(key, table)` | Stores `table` (string, number and boolean values, kept as strings) under `key` in the simulation's script state; `nil` or `{}` deletes the key. Hooks are stateless, so this is how a script remembers anything between ticks. Hashed for replays, not saved. |

### Tile Functions

Coordinates are tiles; layers are `ground`, `mask_1`, `mask_2`, `fringe_1`, `fringe_2`, `roof`. The queries work in every hook; the three changes are effects that need the `tiles` capability and, like every effect, apply after the hook returns (a `get_tile` in the same call still sees the old tile).

| Function | Parameters | Description |
|---|---|---|
| `world.get_tile` | `(mapId, x, y)` | The tile as `{ map_id, x, y, layers, attribute, attributes, tags, material, blocks, edited }`, or `nil` off the map. `layers.ground` is `{ tileset, x, y, frames, speed_ms, frame_step, roof_group, flip_x, flip_y, rotation }` (absent when the layer is empty). `attribute` is the main attribute, `{ type = "blocked" }`, `{ type = "warp", targetMapId, targetX, targetY }`... with the field names of a map file; `attributes` lists every attribute of the tile (main first, then its extras; empty for none). `tags` is a set (`tile.tags.door == true`) gathered from the tileset documents of every layer; `material` and `blocks` come from them too. `edited` is true when a script changed the tile. |
| `world.is_walkable` | `(mapId, x, y)` | True when a character could stand there: on the map, not blocked by its attribute (a locked key door or a whole resource node blocks) and no blocking world object. Creatures are not counted. |
| `world.find_path` | `(mapId, fromX, fromY, toX, toY, [maxNodes \| opts])` | A shortest walking path as a list of `{ x, y }` without the start, ending on the goal (empty when start and goal are the same; `nil` when unreachable). When argument 6 is a number (or omitted), runs four-way BFS up to `maxNodes` (default 4096, max 65536). When argument 6 is a table `{ max_nodes, diagonal, stop_distance, ignore_entities, ignore_objects, max_climb, max_drop, use_terrain_cost, terrain_costs }`, runs bounded deterministic A* (diagonal steps refuse corner cutting; `terrain_costs = { tag = cost }` overrides tileset tag weights `1..16`). |
| `world.next_step` | `(mapId, fromX, fromY, toX, toY, [maxNodes \| opts])` | Returns the immediate next step `{ x, y, dir }` from A* toward `(toX, toY)`, or `nil` when already there or unreachable. Accepts the same options table as `world.find_path` (`max_climb`, `max_drop`, `use_terrain_cost`, `terrain_costs`). |
| `world.flow_step` | `(mapId, fromX, fromY, goals, [maxRange])` | Queries a cached multi-source BFS flow field toward `goals` (array of `{ x, y }`, default range 64), returning `{ x, y, dir, dist }` or `nil`. |
| `world.line_of_sight` | `(mapId, x0, y0, x1, y1)` | True when no `blocked` tile or blocking world object stands on the straight line between the two tiles (the ends are not counted). The same answer both ways round. |
| `world.raycast` | `(mapId, x0, y0, x1, y1, [maxSteps])` | Walks an integer Bresenham ray from `(x0, y0)` toward `(x1, y1)` (default 128, max 512 steps) and returns `{ hit, x, y, last_open_x, last_open_y, steps }`, or `nil` if the map is missing. |
| `world.visible_tiles` | `(mapId, x, y, radius, [facing], [coneDeg])` | Deterministic 8-octant shadowcasting FOV around `(x, y)` (max radius 48), optionally clipped to a vision cone centered on `facing` (`"UP"`, `"DOWN"`, `"LEFT"`, `"RIGHT"`, diagonals) with half-angle `coneDeg` (1–180). Returns a list of `{ x, y }` in row-major order. |
| `world.turn_state` | `(mapId)` | Current turn/phase table `{ round, phase_index, phase, active_id, participants, ticks_remaining }` or `nil`. |
| `world.start_turns` | `(mapId, participants?, phase?)` | Starts a map's deterministic turn sequence (`TurnSystem`). Needs the `state` capability. |
| `world.advance_turn` | `(mapId)` | Advances to the next participant, phase, or round in a map's turn sequence (`TurnSystem`). Needs the `state` capability. |
| `world.end_turns` | `(mapId)` | Ends a map's active turn sequence and restores free action (`TurnSystem`). Needs the `state` capability. |
| `world.set_tile_highlights` | `(playerId, mapId, group, tiles)` | Sends tactical tile highlight overlays (`s_tile_highlights`). Needs the `visual` capability. |
| `world.clear_tile_highlights` | `(playerId, group?)` | Clears tactical tile highlight overlays (`s_tile_highlights`). Needs the `visual` capability. |
| `world.spawn_swarm` | `(mapId, opts)` | Spawns lightweight horde/swarm entities (`{ kind, sprite_id, x, y, count, spread, hp, speed, damage, radius }`). Needs the `state` capability. |
| `world.clear_swarm` | `(mapId, [kind])` | Clears lightweight swarm entities on `mapId` (optionally filtered by `kind`). Needs the `state` capability. |
| `world.swarm_count` | `(mapId, [kind])` | Returns the active count of lightweight swarm entities on `mapId` (optionally filtered by `kind`). |
| `world.physics_impulse` | `(entityId, vx, vy)` | Applies a deterministic kinematic velocity impulse to a player or NPC body (`SIDE_VIEW` / `BELT_Z`). Needs the `state` capability. |
| `world.physics_state` | `(entityId)` | Returns `{ vx, vy, altitude_px, grounded, on_ladder }` for an active kinematic body, or `nil`. |
| `world.reachable_tiles` | `(mapId, x, y, range, [opts])` | Returns reachable `{ x, y, cost }` entries within `range` steps (supports hex grids, `diagonal`, `ignore_entities`, `ignore_objects`, `max_climb`, `max_drop`, `use_terrain_cost`, `terrain_costs`). |
| `world.spawn_bullet_pattern` | `(mapId, opts)` | Emits deterministic free-flight bullet-hell/shmup volleys (`radial`, `ring`, `spread`, `fan`, `spiral`, `aimed`, `line`, `burst`) with optional `accel`, `turn_rate_deg`, `wave_amp`/`wave_freq`, `homing_target_id`/`homing_turn_deg`, `hit_radius_px`, `pierce`, and `scale_with_source` (true multiplies `damage` by the `source_id` monster's attack scaling: party size, tier, depth, variant, boss phase and enrage) (capped at 512 projectiles per map). Needs the `projectile` capability. |
| `world.set_tile` | `(mapId, x, y, layer, tile)` | Puts `tile` (`{ tileset, x, y, [frames], [speed_ms], [frame_step], [roof_group], [flip_x], [flip_y], [rotation] }`, `x`/`y` on the sheet; mirrored, then turned clockwise by 0, 90, 180 or 270) on that layer, or empties the layer when `tile` is `nil`. An unknown layer, a missing tileset or sheet position, or bad animation values are script errors. |
| `world.set_tile_attribute` | `(mapId, x, y, attribute)` | Replaces the tile's attribute: a name (`"blocked"`, `"none"`, `"npc_avoid"`, `"bank"`) or a table such as `{ type = "warp", targetMapId = 2, targetX = 5, targetY = 9 }` or `{ type = "slide", direction = "left" }`. `item_spawn` and `resource_node` cannot be set (their spawns are laid out when a map loads). |
| `world.restore_tile` | `(mapId, x, y)` | Puts the tile back as the map file has it. |

Tile changes are **runtime state**: every rule sees them at once (movement, monsters, warps, paths), they are hashed for replays and sent to clients, but they are never written to the map file. They last until `world.restore_tile`, `world.reset_map`, a new version of the map (an F1 edit or a changed map file on reload) or a server restart; a script that wants a lasting change keeps it in `world.set_state` or a world object and puts it back when it runs again.

### Content and State Queries (action combat)

| Function | Returns |
|---|---|
| `world.get_action_skill(id)` | The `action_skills` definition as a table (`startupTicks`, `hitboxes`, ...), or `nil`. Defaults are filled in; absent optional fields are `nil`. |
| `world.get_weapon_set(id)` | The `weapon_sets` definition (`entries`, `edges`, `inputBufferTicks`, ...), or `nil`. |
| `world.get_state(key)` | A table of the strings stored by `world.set_state`, or `nil`. Convert numbers with `tonumber`. |
| `world.state_keys(prefix)` | Sorted array of state keys starting with `prefix`. |
| `world.get_world_text(key)` | The world text (world string variable) `key`, or `nil`. |
| `world.world_text_keys(prefix)` | Sorted array of world text keys starting with `prefix`. |

Players, NPCs and range-query entities also carry `px` / `py`, the centre of the character in world pixels (a tile is 32).

