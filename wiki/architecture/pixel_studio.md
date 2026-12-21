---
type: Module
title: "Tool: Pixel Studio (local RD Flow 64 + Aseprite)"
description: "Creator tool that draws, edits, scores and finishes 64 x 64 pixel art locally with RD Flow 64 and Aseprite, driven by agents through pixel_* MCP tools."
tags: [tooling, assets, art, llm, mcp, aseprite]
code: ["tools/pixel-studio/pixelstudio/engine.py", "tools/pixel-studio/pixelstudio/rdedit.py", "tools/pixel-studio/pixelstudio/studio.py", "tools/pixel-studio/pixelstudio/turnaround.py", "tools/pixel-studio/pixelstudio/tiles.py", "tools/pixel-studio/pixelstudio/paperdoll.py", "tools/pixel-studio/pixelstudio/paperdoll_ops.py", "tools/pixel-studio/pixelstudio/score.py", "tools/pixel-studio/pixelstudio/aseprite.py", "tools/pixel-studio/lua/studio.lua", "tools/game-dev/pixel-studio.mjs"]
symbols: ["sample_edit", "Engine", "draw_run", "upscale_run", "turnaround_run", "tile_run", "extend_run", "tall_run", "paperdoll_run", "resolve_slot", "SlotSpec", "game_item", "material", "dress", "pick", "measure", "PIXEL_TOOLS"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-19T22:00:00Z }
stale_after: 2027-06-19T00:00:00Z
---

# Tool: Pixel Studio

