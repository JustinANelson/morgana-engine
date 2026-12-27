#include "ui/CardInk.hpp"

#include <algorithm>
#include <vector>

namespace morgana::render::ui {

namespace {

struct Surface {
    float x, y, w, h;
    bool light;
};

/** What this frame's interface has painted so far, oldest first: text asks it whether it lies on a light card. */
std::vector<Surface> g_surfaces;

} // namespace

void beginSurfaces() { g_surfaces.clear(); }

void noteSurface(float x, float y, float w, float h, bool light) {
    if (g_surfaces.size() < 4096) g_surfaces.push_back({x, y, w, h, light});
}

bool onLightSurface(float x, float y) {
    for (auto it = g_surfaces.rbegin(); it != g_surfaces.rend(); ++it) {
        if (x >= it->x && x <= it->x + it->w && y >= it->y && y <= it->y + it->h) return it->light;
    }
    return false;
}

void inkFor(std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) {
    const float hi = static_cast<float>(std::max({r, g, b})), lo = static_cast<float>(std::min({r, g, b}));
    const float lum = 0.299f * static_cast<float>(r) + 0.587f * static_cast<float>(g) + 0.114f * static_cast<float>(b);
    if (lum < 95.0f) return;
    const auto put = [](std::uint8_t& to, float v) { to = static_cast<std::uint8_t>(std::clamp(v, 0.0f, 255.0f)); };
    if (hi - lo < hi * 0.30f) {
        // Whites and greys become brown ink: the brighter they were, the darker they are now.
        const float t = std::clamp((lum - 120.0f) / 110.0f, 0.0f, 1.0f);
        put(r, 146.0f + (82.0f - 146.0f) * t);
        put(g, 112.0f + (52.0f - 112.0f) * t);
        put(b, 82.0f + (34.0f - 82.0f) * t);
        return;
    }
    // Colours keep their hue, a little stronger and dark enough to read on cream.
    const float k = 96.0f / lum;
    put(r, (lum + (static_cast<float>(r) - lum) * 1.25f) * k);
    put(g, (lum + (static_cast<float>(g) - lum) * 1.25f) * k);
    put(b, (lum + (static_cast<float>(b) - lum) * 1.25f) * k);
}

} // namespace morgana::render::ui
