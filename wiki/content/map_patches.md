---
type: Concept
title: "Map Patches"
description: "Small, reviewable map edits (roadmap M7): a MapPatch of steps previewed, applied and undone through the content validator and the playability lint, live or on files."
tags: [content, maps, tooling, mcp, ai]
code: ["core-domain/src/main/kotlin/com/morgana/domain/map/MapPatch.kt", "server-app/src/main/kotlin/com/morgana/server/MorganaWorldCoordinator.kt", "server-app/src/main/kotlin/com/morgana/server/CoordinatorAdminApi.kt", "server-app/src/main/kotlin/com/morgana/server/admin/AdminApi.kt", "server-app/src/main/kotlin/com/morgana/server/tools/ContentTool.kt", "tools/morgana-ctl/tools.mjs"]
symbols: ["MapPatch", "MapPatchOp", "MapPatcher", "MapPatchResult", "adminMapPatch", "adminMapPatchUndo", "mapPatchCommand", "patch_map", "undo_map_patch"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-20T12:00:00-05:00 }
stale_after: 2027-06-20T00:00:00-05:00
---

# Map Patches

A `MapPatch` is a list of steps and a description. Instead of sending a whole map back, a model (or a script) says what to change,
sees what it would do, and can take it back. `MapPatcher.apply` (pure, in `core-domain`) runs the steps on copies and returns the
changed maps, the area touched on each, any problems, and an undo patch (`replace_map` steps holding the maps as they were).

## Steps (`_type` tag, as in content files)

| Step | Fields |
| :--- | :--- |
| `paint` | `mapId, x, y, w, h, layer, tile` (a tile placement) |
| `erase` | `mapId, x, y, w, h, layers` (all layers when empty) |
| `set_attribute` | `mapId, x, y, w, h, attribute` (sets the main attribute; extra ones stay) |
| `clear_attributes` | `mapId, x, y, w, h` |
| `carve_path` | `mapId, points [[x,y],...], width, layer, tile?, clearBlocked` (removes `blocked` along the way) |
| `place_npc` / `remove_npc` | `mapId, npcId, x, y, respawnTicks` / `mapId, slotIndex` |
| `put_region` / `remove_region` | `mapId, region` / `mapId, regionId` ([named regions](/domain/maps_and_tiles.md)) |
| `link_warps` | `mapId, x, y, toMapId, toX, toY, oneWay, arriveDx, arriveDy` (each warp lands one step from the other) |
| `replace_map` | `map` (what undo patches are made of) |

Rectangles are clipped to the map. A step on a missing map, a spawn slot or region that does not exist, or an empty path is a
problem, and a patch with any problem changes nothing.

## Preview, apply, undo

- **Live**: `POST /api/maps/patch {patch, dryRun}` (MCP `patch_map`, `dryRun` defaults to true). The server validates the whole catalog
  with the patch applied and runs the [playability lint](/content/playability_lint.md) before and after. It answers with the changed
  areas, validation errors, playability findings the patch adds or resolves, an ASCII picture of each changed area (legend as in
  `inspect_map`), and on apply an `undoId`. A patch that leaves a validation error or adds a playability error is refused. An applied
  patch is saved, hot-swapped to connected clients and audited. `POST /api/maps/undo {undoId}` (MCP `undo_map_patch`) reverts the
  newest patch only, and refuses when its maps were edited after it; the last 32 patches are kept.
- **Files**: `.\gradlew.bat :server-app:mapPatch -PcontentArgs="--game games/x --file patch.json [--apply]"` previews (default) or
  saves, and writes `patch.undo.json`, which the same command applies to revert.

The older `tools/game-dev/patch-map.mjs` edits map files directly without the validator; prefer these paths.
