# Make a tile-based game

*New to Morgana? Do [Make your first game in 15 minutes](GETTING_STARTED.md) first: it shows the client, the F1 editors and how a realm is made. This guide is the next step for a game built on tiles: your own pixel art, tiles that know what they are, terrain that joins up by itself, maps drawn in Tiled or written as text, and tile rules in Lua.*

Everything here is data. A game is a folder (`games/<id>/`) with `game.json`, `data/` (JSON content), `assets/` (pictures and sounds) and `scripts/` (Lua). The F1 editors and the commands below all read and write those same files and go through the same validation, so you can mix them freely.

| Step | What you do |
| :--- | :--- |
| 1 | Choose your tile size |
| 2 | Add your tileset art |
| 3 | Tell the engine what the tiles are |
| 4 | Declare autotiles (water, paths, cliffs) |
| 5 | Draw the maps: F1, Tiled, recipes or text |
| 6 | Add tile rules in Lua |
| 7 | Check everything |

## 1. Choose your tile size

Set `tileArtSize` in `game.json` to the pixel size of one tile in your art: `16` for classic 16 px pixel art, `32` (the default) for larger tiles, anything from 8 to 128.

```json
{ "id": "my-game", "name": "My Game", "tileArtSize": 16 }
```

Only the pictures change size. The world is always 32 units per tile, so walking speed, ranges, hitboxes and light radii mean the same in every game, and nothing else needs adjusting. See [game definition](../wiki/domain/game_definition.md).

## 2. Add your tileset art

A tileset is a PNG sheet of square tiles: `assets/tilesets/<id>.png`, width and height multiples of `tileArtSize`. The `<id>` is the number maps use to refer to the sheet (`tilesetId`). Use as many sheets as you like; one map can mix them.

* **Your own art**: drop the PNGs in and run the art check. It lists every file the server would refuse and why:
  ```powershell
  .\gradlew.bat :server-app:validateArt "-PcontentArgs=--game games/my-game"
  ```
