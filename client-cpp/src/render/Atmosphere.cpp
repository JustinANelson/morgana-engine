#include "render/Atmosphere.hpp"

#include <algorithm>
#include <cstdlib>

namespace morgana::render {

namespace {

Rgb mix(const Rgb& a, const Rgb& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return Rgb{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

Rgb scaled(const Rgb& a, float k) { return Rgb{a.r * k, a.g * k, a.b * k}; }

Rgb parseHex(const std::string& hex, Rgb fallback) {
    std::string h = hex;
    if (!h.empty() && h[0] == '#') h.erase(0, 1);
    if (h.size() != 6) return fallback;
    char* end = nullptr;
    const unsigned long v = std::strtoul(h.c_str(), &end, 16);
    if (!end || *end != '\0') return fallback;
    return Rgb{static_cast<float>((v >> 16) & 0xFF), static_cast<float>((v >> 8) & 0xFF), static_cast<float>(v & 0xFF)};
}

} // namespace

Atmosphere atmosphereFor(const std::string& weather, bool indoors, const std::string& ambientHex, float daylight) {
    Atmosphere a;
    const Rgb ambient = parseHex(ambientHex, Rgb{255, 255, 255});
    if (indoors) {
        // A dungeon's far side fades into a void tinted by its light: the rooms beyond are only hinted at.
        const Rgb tint = scaled(ambient, 1.0f / 255.0f);
        a.skyTop = Rgb{4, 5, 10};
        a.skyHorizon = Rgb{14 + 22 * tint.r, 16 + 22 * tint.g, 26 + 26 * tint.b};
        a.fog = a.skyHorizon;
        a.fogStartTiles = 4.5f;
        a.fogFullTiles = 15.0f;
        a.fogMaxAlpha = 0.82f;
        a.farShade = 0.35f;
    } else {
        const float day = std::clamp(daylight, 0.0f, 1.0f);
        a.skyTop = mix(Rgb{10, 14, 34}, Rgb{64, 118, 196}, day);
        a.skyHorizon = mix(Rgb{38, 46, 82}, Rgb{178, 206, 232}, day);
        a.fog = mix(Rgb{30, 36, 64}, Rgb{196, 214, 230}, day);
        // A warm or cold ambient light colours the haze a little, so a dusky map gets a dusky horizon.
        const Rgb tint = scaled(ambient, 1.0f / 255.0f);
        a.fog = Rgb{a.fog.r * (0.75f + 0.25f * tint.r), a.fog.g * (0.75f + 0.25f * tint.g), a.fog.b * (0.75f + 0.25f * tint.b)};
        a.skyHorizon = mix(a.skyHorizon, a.fog, 0.35f);
    }
    if (weather == "RAIN" || weather == "STORM") {
        const Rgb grey = indoors ? Rgb{18, 22, 30} : Rgb{92, 102, 116};
        a.skyTop = mix(a.skyTop, scaled(grey, 0.6f), 0.7f);
        a.skyHorizon = mix(a.skyHorizon, grey, 0.7f);
        a.fog = mix(a.fog, grey, 0.7f);
        a.fogStartTiles -= 1.5f;
        a.fogMaxAlpha = std::max(a.fogMaxAlpha, 0.68f);
    } else if (weather == "SNOW") {
        const Rgb pale = indoors ? Rgb{34, 40, 52} : Rgb{214, 224, 236};
        a.skyHorizon = mix(a.skyHorizon, pale, 0.6f);
        a.fog = mix(a.fog, pale, 0.7f);
        a.fogMaxAlpha = std::max(a.fogMaxAlpha, 0.65f);
    } else if (weather == "FOG") {
        const Rgb mist = indoors ? Rgb{40, 44, 54} : Rgb{176, 184, 192};
        a.skyHorizon = mix(a.skyHorizon, mist, 0.8f);
        a.fog = mist;
        a.fogStartTiles = 2.5f;
        a.fogFullTiles = 11.0f;
        a.fogMaxAlpha = 0.85f;
    } else if (weather == "ASH") {
        const Rgb ember = indoors ? Rgb{44, 24, 20} : Rgb{120, 84, 70};
        a.skyTop = mix(a.skyTop, scaled(ember, 0.5f), 0.6f);
        a.skyHorizon = mix(a.skyHorizon, ember, 0.7f);
        a.fog = mix(a.fog, ember, 0.75f);
        a.fogStartTiles -= 1.0f;
        a.fogMaxAlpha = std::max(a.fogMaxAlpha, 0.7f);
    }
    a.fogStartTiles = std::max(1.0f, a.fogStartTiles);
    a.fogFullTiles = std::max(a.fogStartTiles + 1.0f, a.fogFullTiles);
    return a;
}

float fogAlphaAt(const Atmosphere& a, float tilesAhead) {
    const float t = (tilesAhead - a.fogStartTiles) / (a.fogFullTiles - a.fogStartTiles);
    const float s = std::clamp(t, 0.0f, 1.0f);
    return a.fogMaxAlpha * s * s * (3.0f - 2.0f * s); // smoothstep: no visible edge where the haze begins
}

} // namespace morgana::render
