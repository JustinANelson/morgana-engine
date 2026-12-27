#pragma once

#include "ui/CardInk.hpp"

#include <SDL3/SDL.h>

namespace morgana::render::ui {

enum class SkinMode { Classic, Terminal, Cozy, Tactical };
void setSkinMode(SkinMode mode);
SkinMode skinMode();

void setHighContrast(bool enabled);
bool highContrast();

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

// The cozy skin's light cards (UiSkinCozy.cpp); ui/CardInk.hpp keeps words on them readable.

/** Records a painted area as light (words on it become ink) or not. */
inline void noteSurface(const SDL_FRect& r, bool light) { noteSurface(r.x, r.y, r.w, r.h, light); }
/** A filled rectangle with round corners, shaded from [top] to [bottom]. */
void drawRoundedRect(SDL_Renderer* renderer, const SDL_FRect& r, float radius, const SDL_FColor& top, const SDL_FColor& bottom);
/** The cozy panel: a cream card with a warm rim, or a bright button when the colour asked for is clearly a colour. [strong]: a dark rim (high contrast). */
void drawCozyPanel(SDL_Renderer* renderer, const SDL_FRect& r, Uint8 bgR, Uint8 bgG, Uint8 bgB, Uint8 bgA, bool strong);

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

/** A chamfered carbon-obsidian tactical box (top-left & bottom-right 45-degree cuts) with optional signal-orange left rail. */
void drawChamferedRect(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    float cut,
    Uint8 bgR,
    Uint8 bgG,
    Uint8 bgB,
    Uint8 bgA,
    Uint8 borderR,
    Uint8 borderG,
    Uint8 borderB,
    Uint8 borderA,
    bool accentRail = false,
    Uint8 railR = 255,
    Uint8 railG = 94,
    Uint8 railB = 26
);

/** A filled disc (a round button's face) with a lighter top half, like the touch buttons. */
void drawDisc(SDL_Renderer* renderer, float cx, float cy, float radius, Uint8 r, Uint8 g, Uint8 b, Uint8 a);

/** A ring [thickness] wide just inside [radius] (a round button's rim, or a glow when it is ready). */
void drawRing(SDL_Renderer* renderer, float cx, float cy, float radius, float thickness, Uint8 r, Uint8 g, Uint8 b, Uint8 a);

} // namespace morgana::render::ui
