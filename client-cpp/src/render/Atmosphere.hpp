#pragma once

#include <string>

namespace morgana::render {

struct Rgb {
    float r = 0.0f, g = 0.0f, b = 0.0f; // 0..255
};

/**
 * How the far side of the tilted world looks: the sky above the horizon, the haze that swallows distant ground, and
 * how much darker far ground is drawn. Worked out from what a map already says (indoors or out, weather, ambient light)
 * and the time of day, so every map gets depth without new data.
 */
struct Atmosphere {
    Rgb skyTop;
    Rgb skyHorizon;
    Rgb fog;
    float fogStartTiles = 7.0f;  // haze begins this many tiles beyond the camera's focus
    float fogFullTiles = 22.0f;  // and is at its strongest here
    float fogMaxAlpha = 0.55f;   // 0..1 at its strongest
    float farShade = 0.22f;      // far ground is drawn up to this much darker (0..1)
};

/**
 * [weather] is the map's (`NONE`, `RAIN`, `STORM`, `SNOW`, `FOG`, `ASH`), [ambientHex] its `ambientLightHex`, [daylight]
 * 0 (night) to 1 (day). Indoors (dungeons, interiors) the horizon is a dark void tinted by the ambient light.
 */
Atmosphere atmosphereFor(const std::string& weather, bool indoors, const std::string& ambientHex, float daylight);

/** Haze strength (0..fogMaxAlpha) at [tilesAhead] tiles beyond the focus. */
float fogAlphaAt(const Atmosphere& a, float tilesAhead);

} // namespace morgana::render
