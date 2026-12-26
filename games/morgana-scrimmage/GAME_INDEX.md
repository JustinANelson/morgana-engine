# GAME_INDEX — Morgana Scrimmage

- **Game ID**: `morgana_scrimmage`
- **UI Skin**: `tactical`
- **Sprite Cell**: 48x56
- **Capabilities**: `damage`, `heal`, `inventory`, `teleport`, `status`, `message`, `visual`, `projectile`, `progression`, `vital`, `state`

## Next Free IDs
| Collection | Count | Next Free ID | File Pattern |
| :--- | ---: | ---: | :--- |
| `maps` | 4 | **5** | `data/maps/map_005.json` |
| `classes` | 3 | **4** | `data/classes/class_004.json` |
| `items` | 14 | **15** | `data/items/item_015.json` |
| `npcs` | 16 | **21** | `data/npcs/npc_021.json` |
| `spells` | 9 | **15** | `data/spells/spell_015.json` |
| `shops` | 1 | **2** | `data/shops/shop_002.json` |
| `resources` | 0 | **1** | `data/resources/resource_001.json` |
| `recipes` | 3 | **4** | `data/recipes/recipe_004.json` |
| `quests` | 3 | **4** | `data/quests/quest_004.json` |
| `events` | 4 | **5** | `data/events/event_005.json` |
| `common_events` | 0 | **1** | `data/common_events/common_event_001.json` |
| `animations` | 3 | **4** | `data/animations/anim_004.json` |
| `action_skills` | 16 | **26** | `data/action_skills/action_skill_026.json` |
| `weapon_sets` | 3 | **4** | `data/weapon_sets/weapon_set_004.json` |

## Maps & Connectivity
| ID | Name | Size | Moral | Neighbors (N/E/S/W) | Warps To |
| ---: | :--- | :--- | :--- | :--- | :--- |
| 1 | Aegis Staging Deck | 34x26 | SAFE_ZONE | 0/0/0/0 | 2 |
| 2 | Sector 1: Breached Hangar | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 3 | Sector 2: Reactor Core | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 4 | Scrimmage Crucible | 32x26 | ARENA | 0/0/0/0 | - |

## Items
| ID | Name | Type | Price | Icon |
| ---: | :--- | :--- | ---: | ---: |
| 1 | Credits | CURRENCY | 1 | 1 |
| 2 | Salvage Core | MATERIAL | 45 | 2 |
| 3 | Med-Stim | CONSUMABLE | 25 | 3 |
| 4 | Energy Cell | CONSUMABLE | 25 | 4 |
| 5 | Pulse Carbine | WEAPON | 60 | 5 |
| 6 | Twin Sidearms | WEAPON | 60 | 6 |
| 7 | Arc Blaster | WEAPON | 60 | 7 |
| 8 | Overclocked Carbine | WEAPON | 240 | 8 |
| 9 | Rail Sidearm | WEAPON | 240 | 9 |
| 10 | Arc Emitter | WEAPON | 240 | 10 |
| 11 | Vanguard Plating | ARMOR | 80 | 11 |
| 12 | Recon Visor | HELMET | 80 | 12 |
| 13 | Tech Rig | ARMOR | 80 | 13 |
| 14 | Mag Boots | BOOTS | 75 | 14 |

## NPCs
| ID | Name | Behavior | Level | Sprite | Shop | Event |
| ---: | :--- | :--- | ---: | ---: | ---: | ---: |
| 1 | Quartermaster Vance | SHOPKEEPER | 10 | 10 | 1 | 0 |
| 2 | Commander Kira | QUEST_GIVER | 20 | 10 | 0 | 1 |
| 3 | Arena Marshal Rex | QUEST_GIVER | 20 | 11 | 0 | 2 |
| 7 | Med-Bay Console | FRIENDLY_ROAM | 1 | 12 | 0 | 3 |
| 8 | Supply Cache | FRIENDLY_ROAM | 1 | 13 | 0 | 4 |
| 10 | Recon Drone | ATTACK_ON_SIGHT | 1 | 101 | 0 | 0 |
| 11 | Viper Drone | ATTACK_ON_SIGHT | 2 | 102 | 0 | 0 |
| 12 | Defense Turret | ATTACK_ON_SIGHT | 3 | 103 | 0 | 0 |
| 13 | Crimson Sentry Mech | ATTACK_ON_SIGHT | 4 | 104 | 0 | 0 |
| 14 | Hangar Warden Mech | ATTACK_ON_SIGHT | 5 | 104 | 0 | 0 |
| 15 | Overlord Mech Prime | ATTACK_ON_SIGHT | 8 | 105 | 0 | 0 |
| 16 | Fuel Barrel | PASSIVE | 1 | 16 | 0 | 0 |
| 17 | Salvage Crate | PASSIVE | 1 | 17 | 0 | 0 |
| 18 | Lancer Drone | ATTACK_ON_SIGHT | 3 | 102 | 0 | 0 |
| 19 | Extraction Beacon | FRIENDLY_ROAM | 1 | 12 | 0 | 0 |
| 20 | Upgrade Bench | FRIENDLY_ROAM | 1 | 12 | 0 | 0 |

## classes
- `#1` **Vanguard**
- `#2` **Recon**
- `#3` **Arc-Tech**

## quests
- `#1` **Sector Sweep**
- `#2` **Mech Takedown**
- `#3` **Core Liberation**

## shops
- `#1` **Quartermaster Armory**

## recipes
- `#1` **Overclocked Carbine**
- `#2` **Rail Sidearm**
- `#3` **Arc Emitter**

## spells
- `#1` **Nanite Mend**
- `#2` **Shield Overcharge**
- `#3` **Rekindle Protocol**
- `#4` **EMP Pulse**
- `#10` **Mortar Lock**
- `#11` **Reactor Vent**
- `#12` **Orbital Lance**
- `#13` **Core Meltdown**
- `#14` **Lock-On**

## events
- `#1` **Commander Kira**
- `#2` **Arena Marshal Rex**
- `#3` **Med-Bay Console**
- `#4` **Supply Cache**

## animations
- `#1` **Plasma Burst**
- `#2` **Frag Explosion**
- `#3` **EMP Shockwave**

## action_skills
- `#1` **Pulse Bolt**
- `#2` **Burst Bolt**
- `#3` **Scatter Blast**
- `#4` **Frag Grenade**
- `#5` **Thruster Dash**
- `#11` **Rapid Sidearm**
- `#12` **Twin Tap**
- `#13` **Piercing Railshot**
- `#14` **Hyper Rail Lance**
- `#15` **Arc Flare**
- `#16` **Phase Blink**
- `#21` **Arc Bolt**
- `#22` **Tesla Surge**
- `#23` **Orbital Strike**
- `#24` **Repulsor Leap**
- `#25` **Forked Arc**

## weapon_sets
- `#1` **Vanguard Arsenal**
- `#2` **Recon Arsenal**
- `#3` **Arc-Tech Arsenal**

## Lua Scripts
- **Files**: `main.lua`
- **Hooks**: `register.combat_observer`, `register.event_command`, `register.npc_talk`, `register.on_kill`, `register.plugin`, `register.tick`
- **Player Variables**: `boon:`, `threat_here`
- **State Keys**: `offer_`

## HUD Sources (`game.json`)
`spell:1`, `spell:2`, `spell:3`, `spell:4`, `var:dungeon_tier`, `var:threat_here`, `var:threat_here==0`, `var:threat_here>0`, `vital:hp<1`
