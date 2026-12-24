#include "render/VisibilityFog.hpp"

#include <algorithm>

namespace morgana::render {

namespace {

constexpr int kOctantXX[8] = {1, 0, 0, -1, -1, 0, 0, 1};
constexpr int kOctantXY[8] = {0, 1, -1, 0, 0, -1, 1, 0};
constexpr int kOctantYX[8] = {0, 1, 1, 0, 0, -1, -1, 0};
constexpr int kOctantYY[8] = {1, 0, 0, 1, -1, 0, 0, -1};

} // namespace

void VisibilityFog::reset() {
    mapId_ = -1;
    width_ = 0;
    height_ = 0;
    mapRevision_ = -1;
    objectCount_ = 0;
    lastOriginX_ = -999999;
    lastOriginY_ = -999999;
    lastRadius_ = -1;
    state_.clear();
}

std::uint8_t VisibilityFog::tileState(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return kUnseen;
    const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
    return idx < state_.size() ? state_[idx] : kUnseen;
}

void VisibilityFog::castLight(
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
) {
    if (startSlope < endSlope) return;
    double nextStartSlope = startSlope;
    const int rSq = radius * radius;
    for (int i = row; i <= radius; ++i) {
        bool blocked = false;
        const int dy = -i;
        for (int dx = -i; dx <= 0; ++dx) {
            const double leftSlope = (static_cast<double>(dx) - 0.5) / (static_cast<double>(dy) + 0.5);
            const double rightSlope = (static_cast<double>(dx) + 0.5) / (static_cast<double>(dy) - 0.5);
            if (startSlope < rightSlope) continue;
            if (endSlope > leftSlope) break;

            const int mapX = originX + dx * xx + dy * xy;
            const int mapY = originY + dx * yx + dy * yy;
            const bool inBounds = mapX >= 0 && mapY >= 0 && mapX < width_ && mapY < height_;
            if (inBounds && dx * dx + dy * dy <= rSq) {
                state_[static_cast<std::size_t>(mapY) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(mapX)] = kVisible;
            }
            const bool opaque = !inBounds || isOpaque(mapX, mapY);
            if (blocked) {
                if (opaque) {
                    nextStartSlope = rightSlope;
                    continue;
                }
                blocked = false;
                startSlope = nextStartSlope;
            } else if (opaque && i < radius) {
                blocked = true;
                castLight(originX, originY, radius, i + 1, startSlope, leftSlope, xx, xy, yx, yy, isOpaque);
                nextStartSlope = rightSlope;
            }
        }
        if (blocked) break;
    }
}

void VisibilityFog::update(
    int mapId,
    int width,
    int height,
    int mapRevision,
    std::size_t objectCount,
    int originX,
    int originY,
    int radius,
    const std::function<bool(int, int)>& isOpaque
) {
    if (width <= 0 || height <= 0) {
        reset();
        return;
    }
    const int r = std::clamp(radius, 0, 48);
    if (mapId != mapId_ || width != width_ || height != height_) {
        mapId_ = mapId;
        width_ = width;
        height_ = height;
        state_.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), kUnseen);
        lastRadius_ = -1;
    } else if (mapRevision == mapRevision_ && objectCount == objectCount_ &&
               originX == lastOriginX_ && originY == lastOriginY_ && r == lastRadius_) {
        return;
    }
    mapRevision_ = mapRevision;
    objectCount_ = objectCount;
    lastOriginX_ = originX;
    lastOriginY_ = originY;
    lastRadius_ = r;

    for (std::uint8_t& s : state_) {
        if (s == kVisible) s = kRemembered;
    }
    if (originX >= 0 && originY >= 0 && originX < width_ && originY < height_) {
        state_[static_cast<std::size_t>(originY) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(originX)] = kVisible;
    }
    if (r == 0) return;
    for (int oct = 0; oct < 8; ++oct) {
        castLight(originX, originY, r, 1, 1.0, 0.0, kOctantXX[oct], kOctantXY[oct], kOctantYX[oct], kOctantYY[oct], isOpaque);
    }
}

} // namespace morgana::render
