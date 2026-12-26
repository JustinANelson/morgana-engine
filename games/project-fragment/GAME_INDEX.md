# GAME_INDEX — Project Fragment

- **Game ID**: `project_fragment`
- **UI Skin**: `terminal`
- **Sprite Cell**: 64x64
- **Capabilities**: `damage`, `heal`, `inventory`, `teleport`, `status`, `message`, `visual`, `projectile`, `progression`, `vital`, `state`

## Next Free IDs
| Collection | Count | Next Free ID | File Pattern |
| :--- | ---: | ---: | :--- |
| `maps` | 14 | **15** | `data/maps/map_015.json` |
| `classes` | 4 | **5** | `data/classes/class_005.json` |
| `items` | 90 | **116** | `data/items/item_116.json` |
| `npcs` | 70 | **102** | `data/npcs/npc_102.json` |
| `spells` | 4 | **8** | `data/spells/spell_008.json` |
| `shops` | 4 | **5** | `data/shops/shop_005.json` |
| `resources` | 0 | **1** | `data/resources/resource_001.json` |
| `recipes` | 14 | **15** | `data/recipes/recipe_015.json` |
| `quests` | 20 | **21** | `data/quests/quest_021.json` |
| `events` | 17 | **19** | `data/events/event_019.json` |
| `common_events` | 0 | **1** | `data/common_events/common_event_001.json` |
| `animations` | 18 | **19** | `data/animations/anim_019.json` |
| `action_skills` | 41 | **59** | `data/action_skills/action_skill_059.json` |
| `weapon_sets` | 4 | **5** | `data/weapon_sets/weapon_set_005.json` |

## Maps & Connectivity
| ID | Name | Size | Moral | Neighbors (N/E/S/W) | Warps To |
| ---: | :--- | :--- | :--- | :--- | :--- |
| 1 | Nullgate Plaza | 64x48 | SAFE_ZONE | 0/0/0/0 | - |
| 2 | Labyrinth F1 | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 3 | Warren F1 | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 4 | Grotto F1 | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 5 | The Expanse | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 6 | Labyrinth F2 | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 7 | Warren F2 | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 8 | Grotto F2 | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 9 | Labyrinth Depths | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 10 | Warren Depths | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 11 | Grotto Depths | 5x5 | INSTANCED_DUNGEON | 0/0/0/0 | - |
| 12 | The Ruined Plaza | 80x58 | INSTANCED_DUNGEON | 0/0/0/0 | 1 |
| 13 | The Archivist's Room | 16x12 | SAFE_ZONE | 0/0/0/0 | 1 |
| 14 | Fractured Entry Sector | 36x14 | INSTANCED_DUNGEON | 0/0/0/0 | 1 |

