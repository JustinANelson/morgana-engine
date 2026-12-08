#pragma once

#include "render/WorldFx.hpp"

#include <SDL3/SDL.h>

#include <vector>

namespace morgana::render {

/**
 * Draws [segs] offset by (-[camX], -[camY]) and scaled by [scale], as strokes [width] screen pixels thick, added onto what is
 * there (glowing) in [aura]'s colour.
 */
void drawAuraSegments(SDL_Renderer* renderer, const AuraStyle& aura, const std::vector<AuraSegment>& segs, float camX, float camY,
                      float scale, float width);

/**
 * Draws an upright animated portal gate vortex centered at screen ([cx], [cy]) with radii ([rx], [ry]):
 * inner energy membrane, counter-rotating glyph rings, rising data streams, and orbiting holographic panels.
 */
void drawPortalGateVortex(SDL_Renderer* renderer, const AuraStyle& aura, float cx, float cy, float rx, float ry,
                          std::uint64_t nowMs, float scale);

/**
 * Lays [grade] over the [w] x [h] screen: the shade multiplied in, the key light added, then the vignette darkening the
 * edges. Nothing when the grade is inactive.
 */
void drawGrade(SDL_Renderer* renderer, const GradeStyle& grade, float w, float h);

/** Draws a map transition [elapsedMs] after the new map appeared over the whole [w] x [h] screen; nothing once it is over. */
void drawMapTransition(SDL_Renderer* renderer, int style, float elapsedMs, float w, float h,
                       std::uint8_t tr = 60, std::uint8_t tg = 170, std::uint8_t tb = 230);

/** Draws an optional subtle CRT scanline & vignette pass over the [w] x [h] viewport. */
void drawCrtOverlay(SDL_Renderer* renderer, float w, float h, std::uint64_t nowMs);

/** Draws a brief slipping-scanline & chromatic glitch burst (progress01 in 0..1) for corruption/finisher impacts. */
void drawGlitchBurst(SDL_Renderer* renderer, float progress01, float w, float h);

} // namespace morgana::render
