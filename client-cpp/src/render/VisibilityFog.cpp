#include "render/VisibilityFog.hpp"

#include "morgana/domain/spatial/GridVisibility.hpp"

#include <algorithm>

namespace morgana::render {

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
    const int r = std::clamp(radius, 0, domain::spatial::GridVisibility::kMaxRadius);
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
    const auto fov = domain::spatial::GridVisibility::computeFov(
        width_, height_, originX, originY, r, isOpaque
    );
    for (std::size_t i = 0; i < fov.size() && i < state_.size(); ++i) {
        if (fov[i]) state_[i] = kVisible;
    }
}

} // namespace morgana::render
