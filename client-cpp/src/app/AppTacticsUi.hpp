#pragma once

#include <SDL3/SDL.h>

struct AppContext;

namespace morgana::app {

/** Handles marquee box selection, Shift-click toggle, ground right-click unit orders, and End Turn clicks. */
bool handleTacticsEvent(AppContext& app, const SDL_Event& ev, int sw, int sh, float mxScale, float myScale, bool modalOpen);

/** Draws the marquee selection rectangle and the turn/phase HUD badge (when active). */
void renderTacticsOverlay(AppContext& app, SDL_Renderer* renderer, int sw, int sh);

} // namespace morgana::app
