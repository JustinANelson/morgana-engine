# Morgana Sprite Tools

Python 3 + Pillow + NumPy. Turn image-model "pixel art" (Gemini and similar: blurred cells, a drifting grid, tens of
thousands of colours) into clean, indexed sprites that match each other, then preview them with `artgen preview`.

- `sprite_clean.py` — one frame per view: finds the real pixel grid, resamples one pixel per cell (`--height` picks the
  figure height, sampled from the big source rather than by shrinking pixel art), cuts the flat background and grid
  lines, snaps every view to one shared palette (`--colors`), removes stray pixels, adds a 1 px outline
  (`--no-outline`), lines frames up by head and feet, and mirrors views (`--mirror right=left`).
  A view is `name=path[@x0,y0,x1,y1][#scale]`.
- `sprite_walk.py <spec.walk.json> [--out dir]` — idle (2) and walk (4) frames in four directions (rows down, left,
  right, up) from a standing pose and a `<dir>_step` pose (other foot forward) per direction. Walk is stand, stand
  raised, step, step raised. A pose whose picture is missing falls back to the standing pose and is listed under
  `missing`. Writes only `<name>.png`, `<name>.anim.json`, `<name>.gpl` and `keyframes/` in `--out`.

Spec (paths relative to the spec file; crop in source pixels):

```json
{
  "name": "hero", "frame": [64, 64], "height": 58, "heightRef": "down",
  "colors": 24, "outline": true, "pad": 2,
  "poses": {
    "down":      {"src": "hero_turnaround.webp", "crop": [0, 0, 1000, 910]},
    "down_step": {"src": "hero_down_step.webp"},
    "up":        {"src": "hero_turnaround.webp", "crop": [1000, 0, 2000, 910]},
    "up_step":   {"src": "hero_up_step.webp"},
    "left":      {"src": "hero_left.webp"},
    "left_step": {"src": "hero_left_step.webp"}
  },
  "mirror": {"right": "left", "right_step": "left_step"},
  "walk": {"fps": 8, "bob": 1}, "idle": {"fps": 2}
}
```

Leave room for the bob: a figure `height` of about frame height minus 6 keeps the outline and the raised frames inside.

Getting references that work: ask for all directions of the same character in one image (a turnaround), or give the
image model a finished view as the reference; one true side profile (body turned 90°), then mirror it for the other
side; plain background, no labels. For a step pose: "same character, same pixel scale, mid-stride with the other foot
and arm forward".

Preview while you work (refreshes when the files change):

```
.\gradlew.bat :artgen:run --args="preview --root build/sprites"
```
