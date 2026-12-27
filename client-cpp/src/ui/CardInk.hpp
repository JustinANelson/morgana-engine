#pragma once

#include <cstdint>

// Which words lie on a light card. Callers choose text colours for dark panels, so a skin with light cards (cozy) remembers
// what it painted this frame and turns the colours of words on a light card into ink. Plain numbers, no SDL.
namespace morgana::render::ui {

/** Forgets the painted surfaces; call once a frame. */
void beginSurfaces();
/** Records a painted area as light (words on it become ink) or not. */
void noteSurface(float x, float y, float w, float h, bool light);
/** True when the last thing painted under ([x], [y]) is a light card. */
bool onLightSurface(float x, float y);
/** Turns a colour chosen for a dark panel into one that reads on cream: greys to brown, colours darker in the same hue. */
void inkFor(std::uint8_t& r, std::uint8_t& g, std::uint8_t& b);

} // namespace morgana::render::ui