## Items
| ID | Name | Type | Price | Icon |
| ---: | :--- | :--- | ---: | ---: |
| 1 | Gold | CURRENCY | 1 | 1 |
| 2 | Data Scrap | MATERIAL | 12 | 38 |
| 3 | Ember Shard | MATERIAL | 25 | 39 |
| 4 | Hollow Shard | MATERIAL | 35 | 40 |
| 5 | Clean Fragment | MATERIAL | 120 | 46 |
| 6 | Virus Core | MATERIAL | 250 | 42 |
| 7 | Sentinel Seal | MATERIAL | 120 | 41 |
| 10 | Patch Vial | CONSUMABLE | 45 | 32 |
| 11 | Restore Ampoule | CONSUMABLE | 135 | 34 |
| 12 | Sovereign Ampoule | CONSUMABLE | 320 | 34 |
| 13 | Flux Cell | CONSUMABLE | 40 | 33 |
| 14 | Surge Cell | CONSUMABLE | 140 | 33 |
| 15 | Reboot Sigil | CONSUMABLE | 200 | 37 |
| 16 | Ward Stim | CONSUMABLE | 70 | 36 |
| 17 | Overclock Stim | CONSUMABLE | 75 | 35 |
| 20 | Keen Circuit | MATERIAL | 140 | 47 |
| 21 | Ruin Circuit | MATERIAL | 380 | 47 |
| 22 | Plated Circuit | MATERIAL | 140 | 48 |
| 23 | Bastion Circuit | MATERIAL | 380 | 48 |
| 24 | Stride Module | MATERIAL | 180 | 49 |
| 25 | Cipher Module | MATERIAL | 180 | 49 |
| 26 | Archive Index | MATERIAL | 420 | 49 |
| 27 | Apex Module | MATERIAL | 650 | 49 |
| 30 | Twin Fangs | WEAPON | 25 | 2 |
| 31 | Paired Stilettos | WEAPON | 120 | 3 |
| 32 | Gutting Fangs | WEAPON | 260 | 4 |
| 33 | Null Razors | WEAPON | 520 | 3 |
| 34 | Eclipse Twins | WEAPON | 1100 | 4 |
| 35 | Ashen Claymore | WEAPON | 30 | 6 |
| 36 | Tempered Greatsword | WEAPON | 130 | 7 |
| 37 | Gravecleaver | WEAPON | 280 | 8 |
| 38 | Faultline Blade | WEAPON | 560 | 5 |
| 39 | Sovereign Ruin | WEAPON | 1200 | 5 |
| 40 | Signal Rod | WEAPON | 30 | 9 |
| 41 | Lattice Staff | WEAPON | 130 | 10 |
| 42 | Archive Scepter | WEAPON | 290 | 11 |
| 43 | Astral Conduit | WEAPON | 550 | 10 |
| 44 | Keyframe Grimoire | WEAPON | 1180 | 57 |
| 45 | Rift Cleaver | WEAPON | 30 | 43 |
| 46 | Jagged Halberd | WEAPON | 130 | 44 |
| 47 | Headsman's Moon | WEAPON | 285 | 44 |
| 48 | Cinder Waraxe | WEAPON | 560 | 44 |
| 49 | Oblivion Reaver | WEAPON | 1200 | 44 |
| 50 | Data Shroud | ARMOR | 35 | 22 |
| 51 | Weaver Coat | ARMOR | 110 | 22 |
| 52 | Archive Vestments | ARMOR | 240 | 22 |
| 53 | Phase Mantle | ARMOR | 480 | 22 |
| 54 | Aether Raiment | ARMOR | 950 | 22 |
| 55 | Runner Jacket | ARMOR | 40 | 20 |
| 56 | Striker Harness | ARMOR | 125 | 20 |
| 57 | Hollow Brigandine | ARMOR | 260 | 20 |
| 58 | Static Carapace | ARMOR | 510 | 20 |
| 59 | Vanguard Rig | ARMOR | 1020 | 20 |
| 60 | Ironclad Harness | ARMOR | 40 | 21 |
| 61 | Bulwark Mail | ARMOR | 140 | 23 |
| 62 | Cinder Plate | ARMOR | 290 | 24 |
| 63 | Bastion Aegis | ARMOR | 560 | 24 |
| 64 | Sentinel Dreadplate | ARMOR | 1120 | 24 |
| 65 | Pulse Bangle | AMULET | 45 | 27 |
| 66 | Signal Band | AMULET | 45 | 28 |
| 67 | Ember Charm | AMULET | 160 | 29 |
| 68 | Ward Seal | AMULET | 150 | 30 |
| 69 | Strider Crest | AMULET | 320 | 27 |
| 70 | Cipher Pendant | AMULET | 320 | 28 |
| 71 | Archivist's Locket | AMULET | 620 | 31 |
| 72 | Bloodstone Core | AMULET | 640 | 29 |
| 73 | Sentinel's Circlet | AMULET | 1200 | 19 |
| 74 | Archivist's Keyframe | AMULET | 1500 | 31 |
| 75 | Valkyrie Circuit | MATERIAL | 480 | 47 |
| 76 | Aether Core | MATERIAL | 480 | 49 |
| 77 | Titan Circuit | MATERIAL | 480 | 48 |
| 78 | Catalyst Node | MATERIAL | 550 | 49 |
| 79 | Rogue Tag | MATERIAL | 150 | 53 |
| 80 | Signal Treat | MATERIAL | 80 | 54 |
| 81 | Bypass Wire | MATERIAL | 45 | 45 |
| 82 | Radar Pulse | CONSUMABLE | 55 | 50 |
| 83 | Return Sigil | CONSUMABLE | 50 | 51 |
| 84 | Echo Shard | QUEST | 0 | 46 |
| 85 | Warden's Core Key | QUEST | 0 | 55 |
| 86 | Stabilized Trace | QUEST | 0 | 49 |
| 87 | Origin Keyframe | QUEST | 0 | 42 |
| 88 | Revive Shard | CONSUMABLE | 120 | 52 |
| 89 | Sunken Ledger | QUEST | 0 | 56 |
| 90 | Fractured Seal | QUEST | 0 | 41 |
| 110 | Chip: Interrupt Slam | CONSUMABLE | 240 | 50 |
| 111 | Chip: Link Follow-Up | CONSUMABLE | 240 | 50 |
| 112 | Chip: Hold for Rewrite | CONSUMABLE | 280 | 50 |
| 113 | Chip: Static Purge | CONSUMABLE | 260 | 50 |
| 114 | Chip: Execute | CONSUMABLE | 260 | 50 |
| 115 | Chip: Auto-Revive | CONSUMABLE | 320 | 50 |

