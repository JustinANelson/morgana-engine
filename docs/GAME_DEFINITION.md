# Game Definition (`game.json`): Data-Defined Stats and Vitals

**Status:** design agreed on 2026-11-08 and **fully implemented** (all six steps of section 9). The simulation, content, protocol and clients run from the definition; the neutral default is `BlankGame`, and the original hard-wired rules survive only as the `MorganaClassic` test fixture that the oracle tests compare against. This is phase 1 of the engine/game split in
[`PLUGIN_ARCHITECTURE.md`](PLUGIN_ARCHITECTURE.md) (direction: [ADR 0013](../wiki/decisions/0013_engine_game_split_and_lua_scripting.md)). The current reference for the file format is [the wiki page](../wiki/domain/game_definition.md); sections 3 to 8 below are the original design, kept for the reasoning, and may lag the code in small details.

## 1. Decisions

| Question | Decision |
| :--- | :--- |
| Formulas in phase 1? | **Yes, a small expression language** in `game.json` (max vitals, regeneration, damage, crit and dodge chance, XP curve). Lua plugs into the same slots in phase 2. |
| Number model | **Integers only (fixed-point).** No floating point anywhere in rules. |
| Where it lives | `<data dir>/game.json`, next to `server.json`. If the file is absent the engine default **`BlankGame`** definition is used (updated 2026-11-14; Morgana Classic is now a test fixture). A game folder carries its own (`games/blank/game.json`). |
| Old data | **No migration.** The project is pre-release: old files are rejected with a clear message, and the starter world, fixtures and golden replay are regenerated. |

