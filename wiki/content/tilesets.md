---
type: Concept
title: "Tileset Documents"
description: "Optional data/tilesets/tileset_<id>.json files that say what a sheet's tiles are: blocking, material (footsteps), flat, default animation and tags."
tags: [content, tiles, tilesets]
code: ["core-domain/src/main/kotlin/com/morgana/domain/map/TilesetDefinition.kt", "core-domain/src/main/kotlin/com/morgana/domain/map/Autotiling.kt"]
symbols: ["TilesetDefinition", "TileProperties", "ResolvedTileProperties", "TilesetCatalog", "withTileCollision", "AutotileDefinition", "AutotileLayout", "AutotileCell", "Autotiler"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-05T12:00:00Z }
stale_after: 2027-06-05T00:00:00Z
---

# Tileset Documents

*Creator walkthrough: [Make a tile-based game](../../docs/MAKE_A_TILE_GAME.md).*

A tileset's pixels are `assets/tilesets/<id>.png` (or the built-in art). A **tileset document**, `data/tilesets/tileset_<id>.json` (collection `TILESETS`, model `TilesetDefinition`, schema `docs/schemas/tilesets.schema.json`), says what those tiles *are*. It is optional: a game without any behaves as before. Added 2026-12-05 to replace guesses from tileset ids hard-coded in the client.

```json
{
  "id": 4,
  "name": "Dungeon",
  "defaultMaterial": "stone",
  "tiles": [
    { "x": 0, "y": 0, "width": 8, "height": 2, "flat": true },
    { "x": 0, "y": 2, "width": 8, "blocks": true, "tags": ["wall"] },
    { "x": 3, "y": 2, "blocks": false, "material": "wood", "tags": ["door"] },
    { "x": 0, "y": 5, "animationFrames": 4, "animationSpeedMs": 150 }
  ]
}
```

`tiles` is a list of rectangles (`x`, `y`, `width`, `height` in tiles, default 1 x 1). Every property is optional; **later entries override earlier ones field by field** and `tags` add up, so a sheet is described as a broad rule followed by its exceptions (`TilesetDefinition.propertiesAt`).

| Property | Effect |
| :--- | :--- |
| `blocks` | Painting the tile in the [F1 map editor](/client/f1_editor.md) also sets the cell to `blocked` when the brush paints no attribute and the cell has none; erasing it opens a cell that was blocked only by it. A map drawn purely in Tiled gets the same collision on [import](/content/tiled_conversion.md) (`TilesetCatalog.withTileCollision`). Movement still reads only the cell's attribute, so a map file means exactly what it says. |
| `material` (and `defaultMaterial`) | The footstep sound `footstep_<material>` when the local player steps on the tile (`FootstepSurface`: MASK_2, then MASK_1, then GROUND, first tile whose tileset names one). A game adds its own `footstep_grass` etc. as sound files; without one the step plays `footstep_dirt`. |
| `flat` | The tile lies flat (floor, water, path): it never casts a sun shadow or roots a standing prop (`TileShadowModel.isFlatSurface`, [rendering](/client/rendering.md)). `false` makes a tile stand even where the old guess said flat. |
| `standeeBasePx` | Makes the whole `width` x `height` rectangle one upright picture that faces the camera (a tree, a house, a crop). A map cell or a world object places only its top-left tile; the picture stands on the centre of that cell, with its ground point this many pixels above the rectangle's bottom edge (`0..1024`). Works in every camera, on `MASK_*` and `FRINGE_*` layers, and with `<sheet>_glow.png` (`world/TileStandees`, `render/MapRendererStandees.cpp`). Picture size does not block: block the footprint's cells yourself. |
| `standeeTurns` | The same thing seen from other sides, for a camera the player can turn: `[{"tilesetId": 70, "x": 0, "y": 0}, ...]` (at most 31), each naming the top-left tile of another standee entry. With N of them the circle has N + 1 equal steps: the entry itself is the view at `ui.cameraYawDeg`, then these in order as the camera turns clockwise (yaw rises). The client draws the nearest view (`TileStandees::facing`). Without it a picture faces the camera from every side, which suits trees and barrels but makes a house seem to turn. Pair it with `ui.cameraYawSnapDeg`; one sheet for each angle keeps unused angles out of a phone's memory. A map places only the first entry. |
| `animationFrames`, `animationSpeedMs`, `animationFrameStep` | The tile is placed animated when painted (unless the brush animates it itself); same meaning and ranges as on a placement ([maps and tiles](/domain/maps_and_tiles.md)). Standees and world objects (a kind's sprite, each of its `looks`, a crop's stages) animate by this entry without being painted, so a building a player places moves too, and a `working` look can smoke while the plain one does not. A standee seen from another side uses the entry of that side. The frames of a standee are whole pictures side by side: write the step, at least its `width` (error `overlapping_frames`). |
| `animationSpread` | `true`: each copy of an animated standee starts its loop at a moment worked out from its cell (`TileStandee::startMs`), so a row of mills does not turn as one. Default `false`: all copies show the same frame. Warning `no_effect` on an entry that is not an animated standee. |
| `tags` | Free labels for scripts and tools (`door`, `tree`, `farmable`): `world.get_tile(...).tags` is the set of every layer's tags, and `register.on_enter_tile{ tags = { "trap" } }` runs only on tiles that carry one ([scripting](/systems/scripting.md#tiles)). |

