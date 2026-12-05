---
type: Concept
title: "Tileset Documents"
description: "Optional data/tilesets/tileset_<id>.json files that say what a sheet's tiles are: blocking, material (footsteps), flat, default animation and tags."
tags: [content, tiles, tilesets]
code: ["core-domain/src/main/kotlin/com/morgana/domain/map/TilesetDefinition.kt", "client-core/src/main/kotlin/com/morgana/client/audio/FootstepSurface.kt", "client-core/src/main/kotlin/com/morgana/client/render/TileShadowModel.kt", "client-core/src/main/kotlin/com/morgana/client/editor/MapEditSession.kt", "client-core/src/main/kotlin/com/morgana/client/state/ClientWorldState.kt"]
symbols: ["TilesetDefinition", "TileProperties", "ResolvedTileProperties", "TilesetCatalog", "withTileCollision", "FootstepSurface", "isFlatSurface", "tilesetCatalog"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-05T12:00:00Z }
stale_after: 2027-06-05T00:00:00Z
---

# Tileset Documents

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
| `animationFrames`, `animationSpeedMs`, `animationFrameStep` | The tile is placed animated when painted (unless the brush animates it itself); same meaning and ranges as on a placement ([maps and tiles](/domain/maps_and_tiles.md)). |
| `tags` | Free labels for scripts and tools (`door`, `tree`, `farmable`): `world.get_tile(...).tags` is the set of every layer's tags, and `register.on_enter_tile{ tags = { "trap" } }` runs only on tiles that carry one ([scripting](/systems/scripting.md#tiles)). |

Names (`material`, `defaultMaterial`, tags) are lowercase letters, digits and `_`, 1 to 32 characters. Validation (`ContentValidator`, collection `TILESETS`): `invalid_name`, `out_of_range` for negative positions, spans outside 1..256 and animation values outside the tile animation limits, and an `empty_entry` warning for an entry that sets nothing.

**Where it travels**: loaded with the other content (`WorldContentRepository.tilesets`, hot reload `sync("tileset", ...)`), kept on `WorldSimulation.tilesets` (no engine rule reads it, but scripts read tags and materials, so it is part of a replay's content fingerprint when a game has any) and sent to clients in `WorldContentCatalogDto.tilesets`; `ClientWorldState.tilesetCatalog` is the lookup the renderer, footsteps and map editor share.

**Legacy guesses**: tiles of a tileset with no document keep the engine's old rules for its built-in sheets: tileset 104 is wood and the `x4` RPG Maker pack slots and two regions of tileset 101 are stone (`FootstepSurface.legacyMaterial`); animated water and the `x0`/`x1`/`x4` pack slots are flat. A document overrides them.

**Authoring**: files only for now; the F1 editors have no tileset-properties form yet ([authoring gaps](/issues/f1_editor_authoring_gaps.md)).

Tests: `TilesetDefinitionTest` (resolution, defaults, collision, validation), `TilesetPropertiesInClientTest` (editor blocking, footsteps, flat tiles), `TiledCommandsTest` (Tiled-drawn collision).