* **Generated art**: the `tilegen` tool turns short JSON specs into themed sheets, including the autotiles of step 4, and writes `tilesets.index.json` naming every tile. See [tilegen](../wiki/architecture/tilegen.md) and [make your game's art](../wiki/playbooks/make_game_art.md).

The F1 **Art** panel shows what your game ships.

## 3. Tell the engine what the tiles are

A **tileset document**, `data/tilesets/tileset_<id>.json`, says what the tiles of sheet `<id>` are. It is optional, and a list of rectangles where later entries override earlier ones, so you describe a sheet as a broad rule and then the exceptions:

```json
{
  "id": 4,
  "name": "Dungeon",
  "defaultMaterial": "stone",
  "tiles": [
    { "x": 0, "y": 0, "width": 8, "height": 2, "flat": true },
    { "x": 0, "y": 2, "width": 8, "blocks": true, "tags": ["wall"] },
    { "x": 3, "y": 2, "blocks": false, "material": "wood", "tags": ["door"] },
    { "x": 0, "y": 5, "animationFrames": 4, "animationSpeedMs": 150 },
    { "x": 6, "y": 6, "tags": ["spikes"] }
  ]
}
```

| Property | What it does |
| :--- | :--- |
| `blocks` | Painting the tile also makes the cell solid, in the F1 editor and for maps drawn in Tiled. |
| `material` | The footstep sound `footstep_<material>`. |
| `flat` | Floors, water and paths: no shadow, nothing stands on them. |
| `animationFrames`, `animationSpeedMs`, `animationFrameStep` | The tile is placed animated; the frames are the tiles to its right. Buildings and other world objects move by it too. |
| `animationSpread` | Each copy of an animated upright picture (`standeeBasePx`) starts at its own moment. |
| `tags` | Your own labels, for Lua rules (step 6) and tools. |

You can also edit this in the game: `F1`, then the **Tilesets** panel, where each rectangle is one line such as `0,2 8x1 blocks tags=wall`. Full reference: [tileset documents](../wiki/content/tilesets.md).

## 4. Declare autotiles

An autotile is a family of tiles (water, a dirt path, a cliff top) whose pieces join up by themselves: paint any piece and the editor picks the right edge or corner for it and its eight neighbours. Declare them in the same tileset document:

```json
"autotiles": [
  { "name": "water", "x": 0, "y": 8 },
  { "name": "path", "layout": "CARDINAL_16", "x": 8, "y": 8, "edgesJoin": false }
]
```

* `BLOB_47` (the default) uses all eight neighbours and has 47 pieces; `CARDINAL_16` uses the four sides and has 16.
* `x`, `y` is where the pieces start. The standard order is the one `tilegen` writes: the masks in ascending order, row by row, 8 to a row for a blob and 4 for cardinal. A sheet laid out another way places its pieces with `cells`.
* `joins` lists other autotiles that count as more of this one (a `bridge` that continues a `path`). `edgesJoin: false` stops the map's edge counting as more of it.

The chosen pieces are stored as ordinary tiles, so maps work everywhere. See [autotiles](../wiki/content/tilesets.md#autotiles).

## 5. Draw the maps

Four ways, all ending in the same `data/maps/map_<id>.json`. Use whichever suits each map.

**In the game (F1).** Stand in your world as the Owner and press `F1`. `B` brush, `R` rectangle, `G` fill, `E` erase, `I` eyedropper, `X` / `Y` mirror the brush, `Z` turns it. Drag across the tileset to paint a stamp of several tiles. In **Attributes**, pick what a tile does (blocked, warp, shop, light...); tick **Add to the tile's attributes** to give one tile several, such as a light on a shop counter. `Ctrl+S` saves to the running server. See [the F1 editor](../wiki/client/f1_editor.md).

**In Tiled.** Export the maps, draw in [Tiled](https://www.mapeditor.org/), import them back:
```powershell
.\gradlew.bat :server-app:tiledExport "-PcontentArgs=--game games/my-game"
.\gradlew.bat :server-app:tiledImport "-PcontentArgs=--game games/my-game --file games/my-game/tiled/map_001.tmj"
```
Every sheet stays its own Tiled tileset; flipped and rotated tiles, animation and attributes travel both ways; tiles marked `blocks` become solid in a map drawn only in Tiled. The import validates before it saves and refuses a file that is older than the map on disk. See [Tiled conversion](../wiki/content/tiled_conversion.md).

**From Tiled or patches.** Paint maps in the `F1` map editor, Browser Studio Atlas (`/studio/`), Tiled (`.tmj` round-trip via `:server-app:tiledImport` / `tiledExport`), or non-destructive spatial patches (`node tools/game-dev/cli.mjs patch-map`).

**As text.** A map file keeps its tiles as a palette and one line of numbers per map row, so it is small, diffs well and can be written by hand or by any script:
```json
"tiles": {
  "palette": [ { "tilesetId": 4, "srcTileX": 0, "srcTileY": 0 }, { "tilesetId": 4, "srcTileX": 1, "srcTileY": 2 } ],
  "layers": { "GROUND": [ "1,1,1,1,1", "1,2,2,2,1" ] },
  "attributes": [ { "_type": "blocked" } ],
  "attributeRows": [ "0,0,0,0,0", "0,1,1,1,0" ]
}
```
`0` is empty. In `attributeRows`, `3+7` gives a tile attribute 3 with 7 as an extra. Older files are rewritten in this form with `:server-app:migrateMaps`. See [maps and tiles](../wiki/domain/maps_and_tiles.md#map-files).

## 6. Add tile rules in Lua

Scripts in `scripts/` read and change tiles while the game runs. Give the game the `tiles` capability in `game.json` (`"capabilities": [..., "tiles"]`) to let scripts change tiles.

```lua
-- Spikes hurt, then show as sprung.
register.on_enter_tile{ tags = { "spikes" }, run = function(player, tile, world)
    world.damage_player(player.id, 10)
    world.set_tile(tile.map_id, tile.x, tile.y, "mask_1", { tileset = 4, x = 7, y = 6 })
end }
```

* `world.get_tile(map, x, y)` gives the tile's layers, attributes, tags and material.
* `world.set_tile`, `world.set_tile_attribute` and `world.restore_tile` change a tile for everyone at once (a door that opens, a bridge that falls). Changes last until restored or the server restarts; they are never written to the map file.
* `world.is_walkable`, `world.find_path` and `world.line_of_sight` answer questions monsters and puzzles need.

See [scripting: tiles](../wiki/systems/scripting.md#tiles) and the [API reference](API_REFERENCE.md).

## 7. Check everything

```powershell
.\gradlew.bat :server-app:validateContent "-PcontentArgs=--game games/my-game"
```
Every problem names its file and the exact field (`/tiles/3/material`, `/autotiles/0/cells/2/mask`), so you, an editor or an AI assistant can go straight to it. The server runs the same checks before it accepts any change, from any of the routes above. Then play it: **Local Worlds**, pick the realm, **Play**.
