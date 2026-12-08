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
    a.kind = style == "glyph_rings" ? AuraStyle::GLYPH_RINGS
           : (style == "halo" ? AuraStyle::HALO
           : (style == "portal_gate" ? AuraStyle::PORTAL_GATE : AuraStyle::NONE));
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

float islandDepthAt(int col, int cols, float maxDepth) {
    if (cols <= 0 || maxDepth <= 0.0f || col < 0 || col > cols) return 0.0f;
    const float u = static_cast<float>(col) / static_cast<float>(cols);
    // A blunt cone: deepest in the middle, rising to the edges, with ragged rock teeth.
    const float cone = std::pow(std::max(0.0f, std::sin(3.14159265f * u)), 0.7f);
    const float rag = 0.78f + 0.22f * static_cast<float>(hash2(static_cast<unsigned>(col), 4241u) % 1000u) / 1000.0f;
    return std::clamp(maxDepth * cone * rag, 0.0f, maxDepth);
}

void isletLayout(int count, float width, float top, float bottom, std::uint64_t nowMs, std::vector<Islet>& out) {
    if (count <= 0 || width <= 0.0f || bottom - top < 24.0f) return;
    const float t = static_cast<float>(nowMs % 3600000ULL) * 0.001f;
    for (int i = 0; i < count; ++i) {
        const unsigned h = hash2(static_cast<unsigned>(i), 5527u);
        const float fy = static_cast<float>(h % 1000u) / 1000.0f;            // 0 high .. 1 at the horizon
        const float size = 1.0f - 0.6f * fy;                                  // further off = smaller
        const float w = (26.0f + static_cast<float>((h >> 10) % 30u)) * size;
        const float span = width + w * 2.0f;
        const float drift = t * (2.0f + static_cast<float>((h >> 4) % 4u)) * size;
        float cx = std::fmod(static_cast<float>((h >> 14) % 1000u) / 1000.0f * span + drift, span);
        if (cx < 0.0f) cx += span;
        cx -= w;
        const float cy = top + (bottom - top) * (0.15f + 0.7f * fy) + std::sin(t * 0.6f + static_cast<float>(i)) * 2.5f * size;
        out.push_back(Islet{cx, cy, w, w * 0.8f});
    }
}

GradeStyle gradeStyleFrom(bool on, const std::string& keyHex, const std::string& shadowHex, float strength,
                          const std::string& lightFrom, float vignette) {
    GradeStyle g;
    g.strength = std::clamp(strength, 0.0f, 1.0f);
    g.vignette = std::clamp(vignette, 0.0f, 1.0f);
    g.active = on && (g.strength > 0.0f || g.vignette > 0.0f);
    const AuraStyle key = auraStyleFrom("halo", keyHex.empty() ? "#FFD9A0" : keyHex, 40, 1, 3, 1000);
    const AuraStyle shade = auraStyleFrom("halo", shadowHex.empty() ? "#5A6B9A" : shadowHex, 40, 1, 3, 1000);
    g.kr = key.r; g.kg = key.g; g.kb = key.b;
    g.sr = shade.r; g.sg = shade.g; g.sb = shade.b;
    static const std::pair<const char*, std::pair<float, float>> kSides[] = {
        {"north", {0.0f, -1.0f}}, {"north_east", {1.0f, -1.0f}}, {"east", {1.0f, 0.0f}}, {"south_east", {1.0f, 1.0f}},
        {"south", {0.0f, 1.0f}}, {"south_west", {-1.0f, 1.0f}}, {"west", {-1.0f, 0.0f}}, {"north_west", {-1.0f, -1.0f}}};
    float dx = -1.0f, dy = -1.0f;
    for (const auto& [name, d] : kSides) {
        if (lightFrom == name) { dx = d.first; dy = d.second; }
    }
    const float len = std::sqrt(dx * dx + dy * dy);
    g.lx = dx / len;
    g.ly = dy / len;
    return g;
}

