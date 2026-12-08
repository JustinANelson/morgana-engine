#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace morgana::render {

/** An NPC's ground light (`aura` on the NPC definition). style 0 = none. */
struct AuraStyle {
    enum Kind { NONE = 0, GLYPH_RINGS = 1, HALO = 2, PORTAL_GATE = 3 };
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

/** A map's ambient particles (`motes`). */
struct MoteStyle {
    enum Kind { DEFAULT = 0, DATA = 1, EMBERS = 2, DUST = 3, FIREFLIES = 4 };
    int kind = DEFAULT;
    std::uint8_t r = 127, g = 212, b = 255;
    float density = 0.5f;
};

/** Reads a map's `motes` fields; an empty or unknown style is DEFAULT (the client's own day motes and night fireflies). */
MoteStyle moteStyleFrom(const std::string& style, const std::string& colorHex, float density);

/** One particle on the screen this frame: a filled box [w] x [h] at ([x], [y]) with opacity [alpha] (0..1). */
struct MoteRect {
    float x = 0.0f, y = 0.0f, w = 1.0f, h = 1.0f;
    float alpha = 1.0f;
};

/**
 * The particles of [motes] on a [width] x [height] screen at [nowMs], [px] screen pixels to a world pixel (their size): 10 to
 * 80 of them by density. Data bits rise slowly and flicker, some as short binary columns, and now and then one jumps sideways
 * (a glitch); embers rise faster and fade; dust drifts; fireflies wander and pulse. Positions wrap around the screen.
 */
void moteRects(const MoteStyle& motes, float width, float height, std::uint64_t nowMs, float px, std::vector<MoteRect>& out);

/**
 * How far an island's underside hangs below its near edge at column [col] of [cols] (0 at either end, deepest in the middle,
 * ragged like rock), as a share of [maxDepth]: never more than [maxDepth], never negative.
 */
float islandDepthAt(int col, int cols, float maxDepth);

/** A small island drifting in the distant sky: its top at ([cx], [cy]), [w] wide, its rocky underside [h] deep. */
struct Islet {
    float cx = 0.0f, cy = 0.0f, w = 0.0f, h = 0.0f;
};

/**
 * [count] islets in the band from [top] to [bottom] of a [width]-wide screen at [nowMs]: each drifts slowly sideways (wrapping)
 * and bobs a little; nearer the bottom (the horizon) they are smaller, as if further away. Empty when the band is too thin.
 */
void isletLayout(int count, float width, float top, float bottom, std::uint64_t nowMs, std::vector<Islet>& out);

/** A map's colour grade (`grade`), ready to draw. */
struct GradeStyle {
    bool active = false;
    std::uint8_t kr = 255, kg = 217, kb = 160; // key light
    std::uint8_t sr = 90, sg = 107, sb = 154;  // shade
    float strength = 0.5f;
    float vignette = 0.3f;
    float lx = -0.7071f, ly = -0.7071f;        // unit vector from the screen's middle towards the light
};

/** Reads a map's `grade` fields ([on] false: inactive); an unknown side is north_west, values are clamped to 0..1. */
GradeStyle gradeStyleFrom(bool on, const std::string& keyHex, const std::string& shadowHex, float strength,
                          const std::string& lightFrom, float vignette);

/** The grade at screen point ([u], [v]) (-1..1 each, 0 the middle): how much key light is added (0..1, already scaled for
 * an additive pass), how far the colour is pulled towards the shade (0..1) and how dark the vignette is (0..1). */
struct GradeSample {
    float key = 0.0f, shade = 0.0f, vignette = 0.0f;
};
GradeSample gradeAt(const GradeStyle& g, float u, float v);

/**
 * The shadow an upright card casts on the ground, in world pixels: the card spans [left]..[right] along the ground line
 * [groundY] and rises from height [bottom] to [top] above it. Each point at height z falls (-lx, -ly) * [length] * z away
 * from where it stands (plus a lean away from the camera the more sideways the light comes, since a card has no depth),
 * so the shadow points away from the light. Corners: top-left, top-right, bottom-right, bottom-left
 * (the card's own corners, so a texture maps straight across).
 */
struct ShadowQuad {
    float x[4]{}, y[4]{};
};
ShadowQuad castShadowQuad(const GradeStyle& g, float length, float left, float right, float groundY, float bottom, float top);

/** A small stable hash, for placing effect pieces the same way every frame. */
unsigned fxHash(unsigned a, unsigned b);

/**
 * Which tiles of a [w] x [h] glow mask (packed RGBA, 0xRRGGBBAA) hold any glowing pixel: one byte per tile in reading
 * order, [tileSize] pixels a side, so the renderer spends extra draws only on tiles that glow.
 */
std::vector<std::uint8_t> glowingTiles(const std::uint32_t* pixels, int w, int h, int tileSize);

/** How bright a glowing tile at world tile ([tx], [ty]) is at [nowMs]: a slow pulse, 0.55 to 1, offset per tile. */
float tileGlowPulse(std::uint64_t nowMs, int tx, int ty);

} // namespace morgana::render
