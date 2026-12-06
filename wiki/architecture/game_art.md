---
type: Module
title: "Module: game-art"
description: "Tooling, not engine: the shared 32 x 48 sprite kit, the public games' art exporters and the command line, on top of the generic :tilegen generators."
tags: [module, tooling, assets, sprites, games]
code: ["game-art/src/main/kotlin/com/morgana/gameart", "game-art/build.gradle.kts", "game-art/specs"]
symbols: ["GameArtCli", "LpcRpgArtExporter", "VfxArt", "PngFinish", "RoguelikeGameExporter", "RoguelikeIconArt", "RpgSpriteGenerator", "RpgNpcKind", "RpgEnemyKind", "WhiteRiverPlayerGenerator"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-22T12:00:00Z }
stale_after: 2027-05-21T00:00:00Z
---

# Module: `:game-art`

`:tilegen` is the generic pixel-art toolkit; it knows no game. `:game-art` holds everything that is specific to one of the bundled games and nothing else: a game's NPC, monster and class sprite kits, the JSON specs for its class looks (`game-art/specs/`), and the exporters that write the result into that game's `assets/` in the engine layout. It depends on `:tilegen`; no engine module depends on it, and the engine boundary test (`EngineBoundaryTest`) does not let an engine module name a game.

| Package | Role |
| :--- | :--- |
| `sprite` | `RpgSpriteGenerator` (with `RpgNpcKind` and `RpgEnemyKind`) and `MonsterArt`: the shared 32 x 48 NPC and monster kit that the exporters build on. |
| `export` | `RoguelikeGameExporter` and `RoguelikeIconArt`: draw a game's sprites, paperdolls, tilesets and icons straight into its `assets/`, writing only the ids they own. |
| `whiteriver` | Player, enemy, item and skill generators for the action RPG. |
| `cli` | `GameArtCli`; run `.\gradlew.bat :game-art:run "--args=<command> ..."` from the repository root. Commands: `sprites <npcs|enemies|all>`, `roguelike export --game <folder> [--only ...] [--enemies 201:ratling,202:apparition]` (`--enemies` draws any `RpgEnemyKind` at sprite ids of the game's choosing, for games built on the template), `whiteriver <players|enemies|items|skills|all>`. |

Per-game tileset specs are plain JSON that tilegen's `gametilesets` command renders (`--specs <folder>`); the public games keep theirs in their own folders. A private game's own exporter, specs and tests stay local and gitignored, next to the game: run a local-only exporter with `.\gradlew.bat :game-art:runLocal -PmainClass=<its main class> --args="..."`, which runs any main class on this module's classpath. See [tilegen](/architecture/tilegen.md).

## LPC 64 x 64 art, effects and the RMXP finish
`LpcRpgArtExporter` (`lpc-rpg --game <folder> [--only sprites,icons,projectiles,animations,paperdolls,appearance] [--finish rmxp]`) draws 64 x 64 LPC-layout NPCs, monsters, worn-gear paper dolls, appearance layers, icons, projectiles and spell effects.

* **NPC colours.** `PaperDollLoadout` carries its own `outfitPalette` / `accentPalette` / `hairPalette`, which `effectiveTheme()` lays over the theme, so `base.copy(theme = theme.copy(outfitPalette = ...))` silently kept the base's grey undercloth and every NPC came out in the same white clothes. `LpcRpgArtExporter.dressed` takes the palettes from the theme and gives each NPC trousers in a dark, muted step of its outfit colour.
* **Effects** (`VfxArt`, ids 1 to 7: fire burst, mending light, frost nova, rekindle, arcane burst, impact slam, sword slash): five 32 x 32 frames with anticipation, peak and dissipation, hard bands of a five-step element ramp with translucent outer bands, lobed edges, and particles (sparks with trails, shards, motes, runes, smoke, dust, debris) that keep their direction across frames. They replace the expanding circles and rings of `RoguelikeIconArt` in this exporter (the roguelike's own export is unchanged).
* **`--finish rmxp`**: icons and projectiles get `RmxpFinish.finishIcon` (bevel, object grade, sel-out), NPC and monster sprites `RmxpFinish.finishSprite` (grade and sel-out, no bevel). Player bodies (1, 11), paper dolls and appearance layers are left as drawn: the engine tints them and lays them over one another.
* **`finish-png --kind icon|sprite --in <folder> --out <other folder> [--files a.png,b.png]`** (`PngFinish`) applies the same finish to PNGs drawn elsewhere (hand-made or script-made art), so they need not be redrawn. It refuses to write into its input folder, since finishing a finished file grades it twice.

Tests: `LpcArtPolishTest`.

Tests never write into `games/`: they export into a temp directory. A new game with its own art kit adds its generator and exporter here (or ships its own art as plain files).