GradeSample gradeAt(const GradeStyle& g, float u, float v) {
    GradeSample s;
    if (!g.active) return s;
    // How lit a point is: 1 on the light's side, 0 on the far side, a soft ramp between.
    const float lit = std::clamp(0.5f + 0.5f * (u * g.lx + v * g.ly), 0.0f, 1.0f);
    s.key = g.strength * 0.30f * lit * lit;
    s.shade = g.strength * 0.55f * std::pow(1.0f - lit, 1.5f);
    // The vignette: nothing in the middle, darkening towards the corners.
    const float r = std::clamp(std::sqrt(u * u + v * v) / 1.41421356f, 0.0f, 1.0f);
    const float t = std::clamp((r - 0.45f) / 0.55f, 0.0f, 1.0f);
    s.vignette = g.vignette * 0.75f * t * t * (3.0f - 2.0f * t);
    return s;
}

ShadowQuad castShadowQuad(const GradeStyle& g, float length, float left, float right, float groundY, float bottom, float top) {
    ShadowQuad q;
    // A card has no depth, so light from the side would lay its shadow flat along a line: the more sideways the light, the
    // more the shadow also leans away from the camera (north), as a low sun behind the scene would throw it.
    const float sx = -g.lx * length;
    const float sy = -g.ly * length - 0.45f * length * (1.0f - std::abs(g.ly));
    const float zs[4] = {top, top, bottom, bottom};
    const float xs[4] = {left, right, right, left};
    for (int k = 0; k < 4; ++k) {
        q.x[k] = xs[k] + sx * zs[k];
        q.y[k] = groundY + sy * zs[k];
    }
    return q;
}

MoteStyle moteStyleFrom(const std::string& style, const std::string& colorHex, float density) {
    MoteStyle m;
    if (style == "data") m.kind = MoteStyle::DATA;
    else if (style == "embers") m.kind = MoteStyle::EMBERS;
    else if (style == "dust") m.kind = MoteStyle::DUST;
    else if (style == "fireflies") m.kind = MoteStyle::FIREFLIES;
    const AuraStyle colour = auraStyleFrom("halo", colorHex, 40, 1, 3, 1000);
    m.r = colour.r;
    m.g = colour.g;
    m.b = colour.b;
    m.density = std::clamp(density, 0.0f, 1.0f);
    return m;
}

