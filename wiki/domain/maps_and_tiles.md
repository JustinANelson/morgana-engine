---
type: Concept
title: "Maps, Layers, Tile Attributes, and Morals"
description: "The map data model: size limits, six layers, neighbor links, tile attribute types, and map rulesets."
tags: [maps, tiles]
code: ["core-domain/src/main/kotlin/com/morgana/domain/map/MapModels.kt", "core-domain/src/main/kotlin/com/morgana/domain/map/TileTransform.kt", "server-persistence/src/main/kotlin/com/morgana/persistence/MapFileFormat.kt", "core-domain/src/main/kotlin/com/morgana/domain/map/TileAnimation.kt", "core-domain/src/main/kotlin/com/morgana/domain/spatial/SpatialTypes.kt"]
symbols: ["MapDefinition", "MapCell", "extraAttributes", "TileTransform", "MapFileSerializer", "MapFileTiles", "MapFileMigration", "TileAnimation", "animationFrameStep", "TileAttribute", "MapMoral", "MapLayer", "MapNeighborLinks", "OPEN_PVP", "safeRespawnInPlace"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-07T12:00:00Z }
stale_after: 2027-05-06T00:00:00Z
---

# Maps, Layers, Tile Attributes, and Morals

## MapDefinition
- Width/height must be 5..256; `cells.size == width*height` (enforced in `init`). Default tile size 32 px. Fields include `revision`, `moral`, `weather`, `ambientLightHex`, `bgmTrackId`, `neighbors`, `npcSpawns`, `eventIds`.
- On the wire a map is sent as a palette plus run-length indices ([wire format](/protocol/wire_format.md)); in memory it is the plain cell list; on disk it is the compact `tiles` block below.

## Map files (`tiles`)
Since 2026-12-05 a map file (`data/maps/map_NNN.json`) stores its cells as a `tiles` block instead of a `cells` list with one JSON object per cell (`MapFileSerializer`, used by `WorldContentRepository.maps`, `ContentLoader` and the schema export):

```json
"tiles": {
  "palette": [ { "tilesetId": 2, "srcTileX": 0, "srcTileY": 0 }, { "tilesetId": 3, "srcTileX": 5, "srcTileY": 1 } ],
  "layers": {
    "GROUND":   [ "1,1,1,1,1", "1,1,1,1,1", ... one string per map row ],
    "FRINGE_1": [ "0,2,0,0,0", ... ]
  },
  "attributes": [ { "_type": "blocked" }, { "_type": "warp", "targetMapId": 2, "targetX": 1, "targetY": 1 } ],
  "attributeRows": [ "1,1,0,0,2", ... ]
}
```

* `palette` lists each distinct tile placement once (fields at their default left out, but always the tileset and tile position); a layer row holds `width` comma-separated numbers, **1-based** palette positions, `0` for nothing. Layers with nothing on them are left out.
* `attributes` and `attributeRows` work the same for tile attributes (`0` = none); both are left out when no tile has one.
* A pretty-printed file shows the map as a grid and a one-tile change is a one-line diff. Sizes: White River maps went from about 800 KB to 35 KB each, a private 42-map game from 190 MB to 7.3 MB.
* Reading also accepts the old `cells` list, so old files load unchanged; a file with both is refused. Rows with the wrong count, a number outside the palette or a non-number fail with a message naming the layer, row and column. Validation pointers still use the cell index (`/cells/<y * width + x>/...`).
* `.\gradlew.bat :server-app:migrateMaps "-PcontentArgs=--game games/mine [--dry-run]"` rewrites a game's old map files (`MapFileMigration`: each file is decoded, written, read back and compared before it replaces the original; compact files are left alone). Any save (F1, Tiled import, map builder) also writes the new form. `ContentSchema.CURRENT_VERSION` did not change: the model is the same, only its file form. `docs/schemas/maps.schema.json` describes `tiles` (and the old `cells`). `tools/map-tools/render_map.py` reads both.
* Tests: `MapFileFormatTest` (round trip, layout, legacy files, bad rows, repository save and load, migration, every map of the games in the repository).
- `revision` is bumped on every live edit or hot reload so clients can refresh.
- `neighbors` holds N/S/E/W map ids; `0` means none. Linked maps should be reciprocal (the validator warns otherwise).

## Layers (render order)
`GROUND(0)`, `MASK_1(1)`, `MASK_2(2)` render below entities; `FRINGE_1(3)`, `FRINGE_2(4)`, `ROOF(5)` render above. The roof fades when the local player is underneath ([rendering](/client/rendering.md)).

## Generated floors
An instanced map with a `generator` recipe is a template for procedurally generated dungeon floors; see [procedural floors](/systems/procedural_floors.md).

