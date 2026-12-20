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

## Characters: turnarounds, walk cycles and actions

RD Flow 64 has no reference-image input, but it draws a whole 64 x 64 picture at once, so a known view goes in the
left half and the new one is inpainted in the right half, captioned as "two views of the same character side by
side". The model copies hair, clothes, colours, height and feet from its neighbour.

1. Draw an anchor: a caption for "a front view and a side view of the same <character> stand side by side ... each
   one small, about two thirds of the height of the frame, standing at the bottom of the frame" gives two matching
   figures about 44-48 px tall (sized for 32 x 48 cells). Pick a candidate whose left figure faces the viewer.
2. `studio.ps1 --human turnaround --name hero --anchor hero_pair/001#4 --anchor-right --subject "young adventurer"
   --look-file look.txt --game games/roguelike`. `look.txt` holds the sentences describing the character (repeated in
   every caption); `--anchor-right` keeps the anchor's right figure as the right-facing view.
3. It draws the back (and side) views beside the front view, and walk strides by redrawing only the legs of each idle
   frame (the kept upper body stops the model turning walkers side-on). Candidates are ranked by the usual checks
   plus colour identity, height and feet against the anchor; strides are put on the idle frame's exact colours.
   Left is the mirror of right. The side view is checked for which way it faces (the lightest part of the head is
   usually the face) and mirrored to face right if needed; the result reports it, and `--right-faces left|right`
   overrides the check for light hair or helmets.
4. Actions (attack, cast, harvest, hurt, pickup) redraw each idle frame from the shoulders down (from the feet up
   for pickup) with the pose in the caption, and pick two different key frames per direction. From behind, only the
   space around the body and the feet are redrawn, so the cape stays and the weapon or spell appears beside it
   (otherwise the model turns the figure to face the camera); side-view casts do the same, so the spell appears in
   front of a figure that stays in profile. Jump lifts the idle frame along an arc. By default
   every state the game's `stateFrames` uses is drawn; `--actions attack,cast` or `none` chooses. `ride` is the
   seated rider with empty hands (the engine draws the mount separately). Crouching, flinching and seated poses never
   reach below the anchor's feet.
5. Out come `sheet_engine.png` in the game's `sprites` layout (rows down, left, right, up; columns per
   `stateFrames`; any state not drawn is filled with idle frames and reported as a placeholder), a 4x preview,
   `walk.gif`, and every step's candidates. `pick hero/001#0 --to games/<id>/assets/sprites/<n>.png --game
   games/<id>` installs it with provenance. A full 23 x 4 roguelike sheet takes about 10 minutes the first time
   (each new caption is read once) and 3-4 minutes after.

## Map tiles and wide scenes

* `tile --name grass --caption-file cap.txt`: 64 x 64 textures made seamless by a seam pass (roll by half, inpaint
  the cross where the edges meet, roll back). `seam_after` is a z-score of the join against the texture's own lines
  (below 2.5 cannot be seen). Finish with `pick grass#2 --to ... --colours 5 --cells 32`: few colours read as clean
  ground, and `--cells 32` writes the texture's 2 x 2 grid tiles as one strip.
* `extend --name hills --caption-file cap.txt --width 256 --wrap`: a scene of any width at the model's own quality,
  32 columns at a time beside the last 32, then a band redrawn across every join; `--wrap` joins the ends for a
  repeating parallax layer. Captions should say the landscape continues past both sides and keep the horizon level.

## Paperdoll gear layers

`paperdoll` draws worn gear as a layer sheet for the engine's paperdolls (an item's `paperdollSpriteId`, file
`games/<id>/assets/paperdolls/<n>.png`): the same layout as the body, transparent except the gear.

    studio.ps1 paperdoll --name iron_helm --body hero_full/004 --slot head --item "a round steel helmet with a riveted brim and a short nose guard"
    studio.ps1 pick iron_helm#0 --to games/<id>/assets/paperdolls/10.png

* `--body` is a turnaround run (its subject, look, style, cell and frames are reused) or any body sheet PNG in the
  engine layout (then pass `--game` or the look). The layer only fits the body it was drawn on.
* `--slot` names where it is worn. Slots are data: a band of the figure's height (`--band TOP,BOTTOM`, shares of the
  height from the top of the head; write `--band=-0.1,0.4` when it starts above the head), how far past the outline
  the gear may reach (`--pad`, px) and a method (`--method shape` for gear moved with that part of the body, such as
  headgear; `material` for clothing, which follows the body's colours). The built-in slots are `head` (shape),
  `torso`, `legs`, `feet` and `back` (material); the engine's names work too (`HELMET`, `ARMOR`, `BOOTS`,
  `CLOAK`, or the paperdoll slots `HEAD`, `TORSO`, `LEGS`, `FEET`, `BACK`). A name of your own takes a band and a
  method (`--slot hood --band=-0.1,0.4 --method shape`), and a built-in takes another band (a long coat:
  `--slot torso --band 0.3,0.85`). Headgear, body armour and leg armour were checked on the roguelike hero (a steel
  helmet, a red tabard, a grey mail shirt, steel greaves: on every frame in every direction); every other slot, and
  any slot given a band, pad or method of its own, is flagged experimental. A wide waist band (0.5-0.68) for a
  leather belt on the roguelike hero, who already wears one, repainted the whole tunic band and blotched every pose,
  so there is no built-in belt slot: give a narrow band of your own and check every frame. Weapons, shields and
  gloves are not drawn yet.
