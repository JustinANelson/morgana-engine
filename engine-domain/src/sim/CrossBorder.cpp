#include "morgana/domain/sim/WorldSimulation.hpp"

#include <algorithm>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

constexpr int kBorderCombatTiles = 12;

} // namespace

bool WorldSimulation::isHostileNpc(const entity::MapNpcInstance& npc) const {
    auto it = npcs.find(npc.npcId);
    if (it == npcs.end() || !npc.isAlive()) return false;
    const auto b = it->second.behavior;
    return b != content::NpcBehavior::SHOPKEEPER &&
           b != content::NpcBehavior::BANKER &&
           b != content::NpcBehavior::GUILD_BANKER &&
           b != content::NpcBehavior::QUEST_GIVER &&
           b != content::NpcBehavior::FRIENDLY_ROAM;
}

bool WorldSimulation::mayFlyOver(const map::MapDefinition& map) const {
    return !game.definition().guildWar.has_value() || game.definition().guildWar->mapId != map.id;
}

std::vector<ReachNpc> WorldSimulation::hostileNpcsInReach(int mapId, int originX, int originY, int reachTiles) const {
    std::vector<ReachNpc> out;
    if (auto it = mapNpcs.find(mapId); it != mapNpcs.end()) {
        for (const auto& npc : it->second) {
            if (npc.isAlive() && isHostileNpc(npc) &&
                std::abs(npc.tileX - originX) <= reachTiles &&
                std::abs(npc.tileY - originY) <= reachTiles) {
                out.push_back(ReachNpc{npc, 0, 0});
            }
        }
    }
    if (!layout.isPlaced(mapId)) return out;
    for (const auto& [other, offset] : layout.around(mapId, reachTiles)) {
        auto it = mapNpcs.find(other->id);
        if (it == mapNpcs.end()) continue;
        for (const auto& npc : it->second) {
            if (!npc.isAlive() || !isHostileNpc(npc)) continue;
            if (std::abs(npc.tileX + offset.x - originX) <= reachTiles &&
                std::abs(npc.tileY + offset.y - originY) <= reachTiles) {
                out.push_back(ReachNpc{npc, offset.x, offset.y});
            }
        }
    }
    return out;
}

std::optional<entity::CharacterState> WorldSimulation::ghostOf(const entity::CharacterState& p, int toMapId) {
    if (p.position.mapId == toMapId) return p;
    if (!layout.isPlaced(toMapId) || !layout.isPlaced(p.position.mapId)) return std::nullopt;
    auto mit = maps.find(toMapId);
    if (mit == maps.end()) return std::nullopt;
    const auto offset = layout.offsetBetween(toMapId, p.position.mapId);
    if (!offset.has_value()) return std::nullopt;
    const int tx = p.position.tileX + offset->x;
    const int ty = p.position.tileY + offset->y;
    if (tx < -kBorderCombatTiles || ty < -kBorderCombatTiles ||
        tx >= mit->second.width + kBorderCombatTiles || ty >= mit->second.height + kBorderCombatTiles) {
        return std::nullopt;
    }
    const int ts = mit->second.tileSize;
    auto ghost = p.position;
    ghost.tileX = tx;
    ghost.tileY = ty;
    ghost.pixelX = p.position.pixelX + static_cast<float>(offset->x * ts);
    ghost.pixelY = p.position.pixelY + static_cast<float>(offset->y * ts);
    borderGhosts[p.id].push_back({ghost, p.position});
    auto copy = p;
    copy.position = ghost;
    return copy;
}

std::optional<entity::CharacterState> WorldSimulation::playerOnOrNear(int mapId, std::string_view id) {
    auto it = players.find(std::string(id));
    if (it == players.end()) return std::nullopt;
    return ghostOf(it->second, mapId);
}