## NPCs
| ID | Name | Behavior | Level | Sprite | Shop | Event |
| ---: | :--- | :--- | ---: | ---: | ---: | ---: |
| 1 | Dispatcher Halle | QUEST_GIVER | 20 | 10 | 0 | 1 |
| 2 | Gate Attendant Orin | QUEST_GIVER | 20 | 11 | 0 | 2 |
| 3 | Apothecary Lyra | SHOPKEEPER | 10 | 12 | 1 | 0 |
| 4 | Forgemaster Torin | QUEST_GIVER | 10 | 13 | 0 | 6 |
| 5 | Relic Broker Vex | SHOPKEEPER | 10 | 14 | 3 | 0 |
| 6 | Vaultkeeper Maren | BANKER | 10 | 15 | 0 | 0 |
| 7 | Data Altar | QUEST_GIVER | 1 | 16 | 0 | 3 |
| 8 | Wandering Peddler | SHOPKEEPER | 5 | 17 | 4 | 0 |
| 9 | Signal Watcher Lyre | QUEST_GIVER | 20 | 20 | 0 | 7 |
| 16 | Archive Monument | QUEST_GIVER | 1 | 16 | 0 | 4 |
| 17 | Portal | QUEST_GIVER | 1 | 18 | 0 | 5 |
| 18 | Nullgate | QUEST_GIVER | 1 | 19 | 0 | 2 |
| 20 | Ashtail | ATTACK_ON_SIGHT | 1 | 220 | 0 | 0 |
| 21 | Cinder Wisp | ATTACK_ON_SIGHT | 2 | 221 | 0 | 0 |
| 22 | Slag Brute | ATTACK_ON_SIGHT | 3 | 222 | 0 | 0 |
| 24 | Tide Serpent | ATTACK_ON_SIGHT | 1 | 224 | 0 | 0 |
| 25 | Brine Lantern | ATTACK_ON_SIGHT | 2 | 225 | 0 | 0 |
| 26 | Brine Harpy | ATTACK_ON_SIGHT | 3 | 226 | 0 | 0 |
| 28 | Bone Gnawer | ATTACK_ON_SIGHT | 1 | 228 | 0 | 0 |
| 29 | Husk Imp | ATTACK_ON_SIGHT | 2 | 229 | 0 | 0 |
| 30 | Hollow Reaper | ATTACK_ON_SIGHT | 3 | 230 | 0 | 0 |
| 32 | Gilt Raider | ATTACK_ON_SIGHT | 1 | 232 | 0 | 0 |
| 33 | Gilt Lantern | ATTACK_ON_SIGHT | 2 | 233 | 0 | 0 |
| 34 | Treasure Burrower | ATTACK_ON_SIGHT | 3 | 234 | 0 | 0 |
| 36 | Signal Raptor | ATTACK_ON_SIGHT | 1 | 236 | 0 | 0 |
| 37 | Glitch Wisp | ATTACK_ON_SIGHT | 2 | 237 | 0 | 0 |
| 38 | Static Ape | ATTACK_ON_SIGHT | 3 | 238 | 0 | 0 |
| 40 | Briar Hen | ATTACK_ON_SIGHT | 1 | 240 | 0 | 0 |
| 41 | Thicket Sprite | ATTACK_ON_SIGHT | 2 | 241 | 0 | 0 |
| 42 | Mossfur | ATTACK_ON_SIGHT | 3 | 242 | 0 | 0 |
| 44 | Frostfinch | ATTACK_ON_SIGHT | 1 | 244 | 0 | 0 |
| 45 | Rime Lantern | ATTACK_ON_SIGHT | 2 | 245 | 0 | 0 |
| 46 | Frost Hulk | ATTACK_ON_SIGHT | 3 | 246 | 0 | 0 |
| 48 | Hush Scrambler | ATTACK_ON_SIGHT | 1 | 248 | 0 | 0 |
| 49 | Mute Imp | ATTACK_ON_SIGHT | 2 | 249 | 0 | 0 |
| 50 | Hush Reaper | ATTACK_ON_SIGHT | 3 | 250 | 0 | 0 |
| 52 | Null Mote | ATTACK_ON_SIGHT | 2 | 252 | 0 | 0 |
| 60 | The Hall Sentinel | ATTACK_ON_SIGHT | 5 | 260 | 0 | 0 |
| 61 | Burrowmother | ATTACK_ON_SIGHT | 5 | 261 | 0 | 0 |
| 62 | Undertow Drake | ATTACK_ON_SIGHT | 5 | 262 | 0 | 0 |
| 63 | The Field Mourner | ATTACK_ON_SIGHT | 5 | 263 | 0 | 0 |
| 64 | Fractured Warden | ATTACK_ON_SIGHT | 1 | 264 | 0 | 0 |
| 70 | Kestrel_9 | FRIENDLY_ROAM | 1 | 102 | 0 | 10 |
| 71 | Mossgrave | FRIENDLY_ROAM | 1 | 111 | 0 | 11 |
| 72 | juno.dat | FRIENDLY_ROAM | 1 | 121 | 0 | 12 |
| 73 | PellPell | FRIENDLY_ROAM | 1 | 134 | 0 | 13 |
| 74 | Tamsin | QUEST_GIVER | 1 | 122 | 0 | 14 |
| 75 | HexBolt | FRIENDLY_ROAM | 1 | 113 | 0 | 15 |
| 76 | Orrin_K | FRIENDLY_ROAM | 1 | 131 | 0 | 16 |
| 77 | sable | FRIENDLY_ROAM | 1 | 103 | 0 | 17 |
| 80 | Kestrel_9 | FRIENDLY_ROAM | 1 | 102 | 0 | 0 |
| 81 | Mossgrave | FRIENDLY_ROAM | 1 | 111 | 0 | 0 |
| 82 | juno.dat | FRIENDLY_ROAM | 1 | 121 | 0 | 0 |
| 83 | PellPell | FRIENDLY_ROAM | 1 | 134 | 0 | 0 |
| 84 | Tamsin | FRIENDLY_ROAM | 1 | 122 | 0 | 0 |
| 85 | HexBolt | FRIENDLY_ROAM | 1 | 113 | 0 | 0 |
| 86 | Orrin_K | FRIENDLY_ROAM | 1 | 131 | 0 | 0 |
| 87 | sable | FRIENDLY_ROAM | 1 | 103 | 0 | 0 |
| 90 | Kuro_0 | ATTACK_ON_SIGHT | 5 | 104 | 0 | 0 |
| 91 | Vane_X | ATTACK_ON_SIGHT | 5 | 112 | 0 | 0 |
| 92 | Nyx.exe | ATTACK_ON_SIGHT | 5 | 124 | 0 | 0 |
| 93 | Grimjaw | ATTACK_ON_SIGHT | 5 | 132 | 0 | 0 |
| 94 | Stray Signal | PASSIVE | 1 | 252 | 0 | 0 |
| 95 | Data Chest | QUEST_GIVER | 1 | 23 | 0 | 8 |
| 96 | Supply Crate | PASSIVE | 1 | 21 | 0 | 0 |
| 97 | Data Barrel | PASSIVE | 1 | 22 | 0 | 0 |
| 98 | Volatile Portal | QUEST_GIVER | 1 | 18 | 0 | 5 |
| 99 | Glitched Portal | QUEST_GIVER | 1 | 18 | 0 | 5 |
| 100 | Training Dummy | PASSIVE | 1 | 24 | 0 | 0 |
| 101 | Signal Node | QUEST_GIVER | 1 | 16 | 0 | 18 |

