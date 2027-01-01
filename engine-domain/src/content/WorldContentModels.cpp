#include "morgana/domain/content/WorldContentModels.hpp"

#include <algorithm>

namespace morgana::domain::content {

std::vector<spatial::TileCoord> NpcDefinition::footprintTiles(int anchorX, int anchorY) const {
    const int w = std::clamp(footprintWidth, 1, 8);
    const int h = std::clamp(footprintHeight, 1, 8);
    std::vector<spatial::TileCoord> out;
    out.reserve(static_cast<size_t>(w * h));
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            out.push_back(spatial::TileCoord{anchorX + dx, anchorY + dy});
        }
    }
    return out;
}

bool NpcDefinition::occupies(int anchorX, int anchorY, int x, int y) const noexcept {
    const int w = std::clamp(footprintWidth, 1, 8);
    const int h = std::clamp(footprintHeight, 1, 8);
    return x >= anchorX && x < anchorX + w && y >= anchorY && y < anchorY + h;
}

std::pair<float, float> NpcDefinition::footprintCenterPixels(float anchorPx, float anchorPy, int tileSize) const noexcept {
    const int w = std::clamp(footprintWidth, 1, 8);
    const int h = std::clamp(footprintHeight, 1, 8);
    return {
        anchorPx + static_cast<float>(w * tileSize) * 0.5f,
        anchorPy + static_cast<float>(h * tileSize) * 0.5f
    };
}

float NpcDefinition::extraRadiusPixels(int tileSize) const noexcept {
    const int maxDim = std::max(std::clamp(footprintWidth, 1, 8), std::clamp(footprintHeight, 1, 8));
    return static_cast<float>((maxDim - 1) * tileSize) * 0.5f;
}

int SpellDefinition::effectiveHitCount(int spellLevel) const noexcept {
    const int base = std::max(1, hitCount);
    if (maxHitCount <= base || maxSpellLevel <= 1) return base;
    const int clampedLv = std::clamp(spellLevel, 1, maxSpellLevel);
    return base + ((maxHitCount - base) * (clampedLv - 1)) / (maxSpellLevel - 1);
}

} // namespace morgana::domain::content
