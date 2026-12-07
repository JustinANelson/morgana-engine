#include "render/WorldFx.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace morgana::render {

namespace {

constexpr float kTau = 6.28318530718f;

// Small glyphs in a unit box (u along the ring, v outward), as strokes: a cut-down alphabet of the "old code" kind.
struct Stroke { float u0, v0, u1, v1; };
const std::vector<Stroke>& glyph(int index) {
    static const std::vector<Stroke> glyphs[6] = {
        {{-1, -1, -1, 1}, {-1, 0, 1, 0}},                                  // a post with an arm
        {{-1, 1, 0, -1}, {0, -1, 1, 1}, {1, 1, -1, 1}},                    // a triangle
        {{-1, -1, 1, -1}, {1, -1, -1, 1}, {-1, 1, 1, 1}},                  // a Z
        {{-1, -1, 1, -1}, {1, -1, 1, 1}, {1, 1, -1, 1}, {-1, 1, -1, -1}},  // a box
        {{-1, -1, -1, 1}, {0, -1, 0, 1}, {1, -1, 1, 1}, {-1, 1, 1, 1}},    // a comb
        {{0, -1, 0, 1}, {-1, -0.3f, 1, -0.3f}, {-0.6f, 0.5f, 0.6f, 0.5f}}, // a double cross
    };
    return glyphs[static_cast<unsigned>(index) % 6];
}

unsigned hash2(unsigned a, unsigned b) {
    unsigned h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}

void circle(std::vector<AuraSegment>& out, float cx, float cy, float r, float alpha, int steps) {
    for (int i = 0; i < steps; ++i) {
        const float a0 = kTau * static_cast<float>(i) / steps;
        const float a1 = kTau * static_cast<float>(i + 1) / steps;
        out.push_back(AuraSegment{cx + std::cos(a0) * r, cy + std::sin(a0) * r, cx + std::cos(a1) * r, cy + std::sin(a1) * r, alpha});
    }
}

} // namespace

AuraStyle auraStyleFrom(const std::string& style, const std::string& colorHex, int radiusPixels, int rings, int glyphsPerRing, int turnMillis) {
    AuraStyle a;
    a.kind = style == "glyph_rings" ? AuraStyle::GLYPH_RINGS : (style == "halo" ? AuraStyle::HALO : AuraStyle::NONE);
    std::string h = colorHex;
    if (!h.empty() && h[0] == '#') h.erase(0, 1);
    if (h.size() == 6) {
        char* end = nullptr;
        const unsigned long v = std::strtoul(h.c_str(), &end, 16);
        if (end && *end == '\0') {
            a.r = static_cast<std::uint8_t>((v >> 16) & 0xFF);
            a.g = static_cast<std::uint8_t>((v >> 8) & 0xFF);
            a.b = static_cast<std::uint8_t>(v & 0xFF);
        }
    }
    a.radius = static_cast<float>(std::clamp(radiusPixels, 8, 256));
    a.rings = std::clamp(rings, 1, 4);
    a.glyphs = std::clamp(glyphsPerRing, 3, 48);
    a.turnMs = static_cast<float>(std::clamp(turnMillis, 500, 120000));
    return a;
}

void auraSegments(const AuraStyle& aura, float cx, float cy, std::uint64_t nowMs, std::vector<AuraSegment>& out) {
    if (aura.kind == AuraStyle::NONE) return;
    // Phase within a long period so float precision holds however long the client runs.
    const auto periodMs = static_cast<std::uint64_t>(std::max(1.0f, aura.turnMs)) * 12ULL;
    const float t = static_cast<float>(nowMs % periodMs);
    if (aura.kind == AuraStyle::HALO) {
        const float pulse = 0.5f + 0.5f * std::sin(kTau * t / aura.turnMs);
        circle(out, cx, cy, aura.radius * (0.94f + 0.06f * pulse), 0.55f + 0.35f * pulse, 48);
        circle(out, cx, cy, aura.radius * 0.72f, 0.25f + 0.2f * (1.0f - pulse), 40);
        return;
    }
    const float turn = kTau * t / aura.turnMs;
    for (int ring = 0; ring < aura.rings; ++ring) {
        const float r = aura.radius * static_cast<float>(aura.rings - ring) / static_cast<float>(aura.rings);
        const int n = std::max(3, static_cast<int>(std::lround(static_cast<float>(aura.glyphs) * r / aura.radius)));
        // Ring 0 turns once per turnMs; inner rings turn faster (a whole number of times per period) and the other way.
        const float dir = (ring % 2 == 0) ? 1.0f : -1.0f;
        const float rot = dir * turn * static_cast<float>(ring + 1);
        const float size = std::clamp(r * 0.11f, 2.0f, 5.0f);
        for (int k = 0; k < n; ++k) {
            const float a = rot + kTau * static_cast<float>(k) / static_cast<float>(n);
            const float ca = std::cos(a), sa = std::sin(a);
            const float gx = cx + ca * r, gy = cy + sa * r;
            // A glyph flickers now and then, as if being rewritten.
            const unsigned h = hash2(static_cast<unsigned>(ring), static_cast<unsigned>(k));
            const float flicker = 0.65f + 0.35f * std::sin(t * 0.004f + static_cast<float>(h % 628) * 0.01f);
            for (const Stroke& s : glyph(static_cast<int>(h % 6))) {
                // u runs along the ring (the tangent), v outward.
                const float x0 = gx + (-sa * s.u0 + ca * s.v0) * size, y0 = gy + (ca * s.u0 + sa * s.v0) * size;
                const float x1 = gx + (-sa * s.u1 + ca * s.v1) * size, y1 = gy + (ca * s.u1 + sa * s.v1) * size;
                out.push_back(AuraSegment{x0, y0, x1, y1, flicker});
            }
        }
    }
    for (int ring = 0; ring < aura.rings; ++ring) {
        const float r = aura.radius * static_cast<float>(aura.rings - ring) / static_cast<float>(aura.rings);
        const float gap = std::clamp(r * 0.11f, 2.0f, 5.0f) + 2.0f;
        circle(out, cx, cy, r + gap, 0.45f, 48);
        if (ring == 0) circle(out, cx, cy, r - gap, 0.3f, 48);
    }
}

int mapTransitionFrom(const std::string& name) {
    if (name == "fade") return 1;
    if (name == "data") return 2;
    return 0;
}

float mapTransitionDurationMs(int style) {
    switch (style) {
        case 1: return 450.0f;
        case 2: return 950.0f;
        default: return 0.0f;
    }
}

unsigned fxHash(unsigned a, unsigned b) { return hash2(a, b); }

} // namespace morgana::render