void moteRects(const MoteStyle& motes, float width, float height, std::uint64_t nowMs, float px, std::vector<MoteRect>& out) {
    if (motes.kind == MoteStyle::DEFAULT || width <= 0.0f || height <= 0.0f || motes.density <= 0.0f) return;
    const int count = 10 + static_cast<int>(std::lround(motes.density * 70.0f));
    const float t = static_cast<float>(nowMs % 3600000ULL) * 0.001f; // seconds, wrapped hourly
    const float p = std::max(1.0f, std::round(px));
    auto wrap = [](float v, float span) { const float m = std::fmod(v, span); return m < 0.0f ? m + span : m; };
    for (int i = 0; i < count; ++i) {
        const unsigned h = hash2(static_cast<unsigned>(i), 911u);
        const float fx = static_cast<float>(h % 10007u) / 10007.0f;
        const float fy = static_cast<float>((h >> 8) % 10009u) / 10009.0f;
        const float phase = static_cast<float>((h >> 4) % 628u) * 0.01f;
        const float speed = 0.6f + static_cast<float>((h >> 12) % 100u) / 100.0f; // 0.6 .. 1.6
        switch (motes.kind) {
            case MoteStyle::DATA: {
                // Rising bits; a third are short columns of bits (a "binary" streak), each bit blinking on and off.
                float x = fx * width;
                const float y = wrap(fy * height - t * 14.0f * speed * p, height);
                const float slot = std::floor(t * 0.5f + phase);
                if (hash2(static_cast<unsigned>(i), static_cast<unsigned>(slot)) % 23u == 0u) x += 6.0f * p; // a glitch step
                const bool column = (h % 3u) == 0u;
                const int bits = column ? 3 + static_cast<int>(h % 3u) : 1;
                for (int b = 0; b < bits; ++b) {
                    const float on = std::sin(t * (2.0f + speed) + phase + static_cast<float>(b) * 1.9f);
                    if (column && on < -0.2f) continue; // a 0 in the column
                    const float a = 0.35f + 0.45f * (0.5f + 0.5f * on);
                    out.push_back(MoteRect{x, y + static_cast<float>(b) * 3.0f * p, 2.0f * p, 2.0f * p, a});
                }
                break;
            }
            case MoteStyle::EMBERS: {
                const float life = wrap(t * 0.35f * speed + phase, 1.0f); // 0 born .. 1 gone
                const float x = wrap(fx * width + std::sin(t * 1.3f + phase) * 10.0f * p + life * 14.0f * p, width);
                const float y = wrap(fy * height - life * height * 0.35f, height);
                out.push_back(MoteRect{x, y, 2.0f * p, 2.0f * p, (1.0f - life) * (0.6f + 0.4f * std::sin(t * 9.0f + phase))});
                break;
            }
            case MoteStyle::DUST: {
                const float x = wrap(fx * width + t * 6.0f * speed * p + std::sin(t * 0.4f + phase) * 12.0f * p, width);
                const float y = wrap(fy * height + std::cos(t * 0.3f + phase) * 10.0f * p + t * 2.0f * p, height);
                out.push_back(MoteRect{x, y, p, p, 0.25f + 0.2f * std::sin(t * 0.8f + phase)});
                break;
            }
            case MoteStyle::FIREFLIES: {
                const float x = wrap(fx * width + std::sin(t * 0.5f * speed + phase) * 30.0f * p, width);
                const float y = wrap(fy * height + std::cos(t * 0.4f * speed + phase * 1.3f) * 22.0f * p, height);
                const float pulse = std::max(0.0f, std::sin(t * 2.4f * speed + phase));
                out.push_back(MoteRect{x, y, 2.0f * p, 2.0f * p, 0.15f + 0.75f * pulse});
                break;
            }
            default: break;
        }
    }
    // Each particle gets a faint halo one particle-size wider on every side, so it reads on pale ground too.
    const std::size_t cores = out.size();
    for (std::size_t i = 0; i < cores; ++i) {
        MoteRect& m = out[i];
        m.alpha = std::clamp(m.alpha * 1.25f, 0.0f, 1.0f);
        out.push_back(MoteRect{m.x - m.w * 0.5f, m.y - m.h * 0.5f, m.w * 2.0f, m.h * 2.0f, m.alpha * 0.3f});
    }
}

std::vector<std::uint8_t> glowingTiles(const std::uint32_t* pixels, int w, int h, int tileSize) {
    if (!pixels || tileSize <= 0 || w < tileSize || h < tileSize) return {};
    const int cols = w / tileSize, rows = h / tileSize;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(cols * rows), 0);
    for (int y = 0; y < rows * tileSize; ++y) {
        for (int x = 0; x < cols * tileSize; ++x) {
            if ((pixels[static_cast<std::size_t>(y) * w + x] & 0xFFu) != 0) out[static_cast<std::size_t>((y / tileSize) * cols + x / tileSize)] = 1;
        }
    }
    return out;
}

float tileGlowPulse(std::uint64_t nowMs, int tx, int ty) {
    const float phase = static_cast<float>(fxHash(static_cast<unsigned>(tx) * 7u + 3u, static_cast<unsigned>(ty) * 13u + 5u) % 628u) * 0.01f;
    return 0.775f + 0.225f * std::sin(static_cast<float>(nowMs % 600000u) * 0.0021f + phase);
}

} // namespace morgana::render
