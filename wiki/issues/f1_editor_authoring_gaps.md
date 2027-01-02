---
type: Known Issue
title: "F1 Editors Cannot Author Everything a Game Needs"
description: "Parts of a game that exist only as JSON today: game.json, classes, floor recipes and scaling, action skills and weapon sets, server.json modules. A full roguelike (or any game) still needs a text editor for these."
tags: [f1-editor, content, roguelike, gap]
code: ["engine-domain/include/morgana/domain/validation/ContentValidation.hpp", "engine-domain/src/validation/ContentValidation.cpp"]
symbols: ["ContentCollection", "GameDefinition"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-21T12:00:00Z }
stale_after: 2027-05-20T00:00:00Z
---

# F1 Editors Cannot Author Everything a Game Needs

**Updated 2026-12-27 (Wave 3):** Added declarative `CommonEventTrigger`s (`ON_ENTER_TILE`, `ON_KILL_NPC`, `ON_USE_ITEM`, `ON_DEATH`, `ON_QUEST_COMPLETE`) with `triggerFilter` and `EventCommand`s (`floating_text`, `damage_player`, `consume_vital`, `set_tile`, `restore_tile`) across `core-domain`, `docs/schemas/`, and C++ Event Editor; enabled live hot-swap of safe `game.json` sections on F1 save (`handleSaveGame`); added Browser **Atlas & Painter** tab (`app-world-atlas.js`); added Desktop Local Worlds Genre Preset selector, **Open Folder** button, and `renameLocalWorld`.

**Updated 2026-12-27 (Wave 2):** Added `/api/assets` list/binary/upload endpoints, Browser **Assets** gallery/uploader tab, interactive 9-anchor **HUD Designer** (`hud.hide`, panels/readouts/buttons across Desktop/Deck/Mobile), CSP-safe **Formula Builder & SVG Curve Plotter** (Lv 1–50), and switch/variable `<datalist>` autocomplete. Added C++ `TilesetRules.{hpp,cpp}` (`BLOB_47`/`CARDINAL_16` autotiling, auto-blocking/unblocking, default animation), animated tile brush controls, `ArtStudioUi.{hpp,cpp}` (`c_admin_import_art`, missing art checker, `SDL_ShowOpenFileDialog` on desktop), `spritePickerField`, and `collectSwitchesAndVariables` pickers in `EventEditorUiInspector.cpp`.

**Updated 2026-12-27 (Wave 1):** Fixed `MapPropertiesUi` Weather enum (`FOG`/`ASH`, removing invalid `STORM`), added `+ New Map` creation in C++ Map Switcher, extracted `ContentSubEditors.{hpp,cpp}` + `ModuleCatalog.cpp` (catalog combos across Shop/Recipe/Quest/Weapon Set repeaters, Quest Rewards & Prerequisites, Class Starting Items/Spells/Sprites, and genre-grouped Modules editor with dependency warnings). Browser Admin Workbench gained **Health & Trace** (Playability Lint + Event Trace), **Systems** (`GET/PUT /api/modules`), Playtest Checkpoints (Snapshots), Live Weather/Clock controls, Studio **Delete** (`DELETE /api/content/<col>/<id>` with reference rollback), and Overview **Game Wiki** link.

**Updated 2026-12-27:** Phases 1-3 aligned `ContentFormSession.cpp` prefixes/enums/`OptionalModule` keys, replaced optimistic saves with `savePending`/`lastSaveError` server-ack reconciliation, added `EditorPickers` (icon grid, searchable catalog combos, dynamic `game.json` attribute/vital editors), persistent ImGui layout, multi-editor `Ctrl+S`/`Ctrl+Z`/`Ctrl+Y`, unsaved-changes confirmation modal, `MapEditorTool::ATTRIBUTE` (all remaining tile attributes + stacking), `MapEditSession::resize()`, `Ctrl+C`/`Ctrl+V` hover-tile clipboard, `MapPropertiesUi` (`moral`, `indoors`, `instanced`, `neighbors`, resize, map switcher), catalog-aware event validation, and `if` `extraConditions`. Browser Content Studio gained schema-driven Array Repeaters, `tilesets`, dirty guards, undo/redo, CSV Balance Table, interactive event tree + SVG flowcharts, and World Map blocked/warp overlays with "Edit in Studio" jumps.

