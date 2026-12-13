#include "core/WorldZoom.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::core {

int WorldZoom::resolve(int setting, int screenWidth, int screenHeight, float density) {
    if (setting == FIT || setting == HALF || (setting >= MIN && setting <= MAX)) return setting;
    return autoScale(screenWidth, screenHeight, density);
}

float WorldZoom::resolveScale(
    int setting,
    int screenWidth,
    int screenHeight,
    float density,
    int mapWidthTiles,
    int mapHeightTiles,
    int tileSize) {
    const int resolved = resolve(setting, screenWidth, screenHeight, density);
    if (resolved == FIT) {
        if (mapWidthTiles > 0 && mapHeightTiles > 0 && tileSize > 0 && screenWidth > 0 && screenHeight > 0) {
            const float mapW = static_cast<float>(mapWidthTiles * tileSize);
            const float mapH = static_cast<float>(mapHeightTiles * tileSize);
            const float fit = 0.94f * std::min(static_cast<float>(screenWidth) / mapW, static_cast<float>(screenHeight) / mapH);
            return std::clamp(fit, MIN_SCALE, 1.0f);
        }
        return 0.35f;
    }
    if (resolved == HALF) return 0.5f;
    return static_cast<float>(resolved);
}

int WorldZoom::autoScale(int screenWidth, int screenHeight, float density) {
    const int densityScale = static_cast<int>(std::floor(std::max(1.0f, density) + 0.25f));
    const int shortSide = std::max(1, std::min(screenWidth, screenHeight));
    const int resolutionScale = (shortSide >= 1440) ? 3 : (shortSide >= 900 ? 2 : 1);
    const int wanted = std::clamp(std::max(densityScale, resolutionScale), MIN, MAX);
    const int fits = std::max(MIN, shortSide / MIN_VISIBLE_SHORT_SIDE);
    return std::clamp(std::min(wanted, fits), MIN, MAX);
}

float WorldZoom::cameraZoom(int scale) {
    return 1.0f / static_cast<float>(std::clamp(scale, MIN, MAX));
}

float WorldZoom::snap(float value, int scale) {
    const int s = std::clamp(scale, MIN, MAX);
    return std::round(value * static_cast<float>(s)) / static_cast<float>(s);
}

float WorldZoom::snap(float value, float scale) {
    if (scale <= 0.0f) return value;
    return std::round(value * scale) / scale;
}

int WorldZoom::step(int current, int delta) {
    static constexpr int kLadder[] = {FIT, HALF, 1, 2, 3};
    int idx = 2; // default 1x
    for (int i = 0; i < 5; ++i) {
        if (kLadder[i] == current) {
            idx = i;
            break;
        }
    }
    return kLadder[std::clamp(idx + delta, 0, 4)];
}

int WorldZoom::nextSetting(int setting) {
    if (setting == 0) return 1;
    if (setting >= 1 && setting < MAX) return setting + 1;
    if (setting == MAX) return HALF;
    if (setting == HALF) return FIT;
    return 0;
}

int WorldZoom::pinchDelta(float startDistance, float distance) {
    if (startDistance <= 1.0f || distance <= 0.0f) return 0;
    const float ratio = distance / startDistance;
    if (ratio >= 1.25f) return 1;
    if (ratio <= 0.8f) return -1;
    return 0;
}

std::string WorldZoom::label(int setting) {
    if (setting == FIT) return "Fit";
    if (setting == HALF) return "0.5x";
    if (setting >= MIN && setting <= MAX) return std::to_string(setting) + "x";
    return "Auto";
}

} // namespace morgana::core
