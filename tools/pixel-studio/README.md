# Pixel studio: local AI pixel art with RD Flow 64 and Aseprite

Draws real pixel art on your own GPU with [RD Flow 64](https://github.com/Retro-Diffusion/rd-flow-64) (Retro Diffusion's
271M-parameter model that draws every pixel on a 64 x 64 grid with its own palette and real transparency), scores the
candidates, finishes the chosen one into a game asset, and hands work to and from Aseprite. Agents drive it through the
`pixel_*` MCP tools or the CLI; a person can drive it from Aseprite.

Measured on an RTX 3060 laptop (6 GB): loading 10-40 s once, reading a new caption about 25 s (CPU, then cached on
disk for good), drawing 8 candidates 3-9 s, a palette-locked refine 1-4 s.

## Setup (once)

```powershell
.\tools\pixel-studio\setup.ps1            # clones rd-flow-64 into artgen/rd/rd-flow-64 (gitignored), makes its venv,
                                          # installs PyTorch (CUDA 12.8; -Torch cu126 for GTX 10, -Torch cpu)
$env:MORGANA_ASEPRITE = 'C:\path\to\aseprite.exe'   # or ASEPRITE_PATH, or aseprite on PATH
.\tools\pixel-studio\studio.ps1 serve     # keeps the model loaded on http://127.0.0.1:7071 (loopback only)
```

The weights (about 6.8 GB) download from Hugging Face on first use. `studio.sh` is the Linux/macOS launcher.

**Licence.** The code here is the engine's. RD Flow 64's weights are under the RD Flow 64 Model License: the model is
non-commercial (a game must not ship it or call it), the **images you make are yours** to use commercially, and images
made with it **must not be used to train AI models**. That is why the studio is a creator tool that writes PNGs and
never a runtime dependency, and why `pick` records each asset's origin in the game's `art-provenance.json`.

## The agent loop

1. **Caption.** `pixel_caption_guide {idea}` (or `studio.ps1 caption-guide "a red health potion"`) returns the rules
   the model was trained on: 120-200 words of plain sentences, subject part by part, pose, view and framing,
   background, rendering. The agent writes the caption itself; no other LLM is needed. Never "pixel art", "sprite",
   tag lists or hedges. **Framing sets the size**: "filling only the middle half of the frame" gives a subject about
   32 px tall (a 32 x 32 icon, no scaling); "the middle three quarters from top to bottom" about 48 px (a 32 x 48
   character cell).
2. **Draw.** `pixel_draw {name, caption, n: 8, target: "32x32", palette?}` writes `build/pixel-studio/runs/<name>/<NNN>/`
   and returns refs (`name/001#3`), checks and the numbered contact sheet as an image.
3. **Look and decide.** Drop candidates with flags (`cut_off`, `fragmented`, `too_big_for_target`, `noisy`,
   `off_palette`...); judge the rest by eye against the brief. Change the caption, not the seed, when every candidate
   misses the same way.
4. **Refine** (`pixel_refine`, all 64 x 64, all palette-aware):
   * img2img from a ref or PNG: `strength` 0.3 keeps layout and colours, 0.6 restyles or recolours, 0.85 mostly redraws.
   * inpaint with a 64 x 64 `mask` (white = redraw): add a crown, fix a face; everything else stays pixel-identical.
   * clean colours: `palette: "ref:<ref>:14"` with `from: <ref>` at strength 0.3 redraws on the candidate's own 14
     best colours (the model re-assigns pixels, cleaner than a naive remap).
   * variants that keep identity: the same source with a changed caption (a recolour, a pose change, a slight turn).
5. **Pick.** `pixel_pick {ref, to, size: "32x32", anchor: "center", colours?, outline?, game}` hardens alpha, optionally
   remaps or reduces colours, removes orphan pixels, trims and places the subject on the target canvas (no scaling),
   and records provenance when `to` is inside `game`. Use `anchor: "bottom"` for characters and props that stand.

`palette` everywhere accepts a preset (`pico8`, `sweetie16`, `endesga32`), a `.gpl`/`.hex`/`.pal`/`.txt`/`.json` file,
a hex list, `game` (the `palette` of the game's `art-bible.json`, the same file `art-audit` checks) or `ref:<image>:K`.

## The Aseprite loop

* `studio.ps1 aseprite sketch --out idea.aseprite --palette game --game games/roguelike`: a 64 x 64 file with a
  `sketch` layer and a translucent `mask` layer. Block out flat shapes in `sketch`; paint over what should change in
  `mask` (optional).
* `studio.ps1 refine --name idea --from idea.aseprite --caption-file cap.txt --strength 0.6`: the visible layers
  (minus `mask` and `rd ...`) are the source, the `mask` layer is the inpaint mask, and the candidates come back as
  layers `rd idea/001#i` (best first, only the first visible) in `idea.rd.aseprite` (`--in-place` to add them to the
  original). Toggle layers, keep one, paint over it.
* `studio.ps1 aseprite review <name/NNN>`: a run's candidates as frames with tags, on the run's palette.
* Finished `.aseprite` files go into the game with `node tools/game-dev/cli.mjs aseprite-sync`.

## Commands

`studio.ps1 <command>` (or `node tools/game-dev/cli.mjs pixel <command>`): `serve`, `status`, `stop`,
`caption-guide`, `caption-check`, `draw`, `refine`, `upscale`, `pick`, `score`, `sheet`, `palette list|show|export`,
`aseprite review|sketch`. Output is JSON (`--human` for a summary). Without a running daemon, `draw` loads the model
in-process (about a minute).

## What it is good at, and what it is not

* **Good:** items and icons, monsters and characters as single images, props, small buildings, portraits and small
  scenes (`--opaque`), at 64 x 64 or smaller; sketch-to-finished-art; local edits; palette-locked sets.
* **Experimental: `upscale`** (2-4x, up to 256 px): enlarge, then redraw in overlapping 64 x 64 windows on the
  source's palette. It adds texture at the new size but also stray marks; review it closely.
* **Not yet:** true direction turnarounds and animation. img2img keeps identity but turns a figure only part way.
  Animated 23 x 4 character sheets go through `artgen/spritekiln` (SpriteKiln -> Aseprite -> sheet).
* **Text and lettering** are beyond the model.

## Tests

```powershell
artgen\rd\rd-flow-64\.venv\Scripts\python.exe -m unittest discover -s tools/pixel-studio/tests -t tools/pixel-studio
node --test tools/game-dev/test/pixel-studio.test.mjs
```

The Python tests need only numpy and Pillow (the Aseprite test runs when Aseprite is found); the model itself is
exercised by running `draw` against the daemon.
