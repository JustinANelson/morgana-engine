#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace morgana::render {

/**
 * Pure C++ deterministic 8-octant recursive shadowcasting fog-of-war tracker (mirrors Kotlin `GridVisibility`).
 * Tracks three states per tile: unseen (0), remembered (1), and currently visible (2).
 */
class VisibilityFog {
public:
    static constexpr std::uint8_t kUnseen = 0;
    static constexpr std::uint8_t kRemembered = 1;
    static constexpr std::uint8_t kVisible = 2;

    void reset();

    void update(
        int mapId,
        int width,
        int height,
        int mapRevision,
        std::size_t objectCount,
        int originX,
        int originY,
        int radius,
        const std::function<bool(int, int)>& isOpaque
    );

    std::uint8_t tileState(int x, int y) const;
    bool isVisible(int x, int y) const { return tileState(x, y) == kVisible; }

private:
    void castLight(
        int originX,
        int originY,
        int radius,
        int row,
        double startSlope,
        double endSlope,
        int xx,
        int xy,
        int yx,
        int yy,
        const std::function<bool(int, int)>& isOpaque
    );

    int mapId_ = -1;
    int width_ = 0;
    int height_ = 0;
    int mapRevision_ = -1;
    std::size_t objectCount_ = 0;
    int lastOriginX_ = -999999;
    int lastOriginY_ = -999999;
    int lastRadius_ = -1;
    std::vector<std::uint8_t> state_;
};

} // namespace morgana::render
