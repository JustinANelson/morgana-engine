#include "core/GamepadProfile.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::core {

GlyphLabels glyphLabelsFor(GlyphFamily family) {
    switch (family) {
        case GlyphFamily::PLAYSTATION:
            return GlyphLabels{
                "Cross", "Circle", "Square", "Triangle",
                "R2", "L2", "L1", "Touchpad", "Options",
                "L1", "R1", "R1",
                "Triangle", "Circle", "Cross", "Square"
            };
        case GlyphFamily::NINTENDO:
            return GlyphLabels{
                "B", "A", "Y", "X",
                "ZR", "ZL", "L", "-", "+",
                "L", "R", "R",
                "X", "A", "B", "Y"
            };
        case GlyphFamily::XBOX:
        default:
            return GlyphLabels{
                "A", "B", "X", "Y",
                "RT", "LT", "LB", "View", "Menu",
                "LB", "RB", "RB",
                "Y", "B", "A", "X"
            };
    }
}

StickResult applyRadialDeadzone(float rawX, float rawY, float deadzone) {
    const float dz = std::clamp(deadzone, 0.0f, 0.95f);
    const float mag = std::hypot(rawX, rawY);
    if (mag <= dz || mag <= 1e-6f) {
        return StickResult{0.0f, 0.0f, 0.0f};
    }
    const float clampedMag = std::min(1.0f, mag);
    const float rescaled = (clampedMag - dz) / (1.0f - dz);
    const float scale = rescaled / mag;
    return StickResult{rawX * scale, rawY * scale, rescaled};
}

int moveGridFocus(int currentIdx, int cols, int totalCount, int dCol, int dRow) {
    if (totalCount <= 0 || cols <= 0) return -1;
    if (currentIdx < 0 || currentIdx >= totalCount) return 0;

    int row = currentIdx / cols;
    int col = currentIdx % cols;
    const int numRows = (totalCount + cols - 1) / cols;

    col = (col + dCol + cols) % cols;
    row = (row + dRow + numRows) % numRows;

    int nextIdx = row * cols + col;
    if (nextIdx >= totalCount) {
        nextIdx = totalCount - 1;
    }
    return nextIdx;
}

} // namespace morgana::core