* `--item-id ID --game games/<id>` draws an item of that game: its slot (its `paperdollSlot`, else its equipment
  slot's, as the engine resolves it; an `ACCESSORY` needs `--slot`) and, without `--item`, its name and description
  as the gear's words. The run reports `target`, the `assets/paperdolls/<paperdollSpriteId>.png` to pick it to.
* Headgear is moved with the head. Clothing follows the body's colours instead, since arms move in every pose: the
  idle frame shows which colours the gear covered (the tunic's) and what it made of them, and every other frame gets
  the same change wherever those colours are (shades of their own matched to the nearest), using the drawn pattern
  where the body did not move. Pose frames are also redrawn in a mask of just their clothing pixels and keep the
  drawing when it adds as much of the gear's colour as the idle gear has; gear without colours clearly apart from the
  clothing it covers (grey mail on a grey tunic) cannot be checked, so it keeps the colour transfer (subtler on
  action frames). Gear that covers a colour only in part (greaves that stop at the knee) carries only its own colour
  (the steel) to the same place nearby. Gear colours are told apart from the clothing underneath and from the body
  outside the slot (a knife at the hip does not count); a side view with too few of its own is checked by the
  front's colours (the same piece), but the back never is, since a cape there fills the redraw mask.
* The gear is drawn on the front idle frame, then on the side and back idle frames beside the geared front, so it is
  one piece all the way round; left mirrors right when the body's rows are mirrors.
* Every other frame gets the idle layer moved to where that part of the body went (walks, attacks, jumps). Where it
  cannot be found (a crouch redraws the head), the gear is drawn on that frame, and kept only if it has most of the
  idle gear's own colours (the colours the body does not have, such as a helmet's steel); otherwise the idle layer is
  moved to the nearest match. `--human` lists the frames that needed either.
* Check `worn_x4.png` (the body wearing it). On a 48 px cell, jump frames lift the head to the top edge, which can
  clip a tall helmet.

## Bosses and other tall figures

`tall` grows a figure past 64 px. Draw its upper half first (`draw` with a caption for "the upper half of a huge
stone golem ..., its body continuing below the bottom of the frame") and pick a candidate. Then
`tall --name golem --from golem_top/001#3 --caption-file lower.txt --height 96` draws n continuations, 32 rows at a
time, each with the figure's last 32 rows as context and the last 8 of them redrawn (without that overlap the model
fills the join with flat black blocks). For 128 px and more, give one `--caption-file` per step, each describing what
its window shows (the waist and thighs, then the legs and feet): one caption reused over two steps draws a second
waist. A 96 px figure is one step (about 5 s once the caption is read).

## Commands

`studio.ps1 <command>` (or `node tools/game-dev/cli.mjs pixel <command>`): `serve`, `status`, `stop`,
`caption-guide`, `caption-check`, `draw`, `refine`, `turnaround`, `paperdoll`, `tile`, `extend`, `tall`, `upscale`, `pick`, `score`,
`sheet`, `palette list|show|export`, `aseprite review|sketch`. Output is JSON (`--human` for a summary). Without a
running daemon, the drawing commands load the model in-process (about a minute). MCP: `pixel_draw`, `pixel_refine`,
`pixel_turnaround`, `pixel_paperdoll`, `pixel_tile`, `pixel_extend`, `pixel_tall`, `pixel_pick`, `pixel_score`, `pixel_aseprite`, `pixel_status`,
`pixel_caption_guide`.

## What it is good at, and what it is not

* **Good:** items and icons, monsters and characters, props, small buildings, portraits and small scenes
  (`--opaque`) at 64 x 64 or smaller; complete four-direction character sheets (idle, walk, attack, cast,
  harvest, hurt, pickup, jump, ride) and worn-gear paperdoll layers for them (headgear, body and leg armour checked); bosses up to 256 px tall; seamless ground textures;
  wide backgrounds; sketch-to-finished-art; local edits; palette-locked sets.
* **Experimental: `upscale`** (2-4x, up to 256 px): enlarge, then redraw in overlapping 64 x 64 windows on the
  source's palette. It adds texture at the new size but also stray marks; review it closely. For width, prefer
  `extend`.
* **Weaker:** weapons and spells are cut at the cell's width (a game choice: wider cells keep more); action
  timing is two key frames, not in-betweens. Review the sheet and repaint frames in Aseprite where needed.
* **Not yet:** turnarounds of figures taller than 64 px (`tall` draws one view); paperdolls of held weapons, shields
  and gloves; feet, back and custom-slot layers are untested (a belt failed).
  Busy textures (grass) need `--colours 4-6` to read cleanly; regular grids (brick) may lose alignment at the seam.
* **Text and lettering** are beyond the model.

## Tests

```powershell
artgen\rd\rd-flow-64\.venv\Scripts\python.exe -m unittest discover -s tools/pixel-studio/tests -t tools/pixel-studio
node --test tools/game-dev/test/pixel-studio.test.mjs
```

The Python tests need only numpy and Pillow (the Aseprite test runs when Aseprite is found); the model itself is
exercised by running `draw` against the daemon.
