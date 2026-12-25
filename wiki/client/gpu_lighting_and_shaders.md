---
type: Architecture
title: "GPU Lighting, Shadows, and Shaders"
description: "Progressive SDL_GPU backend selection with graceful fallback, 2D raycast shadow-casting lightmap, bloom, and water reflections."
tags: [client, rendering, lighting, gpu]
code:
  - "core-domain/src/main/kotlin/com/morgana/domain/game/GamePresentationProfiles.kt"
  - "client-cpp/src/render/LightShadow2D.hpp"
  - "client-cpp/src/render/GpuShaderPass.hpp"
symbols: ["LightingProfile", "castLightFan", "GpuShaderPass", "GpuCapabilities"]
generated: { by: antigravity, at: 2026-12-25T00:25:00-05:00 }
stale_after: 2027-06-25T00:00:00Z
---

# GPU Lighting, Shadows, and Shaders

Opt-in lighting and post-processing pipeline configured via `lighting` in `game.json` (`LightingProfile`), paired with progressive SDL3 `"gpu"` backend selection (`--gpu` CLI flag or `lighting.gpuPreferred = true`).

## Configuration (`game.json` -> `lighting`)

- `dynamicShadows` (`false`): enables 2D raycast shadow-casting light fans (`LightShadow2D::castLightFan`) rendered to a half-resolution multiplicative offscreen lightmap (`SDL_BLENDMODE_MOD`).
- `shadowSoftness` (`0.35`, `0..1`): ambient floor luminance inside shadowed regions.
- `bloomIntensity` (`0.0`, `0..1`): dual-radius soft additive bloom halos around lights, projectiles, and skill FX.
- `waterReflections` (`false`): translucent vertically-flipped entity reflections drawn over adjacent water tiles.
- `gpuPreferred` (`false`): requests SDL3 `"gpu"` renderer backend on desktop with automatic fallback to `SDL_CreateRenderer(window, nullptr)`.

## Graceful Fallback & Portability

- `GpuCapabilities::query(renderer)` inspects `SDL_PROP_RENDERER_GPU_DEVICE_POINTER` when `"gpu"` is active and records driver + shader format availability (`SPIRV`, `DXIL`, `MSL`).
- On WebAssembly, headless runs, or drivers where `"gpu"` is unavailable, the client automatically falls back to the standard SDL3 renderer while keeping raycast shadow lightmaps, bloom, and water reflections operational.