## Animated tiles (`TileAnimation`)
Any tile on any layer can animate (added 2026-11-13, owner feedback). A `TilePlacement` with `animationFrames` above 1 cycles through that many frames, each shown for `animationSpeedMs`; the frames are tiles of the same sheet row starting at `srcTileX` and going right, `animationFrameStep` tiles apart (1 for a single tile, the object's width for a multi-tile one). The frame depends only on the placement and the elapsed time (`TileAnimation.frameAt`, `sourceAt`), so it is deterministic and every client shows the same frame. Validation (`invalid_tile_animation`, pointer `/cells/<i>/layers/<LAYER>/<field>`): frames 1..32, speed 16..60000 ms for an animated tile, step 1..64. The legacy `AutotileMode.ANIMATED_3_FRAME` water tile of the built-in tileset keeps its own fixed frames. Authoring in JSON: set the three fields on a placement; in the editor: the Tileset editor's **Anim** controls ([F1 editor](/client/f1_editor.md)). Tile attributes do not animate on their own; the `heal_trap` attribute's `animationId` plays an [animation](/client/rendering.md) when it fires.

## Tileset documents
What a sheet's tiles *are* (blocking, footstep material, flat, default animation, tags) lives in optional `data/tilesets/tileset_<id>.json` files; see [tileset documents](/content/tilesets.md). The cell's attribute stays the only thing movement reads.

## Tile attributes (`TileAttribute`, JSON `_type`)
`none`, `blocked`, `dir_block`, `warp`, `item_spawn`, `npc_avoid`, `key_door`, `resource_node`, `shop`, `bank`, `heal_trap`, `slide`, `light_source`, `sound_emitter`.

Heights (with the `Z_LEVELS` module): `z_gateway` (`targetZ`, optional `direction`) sets the height of a character who steps on it, a bridge or stair ramp; `z_block` (`zLevel`) blocks only characters at that height, so a bridge deck is `z_block` 0 (solid from below, a floor at height 1) and its rails `z_block` 1. A height above 0 needs something under it (`MapDefinition.supportsZLevel`): a `z_block` for a lower height or a `z_gateway` up to that height; anywhere else a raised character drops to height 0 ([movement](/systems/movement.md)).
Movement semantics: [movement](/systems/movement.md). To add one: [playbook](/playbooks/add_tile_attribute.md).

## Autotiles
Tileset documents can declare autotiles whose pieces the F1 editor picks from the neighbouring tiles (47-piece blob or 16-piece cardinal, `tilegen`'s layout by default): see [tileset documents](/content/tilesets.md#autotiles). Maps store the chosen pieces as ordinary placements, so nothing changes for the server, clients or older tools.

## More than one attribute per tile
Since 2026-12-05 a `MapCell` has `extraAttributes` besides its main `attribute`, so one tile can be a shop counter with a light, a warp with a sound, or a trap monsters avoid (`npc_avoid`). Rules read every attribute through `MapCell.attributes` (main first, `none` left out), `isBlocked`, `find<T>()` and `has<T>()`:
* a step needs **every** attribute to allow it (`canTraverse`, `isWalkable`, standable tiles); one-way exits are checked on all of them;
* each effect uses the **first attribute of its kind**: a warp first, then a slide, shop or bank in the tile's order (`movePlayer`), the first usable door, resource, shop or bank when facing a tile (`interact`), the first heal trap, the first light (renderer, lighting, shadows), resource nodes on any position;
* validation checks extras like the main attribute (links, colours) and refuses `none` (`invalid_extra_attribute`) and two attributes of one kind (`duplicate_tile_attribute`).
In a map file, an `attributeRows` entry joins the numbers with `+`: `3+7` is attribute 3 with attribute 7 as an extra, `0+7` attribute 7 alone as an extra. Scripts get `tile.attributes` (a list of every attribute) beside `tile.attribute`; `world.set_tile_attribute` sets the main one and keeps the extras. In the F1 editor, ticking **Add to the tile's attributes** in the Attributes panel adds the painted attribute (replacing one of the same kind) instead of replacing the main one; erasing attributes clears them all. The debug overlay shows the main attribute with `+N` for extras. `MapCell.toString` leaves `extraAttributes` out while it is empty, so replay fingerprints did not change. Older clients ignore the field (they see only the main attribute). Tests: `StackedTileAttributesTest`, `MapFileFormatTest`, `MapEditSessionTest`, `LuaTileApiTest`.

## Mirrored and turned tiles
Since 2026-12-05 a `TilePlacement` can be drawn mirrored and turned: `flipX` (left-right), `flipY` (top-bottom), then `rotation` clockwise (0, 90, 180 or 270; anything else is `invalid_tile_transform`). Only the picture changes; attributes, blocking and scripts see the same tile. `TileTransform` holds the rules: the eight results as matrices, `normalized` (the single spelling without `flipY`), and Tiled's gid flag bits (`fromTiledFlags`, `tiledFlags`), so a tile mirrored or turned in Tiled imports and exports that way ([Tiled conversion](/content/tiled_conversion.md)). The client draws it with LibGDX's scale and rotation (`MorganaWorldRenderer.drawTile`); the soft sun shadows are cast from the unturned picture. In the F1 editor **X** and **Y** mirror the brush and **Z** turns it (also the buttons beside Anim in the Tileset panel); a multi-tile stamp turns as one block (`MapEditSession.stampPlacement`), and the eyedropper picks up a tile's turn. `TilePlacement.toString` leaves the three fields out while they are unset, so replay content fingerprints of maps without turned tiles did not change. Tests: `TileTransformTest`, `MapEditSessionTest`, `TiledMultiTilesetTest`.

## Runtime tile changes
Scripts can change tiles while the game runs: `world.set_tile`, `world.set_tile_attribute` and `world.restore_tile` (capability `tiles`), and read them with `world.get_tile`, `is_walkable`, `find_path` and `line_of_sight` ([scripting](/systems/scripting.md#tiles)). A change lives in the simulation's copy of the map (same revision) and is undone by `restore_tile`, `reset_map`, a new version of the map or a restart; the map file is never written. `item_spawn` and `resource_node` cannot be set at runtime. Clients get the new cells as `MapTilesChanged`. Caveat: an F1 map edit saved while a script's change is on the map saves it into the file.

## Morals (`MapMoral`)
| Moral | PvP | Drop items on death | Notes |
| :--- | :--- | :--- | :--- |
| SAFE_ZONE | no | no | |
| OPEN_PVP | yes | yes | non-bound items drop and despawn after 2400 ticks |
| ARENA | yes | no | respawn in place |
| INSTANCED_DUNGEON | no | no | |

`Direction` has 8 values (4 cardinal + 4 diagonal). `MovementMode` is `GRID_LOCKED` or `SUB_TILE`.