## classes
- `#1` **Duelist**
- `#2` **Breaker**
- `#3` **Invoker**
- `#4` **Reaver**

## quests
- `#1` **First Address**
- `#2` **Harder Things**
- `#3` **The Guardians**
- `#4` **Whispers on the Board**
- `#5` **Static Interference**
- `#6` **The Virus Cores**
- `#7` **Origin Breach**
- `#8` **First Partner**
- `#9` **Plaza Orientation**
- `#10` **Steel and Circuits**
- `#11` **Rogue Signal**
- `#12` **The Sunken Archive**
- `#13` **Ashen Bastion**
- `#14` **Hold the Line**
- `#15` **Fellow Divers**
- `#16` **Ember Calibration**
- `#17` **Deep Sector Clearance**
- `#18` **Nightmare Briefing**
- `#19` **Static Harvest**
- `#20` **Fracture Signal**

## shops
- `#1` **Lyra's Apothecary**
- `#2` **Torin's Forge**
- `#3` **Vex's Reliquary**
- `#4` **Wandering Peddler**

## recipes
- `#1` **Null Razors**
- `#2` **Faultline Blade**
- `#3` **Astral Conduit**
- `#4` **Cinder Waraxe**
- `#5` **Ruin Circuit**
- `#6` **Bastion Circuit**
- `#7` **Apex Module**
- `#8` **Reboot Sigil**
- `#9` **Valkyrie Circuit**
- `#10` **Aether Core**
- `#11` **Bypass Wire**
- `#12` **Radar Pulse**
- `#13` **Restore Ampoule**
- `#14` **Revive Shard**

