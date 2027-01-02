---
type: Playbook
title: "Make Your Game's Art"
description: "A creator's guide to giving a game its own tilesets, characters, icons, worn gear, projectiles and effects: file layout, sizes, the export, the art check and the F1 Art panel."
tags: [playbook, assets, creators, art]
code: ["engine-server/include/morgana/server/GameAssets.hpp", "engine-server/src/GameAssets.cpp", "engine-server/include/morgana/server/ArtCheck.hpp", "engine-server/src/ArtCheck.cpp"]
symbols: ["ArtCheck", "ArtReport", "GameAssets"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-12T12:00:00Z }
stale_after: 2027-05-11T00:00:00Z
---

# Make Your Game's Art

A game gets its own look by putting PNG files in its `assets/` folder. Nothing needs compiling. Anything you do not draw keeps the built-in art, so you can replace one picture at a time. The rules are in [game-owned art](/server/game_assets.md); this page is the order to work in.

## 1. Start from the built-in art
```
.\gradlew.bat :client-desktop:exportGameArt "-PartArgs=--game games/my-game"
```
This writes the tileset and the pictures your content actually uses (the characters your NPCs use, the icons your items use, and so on) as normal PNG files you can open in any paint program. They look exactly like the defaults until you change them. Run it from PowerShell. Files that already exist are kept unless you add `--force`.

## 2. What goes where
| Folder | One file is | Size |
| :--- | :--- | :--- |
| `assets/tilesets/<id>.png` | a sheet of square tiles, 32 x 32 unless `game.json` sets `tileArtSize` (16 for 16 px pixel art) | width and height multiples of the tile size |
| `assets/sprites/<id>.png` | a character: 3 walking frames across, 4 directions down (down, left, right, up) | width divisible by 3, height by 4 |
| `assets/icons/<id>.png` | an item picture | square, 8 to 256 pixels |
| `assets/paperdolls/<id>.png` | a layer drawn over a character for worn gear | square (8..256 px) or directional sheet matching `sprites` |
| `assets/projectiles/<id>.png` | an arrow, bolt or the like | square, 8 to 256 pixels |
| `assets/animations/<id>.png` | a spell or combat effect strip | single square (8..256 px) or horizontal strip of 1..64 square frames (e.g. `160 x 32`) |

The number in the file name is the id the content uses: an item with `iconId` 12 shows `icons/12.png`. Limits: 4 MB per file on disk (1 MB per file when uploaded live in-game) and 32 MB per game. Single pictures are drawn at tile size, so a bigger square is just sharper.

## 3. Check it
```
.\gradlew.bat :server-app:validateArt "-PcontentArgs=--game games/my-game"
```
(leave the argument off to check every game). It lists how many files of each kind you ship, every file the server would refuse and why (wrong size, bad name, not a PNG), and warns about files nothing uses, such as `icons/9.png` when no item has icon 9. Errors fail the command; warnings do not. It also runs as part of `.\gradlew.bat check`.

## 4. Import or preview it in the game
Join, press `F1`, then Panels (or `P`) and open **Art**. It shows every tileset, icon, character, worn-gear layer, projectile and effect picture, with a gold corner on the ones your game supplied, and says which ids your items and NPCs use that have no picture at all (the game draws a stand-in for those).

To replace or add art without restarting the server, select a category tab, enter or click a target id (for example `12`), and click **Import PNG...** (desktop uses the native file dialog; web uses the browser file picker). The client validates dimensions first (`ArtImportValidator`), sends `c_admin_import_art` (`EDIT_CONTENT`), and the server writes the file atomically and pushes `s_admin_art_updated` live to all connected players (disk edits made directly still require a server restart unless imported through the editor).

## Authoring art externally
Procedural pixel-art, layered paper-doll characters, music, SFX, and AI pixel-art tooling (`:artgen`, `:game-art`, and the audio/image generators in `tools/game-dev/`) were moved out of Morgana Engine into the standalone **AssetForge** toolkit on 2026-12-21. You can generate PNGs and OGG/WAV audio with AssetForge, Aseprite, or any paint/audio editor, then drop the resulting files into the game's `assets/` folders above and validate them with `:server-app:validateArt`.

For layered characters (`paperdollingV2: true` in `game.json`), match your game's `sprites` profile (default 23 columns x 4 rows of 32 x 48 cells), give items `paperdollSpriteId`, and update `sprites.uiHeights` in `game.json` if frame heights change.

## Good to know
- Clients that predate the extra kinds are sent only tilesets and sprites, so they keep working ([protocol notes](/server/game_assets.md)).
- Audio is still built in. Texture atlas packing is on the [roadmap](/reference/roadmap_status.md).
