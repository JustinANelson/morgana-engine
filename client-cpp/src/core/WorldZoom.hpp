#pragma once

#include <string>

namespace morgana::core {

/**
 * World zoom settings. 1x, 2x and 3x map one world pixel to a whole number of screen pixels, so pixel art stays razor-sharp;
 * the steps between them (0.75x, 1.5x, 2.5x) still draw a 32-pixel tile at a whole size, so tiles never show seams.
 * A setting is stored as an int: 0 = Auto, negative = FIT or HALF, 1 to 3 = that scale, and the in-between steps as percent.
 */
class WorldZoom {
public:
    static constexpr int FIT = -2;
    static constexpr int HALF = -1;
    static constexpr int THREE_QUARTERS = 75;
    static constexpr int ONE_AND_HALF = 150;
    static constexpr int TWO_AND_HALF = 250;
    static constexpr float MIN_SCALE = 0.15f;
    static constexpr int MIN = 1;
    static constexpr int MAX = 3;
    static constexpr int MIN_VISIBLE_SHORT_SIDE = 320;

    /** `setting` when it is a zoom this client knows, else 0 (Auto): for settings read from disk. */
    static int normalize(int setting);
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
    /** The next closer (+1) or wider (-1) zoom; stops at both ends. */
    static int step(int current, int delta);
    /** The zoom button: Auto, 1x and ever closer to 3x, then from the widest back up to Auto. */
    static int nextSetting(int setting);
    static std::string label(int setting);
    /**
     * A two-finger pinch: +1 (zoom in) once the fingers are 1.25x as far apart as when the step began, -1 at 0.8x,
     * otherwise 0. The caller starts a new step from the current distance after each non-zero answer.
     */
    static int pinchDelta(float startDistance, float distance);
};

} // namespace morgana::core
