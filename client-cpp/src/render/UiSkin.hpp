#pragma once

#include <SDL3/SDL.h>

namespace morgana::render::ui {

/**
 * Draws a beveled antique-bronze fantasy frame with outer drop shadow,
 * subtle top sheen, bottom vignette, and optional brass corner rivets.
 */
void drawFantasyPanel(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    Uint8 bgR,
    Uint8 bgG,
    Uint8 bgB,
    Uint8 bgA,
    bool ornate = true
);

/**
 * Draws a recessed vital/progress bar with optional trailing damage-drain fill,
 * glossy top highlight, subtle 25%/50%/75% divider ticks, and bronze rim.
 */
void drawStyledBar(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    float ratio,
    float trailRatio,
    Uint8 rCol,
    Uint8 gCol,
    Uint8 bCol,
    Uint8 a = 240
);

/**
 * Draws a double-beveled antique-gold portrait border with corner accents.
 */
void drawPortraitFrame(SDL_Renderer* renderer, const SDL_FRect& r);

/**
 * Draws a compact non-ornate fantasy toast pill with a left accent stripe.
 */
void drawToastPill(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    Uint8 accentR,
    Uint8 accentG,
    Uint8 accentB,
    float alpha
);

} // namespace morgana::render::ui
