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

/** Draws a map transition [elapsedMs] after the new map appeared over the whole [w] x [h] screen; nothing once it is over. */
void drawMapTransition(SDL_Renderer* renderer, int style, float elapsedMs, float w, float h);

} // namespace morgana::render
