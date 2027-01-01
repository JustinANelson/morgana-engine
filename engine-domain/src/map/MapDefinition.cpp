#include "morgana/domain/map/MapDefinition.hpp"

#include <stdexcept>

namespace morgana::domain::map {

std::vector<TileAttribute> MapCell::attributes() const {
    std::vector<TileAttribute> out;
    if (!attribute.is<tile_attr::None>()) out.push_back(attribute);
    for (const auto& extra : extraAttributes) {
        if (!extra.is<tile_attr::None>()) out.push_back(extra);
    }
    return out;
}

bool MapCell::isBlocked() const noexcept {
    return has<tile_attr::Blocked>();
}

bool MapCell::isOneWayPlatform() const noexcept {
    return has<tile_attr::OneWayPlatform>();
}

bool MapCell::isLadder() const noexcept {
    return has<tile_attr::Ladder>();
}

void MapDefinition::postFromJson(const schema::Json& j) {
    if (!j.contains("cells") && width > 0 && height > 0) {
        cells.assign(static_cast<size_t>(width) * static_cast<size_t>(height), MapCell{});
    }
}

void MapDefinition::validate() const {
    if (width < 5 || width > 256) {
        throw std::invalid_argument("Map width must be between 5 and 256 (got " + std::to_string(width) + ")");
    }
    if (height < 5 || height > 256) {
        throw std::invalid_argument("Map height must be between 5 and 256 (got " + std::to_string(height) + ")");
    }
    if (tileSize != 32) {
        throw std::invalid_argument("Map tileSize must be 32 (got " + std::to_string(tileSize) + ")");
    }
    if (cells.size() != static_cast<size_t>(width) * static_cast<size_t>(height)) {
        throw std::invalid_argument("Map cells size (" + std::to_string(cells.size()) +
                                    ") must equal width * height (" + std::to_string(width * height) + ")");
    }
}

std::vector<MapRegion> MapDefinition::regionsAt(int tileX, int tileY) const {
    std::vector<MapRegion> out;
    for (const auto& r : regions) {
        if (r.contains(tileX, tileY)) out.push_back(r);
    }
    return out;
}

const MapRegion* MapDefinition::regionById(std::string_view regionId) const noexcept {
    for (const auto& r : regions) {
        if (r.id == regionId) return &r;
    }
    return nullptr;
}

const MapCell* MapDefinition::getCell(int x, int y) const noexcept {
    if (!isInBounds(x, y)) return nullptr;
    const size_t idx = static_cast<size_t>(cellIndex(x, y));
    return idx < cells.size() ? &cells[idx] : nullptr;
}

MapDefinition MapDefinition::withCell(int x, int y, const MapCell& newCell, bool bumpRevision) const {
    if (!isInBounds(x, y)) {
        throw std::invalid_argument("Coordinates out of bounds for map " + std::to_string(id));
    }
    MapDefinition out = *this;
    out.cells[static_cast<size_t>(cellIndex(x, y))] = newCell;
    if (bumpRevision) out.revision += 1;
    return out;
}

bool MapDefinition::supportsZLevel(const spatial::TileCoord& coord, int zLevel) const noexcept {
    if (zLevel <= 0) return true;
    const MapCell* cell = getCell(coord);
    if (!cell) return false;
    auto matches = [zLevel](const TileAttribute& attr) noexcept {
        if (const auto* zb = attr.as<tile_attr::ZBlock>()) return zb->zLevel < zLevel;
        if (const auto* zg = attr.as<tile_attr::ZGateway>()) return zg->targetZ >= zLevel;
        return false;
    };
    if (matches(cell->attribute)) return true;
    for (const auto& extra : cell->extraAttributes) {
        if (matches(extra)) return true;
    }
    return false;
}

bool MapDefinition::canTraverse(const spatial::TileCoord& from,
                                const spatial::TileCoord& to,
                                spatial::Direction direction,
                                bool isNpc,
                                const std::set<spatial::TileCoord>& unlockedDoors,
                                const std::set<spatial::TileCoord>& depletedResources,
                                int zLevel,
                                bool zLevelsEnabled) const {
    if (!isInBounds(to)) return false;
    if (const MapCell* src = getCell(from)) {
        for (const auto& a : src->attributes()) {
            if (const auto* db = a.as<tile_attr::DirectionalBlock>()) {
                if (db->isExitBlocked(direction)) return false;
            }
        }
    }
    const MapCell* dst = getCell(to);
    if (!dst) return false;
    for (const auto& a : dst->attributes()) {
        if (a.is<tile_attr::Blocked>()) return false;
        if (const auto* db = a.as<tile_attr::DirectionalBlock>()) {
            if (db->isEntryBlockedFrom(direction)) return false;
        }
        if (a.is<tile_attr::NpcAvoid>() && isNpc) return false;
        if (a.is<tile_attr::KeyDoor>() && !unlockedDoors.contains(to)) return false;
        if (a.is<tile_attr::ResourceNode>() && !depletedResources.contains(to)) return false;
        if (const auto* zb = a.as<tile_attr::ZBlock>()) {
            if (zLevelsEnabled && zb->zLevel == zLevel) return false;
        }
    }
    return true;
}

} // namespace morgana::domain::map
