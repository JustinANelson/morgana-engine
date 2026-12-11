# RD Flow 64 Integration (`artgen/rd`)

Local **RD Flow 64** (`64×64` native RGBA pixel art) integration for Morgana Engine's `:artgen` CLI.

## Setup

1. Clone `https://github.com/Retro-Diffusion/rd-flow-64.git` into `artgen/rd/rd-flow-64`.
2. Create `artgen/rd/rd-flow-64/.venv` and install CUDA-enabled PyTorch + `requirements.txt`.
3. Run via Gradle from the repository root:

```powershell
.\gradlew.bat :artgen:run --args="rd --help"
.\gradlew.bat :artgen:run --args="rd-sheet --help"
```

## Commands

- `artgen rd "<120-200 word caption>" [-o <dir>] [-n 4] [-s 42] [--prefix sprite] [--palette <file|hexes>] [--sheet] [--opaque]`
- `artgen rd --batch <manifest.json>` — runs multiple jobs with a single model load.
- `artgen rd --extract-palette <in.png> <out.hex>` — dumps unique opaque RGB hexes in OKLab ramp order.
- `artgen rd-sheet --down <png> --left <png> --up <png> --out <sheet.png>` — assembles a `23×4` (`1472×256`) engine hero sprite sheet (`idle`, `walk`, `attack`, `cast`, `harvest`, `jump`, `hurt`; rows `down`, `left`, `right`, `up`).

## Unit Tests

```powershell
.\artgen\rd\rd-flow-64\.venv\Scripts\python.exe -m unittest discover -s artgen/rd -v
```

## Spec-driven production pipeline (`artgen rd-build`, `rd_build.py`)

`rdflow_cli.py` above makes loose candidates. `rd_build.py` (package `rdbuild/`) turns them into finished game art from
specs a game keeps in its own repository, so every asset can be rebuilt from text, picks and hand edits.

A project root holds:

```
art-specs/rd/style.json            the art bible: per kind (hero, monster, icon, prop, portrait) views, proportions,
                                   framing, rendering sentences and targets (height, footY, centerX, maxColors, ...)
art-specs/rd/assets/<name>.json    one asset: subject, identity sentences (repeated in every view), keyframes
                                   (down/left/right/up or any named key), palette files, output ids
art-specs/palettes/*.hex           shared and per-asset palettes (the last file listed is the asset's own)
art-src/rd/<name>/                 committed sources: raw/<key>.png picks, lock.json (caption hash, seed, weights),
                                   parts/<key>.png part masks, overrides/ hand edits, <name>.aseprite
build/rd/<name>/                   scratch: candidates, report.html, the assembled sheet (not committed)
```

Commands (`python artgen/rd/rd_build.py <cmd> --project <root>`, or `artgen rd-build ...`; only `explore` and `edit`
need the model venv and GPU, the rest run on any Python with numpy and Pillow):

| Command | What it does |
| --- | --- |
| `caption [asset ...] [--key K]` | prints the caption the spec builds (subject, pose, identity, view, framing, rendering) |
| `new <name> --sprite <id> [--weapon <id>] [--attack twin\|chop\|slash\|thrust\|cast] [--heroes <spec> --body <id>]` | writes a starting asset spec: output ids, attack style and motion source filled in, captions left as TODOs |
| `status [asset]` | which keyframes are missing a pick or stale (caption changed since the pick), and which pipeline steps are left |
| `explore <asset> [--key K] [-n 8] [--round N]` | generates candidates, finishes and scores them, writes a ranked contact sheet |
| `edit <asset> --key K --from <png or key> [--strength 0.3] [--mirror] [--keep mask.png]` | img2img / inpaint from an existing image (local replacement for RD's paid edit tools) |
| `pick <asset> --key K <candidate>` / `serve` | records a pick (copies the raw PNG, writes lock.json); `serve` is a pick page on 127.0.0.1:7071 |
| `palette <asset> --from down` | writes the asset's own palette file from a pick |
| `parts <asset> [--force] [--aseprite]` | proposes part masks (head, torso, arms, legs, weapons, accessory) for the rig; fix them by hand in `<name>_parts.aseprite` |
| `poses <asset> [--force]` | writes `poses.json` from the hero spec body the asset's `motion` names (`artgen hero-poses`, run through the engine's Gradle build) |
| `prepare <asset> [--force]` | after picking, every step before `build` that needs no GPU: `poses`, `parts --aseprite`, `joints`; says what to review |
| `joints <asset> [--force]` | writes the keyframes' skeletons (`joints/<key>.json`) for motion transfer and a picture of them (`build/rd/<name>/joints.png`); fix a knee or hand by editing the numbers |
| `build <asset> or --all [--game <dir>] [--update-ui-heights] [--dry-run]` | finishes picks, animates the 23 x 4 sheet with the part rig, applies overrides, writes the outputs the spec names |
| `export-aseprite <asset>` / `import-aseprite <asset>` | round-trips the built sheet through Aseprite; changed cells become `overrides/<row>_<col>.png` |
| `lint [asset]` | sheet size, binary alpha, palette, empty cells, foot drift, height, cross-view identity, and that no procedural spec claims the same ids |

