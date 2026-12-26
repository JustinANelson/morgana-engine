# Morgana Scrimmage Changelog

## 0.5.0 — 2026-12-25
Needs a Morgana Engine with `combat.damageTaken`, `tuning.shieldStatusBlocksPercent`, HUD `valueNames` and `world.remove_item` with a slot. An older server refuses this `game.json`.

### New
- Salvage: the Upgrade Bench and every Extraction Beacon break spare gear down into Salvage Cores. A piece gives 1 core, more for its quality (Modded 3, Prototype 6, Mythic 15), plus half of the cores its + levels cost. Worn gear is never listed; anything better than plain asks first; "All plain gear" takes the rest at once.
- The Threat shows under the status box: the one set for the next run in the hub, and the sector's own in a run.

### Fixes
- Defense did nothing against machines: their bullets ignored it and their blows never used it, so helmet, armor and boots upgrades were wasted. Now each point makes Hull last about 3% longer (`combat.damageTaken`). Measured on the Warden: 14 a hit in plain gear, 9 with everything at +5.
- Shield Overcharge spent Energy and did nothing. It now cuts damage by 40% for 10 seconds.
- A skill pressed while holding fire was often dropped. It now always goes off, and on touch it aims at the machines nearest your aim.
- Item tips count + levels, quality and bonuses.

### Balance
- Weapon skills hit two to four times harder, start almost at once and cost less Energy, on slightly longer cooldowns. Holding fire and using both skills deals about 30% more to one target than holding fire alone, and 45 to 120% more to three (before: from 29% less to 43% more, depending on class and target).
- Mend repairs more, EMP Pulse hits much harder. New tip about skills at level 2.
- Warden 24,000 HP (was 18,500), Overlord 27,000 (was 20,000), to keep boss fights as long as they were. Players deal 15% to each other (was 20%), so an arena kill takes about 5 s.

## 0.4.0 — 2026-12-25
Needs a Morgana Engine of 2026-12-25 or later with `spell:<id>` HUD sources and attribute descriptions. An older server refuses this `game.json`.

### Easier to learn
- New tips in order of need: the hub, new gear, stat points, tier 2 weapons at level 3, low Hull, falling. Tips name the menu to open.
- Every item says what it does, how to use it and who it is for. Attributes explain what a point gives.
- Suit abilities (Mend, Shield, Revive, EMP) have buttons under the status box and keys R, F, T, X. Until now no player could use them.
- A fallen marine gets Get up here and Return to hub buttons; the old tip said to type a command, but chat is hidden in sectors.
- Commander Kira lists what each contract pays and what each threat level does, and refuses a contract or threat above your level (before, it said yes and nothing told you). Arena Marshal Rex says what a match pays.
- The three classes say how they play and which abilities they have, on the character creation screen.
- Market and Map entries are hidden (the game has neither), and the Character window shows only the four slots that exist.

### New
- Upgrade Bench (`npc_020`, beside Vance): raises worn gear to +5 (+2 damage or +1 defense a level) and to a better rarity with new random bonuses, for Salvage Cores and Credits. It never fails. Costs are in `scripts/main.lua` and `gearUpgrade`.
- Armor and boots drop from turrets, Sentry Mechs, Lancers, bosses and sector floors; before they came only from the shop, so their better rarities could not be found. The Warden can drop the Rail Sidearm. Vance sells Mag Boots.

### Balance
- Weapons are limited to their class (another class got no skills from them). Tier 2 recipes need level 3, like the weapons.
- Warden 18,500 HP (was 16,000). Rapid Sidearm 108% damage (was 90%): Recon took about 15% longer than the other classes on bosses.
- A bot that never misses needs 27 to 41 s for a boss at level 1, 25 to 35 s at level 5, 34 to 43 s on Hard with upgraded gear at level 6, about 50 to 60 s on Nightmare at level 10. A player hits less often, so expect about half as long again.
- Expected from a full clear: Sector 1 about 12 cores and 620 Credits, Sector 2 about 23 cores and 1,040 Credits, plus gear to wear or sell.

### Fixes
- Reactive Plating and Flux Capacitor now give their Hull and Energy (engine fix).
- `npc_003` held a byte that was not UTF-8.

## 0.3.0 — 2026-12-25
Needs a Morgana Engine with client 0.56.0 or later (facing follows the aim, `compact` windows).

- Characters face where they aim. All four rows of the old marine sheets showed the same front view, so the marine always seemed to face down. Marines, crew, drones, turret and mechs (`sprites` 1, 2, 3, 10, 11, 101 to 105) are redrawn from solid models in eight directions (`sprites.directions` 8), with walk, attack, cast, jump and hurt frames for each. Consoles, crates and barrels (12, 13, 16, 17) got the four extra rows as copies.
- `tools/render_sprites.py` draws those sheets. It writes only to the folder given with `--out`; copy a sheet into `game/assets/sprites` by hand.
- The run upgrade window shows three upright cards with icons and is only as tall as they need; the beacon's window is compact too.

## 0.2.0 — 2026-12-25
Needs Morgana Engine `2ca6256b` or later (new combat and run rules).