**Updated 2026-12-17:** the F1 Map Editor (`MapEditSession` / `MapEditorUi` in `client-cpp/src/editor/`) now also includes `Warp` and `NPC` placement tools, per-layer visibility + Solo Layer toggle, `Copy`/`Paste` stamp clipboard, `Clear Layer`, and `Block Border`.

**Updated 2026-12-15:** the loopback admin web panel now includes a **Content Studio** tab (`GET/PUT /api/content/...` and `GET/PUT /api/game-json`) so any collection or `game.json` can be edited, validated, and hot-reloaded from a browser without touching files on disk.

**Updated 2026-11-21: most of this is closed.** The editors now have a **Game rules** panel (`game.json`), a **Classes** panel, a **Dungeon** panel (floor recipe, scaling, tiers) and boss, revive and unique-item fields; the guide is `docs/BUILD_A_ROGUELIKE_IN_F1.md`. Later the same day the **Systems** (`server.json` module switches, live), **Action skills** and **Weapon sets** panels closed the rest. Still open: live-applying game rules (they apply after a restart) and the operator-only parts of `server.json` and `game.json` (network, TLS, limits, weather zones). **2026-12-02:** the `hud` section of `game.json` (the game's own readouts and buttons) has no form and is JSON only. **2026-12-05:** [tileset documents](/content/tilesets.md) (`data/tilesets/`: blocking, material, flat, default animation, tags per tile) have no form yet; the natural home is a properties mode in the Tileset editor. **2026-12-05:** tiles a script changed at runtime (`world.set_tile`) are in the map the F1 map editor starts from, so saving the map while one is on it writes the change into the file; the editor should start from the authored map (`WorldSimulation.authoredMap`) or warn. **2026-12-06:** floor themes (`generator.themes`, `generator.themeVariable`, see [procedural floors](/systems/procedural_floors.md)) have no form in the Dungeon panel and are JSON only; so are `generator.wallSet` and `generator.floorVariants` (added the same day). The table below is the original finding.

Found 2026-11-21 while checking whether the co-op roguelike (Lanternfall) can be made entirely in the F1 editors ("data first, GUI optional" means every piece of content must be reachable both ways). Items, NPCs (now including boss encounters), spells, shops, resources, recipes, quests, events, common events, animations, maps and tiles all have forms. These do **not**:

| Gap | Today | Why it matters for a roguelike |
| :--- | :--- | :--- |
| **`game.json`** (attributes, vitals, formulas, loot rarities and affixes, `ui`, `sprint`, `jump`, `ghost`, `paragon`, `bestiary`, `onboarding`, ...) | Text file only; the server reads it at start and `/reload` does not re-read it | Loot rarities, the death rule and the stamina vital are the heart of the genre. Needs a typed editor, a save packet and a restart notice (or a live swap of `GameDefinition`). |
| **Classes** (`ContentCollection.CLASSES`) | No form; the catalog carries them but only JSON edits them | A new game's first job is its classes (starting gear, spells, stats). |
| **Floor recipe** (`MapDefinition.generator`) | The map editor keeps it on save but has no form | Room counts, monster and loot tables, the boss, stairs and exit are the dungeon. |
| **Dungeon scaling and difficulty tiers** (`MapDefinition.scaling`) | JSON only | Party-size scaling and tiers. |
| **Action skills and weapon sets** (`ACTION_SKILLS`, `WEAPON_SETS`) | No forms | Action-combat games. |
| **`server.json` modules** (`parties`, `instancing`, ...) | Text file; the admin panel only reads them | Operators toggle co-op systems by hand. |

Done 2026-11-21: the NPC form has a **Boss encounter** section (phases, adds, telegraphed attacks and lockout as text lines, round-trip tested in `ContentFormsTest`).

## Suggested order
1. Classes form (small, same shape as the item form).
2. Floor recipe and scaling groups in the map properties panel.
3. A `game.json` editor: a section per optional system with the generic field widgets, a `c_admin_save_game` packet, validation by `GameDefinitionValidator`, and "applies after restart" until the definition can be swapped live.
4. Action skill and weapon set forms; `server.json` module toggles in the admin panel.