## spells
- `#4` **Rekindle**
- `#5` **Null Bolt**
- `#6` **Crushing Slam**
- `#7` **Static Nova**

## events
- `#1` **Dispatcher Halle**
- `#2` **Fragment Gate**
- `#3` **Data Altar**
- `#4` **Archive Monument**
- `#5` **Portal**
- `#6` **Torin's Forge & Alchemy**
- `#7` **Signal Watcher Lyre**
- `#8` **Data Chest**
- `#10` **Kestrel_9**
- `#11` **Mossgrave**
- `#12` **juno.dat**
- `#13` **PellPell**
- `#14` **Tamsin**
- `#15` **HexBolt**
- `#16` **Orrin_K**
- `#17` **sable**
- `#18` **Signal Node**

## animations
- `#1` **Ember Burst**
- `#2` **Rekindle Pulse**
- `#3` **Frost Ring**
- `#4` **Rekindle Pillar**
- `#5` **Shadow Impact**
- `#6` **Ashen Slam**
- `#7` **Quick Slash**
- `#8` **Reverse Slash**
- `#9` **Crossing Slashes**
- `#10` **Piercing Lunge**
- `#11` **Sidestep Glitch**
- `#12` **Fan of Steel**
- `#13` **Heavy Cleave**
- `#14` **Sunder Impact**
- `#15` **Guard Shockwave**
- `#16` **Spark Burst**
- `#17` **Frost Shatter**
- `#18` **Phase Blink**