std::vector<entity::CharacterState> WorldSimulation::playersOnOrNear(int mapId) {
    std::vector<entity::CharacterState> out;
    if (!layout.isPlaced(mapId)) {
        for (const auto& [_, p] : players) {
            if (p.position.mapId == mapId) out.push_back(p);
        }
        return out;
    }
    for (const auto& [_, p] : players) {
        if (auto g = ghostOf(p, mapId); g.has_value()) out.push_back(std::move(*g));
    }
    return out;
}

void WorldSimulation::restoreBorderGhosts() {
    if (borderGhosts.empty()) return;
    for (const auto& [id, pairs] : borderGhosts) {
        auto it = players.find(id);
        if (it == players.end()) continue;
        for (const auto& [ghost, real] : pairs) {
            if (it->second.position == ghost) {
                it->second.position = real;
                break;
            }
        }
    }
}

void WorldSimulation::fixBorderGhostEvents(std::vector<WorldSimulationEvent>& out, size_t from) {
    if (borderGhosts.empty()) return;
    for (size_t i = from; i < out.size(); ++i) {
        if (auto* cu = std::get_if<ev::CharacterUpdated>(&out[i])) {
            auto bit = borderGhosts.find(cu->character.id);
            if (bit == borderGhosts.end()) continue;
            for (const auto& [ghost, real] : bit->second) {
                if (cu->character.position == ghost) {
                    cu->character.position = real;
                    break;
                }
            }
        }
    }
}

const map::MapCell* WorldSimulation::cellThrough(const map::MapDefinition& map, int tx, int ty) const {
    if (map.isInBounds(tx, ty)) return map.getCell(tx, ty);
    if (!layout.isPlaced(map.id)) return nullptr;
    const auto across = layout.crossing(map, tx, ty);
    if (!across.has_value()) return nullptr;
    return across->map->getCell(across->tileX, across->tileY);
}

bool WorldSimulation::walkableThrough(
    const map::MapDefinition& map, spatial::TileCoord from, spatial::TileCoord to, spatial::Direction dir, bool isNpc
) const {
    if (map.isInBounds(from) && map.isInBounds(to)) {
        return map.canTraverse(from, to, dir, isNpc);
    }
    const auto* cell = cellThrough(map, to.x, to.y);
    return cell != nullptr && !cell->isBlocked();
}

bool WorldSimulation::bodyAtTileThrough(const map::MapDefinition& map, int tx, int ty, bool includePlayers) const {
    int mapId = map.id;
    int x = tx;
    int y = ty;
    if (!map.isInBounds(tx, ty)) {
        if (!layout.isPlaced(map.id)) return false;
        const auto across = layout.crossing(map, tx, ty);
        if (!across.has_value()) return false;
        mapId = across->map->id;
        x = across->tileX;
        y = across->tileY;
    }
    if (auto it = mapNpcs.find(mapId); it != mapNpcs.end()) {
        for (const auto& npc : it->second) {
            if (npc.isAlive() && npc.tileX == x && npc.tileY == y) return true;
        }
    }
    if (includePlayers) {
        const auto& lifeId = game.lifeVitalId();
        for (const auto& [_, p] : players) {
            if (p.position.mapId == mapId && p.isAlive(lifeId) && p.position.tileX == x && p.position.tileY == y) {
                return true;
            }
        }
    }
    return false;
}