Consequences of integers-only (checked against today's numbers, so the classic game does not change):
* **XP curve:** today `round(100 * level^1.65)`. A table in `game.json` holds the 99 values generated once from that formula, so XP needed is identical.
* **Crit damage:** today `round(base * 1.5)` with a floor of 2. For whole numbers `base`, `(3*base + 1) / 2` equals it exactly (even bases are exact; odd bases round the half up, as `roundToInt` does).
* **Everything else already uses integer arithmetic** (truncating division such as `agi/3`).

Defaults assumed, open to change (section 11): load at startup only (no hot reload); level and XP stay engine concepts; gold stays an item.

## 2. Scope

In: attributes, vitals, progression and combat formulas as data; characters, items, spells, classes, NPCs and status effects refer to them by id;
the protocol and client HUD and editors become generic.
Out (later phases): Lua formulas, status effects as data, replaceable combat, a `games/` directory layout, plugin-defined content types.

## 3. The file

```json
{
  "schemaVersion": 1,
  "id": "example",
  "name": "Example Game",
  "attributes": [
    { "id": "str", "name": "Strength",     "short": "STR", "base": 5, "floor": 1, "allocatable": true },
    { "id": "def", "name": "Defense",      "short": "DEF", "base": 5, "floor": 1, "allocatable": true },
    { "id": "int", "name": "Intelligence", "short": "INT", "base": 5, "floor": 1, "allocatable": true },
    { "id": "agi", "name": "Agility",      "short": "AGI", "base": 5, "floor": 1, "allocatable": true },
    { "id": "vit", "name": "Vitality",     "short": "VIT", "base": 5, "floor": 1, "allocatable": true }
  ],
  "vitals": [
    { "id": "hp", "name": "Health",  "short": "HP", "color": "#dc2626", "role": "life",
      "max": "max(10, 80 + level*20 + vit*12 + str*3 + bonus)",
      "regen": { "everyTicks": 40, "amount": "max(1, vit/3)" } },
    { "id": "mp", "name": "Mana",    "short": "MP", "color": "#2563eb",
      "max": "max(0, 30 + level*10 + int*10 + bonus)",
      "regen": { "everyTicks": 40, "amount": "max(1, int/3)" } },
    { "id": "sp", "name": "Stamina", "short": "SP", "color": "#16a34a",
      "max": "max(10, 80 + level*5 + agi*6 + vit*4 + bonus)",
      "regen": { "everyTicks": 40, "amount": "max(2, agi/2)" } }
  ],
  "progression": {
    "maxLevel": 100,
    "xpTable": [ 100, 314, 613, 985, 1423, 1923, ... ]
  },
  "combat": {
    "melee":  "raw = a.str*2 + weapon + a.agi/3; mit = d.def + armor/2 + d.vit/4; base = max(1, raw - mit); crit ? max(2, (3*base + 1)/2) : base",
    "ranged": "raw = a.agi*2 + a.str/2 + weapon + ammo; mit = d.def + armor/2; base = max(1, raw - mit); crit ? max(2, (3*base + 1)/2) : base",
    "spell":  "raw = max(1, basePower + (scales ? a.int*2 + a.vit/4 : 0)); heals ? raw : max(1, raw - (d.int/2 + d.def/2))",
    "critChanceBp":  "clamp(250 + a.agi*35, 100, 5000)",
    "dodgeChanceBp": "clamp(300 + (d.agi - a.agi)*30, 100, 4000)"
  }
}
```
(The XP table above is abbreviated; the real one lists 99 values, entry *n* is the XP needed to go from level *n* to level *n + 1*. The first
values shown were computed independently; the committed table will be generated once from today's Kotlin formula and checked against it in a test.
I verified that no entry is near a rounding tie, and that `(3*base + 1)/2` equals `round(base * 1.5)` for every `base` from 1 to 99,999.)

### Attributes
| Field | Meaning |
| :--- | :--- |
| `id` | Lowercase identifier (`[a-z][a-z0-9_]*`), unique, not a reserved word (section 4). Used everywhere data refers to the attribute. |
| `name`, `short` | Display name and the short label for the HUD. |
| `base` | Default base value for a new character when its class does not set one. |
| `floor` | Minimum **effective** value (today every effective stat is floored at 1 after equipment and status modifiers). |
| `cap` (optional) | Maximum effective value. Default: an engine hard cap of 1,000,000, which keeps all arithmetic in range. |
| `description` | One or two sentences on what the attribute does, shown in the Character window when the player selects it. Optional. |
| `allocatable` | The player may spend stat points on it (`AllocateStatPoint` adds 1 to the base value per request, as today). |

**Effective value** of an attribute = `base + equipment bonuses + status modifiers`, then clamped to `floor` and `cap`.

### Vitals
| Field | Meaning |
| :--- | :--- |
| `id`, `name`, `short`, `color` | As for attributes; `color` is the HUD bar color. Array order is display order. |
| `role` | `"life"` on **exactly one** vital: damage hits it and reaching 0 means death. The engine never mentions "hp" itself. |
| `max` | Formula for the maximum. Variables: `level`, every attribute id (effective), and `bonus` (sum of that vital's max-bonuses from equipment). |
| `regen` | `everyTicks` (interval) and `amount` (formula over `level` and attribute ids). Omit for no regeneration. |

Today's rules that carry over: current value is clamped to `0..max`; a respawn or level-up refill sets every vital to its max; healing and damage never exceed the bounds; spell costs are paid from vitals other than the life vital (checked at load).

### Progression
`maxLevel` (1 to 1000) and **exactly one** of `xpTable` (a list of `maxLevel - 1` positive, non-decreasing numbers; entry *n* counting from 0 is the XP to go from level *n + 1* to *n + 2*) and
`xpExpr` (a formula over `level`, which must give at least 1 at every level). Everything is plain JSON (no string-or-object unions), so the schema stays simple.

### Combat
Each entry is one formula string. A multi-step formula writes `name = expression;` steps before the final expression (section 4), as in `melee` above.
Variables: `a.<id>` and `d.<id>` (effective attributes of attacker and defender), `weapon` (attack damage), `armor` (defender armor), `ammo`
(ranged), `crit` (0 or 1), `basePower`, `scales` (0 or 1, the spell's "uses the scaling term" flag; replaces `scalesWithInt`), `heals` (0 or 1).
Results of damage formulas are clamped by the engine to `1..1,000,000` and chance formulas to `0..10,000` basis points, as today.
`damageTaken` (optional, default `damage`) is what a player takes from any hit a monster lands: `damage` (the hit), `armor` (of the gear worn, with
+ levels) and `d.<id>` (the player's attributes), at least 1. Example: `damage * 100 / (100 + armor * 3 + d.arm)`. A monster's bullet meets no armour without it.

### Loot (optional)
`"loot": { "rarities": [ ... ], "affixes": [ ... ] }` turns on Diablo-style random item properties: gear that drops from monsters or lies on
generated floors rolls a rarity (weight, minimum item level, affix count, colour, sell-price multiplier) and that many affixes (a bonus to an
attribute, a vital's maximum, weapon damage or armour, with a value range, weight, item-level band and allowed slots). An item opts out with
`"rollAffixes": false`. Without the section nothing rolls. Full format and rules: `wiki/systems/loot_and_affixes.md`.

## 4. Expression language

A formula is a pure function of its inputs: no state, no loops, no strings, no randomness, no time.

* **Values:** 64-bit integers only. Comparisons and logic return 0 or 1; any non-zero value is "true".
* **Operators** (high to low precedence): unary `-` `!`; `*` `/` `%`; `+` `-`; `<` `<=` `>` `>=`; `==` `!=`; `&&`; `||`; `c ? x : y`.
* **Division and remainder** truncate toward zero (the Kotlin/Java rule, so `agi/3` matches today).
* **Functions:** `min(a, b, ...)`, `max(a, b, ...)`, `clamp(x, lo, hi)`, `abs(x)`, `mulDiv(a, b, c)` (`a*b/c`, truncating, with an exact intermediate product so only the final result must fit), `pow(base, exp)` (integer `exp` from 0 to 16), `isqrt(x)` (integer square root).
* **Overflow, division by zero and out-of-range `pow`** are errors, never wraparound. The validator trial-evaluates every formula at the attribute and level extremes to catch them at load; a runtime error fails that single action deterministically and is logged.
* **Reserved names** (cannot be attribute or vital ids): `level`, `bonus`, `a`, `d`, `weapon`, `armor`, `ammo`, `crit`, `basePower`, `scales`, `heals`, and the function names.
* **Limits:** a formula has at most 1000 characters, 200 parts, 16 steps and 40 levels of nesting. Evaluation cost is therefore bounded and identical on every run, so it can run inside the tick and in replay.
* **Steps:** `name = expression;` before the final expression, at most 16, each usable by what follows; a step name may not be a variable, a function or a reserved name.
* **Names:** `identifier` or `prefix.identifier` (`a.str`). **Phase 2:** a Lua function will be accepted wherever a formula is, with the same inputs (the file syntax for that is decided then).

## 5. How data and state refer to it

| Thing | Today | With a game definition |
| :--- | :--- | :--- |
| Character | `baseStats: Stats`, `vitals: Vitals` (hp/mp/sp and max) | `attributes: {id: base}`, `vitals: {id: {cur, max}}` |
| Class | `baseStats` | `baseAttributes: {id: n}` (missing ids use the attribute's `base`); `statPointsPerLevel` stays |
| Item | `statBonuses`, `statReq`, `bonusMaxHp/Mp/Sp`, `restoreHp/Mp/Sp` | `attributeBonuses`, `attributeReq`, `vitalMaxBonuses`, `restore` (each `{id: n}`) |
| Spell | `mpCost`, `spCost`, `scalesWithInt` | `costs: {id: n}`, `scales: Boolean` |
| NPC | `stats`, `maxHp` | `attributes: {id: n}`, `vitals: {id: max}` (life vital required) |
| Status effect | `statModifier: Stats` | `attributeModifiers: {id: n}` |
| Protocol | `hp/maxHp/mp/...` fields | `vitals` map; the definition itself is sent at login (protocol version bump) |
| Client | fixed HP/MP/SP bars, five stat rows | a bar per declared vital, a row per attribute with `+` for allocatable ones |
| F1 editors | "Bonus STR / INT / AGI", "Restore HP/MP", "MP cost" | rows generated from the definition |
| Hooks | `FormulaOverrides` over `Stats` | removed; the `combat` and `progression` blocks (and Lua in phase 2) replace it |

Content definitions that change shape get `schemaVersion: 2`; version-1 files are rejected with a message naming the file and the new format.

## 6. Validation at startup
Strict parse (unknown fields are errors), then: unique identifier-safe ids shared by attributes and vitals; no reserved names; exactly one `life` vital;
`everyTicks` from 1 to 100000; `#rrggbb` colors; every formula parses and uses only variables available in its slot; limits; attribute
`0 <= floor <= cap <= 1,000,000` and `base` within `0..cap`; exactly one of `xpTable` / `xpExpr`, a table of `maxLevel - 1` entries that are positive and not
decreasing; **trial evaluation** of every formula at the extremes of its inputs (and a few values in between) finds no overflow or division by zero; content files
only reference declared ids (`ContentValidator` gains these cross-reference checks in step 4). Every problem is reported, each with a JSON pointer. A bad `game.json` stops startup with a message, like `server.json` does today.

## 7. No migration: what is regenerated
* The starter world and `StarterWorldSeeder` output, committed test fixtures, and `docs/schemas/*`.
* The golden-master replay baseline. Its state hash covers the old structure, so a new baseline is recorded after the refactor.
* The wiki pages that describe stats, vitals, formulas and the hook API, and the client and editor pages.
Existing local `server-data/` worlds stop loading until recreated (`seedWorld`); the repository's own data is ignored by git.

## 8. Test plan
* **Oracle test (equivalence):** keep a copy of today's `StatFormulas` in test code as a reference. For many generated inputs (all attribute and
  level ranges, both crit values, healing and damage), the Morgana Classic expressions must give exactly the oracle's result, and the XP table must
  match `xpRequiredForNextLevel` for every level.
* **Evaluator tests:** precedence, truncating division, every function, overflow and division-by-zero errors, node and step limits, and determinism
  (the same inputs give the same result across runs and across a recorded replay).
* **Definition tests:** each validation rule, plus a malformed-file test per rule that checks the message.
* **Behavior tests:** the existing combat, regeneration, level-up, respawn, equipment and spell-cost tests, rewritten against ids, must pass with the
  same numbers; a second, deliberately different game definition (different attributes and vitals) runs through login, a fight and a save and load.
* **Wire and client:** protocol round trip of the definition and vitals map; the HUD builds from the definition (tested without GL where possible).

## 9. Implementation order
1. **Model, loader, validation, built-in Morgana Classic, exported schema, `gameDefinition` tool** (done).
2. **Expression language** (parser and evaluator, with the validator doing the static checks) and the oracle tests (done).
3. **Domain refactor:** attribute and vital maps in state; combat, inventory, regeneration, level-up, respawn, equipment and status effects read the definition; remove `Stats`, `Vitals`, `StatFormulas` and `FormulaOverrides`.
4. **Content:** definitions, validator checks, seeder, F1 editors, schemas.
5. **Protocol and clients:** send the definition, vitals map, generic HUD and editors.
6. **Replay baseline and docs:** regenerate the golden replay, update the wiki, remove the dead code. (steps 3 to 6 done)

## 10. Implementation notes (steps 1 and 2)
* Code: `com.morgana.domain.game` in `:core-domain` (`GameDefinition`, `Formula`, `GameDefinitionValidator`, `CompiledGame`, `MorganaClassic`); `GameDefinitionLoader` in
  `:server-persistence`; the `game` command in `ContentTool` (`.\gradlew.bat :server-app:gameDefinition`, with `-PcontentArgs="--write"` to create an editable `game.json`).
* The schema is `docs/schemas/game.schema.json` (drift-tested like the content schemas).
* Tests: `FormulaTest`, `GameDefinitionValidatorTest`, `MorganaClassicOracleTest` (`:core-domain`), `GameDefinitionLoaderTest`
  (`:server-persistence`), `GameCommandTest` (`:server-app`). The oracle test proves Morgana Classic equals the original rules over tens of thousands of generated
  inputs, every XP level, and every small critical-damage case. `OracleMatchesOriginalCodeTest` and `StatFormulas` were removed in step 3.

## 11. Details still open (proposed defaults)
1. `scalesWithInt` becomes a neutral `scales` flag; the formula decides which attributes it uses. *(default: yes)*
2. `FormulaOverrides` is removed in phase 1 rather than adapted, since no plugin uses it and Lua replaces it. *(default: remove)*
3. Spell costs may not name the life vital. *(default: yes, validated)*
4. A runtime formula error fails only that action and is logged, deterministically. *(default: yes)*
5. `level` and XP stay engine concepts; gold stays an item. *(default: yes)*
6. Operators and functions in section 4 are the full set for now; adding one later is a compatible change. *(default: yes)*
7. Whether a second, different test game belongs in the repository permanently as a fixture for the engine. *(default: yes, small)*

## 12. The game's own HUD (`hud`)

Optional. Without it the built-in HUD is unchanged. With it a game adds any number of panels, **readouts** (what the player
sees) and **buttons** (what the player does), and switches off the built-in pieces it replaces. Readouts and buttons are
separate lists: a readout never reacts to input, and a button shows data only by naming a source. The schema is
`HudDefinition`; every name is checked at startup.

```json
"hud": {
  "hide": ["hotbar", "action_ring", "touch_buttons"],
  "panels": [
    { "id": "gun", "anchor": "bottom_right", "x": 8, "y": 90 },
    { "id": "keys", "anchor": "bottom", "direction": "row", "wrap": 5 }
  ],
  "readouts": [
    { "id": "ammo", "panel": "gun", "source": "var:ammo", "label": "Ammo", "style": "pips", "max": 6 },
    { "id": "life", "panel": "gun", "source": "vital:hp", "style": "bar", "color": "#c03030" }
  ],
  "buttons": [
    { "id": "fire", "panel": "keys", "label": "Fire", "action": "command:/fire", "key": "G",
      "badge": "var:ammo", "enableWhen": "var:ammo" },
    { "id": "bag", "panel": "keys", "label": "Bag", "action": "open:inventory", "key": "B" }
  ]
}
```

**Panels**: `id`; `anchor` (`top_left`, `top`, `top_right`, `left`, `center`, `right`, `bottom_left`, `bottom`,
`bottom_right`, or `unit_frame`: just under the player's status frame, where several such panels stack and the party
frames and quest tracker move down to make room); `x`, `y` offsets; `direction` (`column` or `row`); `wrap` (widgets per line, 0 never wraps); `spacing`;
`background`; `showOn` (`all`, `desktop`, `touch`). A panel lists its readouts first, then its buttons, each in file order.

**Readouts**: `id`, `panel`, `source`, `label`, `style` (`text`, `bar`, `gauge`, `pips`), `max` or `maxSource` (needed by
`bar`, `gauge` and `pips` unless the source is `xp` or a vital), `color`, `width`, `height`, `showWhen`, `valueNames` (on a `text`
readout: the words to show for the values 0, 1, 2, ...; a value outside the list shows as a number). A `bar` writes its
label on a line above it; a `gauge` is a slim bar with "Label value/max" written inside it (no extra line; its rim glows
while it is full). Pips draw at most 60.

**Buttons**: `id`, `panel`, `label`, `action`, `key`, `icon` (item icon id), `badge` (a source), `showWhen`, `enableWhen`,
`width`, `height`, `color`, `shape` (`rect`, or `round`: a disc as wide as the smaller of `width` and `height`, like the
touch buttons; one with an `enableWhen` glows while it holds). A button whose `enableWhen` does not hold is drawn dimmed.

**Sources**: `level`, `xp`, `points`, `name`, `map`, `position`, `ping`, `fps`, `combat`, `town`, `vital:<id>`,
`attribute:<id>`, `var:<name>`, `switch:<name>`, `text:<name>`, `item:<item id>` (how many are carried), `spell:<spell id>` (1 when the character knows that spell, so one button list can serve every class), `clock:<part>` (the game clock, needs a `clock` section: `date` "Spring 3", `season`, `day` of the season, `year`, `time` "07:30", `hour`, `phase` Night/Dawn/Day/Dusk, `light` 0-1000, `night` 1 at night; text parts compare by number: `season` 1 for the first, `time` minutes since midnight). With `clock.dayNight` the C++ client lights outdoor maps from the clock instead of the player's Day/Night setting. `showWhen` and
`enableWhen` are conditions: a source alone holds while it is above zero (or on, or non-empty text); a source compared
with a whole number holds while the comparison does (`var:link>=100`, `vital:mp<10`, `level==5`; operators `>=`, `<=`,
`==`, `!=`, `>`, `<`). `combat` is 1 on a map meant for fighting (any `moral` but
`SAFE_ZONE`, or a safe zone with monsters on it) and `town` is 1 everywhere else, so a button can belong to one or the other;
the client also puts its touch combat buttons (attack, target, skills) and desktop combat dock away in towns.

**Actions**: `command:/...` (a slash command, normally one a script registered with `register.command`);
`do:` `attack`, `interact`, `pickup`, `jump`, `run`, `potion`, `target`, `stance`, `more`; `open:` `menu`, `character`,
`inventory`, `spells`, `quests`, `crafting`, `party`, `guild`, `friends`, `mail`, `market`, `mastery`, `bestiary`, `pets`,
`minimap`, `world_map`, `settings`, `controls`, `menu` (the phone's Menu drawer; the Settings window in the native desktop client), `chat` (while a button with `open:chat` is on screen, the touch layout's own Chat button is not drawn); `spell:<id>`; `item:<id>`; `hotbar:1` to `hotbar:10`; `input:`
`LMB`, `RMB`, `SPACE`, `Q`, `TAB`, `F` (action combat).

**Keys**: `A`-`Z`, `0`-`9`, `F2`-`F12`, `SPACE`, `TAB`, `ENTER`, `BACKSPACE`, `INSERT`, `DELETE`, `HOME`, `END`, `PAGE_UP`,
`PAGE_DOWN`, `MINUS`, `EQUALS`, `COMMA`, `PERIOD`, `SLASH`, `SEMICOLON`. `F1` and `Esc` stay with the engine. A key works
whatever the panel's `showOn`, takes priority over the engine's binding while its button's `showWhen` holds, and does
nothing (without falling through) while `enableWhen` does not.

**Hiding**: `status`, `menu_dock`, `corner_buttons`, `menu_button`, `hotbar`, `action_ring`, `touch_buttons`, `minimap`,
`chat`, `target_frame`, `quest_tracker`, `party_frames`, `dungeon_hud`, `gm_bar`, `toasts`, `tips`, `link_quality`,
`low_hp_warning`, `movement_stick`, or `all` (everything except `movement_stick`, which a phone needs to walk). Hiding
`menu_dock`, `corner_buttons` or `menu_button` requires an unconditional `open:menu` button on a panel shown everywhere.

**Custom data**: a script command changes what a readout shows with `world.set_variable(player.id, name, value)` (needs the
`progression` capability) and reads it back as `player.variables.name`.

Not covered: the contents of the built-in windows (inventory, quests and so on), world-space markers (name plates, health
bars over heads) and the lost-connection banner. There is no `F1` form for `hud`; it is edited as JSON.

## 13. The client's controls and menus (`ui`)

The client is the same program for every game and knows none of them. What it shows comes from `ui` (`UiProfile`,
`UiClientRules.kt`), which the server validates at startup and sends at sign-in. A field left out keeps a plain default, so a
new game never inherits another game's commands, words or screens.

| Field | Default | Meaning |
|---|---|---|
| `combat`, `spells`, `hotbar`, `minimap`, `chat`, `party` | `true` | `false` removes that part: attack and skill buttons, the Skills window, quick slots, minimap, chat, the Social window |
| `skin` | `classic` | Look of the panels: `classic`, `terminal`, `cozy`, or `tactical`. `cozy` is light: cream cards with brown words, and HUD buttons that have an `icon` show it large on a card. The character screen uses it too |
| `camera`, `cameraYawDeg`, `cameraLock` | `flat`, `0`, `false` | Starting camera; locked, the player cannot tilt or turn it by any control |
| `cameraYawSnapDeg` | `0` | After the player turns a tilted camera and lets go, it settles on the nearest multiple of this many degrees (0 to 180) from `cameraYawDeg`; 0 leaves it where it is. Use the step of the tilesets' `standeeTurns` ([tilesets](../wiki/content/tilesets.md)), for example 45 with eight views |
| `cameraPerspective` | `100` | How much the tilted views shrink with distance, in percent: 100 is a wide lens, 0 keeps parallel lines parallel like an isometric picture. Use a low value with standees ([tilesets](../wiki/content/tilesets.md)) |
| `backdropHex` | empty | `#RRGGBB` shown beyond the edge of outdoor maps in the tilted views (a meadow green, a sea blue); empty shows sky and empty space |
| `zoom` | `auto` | Starting zoom: `auto`, `fit`, `half`, `0.75x`, `1x`, `1.5x`, `2x`, `2.5x`, `3x` |
| `fightOn`, `fightRangeTiles` | `wilds`, `8` | Where combat controls show: `wilds` (maps that are not a safe zone), `near_enemies` (also within the range of a monster), `everywhere`, `never`. It only shows or hides controls; the map's `moral` still sets the rules |
| `chatOn`, `tapToWalkOn` | `everywhere`, `town` | `everywhere`, `town`, `wilds` or `never` |
| `minimapSightTiles`, `minimapRevealVariable` | `0`, none | Away from town, hide what is farther than this (0 shows all) until the character variable holds the map's id |
| `townLabel`, `wildsLabel`, `ghostTitle`, `ghostText` | client's words | Line under a map's name on arrival; heading and advice for a fallen player |
| `ghostReturnButton` | none | Id of the `hud` button offered to a fallen player; none opens the bag |
| `sceneMode` | `world` | Primary viewport mode: `world` (standard rendered map) or `ui_only` (dark backdrop, map and world HUD hidden for menu/card/VN games) |
| `cameraMode`, `freePanSpeedTilesPerSec` | `follow`, `12` | Default camera mode: `follow` (tracks player) or `free_pan` (WASD/arrows pan independently at 1–64 tiles/sec) |
| `multiSelect` | `false` | Enables marquee box selection, Shift-click toggle, and right-click `c_unit_order` packets |
| `twinStickAim` | `false` | Enables right-stick gamepad aiming and auto-fire on right-stick deflection. The character faces its aim (stick, touch or mouse pointer) while it walks another way, so give it art for `sprites.directions: 8`. The HUD keeps the middle of the screen clear: tips under the status box, no empty quick slots, and a bar at the top for an NPC with an `encounter`, marked at its phases |
| `cameraYawFollow`, `cameraYawFollowSpeed` | `none`, `1.8` | Automatic camera yaw following in tilted/steep views: `none`, `move`, `aim`, or `hybrid` (aim while firing, else move), at 0.2–10.0 rad/sec |
| `buttonLabels` | client's words | `attack`, `target`, `talk`, `open`, `shop`, `loot`, `use`, `dash`, `ultimate`, `locked`, `menu` |
| `buttonIcons` | none | Item icon ids for the touch layout's context button by what it does: `target`, `talk`, `open`, `shop`, `loot`, `use`, for example `{"talk": 907}`. In the `cozy` skin that button is a cream card like the HUD's; the other skins put the icon on their disc |
| `menu` | everything | `hide` (entry ids, such as `market`, `map` or `crafting`; Crafting shows only in a game with a recipe that works `ANYWHERE`), `labels` (entries, headings, `settings`, `logout`, `desktop`), `marketOn`. `mute`, `fullscreen` and `touch` keep their on/off words |
| `commandWheel` | none | A round button that opens up to 6 slash commands, with a key, a condition (`showWhen`) and a badge |
| `desktop` | none | Browser client only: a computer desktop over the game with mail, news, a board, objectives and settings |

The hidden pieces of the HUD are listed in `hud.hide` (section 12). `layout: classic` is accepted but the C++ client always
draws the ring.

What a player changes (minimap, zoom, camera, chat fade, auto-loot, auto-gather, auto-potion) is saved on their device under
the game's `id`. Sound, accessibility, language and controller settings apply to every game.

## 14. NPC pathfinding (`combat.npcs`) and multi-tile / ticking world objects (`worldObjects`)

- **`combat.npcs.pathfinding`** (default `false`): enables bounded deterministic A* routing for chasing monsters (`pathfindMaxNodes` 16–4096, default `256`; `pathfindRepathTicks` 1–100, default `8`).
- **`combat.npcs.requireLineOfSightAggro`** (default `false`): requires clear line-of-sight before aggressive monsters acquire a player.
- **`exploration`**: optional `lineOfSightFog` (default `false`), `visionRadiusTiles` (2–32, default `8`), `hideEntitiesOutsideLos` (default `false`, server withholds players/NPCs outside radius and LOS), `shroudMemory` (default `true`, dim remembered tiles), and `safeZonesFullVision` (default `true`).
- **`worldObjects.kinds[]`**: optional `widthTiles` / `heightTiles` (1–16, default `1`, anchored top-left; `farming.soilKind` stays 1×1), `tickIntervalTicks` (0–72000, default `0`), and `behavior` (`kind`: `"turret"`, `"aura"`, `"producer"`, or `"decay"`, with `rangeTiles`, `damage`, `amount`, `vitalId`, `target`, `animationId`, `outputKey`, `outputAmount`, `outputCap`, `readyLook`).
- **Map `parallax[]`**: up to 8 scrolling background/overlay layers drawn from `assets/pictures/<asset>.png` with `scrollX`/`scrollY` (-4..4), `driftX`/`driftY` (-512..512 px/sec), `alpha` (0..1), `above` (draw over fringe/lighting), and `repeatX`/`repeatY`.
- **Event commands `screen_effect` & `camera_control`**: trigger `flash`/`fade_out`/`fade_in`/`tint`/`shake`/`letterbox`/`clear` and switch camera between `follow`/`point`/`npc`/`rail`/`free`/`zoom`/`reset` (`s_screen_effect`, `s_camera_cmd`).
- **`turns`**: optional deterministic turn/phase engine (`enabled`, `turnDurationTicks` 10–72000, `phases` 1–16 unique names, `blockActionsOffTurn`, `autoAdvance`) paired with `s_turn_state`, `s_tile_highlights`, and `c_unit_order`.
- **`swarm`**: optional lightweight horde/swarm entity engine (`enabled`, `maxEntitiesPerMap` 1–4096, `contactDamageCooldownTicks` 1–200, `separationRadiusTiles` 0.1–4.0, `defaultSpeedTilesPerSec` 0.1–30.0) synced via `s_swarm` and driven by `world.spawn_swarm`, `world.clear_swarm`, and `world.swarm_count`.
