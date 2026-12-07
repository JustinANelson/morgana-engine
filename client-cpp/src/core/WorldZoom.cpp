#include "core/WorldZoom.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::core {

int WorldZoom::resolve(int setting, int screenWidth, int screenHeight, float density) {
    if (setting >= MIN && setting <= MAX) return setting;
    return autoScale(screenWidth, screenHeight, density);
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
    return std::clamp(current + delta, MIN, MAX);
}

int WorldZoom::nextSetting(int setting) {
    if (setting >= MAX || setting < 0) return 0;
    return setting + 1;
}

int WorldZoom::pinchDelta(float startDistance, float distance) {
    if (startDistance <= 1.0f || distance <= 0.0f) return 0;
    const float ratio = distance / startDistance;
    if (ratio >= 1.25f) return 1;
    if (ratio <= 0.8f) return -1;
    return 0;
}

std::string WorldZoom::label(int setting) {
    if (setting >= MIN && setting <= MAX) return std::to_string(setting) + "x";
    return "Auto";
}

} // namespace morgana::core