void WorldSimulation::settleBorderCrossings(std::vector<WorldSimulationEvent>& out) {
    if (layout.isEmpty()) return;
    std::vector<std::string> ids;
    ids.reserve(players.size());
    for (const auto& [id, _] : players) ids.push_back(id);
    for (const auto& id : ids) {
        auto pit = players.find(id);
        if (pit == players.end()) continue;
        auto mit = maps.find(pit->second.position.mapId);
        if (mit == maps.end()) continue;
        if (mit->second.isInBounds(pit->second.position.tileX, pit->second.position.tileY)) continue;
        const auto across = layout.crossing(mit->second, pit->second.position.tileX, pit->second.position.tileY);
        if (!across.has_value()) continue;
        const int oldMapId = mit->second.id;
        const int ts = across->map->tileSize;
        const float sx = static_cast<float>(across->shiftTilesX * ts);
        const float sy = static_cast<float>(across->shiftTilesY * ts);
        auto& p = pit->second;
        p.position.mapId = across->map->id;
        p.position.tileX = across->tileX;
        p.position.tileY = across->tileY;
        p.position.pixelX += sx;
        p.position.pixelY += sy;
        if (auto sit = actionStates.find(id); sit != actionStates.end()) {
            sit->second.aimX += sx;
            sit->second.aimY += sy;
            sit->second.leapX += sx;
            sit->second.leapY += sy;
        }
        out.push_back(ev::PlayerMoved{p, oldMapId, across->map->id});
        out.push_back(ev::CharacterUpdated{p});
        if (delegates.checkQuestVisitMap) delegates.checkQuestVisitMap(*this, p, across->map->id, out);
        if (delegates.fireMapEntryEvents) delegates.fireMapEntryEvents(*this, id, out);
    }
}

std::optional<std::pair<float, float>> WorldSimulation::pixelShiftToMap(const entity::CharacterState& p, int mapId) const {
    if (p.position.mapId == mapId) return std::make_pair(0.0f, 0.0f);
    if (!layout.isPlaced(mapId) || !layout.isPlaced(p.position.mapId)) return std::nullopt;
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return std::nullopt;
    const auto offset = layout.offsetBetween(mapId, p.position.mapId);
    if (!offset.has_value()) return std::nullopt;
    const int tx = p.position.tileX + offset->x;
    const int ty = p.position.tileY + offset->y;
    if (tx < -kBorderCombatTiles || ty < -kBorderCombatTiles ||
        tx >= mit->second.width + kBorderCombatTiles || ty >= mit->second.height + kBorderCombatTiles) {
        return std::nullopt;
    }
    return std::make_pair(
        static_cast<float>(offset->x * mit->second.tileSize),
        static_cast<float>(offset->y * mit->second.tileSize)
    );
}

bool WorldSimulation::isOnOrNearMap(const entity::CharacterState& p, int mapId) const {
    return pixelShiftToMap(p, mapId).has_value();
}

std::vector<ReachItem> WorldSimulation::groundItemsInReach(int mapId, int tx, int ty, int range) const {
    std::vector<ReachItem> out;
    if (auto it = mapGroundItems.find(mapId); it != mapGroundItems.end()) {
        for (const auto& item : it->second) {
            if (std::abs(item.tileX - tx) <= range && std::abs(item.tileY - ty) <= range) {
                out.push_back(ReachItem{mapId, item, 0, 0});
            }
        }
    }
    if (!layout.isPlaced(mapId)) return out;
    for (const auto& [other, offset] : layout.around(mapId, range)) {
        auto it = mapGroundItems.find(other->id);
        if (it == mapGroundItems.end()) continue;
        for (const auto& item : it->second) {
            if (std::abs(item.tileX + offset.x - tx) <= range && std::abs(item.tileY + offset.y - ty) <= range) {
                out.push_back(ReachItem{other->id, item, offset.x, offset.y});
            }
        }
    }
    return out;
}

std::optional<int> WorldSimulation::tileDistanceAcross(const entity::CharacterState& a, const entity::CharacterState& b) const {
    if (a.position.mapId == b.position.mapId) {
        return a.position.tileCoord().chebyshevDistanceTo(b.position.tileCoord());
    }
    if (!layout.isPlaced(a.position.mapId) || !layout.isPlaced(b.position.mapId)) return std::nullopt;
    const auto offset = layout.offsetBetween(a.position.mapId, b.position.mapId);
    if (!offset.has_value()) return std::nullopt;
    const int dx = std::abs(b.position.tileX + offset->x - a.position.tileX);
    const int dy = std::abs(b.position.tileY + offset->y - a.position.tileY);
    const int d = std::max(dx, dy);
    return d <= kBorderCombatTiles * 3 ? std::optional<int>(d) : std::nullopt;
}

} // namespace morgana::domain::sim
