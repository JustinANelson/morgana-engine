# game-dev: Fast LLM Tooling for Morgana Games

Zero-dependency Node.js (>= 18) utilities for authoring and verifying Morgana Engine games (such as `games/white-river`, `games/roguelike`, `games/trevana-realms`, or standalone game folders).

## Commands

```powershell
# Interactive no-code game generator (or pass flags)
.\new-game.bat
node tools/game-dev/cli.mjs create --name "Starlight Valley" --genre farming --skin classic

# Generate GAME_INDEX.md (next free IDs, entity tables, map graph, Lua hooks/vars, HUD sources)
node tools/game-dev/cli.mjs index games/white-river --write

# Run sub-second semantic checks (JSON syntax, id==filename, cross-refs, map bounds/warps, Lua capabilities/lint, assets)
node tools/game-dev/cli.mjs check games/white-river
node tools/game-dev/cli.mjs check games/white-river --json

# Generate LuaLS type stubs (types/morgana.lua + .luarc.json) from script-luak Kotlin sources
node tools/game-dev/cli.mjs lua-types games/white-river --write

# Inspect PNG assets, validate tile/cell dimensions, compute sprites.uiHeights, and generate an HTML contact sheet
node tools/game-dev/cli.mjs assets games/white-river --write-ui-heights --sheet build/assets-sheet.html

# Losslessly optimize game PNGs in-place (or --dry-run to preview savings)
node tools/game-dev/cli.mjs assets games/white-river --optimize

# Multi-genre studio SFX synthesis (85+ layered stereo presets across 8 genres, variations, WAV or OGG via ffmpeg/libvorbis)
node tools/game-dev/cli.mjs sfx --list-genres
node tools/game-dev/cli.mjs sfx --list-presets --genre fantasy_rpg
node tools/game-dev/cli.mjs sfx --preset sword_swing --variations 3 --out games/white-river/assets/sounds/sword_swing.ogg
node tools/game-dev/cli.mjs sfx --spec audio-specs/sfx.json --out games/white-river/assets/sounds --format ogg

# Multi-genre seamless stereo music (32 presets, 18 instruments, 15 drums; synth, MIDI, FluidSynth SF2, or Lyria 4 Interactions API)
node tools/game-dev/cli.mjs music --list-genres
node tools/game-dev/cli.mjs music --list-presets --genre scifi_cyberpunk
node tools/game-dev/cli.mjs music --preset cyberpunk_neon --out games/white-river/assets/music/cyberpunk_neon.ogg --bars 8
node tools/game-dev/cli.mjs music --preset fantasy_battle --out build/fantasy_battle.mid
node tools/game-dev/cli.mjs music --preset spring --backend sf2 --soundfont gm.sf2 --out spring.ogg
node tools/game-dev/cli.mjs music --preset spring --backend lyria --model lyria-4 --out spring.ogg
node tools/game-dev/cli.mjs music --preset spring --backend lyria --edit-from <interactionId> --prompt "Replace the flute with cello" --out spring_v2.ogg
node tools/game-dev/cli.mjs ambient --list-presets
node tools/game-dev/cli.mjs ambient --preset birdsong --out games/white-river/assets/sounds/birdsong.ogg --duration 16

# Generate cohesive genre audio pack (auto-detects genre & data/ refs, writes audio-bible.json & audio-provenance.json, never overwrites)
node tools/game-dev/cli.mjs audio-pack games/white-river --variations 3 --dry-run
node tools/game-dev/cli.mjs audio-loopify raw_track.mp3 --out games/white-river/assets/music/theme.ogg
node tools/game-dev/cli.mjs audio-gallery games/white-river --out build/audio-gallery.html

# Audit audio size budgets, LUFS loudness, stereo correlation, loop-seam clicks, missing data/ refs, and optionally normalize/trim
node tools/game-dev/cli.mjs audio-check games/white-river --audit-refs --normalize --trim-silence

# Illustrated banners, splash art, mascots & expression portraits (auto|gemini|comfyui|procedural + post-processing)
node tools/game-dev/cli.mjs illustrate --list-presets
node tools/game-dev/cli.mjs illustrate --preset banner --style-ref anchor.png --out games/white-river/assets/pictures/banner.png
node tools/game-dev/cli.mjs illustrate --preset mascot --remove-bg --pixelize 64x64 --outline --out mascot.png
node tools/game-dev/cli.mjs portraits --name baker --out games/white-river/assets/pictures/portraits --backend auto

# Import RPG Maker 3x4 or Universal LPC 64x64 sheets to Morgana 23x4 layout, and generate interactive visual QA gallery
node tools/game-dev/cli.mjs import-sheet hero_rm.png --out games/white-river/assets/sprites/1.png --format rpgmaker-char
node tools/game-dev/cli.mjs qa-gallery games/white-river --out build/qa-gallery.html

# Non-destructive spatial map patching, transactional content bundles, art-bible audit, isolated sandboxes, and unified MCP
node tools/game-dev/cli.mjs patch-map games/white-river/data/maps/map_001.json --ops ops.json --dry-run
node tools/game-dev/cli.mjs apply-bundle games/white-river --bundle quest_bundle.json --dry-run
node tools/game-dev/cli.mjs art-audit games/white-river --json
node tools/game-dev/cli.mjs sandbox games/white-river --dry-run
node tools/game-dev/cli.mjs mcp

# Pack PNGs into an optimized spritesheet atlas + JSON frame manifest
node tools/game-dev/cli.mjs atlas games/white-river/assets/icons --out build/icons-atlas --padding 1 --pot

# Compile branching .dlg dialogue scripts into EventDefinition JSON files (never overwrites unless --force)
node tools/game-dev/cli.mjs dialogue dialogues/ --out games/white-river/data/events

# Watch data/scripts/dialogues and auto-check + reload a running --agent server
node tools/game-dev/cli.mjs watch games/white-river --admin http://127.0.0.1:7003 --data server-data

# Pixel-diff two PNGs, audit economy loops, inspect flag/var dependencies, or render world seam map
node tools/game-dev/cli.mjs img-diff before.png after.png --out diff.png
node tools/game-dev/cli.mjs economy games/white-river
node tools/game-dev/cli.mjs graph games/white-river --out build/deps.mmd
node tools/game-dev/cli.mjs world-map games/white-river --out build/world-map.html

# Network latency/jitter proxy, 4-bit autotiler, LDtk importer, i18n, Aseprite sync, save inspector
node tools/game-dev/cli.mjs net-sim --listen 7199 --target 127.0.0.1:7002 --latency 100 --jitter 25
node tools/game-dev/cli.mjs autotile map_001.json --rules autotiles.json --write
node tools/game-dev/cli.mjs import-ldtk world.ldtk --out games/my-game/data/maps
node tools/game-dev/cli.mjs i18n extract games/white-river --out build/strings.json
node tools/game-dev/cli.mjs aseprite-sync art-src/ --game games/white-river --dry-run
node tools/game-dev/cli.mjs save-inspect server-data

# Multi-client co-op launcher, reference/orphan finder, balance curve sim, dialogue decompiler, patch manifest
node tools/game-dev/cli.mjs multi-client --count 2 --admin http://127.0.0.1:7003 --data server-data --connect 127.0.0.1:7002
node tools/game-dev/cli.mjs refs games/white-river --orphans
node tools/game-dev/cli.mjs balance-sim games/white-river --max-level 10
node tools/game-dev/cli.mjs dialogue-decompile games/white-river/data/events/event_001.json
node tools/game-dev/cli.mjs patch-manifest build/export/white-river --out build/patch-manifest.json

# Export a validated standalone game bundle (server-only, native client, or wasm)
node tools/game-dev/cli.mjs export games/white-river --out build/export/white-river --target native --zip
```

## Automatic `PostToolUse` Validation

When a game folder is linked via `node tools/agent-coord/cli.mjs link-game <game-dir>` (or inside `Morgana Engine`), editing `data/**/*.json`, `scripts/*.lua`, or `game.json` triggers `validateGameEdit()` in `tools/game-dev/lib/validate-edit.mjs` to catch syntax errors, ID mismatches, missing Lua capabilities, and `.reload-status.json` rejections immediately.

## Tests

```powershell
node --test tools/game-dev/test/*.test.mjs
```