`tools/pixel-studio/` (Python, run with the RD Flow 64 venv) makes game art on the creator's own GPU with
[RD Flow 64](https://github.com/Retro-Diffusion/rd-flow-64), a 271M-parameter model that draws every pixel on a
64 x 64 grid with its own palette and real transparency. It is tooling: no engine module depends on it, and its output
is plain PNGs in a game's `assets/`. The how-to is `tools/pixel-studio/README.md`.

Added 2026-12-19 as the clean-slate rebuild of the RD pipelines removed from `:artgen` on 2026-12-11 (`beae3ff9`):
smaller, one package, tests for everything that runs without the model.

## Parts
| Part | Does |
| :--- | :--- |
| `rdedit.sample_edit` | RD Flow's sampler with a start point and kept pixels. The model samples in pixel space (OKLab + alpha) along `x_t = t * x + (1 - t) * noise`, so **img2img** starts part-way along the source's path (`strength`) and **inpainting** re-projects kept pixels onto that path after every step; with strength 1 and no mask it returns exactly what `Pipeline` does (checked). |
| `engine.Engine` | One loaded pipeline plus a disk cache of caption features (`build/pixel-studio/cache`, by SHA-256), because reading a caption costs about 25 s on the CPU and drawing costs a second or two. |
| `server` | Loopback daemon on port 7071 (`MORGANA_PIXEL_PORT`) that keeps the model loaded and runs requests one at a time, so several agents share one GPU. |
| `studio` | Runs (`build/pixel-studio/runs/<name>/<NNN>/`, never overwritten: candidates, 8x previews, numbered `sheet.png`, `index.html`, `meta.json` with caption, seeds, settings and source), refs `name/NNN#i`, `pick` (finish and record provenance) and the experimental tiled `upscale`. |
| `score.measure` | Objective checks per candidate: cut off, off centre, tiny, fragmented, orphan-pixel ratio, colour budget (about sqrt(area) colours), weak outline, semi-transparency, fit to a target size, palette drift. Taste stays with the agent or person looking at the sheet. |
| `ops`, `palettes` | Exact-colour finishing (hard alpha, trim and place without scaling, mode downscale, OKLab remap, weighted k-means colour reduction that keeps small accents, orphan clean-up, selective outline) and palettes (presets, `.gpl`/`.hex`/`.pal`/`.txt`/`.json`, a game's `art-bible.json`, `ref:<image>:K`). |
| `turnaround` | Four-direction character sheets with walk cycles by **context inpainting**: the known view sits in the left half, the new view is inpainted in the right half under a "two views of the same character side by side" caption, so the model copies the character. Walk strides redraw only the legs of each idle frame (a kept upper body stops the model turning walkers side-on) and are put on the idle frame's exact colours; left is mirrored. Candidates are ranked by checks plus colour identity, height and feet against the anchor. Actions (attack, cast, harvest, hurt, pickup) redraw each idle frame from the shoulders down with the pose in the caption; from behind only the space around the body and the feet change, so the back stays a back; jump lifts the idle frame. Action candidates are also ranked against their own view's colours. The side view's facing is checked (`facing_lean`: the lightest head pixels are usually the face) and mirrored to face right, with a `right_faces` override. Writes a sheet in the game's `sprites` layout (states not drawn filled with idle, reported), a preview and `walk.gif`. |
| `paperdoll` | `paperdoll_run`: worn-gear layer sheets in a body's layout (`games/<id>/assets/paperdolls/`). Slots are data (`SlotSpec`, `resolve_slot`): a band of the figure's height, a pad and a method, built in (`head`, `torso`, `legs`, `feet`, `back`), by the engine's slot names (`HELMET`, `ARMOR`, `CLOAK`, `TORSO`, ...), from a game item (`--item-id`: its `paperdollSlot` or equipment slot, its words and its `paperdollSpriteId` target), or of the caller's own (`--band`, `--method`); a run is a `_Job` and each method a carry function (`CARRY`). The slot is inpainted on the front idle cell, then on the side and back idle cells beside the geared front so it stays one piece; the layer is the changed pixels. Other frames get the idle layer moved to where that part of the body went (`find_shift`), else drawn on that frame and kept only with most of the idle gear's own colours (`gear_colours`: those the body lacks; redrawn hair has none), else moved to the nearest match. That is the `shape` method; `material` slots (clothing) follow the body's colours instead (`material`, `dress`): the colours the idle gear covered are repainted the same way on every frame, and pose frames are redrawn in a mask of their clothing pixels (`covered_mask`), kept when the drawing adds as much gear colour as the idle (per-colour tolerance; skipped when the gear is close in colour to the clothing, as grey mail on a grey tunic). A colour the gear covers only in part (trousers under greaves) carries only the gear's own colours nearby; side views short of own colours are checked by the front's. Head, torso and legs checked on the model; other slots, and any slot with a band, pad or method of its own, are flagged experimental (a wide waist band for a belt on a belted tunic repainted the whole band, so there is no built-in belt slot). |
| `tiles` | `tile_run`: seamless textures (roll by half, inpaint the joins, roll back; seam z-score against the texture's own lines) and `cells` for grid tiles. `extend_run`: scenes of any width, 32 columns at a time beside the last 32, then a band redrawn across every join, optionally wrapping (parallax layers). `tall_run`: figures taller than 64 px (bosses) grown downward from a drawn upper half, 32 rows a step with 8 rows of overlap redrawn (without it the model fills the join with flat black), one caption per step. |
| `aseprite` + `lua/studio.lua` | Headless Aseprite: a run as one file (frame and tag per candidate), a sketch template (`sketch` + `mask` layers), extraction of the sketch and mask, and results written back as `rd ...` layers in `<file>.rd.aseprite`. |
| `tools/game-dev/pixel-studio.mjs` | `PIXEL_TOOLS` in the unified `morgana-dev` MCP server (`pixel_status`, `pixel_caption_guide`, `pixel_draw`, `pixel_refine`, `pixel_turnaround`, `pixel_paperdoll`, `pixel_tile`, `pixel_extend`, `pixel_tall`, `pixel_pick`, `pixel_score`, `pixel_aseprite`) and `cli.mjs pixel ...`. Draw and refine return the contact sheet as MCP image content, so the agent sees what it made. |

## The agent writes the caption
RD Flow 64 was trained on long plain descriptions (120-200 words, fixed order). `caption-guide` returns Retro
Diffusion's own system prompt with two examples; the agent follows it, so no second LLM is needed. The framing
sentence sets the subject's size, which is how assets come out at 32 px (icons) or about 48 px tall (character cells)
without scaling.

## Measured (RTX 3060 laptop, 6 GB, 2026-12-19)
Load 10-40 s; a new caption about 25 s, then cached; 8 candidates 3-9 s; a palette-locked refine 1-4 s; a 2x upscale
4-6 s. Monsters, items and props at Lanternfall's sizes came out game-ready on the first run; img2img recolours keep
shape, inpainting changes only the mask, and flat Aseprite block-outs become finished art at strength 0.5-0.7.

## Limits
* 64 x 64 is the model's native size. `upscale` (tiled, up to 256 px) adds texture but also stray marks: experimental.
* Turnarounds fill every state of a 23 x 4 sheet (idle, walk, attack, cast, harvest, jump, hurt; pickup too),
  checked in the C++ client and `art-audit` with the roguelike's 32 x 48 profile. Weapons are cut at the cell width, actions are two key frames, and `ride` is the seated rider (the mount is drawn separately). Turnarounds are for figures up to 64 px; `tall`
  draws single views up to 256 px. See roadmap G7.
* Seamless textures: busy ones (grass) want `pick --colours 4-6`; regular grids (brick) can lose alignment across
  the seam band. Wide scenes via `extend` are full quality; `upscale` (taller and wider) stays experimental.
* **Licence**: the weights are non-commercial (never ship or call the model from a game); the images belong to the
  creator, may be sold in games, and must not be used to train models. `pick` writes that into the game's
  `art-provenance.json` (roadmap G9), a file only this tool writes.

Tests: `tools/pixel-studio/tests/test_pixelkit.py` (palettes, reduction, finishing, scoring, runs and refs, pick and
provenance, turnaround layout and identity, seam passes and scene extension through a fake engine, the Aseprite round trip with a painted mask when Aseprite is found) and
`tools/game-dev/test/pixel-studio.test.mjs` (MCP listing, schemas, image content, the not-set-up error).