Names (`material`, `defaultMaterial`, tags) are lowercase letters, digits and `_`, 1 to 32 characters. Validation (`ContentValidator`, collection `TILESETS`): `invalid_name`, `out_of_range` for negative positions, spans outside 1..256 and animation values outside the tile animation limits, and an `empty_entry` warning for an entry that sets nothing.

## Autotiles
Since 2026-12-05 a tileset document can declare **autotiles**: families of tiles (water, a cliff, a dirt path) whose pieces are picked from the neighbouring tiles, so painting any piece picks the right edge or corner for it and its eight neighbours (`AutotileDefinition`, `Autotiler`, `core-domain/.../map/Autotiling.kt`).

```json
"autotiles": [
  { "name": "water", "x": 0, "y": 4 },
  { "name": "path", "layout": "CARDINAL_16", "x": 0, "y": 10, "edgesJoin": false, "joins": ["bridge"] }
]
```

| Field | Meaning |
| :--- | :--- |
| `name` | Lowercase letters, digits and `_`; unique in the tileset. |
| `layout` | `BLOB_47` (default; eight neighbours, bits N 1, NE 2, E 4, SE 8, S 16, SW 32, W 64, NW 128, a corner only with both its sides) or `CARDINAL_16` (four sides, N 1, E 2, S 4, W 8). Same bits as `tilegen`. |
| `x`, `y`, `columns` | Where the pieces start on the sheet. In the **standard order** the layout's masks run in ascending order, row by row, `columns` to a row (default 8 for a blob, 4 for cardinal): what `tilegen` writes. |
| `cells` | `{ "mask", "x", "y" }` entries that put a mask's piece elsewhere; a sheet laid out another way lists all of them. |
| `joins` | Other autotile names (in any tileset) that count as more of this one. |
| `edgesJoin` | Past the map's edge counts as joined (default `true`, right for water and ground). |

A neighbour joins when its tile on the same layer is a piece of the same autotile or of one it `joins`. A missing blob piece falls back to the piece of its four sides. Only the tile's sheet position changes: animation, flips and turn are kept, and tiles that are not pieces are never touched. The [F1 map editor](/client/f1_editor.md) re-picks after every brush, rectangle, fill, erase and stamp (`MapEditSession.autotiled`, one undo step with the edit); `Autotiler.retileAll` repairs a whole map for tools. Validation: `invalid_autotile` (name, negative positions, `columns` outside 0..64, a mask the layout does not have, two masks on one tile) and `duplicate_autotile`. `TilesetDefinition.toString` leaves `autotiles` out while it is empty, so replay fingerprints did not change. Tests: `AutotilerTest`, `MapEditSessionTest`.

The older `TilePlacement.autotileMode` (`RMXP_47`, `RMVX_16`...) is a per-placement drawing flag for packed RPG Maker sheets and is unrelated.

**Where it travels**: loaded with the other content (`WorldContentRepository.tilesets`, hot reload `sync("tileset", ...)`), kept on `WorldSimulation.tilesets` (no engine rule reads it, but scripts read tags and materials, so it is part of a replay's content fingerprint when a game has any) and sent to clients in `WorldContentCatalogDto.tilesets`; `ClientWorldState.tilesetCatalog` is the lookup the renderer, footsteps and map editor share.

**Legacy guesses**: tiles of a tileset with no document keep the engine's old rules for its built-in sheets: tileset 104 is wood and the `x4` RPG Maker pack slots and two regions of tileset 101 are stone (`FootstepSurface.legacyMaterial`); animated water and the `x0`/`x1`/`x4` pack slots are flat. A document overrides them.

**Authoring**: as files, or in the F1 **Tilesets** panel (since 2026-12-05; `TilesetForm` over `ContentEditorPanel`, saved with `c_admin_save_tileset` / `SaveTilesetDefinition`, validated like any content and written to `data/tilesets/`). The panel shows the name, the default material and two text areas, one line per entry: tile properties as `x,y [WxH] [blocks|open] [flat|standing] [material=stone] [frames=4] [speed=150] [step=1] [tags=door,wall]`, autotiles as `name [blob|cardinal] x,y [columns=8] [joins=a,b] [edges=no]` (`#` starts a comment line). Pieces a file placed with `cells` are kept for an autotile of the same name. **New tileset** takes the first sheet the game has with no document. Point at a tile in the Tileset panel to read its x, y. Saving reaches every client at once, so the editor's blocking and autotiling use it straight away. Tests: `TilesetFormTest`, `LiveEditGameRulesTest`.

Tests: `TilesetDefinitionTest` (resolution, defaults, collision, validation), `TilesetPropertiesInClientTest` (editor blocking, footsteps, flat tiles), `TiledCommandsTest` (Tiled-drawn collision).