### Combat fixes
- Critical hits deal 1.5x damage (they dealt none extra). Shots are reduced by the target's Plating (`combat.projectilesUseTargetDefence`).
- Grenades, blasts and arcs hit players in PvP (`combat.areaSkillsHitPlayers`); they passed through them before.
- Arc-Tech: Arc Bolt scales with Tech, and has the follow-up shot the other classes had (`action_skill_025` Forked Arc).
- Turret and boss bullets grow with squad size, tier, level, depth and phase (`scale_with_source`).
- Barrels and crates no longer spawn in arenas. Barrels hurt players (40). Crates broken by a barrel drop their loot.

### Balance
- PvP damage is 20% (`combat.pvpDamagePercent`): a level 1 duel takes about 5 s of hits, was under 1 s.
- Warden 16,000 HP (was 420), Overlord 20,000 (was 760), before sector scaling. A level 1 bot that never misses needs about 31 s for the Warden and 40 s for the Overlord at depth 2.
- Sector `percentPerLevel` 15 -> 8: at 15 a level 1 squad met the Overlord at 10% strength.

### New
- Three-phase bosses with marked ground attacks, summoned drones, denser patterns and a 3-minute enrage (`encounter` in `npc_014`, `npc_015`; spells 10 to 13).
- Lancer Drone (`npc_018`): keeps its distance, shows a sight line, then fires one fast bolt.
- Run upgrades: after each boss every squad member picks one of three (`boons`), lasting until the run ends. Closing the window keeps the offer: the beacon shows the same three again.
- Endless sectors: Sector 2 leads back to Sector 1, and each floor adds 20% (`runs.countRepeatFloors`, `percentPerDepth`). An Extraction Beacon (`npc_019`) appears by each fallen boss to go home.
- Contracts are picked from a list and can be repeated a minute after handing them in.
- Tutorial tip and README no longer mention an `F` skill.

## 0.1.3 — 2026-12-25
- Replaced non-interactive decorative barrels and crates in Sector 1 (`map_002.json`) and Sector 2 (`map_003.json`) with shootable **Explosive Fuel Barrels** (`npc_016.json`, `sprites/16.png`) that detonate in 3.5-tile chain reactions for 85 damage, and **Smashable Salvage Crates** (`npc_017.json`, `sprites/17.png`) that drop Credits, Med-Stims, Energy Cells, or Salvage Cores.
- Added `"state"` capability and `uiHeights` entries for sprites `16` and `17` in `game.json`.
- Upgraded Supply Cache (`npc_id 8`) and Med-Bay Console (`npc_id 7`) with responsive `register.npc_talk` handlers (sound, burst FX, floating loot/heal text, one-time consumption on caches, 10s recharge cooldown on consoles).
- Required `world.line_of_sight` before Defense Turrets and Bosses fire bullet patterns.

## 0.1.2 — 2026-12-25
- Switched `ui.skin` from `terminal` to the new `tactical` skin (matte carbon-obsidian, chamfered corners, Signal Orange rails, circular radar, tactical dual-stick mobile shell).
- Marked barrel (`0,1`) and crate (`1,1`) decorations as `"standing": true` in Sector 1 (`map_002.json`) and Sector 2 (`map_003.json`) so they stand upright in 2.5D.
- Replaced misplaced rusted wall tile (`2,2`) in Sector 2 (`map_003.json`) floor variants and decorations with ribbed floor grating (`0,2`) and hazard floor plate (`2,0`).

## 0.1.1 — 2026-12-25
- Hide chat box automatically during combat sectors (`ui.chatOn: "town"`); still accessible in Aegis Hub and via Menu > Chat.
- Tuned Vanguard, Recon, and Arc-Tech action skills for punchier twin-stick combat and clearer visuals:
  - Scatter Blast (`action_skill_003`): 72% per pellet, 280px range, 36-tick cooldown, added `pulse_ring` FX.
  - Frag Grenade (`action_skill_004`): 96px blast radius, 220% damage, 75-tick cooldown, 12 EN cost, switched FX to `trap_blast`.
  - Thruster Dash (`action_skill_005`): 128px dash, 18-tick cooldown, 18 THR cost, switched FX from `dodge` to `dash`.
  - Added/updated visible FX on Recon (`bolt`, `scan_wave`, `blink`) and Arc-Tech (`bolt`, `trap_blast`, `dash`) skills.

## 0.1.0 — 2026-12-25
- Initial playable slice: Aegis Staging Deck hub, procedural Sector 1 (Breached Hangar) and Sector 2 (Reactor Core), and Scrimmage Crucible 1v1/2v2 PvP Arena.
- 3 playable classes (Vanguard, Recon, Arc-Tech) with free-angle twin-stick action skills, combo chains, thruster dodge, and crit-transform empower on Recon.
- 2.5D tilted camera with `hybrid` automatic yaw following and camera-relative right-stick aiming.
- Sandboxed Lua bullet-hell patterns for Defense Turrets, Hangar Warden Mech, and Overlord Mech Prime.
- AssetForge `twinstick_scifi` / `cyber_arena` graphics, UI kit, fonts, sci-fi SFX, ambient hum, and synthwave/cyberpunk/DnB/industrial music.
