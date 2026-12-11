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
| `status [asset]` | which keyframes are missing a pick or stale (caption changed since the pick) |
| `explore <asset> [--key K] [-n 8] [--round N]` | generates candidates, finishes and scores them, writes a ranked contact sheet |
| `edit <asset> --key K --from <png or key> [--strength 0.3] [--mirror] [--keep mask.png]` | img2img / inpaint from an existing image (local replacement for RD's paid edit tools) |
| `pick <asset> --key K <candidate>` / `serve` | records a pick (copies the raw PNG, writes lock.json); `serve` is a pick page on 127.0.0.1:7071 |
| `palette <asset> --from down` | writes the asset's own palette file from a pick |
| `parts <asset> [--force] [--aseprite]` | proposes part masks (head, torso, arms, legs, weapons, accessory) for the rig; fix them by hand in `<name>_parts.aseprite` |
| `joints <asset> [--force]` | writes the keyframes' skeletons (`joints/<key>.json`) for motion transfer and a picture of them (`build/rd/<name>/joints.png`); fix a knee or hand by editing the numbers |
| `build <asset> or --all [--game <dir>] [--update-ui-heights] [--dry-run]` | finishes picks, animates the 23 x 4 sheet with the part rig, applies overrides, writes the outputs the spec names |
| `export-aseprite <asset>` / `import-aseprite <asset>` | round-trips the built sheet through Aseprite; changed cells become `overrides/<row>_<col>.png` |
| `lint [asset]` | sheet size, binary alpha, palette, empty cells, foot drift, height, cross-view identity, and that no procedural spec claims the same ids |

Finishing is deterministic: binarize alpha, snap to the palette (OKLab), anchor the feet and centre, rescale only
within 12% (otherwise the candidate is flagged for regeneration), remove stray pixels. The rig (`rig.py`,
`clips.py`) moves limbs by whole pixels and rotates only weapons (RotSprite), so the drawn pixels stay hand-made;
effects (smears, rings, dust, hurt flash) are snapped to the palette.

**Motion transfer** (`motion.py`). With `"motion": "poses.json"` in the asset spec, the sheet is animated with the
procedural poser's motion instead of the cutout clips: `artgen hero-poses --spec <heroes.json> --body <id> --out
art-src/rd/<name>/poses.json` writes where the poser puts every joint in every frame, and the build bends the
keyframe's own pixels to follow it (legs split at the knee, arms at the elbow, two-bone IK so planted feet stay
planted, body bob and lean, a one-frame lag on accessories, weapons aimed along the poser's grip, contours where
limbs cross, small tears closed). Only the poser's changes from its idle frame are applied, so the drawn stance is
kept. Front and back steps are exaggerated 1.8x (`VIEW_GAIN`) because the poser's stride there is toward the viewer. Arms follow the poser at 45% (`ARM_GAIN`) and each blade turns about its own grip pixel, so weapons stay in the fists; outside the jump the lower foot is held on the ground line, so lunges toward or away from the viewer do not read as hops (a foot lower on the screen is a step toward the viewer and is left alone). The poser's twin-blade attack does not read at sprite size, so `CHOREO` keys it by hand in all four views: per frame a body offset and, per hand, a slide offset, a blade direction and whether it is in front of the body. Facing the viewer it is a wind-up, a diagonal cut each way and a recovery; in profile, a back-swing, the near blade slashing forward, the far blade following through, and a recovery. The frames are meant to read with no effects drawn; each smear then follows the blade tip from its previous frame (`_sweep`).

Outputs an asset may name in `output`: `spriteId` (`assets/sprites/<id>.png`), `paperdolls.weapon` (weapons split
onto their own paperdoll sheet), `hidePaperdolls` (writes a transparent `paperdolls/<id>_b<spriteId>.png` so gear
fitted to other bodies is hidden on this one), `iconId` (`assets/icons/<id>.png`, 64 x 64 by default, drawn
filtered at about half size by the client) and `path` for stills. It writes only those files, and the `uiHeights`
entry for its own sprite id when asked.

Unit tests (no GPU): `python artgen/rd/test_rd_build.py -v` (the Aseprite round trip runs when Aseprite is found on
`PATH`, `$ASEPRITE` or the Windows user `Path`).