Finishing is deterministic: binarize alpha, snap to the palette (OKLab), anchor the feet and centre, rescale only
within 12% (otherwise the candidate is flagged for regeneration), remove stray pixels. The rig (`rig.py`,
`clips.py`) moves limbs by whole pixels and rotates only weapons (RotSprite), so the drawn pixels stay hand-made;
effects (smears, rings, dust, hurt flash) are snapped to the palette.

**Motion transfer** (`motion.py`). With `"motion": {"heroes": "<hero spec>", "body": <id>, "file": "poses.json"}`
in the asset spec (or a plain file name, for a motion file made by hand), the sheet is animated with the procedural
poser's motion instead of the cutout clips. `poses` writes where the poser puts every joint in every frame, and the
build bends the keyframe's own pixels to follow it: legs split at the knee and arms at the elbow, two-bone IK so
planted feet stay planted, body bob and lean, a one-frame lag on accessories, contours where limbs cross, small tears
closed. Only the poser's changes from its idle frame are applied, so the drawn stance is kept, and arms follow it
at 45% (`ARM_GAIN`), with each blade turning about its own grip pixel so weapons stay in the fists.

Where the poser's motion does not read at sprite size, `CHOREO` keys it by hand, per view:

* **Walk** (every asset): contact, passing, contact, passing. Contact frames sit a pixel lower. In profile each leg
  is *sheared* toward its foot rather than turned (rows slide sideways in proportion to their depth below the hip,
  so no pixel is resampled and boots keep pointing forward), the stride is half the drawn feet's spread, the passing
  foot lifts 3 px, and the hands swing against the feet. Facing the camera the lifted shin slides up over the thigh.
* **Attack**, by the spec's `attack`: `twin` (wind-up, a diagonal cut each way, recover; in profile the near blade
  slashes forward and the far one follows through), `chop` (raise overhead, come over, strike low), `slash` (draw
  back, flat sweep, follow through) and `thrust` (draw back, drive forward, hold). One-handed keys name the weapon
  hand `main` and the other `off`, resolved to whichever side holds the weapon (mirrored facing the camera when it
  is in the screen-left hand). Seen from behind, cuts pass behind the body. Per frame: body offset; per hand a
  slide, a blade direction and front or behind; and `cut`, the blades whose tip sweep leaves a smear.

Keyed frames are meant to read with no effects drawn; each smear then follows the blade tip from its previous frame
(`_sweep`). Outside the keyed clips, the lower foot is held on the ground line except in the jump.

The part masks matter most: `parts` finds the crotch from the gap between the legs, starts the legs a few pixels
above it (the thighs) and divides them along that gap; `joints` puts each hip at the top of its leg mask (in profile
both legs share one hip) and each ankle just above the sole.

### A new character, start to finish

1. `new <name> --sprite <id> --weapon <id> --attack <style> --heroes art-specs/heroes.json --body <id>`, then write
   the subject, identity and poses in `art-specs/rd/assets/<name>.json` and add `art-specs/palettes/<name>.hex`.
2. `caption <name>` to read the prompts; `explore <name>` (GPU) and `pick` or `serve` for down, left, up and right.
   RD Flow 64 rarely draws a true profile: `edit <name> --key right --from left --mirror --strength 0.3` helps.
3. `prepare <name>`, then review the masks in `<name>_parts.aseprite` (legs must include the thighs, each weapon its
   own colour; read edits back with `import-aseprite`) and the skeletons in `build/rd/<name>/joints.png`.
4. `build <name> --update-ui-heights`, then check `build/rd/<name>/report.html`; walk and attack should read with no
   effects. `status` says what is left at any point.
5. Hand polish: `export-aseprite <name>`, edit, `import-aseprite <name>`, `build` again. `lint` must pass.

Outputs an asset may name in `output`: `spriteId` (`assets/sprites/<id>.png`), `paperdolls.weapon` (weapons split
onto their own paperdoll sheet), `hidePaperdolls` (writes a transparent `paperdolls/<id>_b<spriteId>.png` so gear
fitted to other bodies is hidden on this one), `iconId` (`assets/icons/<id>.png`, 64 x 64 by default, drawn
filtered at about half size by the client) and `path` for stills. It writes only those files, and the `uiHeights`
entry for its own sprite id when asked.

Unit tests (no GPU): `python artgen/rd/test_rd_build.py -v` (the Aseprite round trip runs when Aseprite is found on
`PATH`, `$ASEPRITE` or the Windows user `Path`).
