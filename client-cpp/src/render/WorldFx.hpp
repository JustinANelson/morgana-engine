#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace morgana::render {

/** An NPC's ground light (`aura` on the NPC definition). style 0 = none. */
struct AuraStyle {
    enum Kind { NONE = 0, GLYPH_RINGS = 1, HALO = 2 };
    int kind = NONE;
    std::uint8_t r = 127, g = 212, b = 255;
    float radius = 40.0f; // world pixels
    int rings = 3;
    int glyphs = 12;      // on the outer ring
    float turnMs = 8000.0f;
};

/** Reads the JSON fields of an `aura` (style, colorHex, radiusPixels, rings, glyphsPerRing, turnMillis), clamped to the engine's ranges. */
AuraStyle auraStyleFrom(const std::string& style, const std::string& colorHex, int radiusPixels, int rings, int glyphsPerRing, int turnMillis);

/** One stroke of an aura in world pixels, with its own opacity (0..1). */
struct AuraSegment {
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    float alpha = 1.0f;
};

/**
 * The strokes of [aura] centred on ([cx], [cy]) at time [nowMs]: for glyph rings the outer ring's glyphs come first (ring 0 turns
 * once every `turnMs`, inner rings faster and the other way), then the ring circles; a halo is two soft pulsing circles.
 */
void auraSegments(const AuraStyle& aura, float cx, float cy, std::uint64_t nowMs, std::vector<AuraSegment>& out);

/** `ui.mapTransition`: 0 none, 1 fade, 2 data. */
int mapTransitionFrom(const std::string& name);

/** How long a map transition of [style] lasts, in milliseconds (0 for none). */
float mapTransitionDurationMs(int style);

/** A small stable hash, for placing effect pieces the same way every frame. */
unsigned fxHash(unsigned a, unsigned b);

} // namespace morgana::render
