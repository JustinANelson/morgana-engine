#include "core/WorldZoom.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace morgana::core {

namespace {
/** Every fixed zoom, widest first. */
constexpr std::array kLadder = {
    WorldZoom::FIT, WorldZoom::HALF, WorldZoom::THREE_QUARTERS, 1, WorldZoom::ONE_AND_HALF, 2, WorldZoom::TWO_AND_HALF, 3
};
constexpr int kOneIdx = 3;

int ladderIndex(int setting) {
    const auto it = std::find(kLadder.begin(), kLadder.end(), setting);
    return it == kLadder.end() ? -1 : static_cast<int>(it - kLadder.begin());
}
} // namespace

int WorldZoom::normalize(int setting) {
    return ladderIndex(setting) >= 0 ? setting : 0;
}

int WorldZoom::resolve(int setting, int screenWidth, int screenHeight, float density) {
    if (ladderIndex(setting) >= 0) return setting;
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
    if (resolved > MAX) return static_cast<float>(resolved) / 100.0f;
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
    const int found = ladderIndex(current);
    const int idx = (found >= 0 ? found : kOneIdx) + delta;
    return kLadder[static_cast<std::size_t>(std::clamp(idx, 0, static_cast<int>(kLadder.size()) - 1))];
}

int WorldZoom::nextSetting(int setting) {
    const int idx = ladderIndex(setting);
    if (idx < 0) return 1;
    if (idx == kOneIdx - 1) return 0;
    return kLadder[(static_cast<std::size_t>(idx) + 1) % kLadder.size()];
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
    if (setting == THREE_QUARTERS) return "0.75x";
    if (setting == ONE_AND_HALF) return "1.5x";
    if (setting == TWO_AND_HALF) return "2.5x";
    if (setting >= MIN && setting <= MAX) return std::to_string(setting) + "x";
    return "Auto";
}

} // namespace morgana::core
