#pragma once

#include <string>

namespace morgana::core {

/**
 * Integer world zoom (1x, 2x, 3x). One world pixel maps to an exact whole number
 * of screen pixels so pixel art stays razor-sharp on desktop, mobile, and consoles.
 */
class WorldZoom {
public:
    static constexpr int FIT = -2;
    static constexpr int HALF = -1;
    static constexpr int SETTING_MIN = FIT;
    static constexpr float MIN_SCALE = 0.15f;
    static constexpr int MIN = 1;
    static constexpr int MAX = 3;
    static constexpr int MIN_VISIBLE_SHORT_SIDE = 320;

    static int resolve(int setting, int screenWidth, int screenHeight, float density);
    static float resolveScale(
        int setting,
        int screenWidth,
        int screenHeight,
        float density,
        int mapWidthTiles = 0,
        int mapHeightTiles = 0,
        int tileSize = 32);
    static int autoScale(int screenWidth, int screenHeight, float density);
    static float cameraZoom(int scale);
    static float snap(float value, int scale);
    static float snap(float value, float scale);
    static int step(int current, int delta);
    static int nextSetting(int setting);
    static std::string label(int setting);
    /**
     * A two-finger pinch: +1 (zoom in) once the fingers are 1.25x as far apart as when the step began, -1 at 0.8x,
     * otherwise 0. The caller starts a new step from the current distance after each non-zero answer.
     */
    static int pinchDelta(float startDistance, float distance);
};

} // namespace morgana::core