## action_skills
- `#1` **Quick Cut**
- `#2` **Reverse Cut**
- `#3` **Fang Flurry**
- `#4` **Lunge**
- `#5` **Quickstep**
- `#6` **Fan of Steel**
- `#7` **Crossing Fangs**
- `#11` **Heavy Swing**
- `#12` **Return Swing**
- `#13` **Sunder**
- `#14` **Shoulder Charge**
- `#15` **Brace**
- `#16` **Counter Cleave**
- `#21` **Spark Bolt**
- `#22` **Ember Bolt**
- `#23` **Frost Ring**
- `#24` **Phase Step**
- `#25` **Static Chain**
- `#31` **Viper Rush**
- `#32` **Rising Fang**
- `#33` **Quake Slam**
- `#34` **Rending Arc**
- `#35` **Cinder Lance**
- `#36` **Glyph Storm**
- `#37` **Ember Pulse**
- `#41` **Hew**
- `#42` **Cross Hew**
- `#43` **Skullsplitter**
- `#44` **Whirl**
- `#45` **Rockfall Leap**
- `#46` **Bloodletter**
- `#47` **Earthsplitter**
- `#48` **Red Harvest**
- `#51` **Phantom Flurry**
- `#52` **Tempest Cross**
- `#53` **Breaker Crash**
- `#54` **Zero Divider**
- `#55` **Arc Surge**
- `#56` **Data Collapse**
- `#57` **Sunder Cyclone**
- `#58` **Crimson Verdict**

## weapon_sets
- `#1` **Twin Daggers**
- `#2` **Greatsword**
- `#3` **Staff**
- `#4` **Axe**

## Lua Scripts
- **Files**: `00_core.lua`, `10_gates.lua`, `20_combat.lua`, `30_dungeons.lua`, `40_party.lua`, `50_story_board.lua`, `60_town_apps.lua`, `70_directives.lua`, `80_intro.lua`, `90_protocols_boons.lua`
- **Hooks**: `register.combat_observer`, `register.command`, `register.event_command`, `register.item_use`, `register.monster`, `register.on_enter_tile`, `register.on_kill`, `register.tick`, `register.warp`
- **Player Variables**: `aff_`, `aff_rew3_`, `aff_rew4_`, `archivist_desk`, `areas_cleared`, `bounty_day`, `comp_atk_`, `comp_gifted_`, `comp_hp_`, `comp_lv_`, `comp_xp_`, `dir_`, `dir_cond_`, `dir_unlocked_mail`, `dungeon_tier`, `explained_link100`, `floor_protocol`, `gate_bonus_loot`, `gate_danger`, `gate_event`, `gate_pick_d`, `gate_pick_s`, `gate_pick_t`, `gate_runs`, `gate_seed`, `gate_shape`, `gate_theme`, `gate_theme_word`, `gate_trait`, `intro_cleared`, `link`, `link_open`, `link_timer`, `mail_cleared3`, `mail_lv5`, `mail_story1`, `mail_story2`, `mail_story5`, `mail_welcome`, `mascot_form`, `mascot_gift_run`, `mascot_stride_run`, `mascot_xp`, `member_`, `member_74`, `members`, `party_hold_until_tick`, `party_order`, `quest_gate_id`, `radar_map_id`, `recruit_sent_`, `recruit_sent_74`, `reply_archivist`, `reply_juno_silent`, `reply_lyre_bounty`, `reply_srank_rumor`, `reply_yuki_flicker`, `reply_yuki_reg`, `rewrite_ready`, `rewrites`, `s_ranks`, `static`, `story`, `unlocked_`, `word_`, `word_hushed`
- **World Text Keys**: `gate.bookmarks.`, `gate.cleared.`, `gate.recent.`
- **State Keys**: `boon_choices_`, `chatter`, `gossip_`, `intro_`, `latest_plaza_gate`, `link_`, `party_players`, `proto_seen_`, `run_start:`, `tamsin_wave:`, `trades_`, `whisper_last_`

## HUD Sources (`game.json`)
`combat`, `town`, `var:link`, `var:link>=100`, `var:link_open>=1`, `var:link_timer`, `var:rewrite_ready>=1`, `var:static`
