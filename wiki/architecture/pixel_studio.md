---
type: Module
title: "Tool: Pixel Studio (local RD Flow 64 + Aseprite)"
description: "Creator tool that draws, edits, scores and finishes 64 x 64 pixel art locally with RD Flow 64 and Aseprite, driven by agents through pixel_* MCP tools."
tags: [tooling, assets, art, llm, mcp, aseprite]
code: ["tools/pixel-studio/pixelstudio/engine.py", "tools/pixel-studio/pixelstudio/rdedit.py", "tools/pixel-studio/pixelstudio/studio.py", "tools/pixel-studio/pixelstudio/score.py", "tools/pixel-studio/pixelstudio/aseprite.py", "tools/pixel-studio/lua/studio.lua", "tools/game-dev/pixel-studio.mjs"]
symbols: ["sample_edit", "Engine", "draw_run", "upscale_run", "pick", "measure", "PIXEL_TOOLS"]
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
| `aseprite` + `lua/studio.lua` | Headless Aseprite: a run as one file (frame and tag per candidate), a sketch template (`sketch` + `mask` layers), extraction of the sketch and mask, and results written back as `rd ...` layers in `<file>.rd.aseprite`. |
| `tools/game-dev/pixel-studio.mjs` | `PIXEL_TOOLS` in the unified `morgana-dev` MCP server (`pixel_status`, `pixel_caption_guide`, `pixel_draw`, `pixel_refine`, `pixel_pick`, `pixel_score`, `pixel_aseprite`) and `cli.mjs pixel ...`. Draw and refine return the contact sheet as MCP image content, so the agent sees what it made. |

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
* img2img variants keep identity but turn a figure only part way: no true turnarounds or animation yet. Animated
  23 x 4 character sheets go through `artgen/spritekiln`. See roadmap G7.
* **Licence**: the weights are non-commercial (never ship or call the model from a game); the images belong to the
  creator, may be sold in games, and must not be used to train models. `pick` writes that into the game's
  `art-provenance.json` (roadmap G9), a file only this tool writes.

Tests: `tools/pixel-studio/tests/test_pixelkit.py` (palettes, reduction, finishing, scoring, runs and refs, pick and
provenance, the Aseprite round trip with a painted mask when Aseprite is found) and
`tools/game-dev/test/pixel-studio.test.mjs` (MCP listing, schemas, image content, the not-set-up error).
