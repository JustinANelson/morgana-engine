#include "morgana/domain/sim/WorldSimulation.hpp"

#include <algorithm>
#include <set>

namespace morgana::domain::sim {

namespace {

constexpr size_t kMaxFlowFieldCache = 32;

std::set<spatial::TileCoord> doorKeysOf(const std::map<int, std::map<spatial::TileCoord, int64_t>>& allDoors, int mapId) {
    std::set<spatial::TileCoord> out;
    if (auto it = allDoors.find(mapId); it != allDoors.end()) {
        for (const auto& [k, _] : it->second) out.insert(k);
    }
    return out;
}

std::set<spatial::TileCoord> depletedKeysOf(
    const std::map<int, std::map<spatial::TileCoord, entity::MapResourceState>>& allRes, int mapId
) {
    std::set<spatial::TileCoord> out;
    if (auto it = allRes.find(mapId); it != allRes.end()) {
        for (const auto& [k, st] : it->second) {
            if (st.depleted) out.insert(k);
        }
    }
    return out;
}

} // namespace

void WorldSimulation::bumpMapNavVersion(int mapId) {
    mapNavVersion[mapId] = mapNavVersion[mapId] + 1;
    for (auto it = flowFieldCache.begin(); it != flowFieldCache.end();) {
        if (it->first.mapId == mapId) it = flowFieldCache.erase(it);
        else ++it;
    }
    flowFieldOrder.erase(
        std::remove_if(flowFieldOrder.begin(), flowFieldOrder.end(),
                       [mapId](const FlowFieldCacheKey& k) { return k.mapId == mapId; }),
        flowFieldOrder.end()
    );
}

void WorldSimulation::clearMapNavCaches(int mapId) {
    bumpMapNavVersion(mapId);
    for (auto it = npcPathCache.begin(); it != npcPathCache.end();) {
        if (it->second.mapId == mapId) it = npcPathCache.erase(it);
        else ++it;
    }
}

std::pair<int, int> WorldSimulation::npcFootprint(const entity::MapNpcInstance& npc) const {
    auto it = npcs.find(npc.npcId);
    if (it == npcs.end()) return {1, 1};
    return {std::clamp(it->second.footprintWidth, 1, 8), std::clamp(it->second.footprintHeight, 1, 8)};
}

bool WorldSimulation::npcOccupiesTile(const entity::MapNpcInstance& npc, int x, int y) const {
    auto it = npcs.find(npc.npcId);
    if (it == npcs.end() || (it->second.footprintWidth == 1 && it->second.footprintHeight == 1)) {
        return npc.tileX == x && npc.tileY == y;
    }
    return it->second.occupies(npc.tileX, npc.tileY, x, y);
}

std::pair<float, float> WorldSimulation::npcBodyCenterPixels(const entity::MapNpcInstance& npc, int tileSize) const {
    auto it = npcs.find(npc.npcId);
    if (it == npcs.end() || (it->second.footprintWidth == 1 && it->second.footprintHeight == 1)) {
        return {npc.bodyX(tileSize) + tileSize / 2.0f, npc.bodyY(tileSize) + tileSize / 2.0f};
    }
    return it->second.footprintCenterPixels(npc.bodyX(tileSize), npc.bodyY(tileSize), tileSize);
}

float WorldSimulation::npcHitRadiusBonus(const entity::MapNpcInstance& npc, int tileSize) const {
    auto it = npcs.find(npc.npcId);
    if (it == npcs.end()) return 0.0f;
    return it->second.extraRadiusPixels(tileSize);
}

bool WorldSimulation::canNpcOccupyFootprint(
    const map::MapDefinition& map, spatial::TileCoord from, int anchorX, int anchorY,
    int w, int h, spatial::Direction dir, std::optional<std::string_view> ignoreNpcInstanceId
) const {
    const auto unlocked = doorKeysOf(unlockedDoors, map.id);
    const auto depleted = depletedKeysOf(mapResources, map.id);
    const auto& lifeId = game.lifeVitalId();
    for (int dy = 0; dy < h; ++dy) {
        for (int dx = 0; dx < w; ++dx) {
            const int tx = anchorX + dx;
            const int ty = anchorY + dy;
            const spatial::TileCoord tile{tx, ty};
            if (!map.isInBounds(tile)) return false;
            const bool wasInside = tx >= from.x && tx < from.x + w && ty >= from.y && ty < from.y + h;
            if (!wasInside) {
                const auto* cell = map.getCell(tile);
                if (!cell || cell->isBlocked() || cell->has<map::tile_attr::NpcAvoid>()) return false;
                if (!map.canTraverse(from, tile, dir, true, unlocked, depleted)) {
                    if (w == 1 && h == 1) return false;
                }
            }
            if (isTileBlockedByObject(map.id, tx, ty)) return false;
            for (const auto& [_, p] : players) {
                if (p.isAlive(lifeId) && p.position.mapId == map.id &&
                    p.position.tileX == tx && p.position.tileY == ty) {
                    return false;
                }
            }
            if (auto nit = mapNpcs.find(map.id); nit != mapNpcs.end()) {
                for (const auto& npc : nit->second) {
                    if (npc.isAlive() && (!ignoreNpcInstanceId.has_value() || npc.instanceId != *ignoreNpcInstanceId) &&
                        npcOccupiesTile(npc, tx, ty)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

bool WorldSimulation::canTraverseForPath(
    const map::MapDefinition& map, spatial::TileCoord from, spatial::TileCoord to, spatial::Direction dir,
    bool isNpc, bool ignoreEntities, bool ignoreObjects,
    std::optional<std::string_view> ignoreNpcInstanceId,
    std::optional<spatial::TileCoord> targetTile,
    int maxClimb, int maxDrop
) const {
    if (!map.isInBounds(to)) return false;
    const auto* toCell = map.getCell(to);
    const auto* fromCell = map.getCell(from);
    const int diff = (toCell ? toCell->elevation : 0) - (fromCell ? fromCell->elevation : 0);
    if (diff > maxClimb || -diff > maxDrop) return false;
    const auto unlocked = doorKeysOf(unlockedDoors, map.id);
    const auto depleted = depletedKeysOf(mapResources, map.id);
    if (!map.canTraverse(from, to, dir, isNpc, unlocked, depleted)) return false;
    if (!ignoreObjects && isTileBlockedByObject(map.id, to.x, to.y)) return false;
    if (!ignoreEntities && (!targetTile.has_value() || to != *targetTile)) {
        const auto& lifeId = game.lifeVitalId();
        for (const auto& [_, p] : players) {
            if (p.isAlive(lifeId) && p.position.mapId == map.id &&
                p.position.tileX == to.x && p.position.tileY == to.y) {
                return false;
            }
        }
        if (auto nit = mapNpcs.find(map.id); nit != mapNpcs.end()) {
            for (const auto& npc : nit->second) {
                if (npc.isAlive() && (!ignoreNpcInstanceId.has_value() || npc.instanceId != *ignoreNpcInstanceId) &&
                    npcOccupiesTile(npc, to.x, to.y)) {
                    return false;
                }
            }
        }
    }
    return true;
}

spatial::PathResult WorldSimulation::findTilePath(
    int mapId, spatial::TileCoord from, spatial::TileCoord to,
    int maxNodes, bool allowDiagonal, int stopDistance,
    bool ignoreEntities, bool ignoreObjects,
    int maxClimb, int maxDrop,
    bool useTerrainCost, const std::map<std::string, int>& terrainCosts
) const {
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return spatial::PathResult{{}, false, 0};
    const auto& map = mit->second;
    std::vector<map::TilesetDefinition> tsList;
    if (useTerrainCost || !terrainCosts.empty()) {
        for (const auto& [_, ts] : tilesets) tsList.push_back(ts);
    }
    map::TilesetCatalog catalog(tsList);
    auto costFn = [&](spatial::TileCoord c) -> int {
        if (!useTerrainCost && terrainCosts.empty()) return 1;
        const auto* cell = map.getCell(c);
        return cell ? catalog.moveCost(*cell, terrainCosts) : 1;
    };
    return spatial::GridPathfinder::findPath(
        map.width, map.height, from, to, maxNodes, allowDiagonal, stopDistance,
        [&](spatial::TileCoord a, spatial::TileCoord b, spatial::Direction d) {
            return canTraverseForPath(map, a, b, d, false, ignoreEntities, ignoreObjects, std::nullopt, to, maxClimb, maxDrop);
        },
        costFn, map.projection
    );
}

std::vector<std::pair<spatial::TileCoord, int>> WorldSimulation::reachableTilesFor(
    int mapId, spatial::TileCoord from, int maxSteps,
    bool allowDiagonal, bool ignoreEntities, bool ignoreObjects,
    int maxClimb, int maxDrop,
    bool useTerrainCost, const std::map<std::string, int>& terrainCosts
) const {
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return {};
    const auto& map = mit->second;
    std::vector<map::TilesetDefinition> tsList;
    if (useTerrainCost || !terrainCosts.empty()) {
        for (const auto& [_, ts] : tilesets) tsList.push_back(ts);
    }
    map::TilesetCatalog catalog(tsList);
    auto costFn = [&](spatial::TileCoord c) -> int {
        if (!useTerrainCost && terrainCosts.empty()) return 1;
        const auto* cell = map.getCell(c);
        return cell ? catalog.moveCost(*cell, terrainCosts) : 1;
    };
    return spatial::GridPathfinder::reachableTiles(
        map.width, map.height, from, std::clamp(maxSteps, 0, 64), map.projection, allowDiagonal,
        [&](spatial::TileCoord a, spatial::TileCoord b, spatial::Direction d) {
            return canTraverseForPath(map, a, b, d, false, ignoreEntities, ignoreObjects, std::nullopt, std::nullopt, maxClimb, maxDrop);
        },
        costFn
    );
}

std::optional<spatial::FlowField> WorldSimulation::flowFieldFor(
    int mapId, const std::vector<spatial::TileCoord>& goals, int maxRange
) {
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return std::nullopt;
    const auto& map = mit->second;
    std::set<spatial::TileCoord> uniq;
    for (const auto& g : goals) {
        if (map.isInBounds(g)) uniq.insert(g);
    }
    if (uniq.empty()) return std::nullopt;
    std::vector<spatial::TileCoord> normalized(uniq.begin(), uniq.end());
    std::sort(normalized.begin(), normalized.end(), [](const spatial::TileCoord& a, const spatial::TileCoord& b) {
        return a.y != b.y ? a.y < b.y : a.x < b.x;
    });
    const int range = std::clamp(maxRange, 1, spatial::GridPathfinder::kMaxFlowRange);
    const int64_t ver = mapNavVersion.contains(mapId) ? mapNavVersion.at(mapId) : 0;
    const FlowFieldCacheKey key{mapId, normalized, range, ver};
    if (auto it = flowFieldCache.find(key); it != flowFieldCache.end()) {
        return it->second;
    }
    auto field = spatial::GridPathfinder::buildFlowField(
        mapId, map.width, map.height, normalized, range,
        [&](spatial::TileCoord a, spatial::TileCoord b, spatial::Direction d) {
            return canTraverseForPath(map, a, b, d, false, true, false);
        }
    );
    if (flowFieldCache.size() >= kMaxFlowFieldCache && !flowFieldOrder.empty()) {
        flowFieldCache.erase(flowFieldOrder.front());
        flowFieldOrder.erase(flowFieldOrder.begin());
    }
    flowFieldCache[key] = field;
    flowFieldOrder.push_back(key);
    return field;
}

std::optional<spatial::TileCoord> WorldSimulation::nextNpcPathStep(
    const entity::MapNpcInstance& npc, const map::MapDefinition& map,
    spatial::TileCoord targetTile, int maxNodes, int repathTicks
) {
    const spatial::TileCoord here = npc.tileCoord();
    if (here == targetTile || here.manhattanDistanceTo(targetTile) <= 1) {
        npcPathCache.erase(npc.instanceId);
        return std::nullopt;
    }
    const int64_t navVer = mapNavVersion.contains(map.id) ? mapNavVersion.at(map.id) : 0;
    if (auto cit = npcPathCache.find(npc.instanceId); cit != npcPathCache.end()) {
        auto& cached = cit->second;
        if (cached.mapId == map.id && cached.targetTile == targetTile && cached.navVersion == navVer &&
            currentTick - cached.computedAtTick < std::max(1, repathTicks)) {
            size_t idx = cached.cursor;
            while (idx < cached.steps.size() && cached.steps[idx] == here) ++idx;
            if (idx < cached.steps.size()) {
                const spatial::TileCoord next = cached.steps[idx];
                const auto dir = spatial::directionFromDelta(next.x - here.x, next.y - here.y);
                if (dir.has_value() && here.manhattanDistanceTo(next) == 1 &&
                    canTraverseForPath(map, here, next, *dir, true, true, false, npc.instanceId, targetTile)) {
                    cached.cursor = idx;
                    return next;
                }
            }
        }
        npcPathCache.erase(cit);
    }
    const auto result = spatial::GridPathfinder::findPath(
        map.width, map.height, here, targetTile,
        std::clamp(maxNodes, 16, spatial::GridPathfinder::kMaxAllowedNodes),
        false, 1,
        [&](spatial::TileCoord a, spatial::TileCoord b, spatial::Direction d) {
            return canTraverseForPath(map, a, b, d, true, true, false, npc.instanceId, targetTile);
        }
    );
    if (result.path.size() <= 1) {
        npcPathCache.erase(npc.instanceId);
        return std::nullopt;
    }
    std::vector<spatial::TileCoord> steps(result.path.begin() + 1, result.path.end());
    const spatial::TileCoord first = steps[0];
    npcPathCache[npc.instanceId] = CachedNpcPath{map.id, targetTile, std::move(steps), 0, currentTick, navVer};
    return first;
}

} // namespace morgana::domain::sim
