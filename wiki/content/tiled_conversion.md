---
type: Concept
title: "Tiled Map Conversion"
description: "Round-tripping maps through Tiled .tmj with every tileset, tile animation and attribute kept, and the tiledExport / tiledImport commands that run it."
tags: [content, tiled]
code: ["engine-persistence/include/morgana/persistence/TiledMapConverter.hpp", "engine-persistence/src/TiledMapConverter.cpp", "engine-server/include/morgana/server/TiledCommands.hpp", "engine-server/src/TiledCommands.cpp"]
symbols: ["TiledMapConverter", "exportToTiled", "importFromTiledDetailed", "TilesetGrid", "TiledImportResult", "morganaAttributes", "morganaTileExtras", "morganaTilesetId", "attributeCode", "simpleAttribute", "tiledExportCommand", "tiledImportCommand"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-05T12:00:00Z }
stale_after: 2027-06-05T00:00:00Z
---

# Tiled Map Conversion (`TiledMapConverter`)

`exportToTiled(map, tilesets = ...)` / `importFromTiledDetailed(doc, ...)` produce and read standard Tiled JSON: one tile layer per used `MapLayer`, a hidden `COLLISION` layer, one Tiled tileset per Morgana tileset, and map properties.

## Commands
```powershell
.\gradlew.bat :server-app:tiledExport "-PcontentArgs=--game games/my-game [--map 1,2] [--out <dir>]"
.\gradlew.bat :server-app:tiledImport "-PcontentArgs=--game games/my-game --file games/my-game/tiled/map_001.tmj [--map <id>] [--force]"
```
* **Tile size**: Tiled sees tiles of the game's `tileArtSize` (16 px art is a 16 px Tiled map); the imported map is always 32 world units per tile. An import whose tile size differs from the game's is reported.
* **Export** writes `map_<id>.tmj` (default folder `<game>/tiled/`) for the maps named, or all of them. Each tileset points at the game's own `assets/tilesets/<id>.png` by a relative path, so Tiled shows the real art. Built-in procedural tilesets have no PNG; Tiled shows their tiles without pictures but the ids stay correct.
* **Import** reads the file, prints what it could not keep (see below), validates the map against the rest of the game's content and saves `data/maps/map_<id>.json` only if it has no errors ([validate before apply](/decisions/0007_validate_before_apply.md)). If the map on disk has a different `revision` from the one in the file, someone edited it since the export and the import is refused unless `--force`. The saved revision is one above both. Fields Tiled has no place for (`zoneId`, `instanced`, `generator`, `scaling`, `worldX`/`worldY`, `weatherIntensity`) are kept from the map on disk.

## What travels where
| Data | Tiled representation |
| :--- | :--- |
| Ground/mask/fringe/roof tiles | One tile layer each. Each Morgana tileset is its own Tiled tileset (`morgana_<id>`, int property `morganaTilesetId`) with its real column count, laid out one after another in gid space, so maps that mix sheets keep every tile |
| Tile animation, autotile mode, roof group | `morganaTileExtras` string property: a JSON list of `{x, y, layer, placement}` for placements that are more than a sheet position. Kept on import while the cell still shows the same tile |
| Tile attributes | `COLLISION` layer numeric **codes** (a visual/collision aid) **and** the `morganaAttributes` string property: a JSON list of `{x, y, attribute}` with full parameters (`_type` discriminator, same as content files) |
| NPC spawns / event ids | `morganaNpcSpawns` / `morganaEventIds` string properties (JSON) |
| Metadata | `morganaMapId`, `morganaMapName`, `morganaMoral`, `morganaRevision`, `bgmTrackId`, `weather`, `ambientLightHex`, `isIndoors`, `neighbor*` |

Codes: `0 None (also item_spawn, npc_avoid, sound_emitter)`, `1 Blocked`, `2 DirectionalBlock`, `3 Warp`, `4 ResourceNode`, `5 ShopTile`, `6 BankTile`, `7 HealTrap`, `8 Slide`, `9 LightSource`, `10 KeyDoor`.

## Import rules
- **Which tileset a Tiled tileset is**: its `morganaTilesetId` property, else a `morgana_<id>` name, else an image or `.tsx`/`.tsj` file named `<id>`; otherwise its position (1, 2, ...) with a warning. A tileset Tiled keeps in its own file has no column count in the map: the command takes it from the game's PNG.
- **Maps as Tiled writes them**: CSV, base64, zlib and gzip layer data; group layers are flattened; flip flags become the placement's `flipX` and `rotation` (`TileTransform.fromTiledFlags`; since 2026-12-05, before which they were stripped), and export writes them back into the gid; object and image layers and layers whose name is not a `MapLayer` are skipped with a warning; infinite maps, non-orthogonal maps, tile margins and spacing are reported.
- **Attributes**: for each cell, if the `COLLISION` code still equals the code of the attribute stored in `morganaAttributes`, the **stored attribute is kept with all its parameters** (warp targets, item ids, directions). If a user changed the cell in Tiled, the new code wins, but only parameter-free codes can be created by hand: `1` -> Blocked, `6` -> BankTile, `0` -> None. Other codes without stored parameters import as None (the importer never invents parameters).
- Maps authored purely in Tiled (no `morganaAttributes`) also get every cell whose tile a [tileset document](/content/tilesets.md) marks `blocks: true` blocked (when its code is 0); they therefore get blocked tiles and banks; add warps, shops, and the like by editing the `morganaAttributes` JSON text property, or finish the map in the [F1 editor](/client/f1_editor.md) or as a file.
- Exports made before `morganaTileExtras` (2026-12-05) are recognised by its absence: tile `(3, 0)` of tileset 1 is then the built-in animated water, as before.
- Old exports with `fade*` property names do not carry metadata ([rename ADR](/decisions/0010_morgana_rename.md)).

## History
Before 2026-12-05 the export ignored `tilesetId` (every tile was numbered as if from one 16-column sheet) and the import put every tile on tileset 1, so a map using several tilesets came back wrong; the converter was also reachable only from tests.

Tests: `TiledMultiTilesetTest` (mixed sheets, Tiled-written files), `Phase3TiledAndInMemoryTest`, `HardeningPersistenceTest` (every attribute type round-trips), `TiledCommandsTest` (export, import, stale-file refusal). Imported maps pass the [content pipeline](/content/content_pipeline.md).
