#include "morgana/domain/sim/WorldSimulation.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>

namespace morgana::domain::sim {

int64_t WorldSimulation::tileKey(int x, int y) noexcept {
    return (static_cast<int64_t>(x) << 32) | (static_cast<int64_t>(y) & 0xFFFFFFFFLL);
}

const entity::WorldObject* WorldSimulation::worldObject(std::string_view id) const {
    const std::string key(id);
    for (const auto& [_, byId] : worldObjects) {
        if (auto it = byId.find(key); it != byId.end()) return &it->second;
    }
    return nullptr;
}

const entity::WorldObject* WorldSimulation::worldObjectAt(int mapId, int tileX, int tileY) const {
    auto tit = worldObjectTiles.find(mapId);
    if (tit == worldObjectTiles.end()) return nullptr;
    auto oidIt = tit->second.find(tileKey(tileX, tileY));
    if (oidIt == tit->second.end()) return nullptr;
    auto mit = worldObjects.find(mapId);
    if (mit == worldObjects.end()) return nullptr;
    auto oit = mit->second.find(oidIt->second);
    return oit != mit->second.end() ? &oit->second : nullptr;
}

std::vector<entity::WorldObject> WorldSimulation::worldObjectsOfKind(int mapId, std::string_view kind) const {
    std::vector<entity::WorldObject> out;
    auto mit = worldObjects.find(mapId);
    auto kit = worldObjectsByKind.find(mapId);
    if (mit == worldObjects.end() || kit == worldObjectsByKind.end()) return out;
    auto listIt = kit->second.find(std::string(kind));
    if (listIt == kit->second.end()) return out;
    for (const auto& id : listIt->second) {
        if (auto oit = mit->second.find(id); oit != mit->second.end()) out.push_back(oit->second);
    }
    return out;
}

std::vector<entity::WorldObject> WorldSimulation::worldObjectsOn(int mapId) const {
    std::vector<entity::WorldObject> out;
    auto mit = worldObjects.find(mapId);
    if (mit == worldObjects.end()) return out;
    out.reserve(mit->second.size());
    for (const auto& [_, obj] : mit->second) out.push_back(obj);
    return out;
}

bool WorldSimulation::isTileBlockedByObject(int mapId, int tileX, int tileY) const {
    const auto* obj = worldObjectAt(mapId, tileX, tileY);
    if (!obj) return false;
    if (!game.definition().worldObjects.has_value()) return true;
    const auto* k = game.definition().worldObjects->kind(obj->kind);
    return k ? k->blocksMovement : true;
}

std::vector<spatial::TileCoord> WorldSimulation::objectFootprint(const entity::WorldObject& obj) const {
    if (game.definition().worldObjects.has_value()) {
        if (const auto* k = game.definition().worldObjects->kind(obj.kind)) {
            return k->footprintTiles(obj.tileX, obj.tileY);
        }
    }
    return {spatial::TileCoord{obj.tileX, obj.tileY}};
}

void WorldSimulation::storeWorldObject(const entity::WorldObject& obj) {
    if (auto mit = worldObjects.find(obj.mapId); mit != worldObjects.end()) {
        if (auto pit = mit->second.find(obj.id); pit != mit->second.end()) {
            auto& tileIdx = worldObjectTiles[obj.mapId];
            for (const auto& t : objectFootprint(pit->second)) {
                const int64_t k = tileKey(t.x, t.y);
                if (auto ti = tileIdx.find(k); ti != tileIdx.end() && ti->second == obj.id) tileIdx.erase(ti);
            }
        }
    }
    worldObjects[obj.mapId][obj.id] = obj;
    auto& tileIdx = worldObjectTiles[obj.mapId];
    for (const auto& t : objectFootprint(obj)) tileIdx[tileKey(t.x, t.y)] = obj.id;
    worldObjectsByKind[obj.mapId][obj.kind].insert(obj.id);
    dirtyWorldObjectMaps.insert(obj.mapId);
    const bool blocks = !game.definition().worldObjects.has_value() ||
                        !game.definition().worldObjects->kind(obj.kind) ||
                        game.definition().worldObjects->kind(obj.kind)->blocksMovement;
    if (blocks) bumpMapNavVersion(obj.mapId);
}

void WorldSimulation::eraseWorldObject(const entity::WorldObject& obj) {
    if (auto mit = worldObjects.find(obj.mapId); mit != worldObjects.end()) {
        mit->second.erase(obj.id);
    }
    if (auto tit = worldObjectTiles.find(obj.mapId); tit != worldObjectTiles.end()) {
        for (const auto& t : objectFootprint(obj)) {
            const int64_t k = tileKey(t.x, t.y);
            if (auto ti = tit->second.find(k); ti != tit->second.end() && ti->second == obj.id) tit->second.erase(ti);
        }
    }
    if (auto kit = worldObjectsByKind.find(obj.mapId); kit != worldObjectsByKind.end()) {
        if (auto kt = kit->second.find(obj.kind); kt != kit->second.end()) kt->second.erase(obj.id);
    }
    if (auto mit = worldObjects.find(obj.mapId); mit != worldObjects.end() && mit->second.empty()) {
        worldObjects.erase(mit);
        worldObjectTiles.erase(obj.mapId);
        worldObjectsByKind.erase(obj.mapId);
    }
    dirtyWorldObjectMaps.insert(obj.mapId);
    const bool blocks = !game.definition().worldObjects.has_value() ||
                        !game.definition().worldObjects->kind(obj.kind) ||
                        game.definition().worldObjects->kind(obj.kind)->blocksMovement;
    if (blocks) bumpMapNavVersion(obj.mapId);
}

void WorldSimulation::loadWorldObjects(const std::vector<entity::WorldObject>& objects) {
    for (const auto& obj : objects) {
        worldObjects[obj.mapId][obj.id] = obj;
        auto& tileIdx = worldObjectTiles[obj.mapId];
        for (const auto& t : objectFootprint(obj)) tileIdx[tileKey(t.x, t.y)] = obj.id;
        worldObjectsByKind[obj.mapId][obj.kind].insert(obj.id);
        const size_t dash = obj.id.rfind('-');
        if (dash != std::string::npos && dash + 1 < obj.id.size()) {
            char* end = nullptr;
            const int64_t parsed = std::strtoll(obj.id.c_str() + dash + 1, &end, 10);
            if (end && *end == '\0' && parsed >= entitySeq) entitySeq = parsed + 1;
        }
    }
}

void WorldSimulation::loadHomes(const std::vector<entity::OwnedHome>& loaded) {
    for (const auto& home : loaded) homes[home.ownerId] = home;
}

int WorldSimulation::contentMapId(int mapId) const {
    auto it = instances.find(mapId);
    return it != instances.end() ? it->second.templateMapId : mapId;
}

std::map<int, map::MapDefinition> WorldSimulation::contentMaps() const {
    std::map<int, map::MapDefinition> out;
    for (const auto& [id, m] : maps) {
        if (!MapInstances::isInstanceId(id)) out[id] = m;
    }
    return out;
}

std::optional<entity::CharacterState> WorldSimulation::warpedPlayer(
    const entity::CharacterState& player, int targetMapId, int tileX, int tileY,
    spatial::Direction direction, std::vector<WorldSimulationEvent>& out
) {
    auto mit = maps.find(targetMapId);
    if (mit == maps.end()) return std::nullopt;
    const auto* dest = routedMap(player, mit->second, tileX, tileY, out);
    if (!dest) return std::nullopt;
    const bool arriving = player.position.mapId != dest->id;
    int x = tileX;
    int y = tileY;
    if (arriving) {
        if (auto iit = instances.find(dest->id); iit != instances.end() &&
            iit->second.entryX.has_value() && iit->second.entryY.has_value()) {
            x = *iit->second.entryX;
            y = *iit->second.entryY;
        }
    }
    const auto pos = spatial::WorldPosition::fromTile(
        dest->id,
        std::clamp(x, 0, dest->width - 1),
        std::clamp(y, 0, dest->height - 1),
        direction,
        dest->tileSize
    );
    const bool fromInst = MapInstances::isInstanceId(player.position.mapId);
    const bool intoInst = MapInstances::isInstanceId(dest->id);
    auto outPlayer = player;
    outPlayer.position = pos;
    if (!intoInst) outPlayer.instanceReturn = std::nullopt;
    else if (!fromInst) outPlayer.instanceReturn = player.position;
    return outPlayer;
}

spatial::WorldPosition WorldSimulation::outsidePosition(const entity::CharacterState& character) const {
    if (character.instanceReturn.has_value() &&
        maps.contains(character.instanceReturn->mapId) &&
        !MapInstances::isInstanceId(character.instanceReturn->mapId)) {
        return *character.instanceReturn;
    }
    const content::ClassDefinition* cls = nullptr;
    if (auto cit = classes.find(character.classId); cit != classes.end()) cls = &cit->second;
    const map::MapDefinition* startMap = nullptr;
    const int wanted = cls ? cls->startMapId : 1;
    if (auto mit = maps.find(wanted); mit != maps.end()) startMap = &mit->second;
    if (!startMap) {
        for (const auto& [id, m] : maps) {
            if (!MapInstances::isInstanceId(id)) { startMap = &m; break; }
        }
    }
    return spatial::WorldPosition::fromTile(
        startMap ? startMap->id : 1,
        cls ? cls->startX : 12,
        cls ? cls->startY : 9,
        spatial::Direction::DOWN,
        startMap ? startMap->tileSize : spatial::WorldPosition::kDefaultTileSize
    );
}

entity::CharacterState WorldSimulation::positionAfterLogin(const entity::CharacterState& saved) const {
    auto ch = saved;
    if (auto mit = maps.find(ch.position.mapId); mit != maps.end()) {
        if (!mit->second.supportsZLevel(ch.position.tileCoord(), ch.position.zLevel)) {
            ch.position.zLevel = 0;
        }
    }
    if (!MapInstances::isInstanceId(ch.position.mapId)) return ch;
    auto iit = instances.find(ch.position.mapId);
    if (iit != instances.end()) {
        const auto& open = iit->second;
        if (open.ownerKey.starts_with("home:")) {
            const std::string ownerId = open.ownerKey.substr(5);
            const bool allowed = delegates.canEnterHome ?
                delegates.canEnterHome(const_cast<WorldSimulation&>(*this), ch, ownerId) : false;
            if (allowed) return ch;
            ch.position = outsidePosition(ch);
            ch.instanceReturn = std::nullopt;
            return ch;
        }
        const bool guildOwned = open.ownerKey.starts_with("guild:");
        const bool stillWelcome = !guildOwned || (ch.guildId.has_value() && open.ownerKey == MapInstances::guildKey(*ch.guildId));
        if (open.memberIds.contains(ch.id) && stillWelcome) return ch;
    }
    ch.position = outsidePosition(ch);
    ch.instanceReturn = std::nullopt;
    return ch;
}

std::vector<WorldSimulationEvent> WorldSimulation::ejectFromGuildHall(std::string_view characterId) {
    const std::string id(characterId);
    auto pit = players.find(id);
    if (pit == players.end()) return {};
    auto iit = instances.find(pit->second.position.mapId);
    if (iit == instances.end() || !iit->second.ownerKey.starts_with("guild:")) return {};
    if (pit->second.guildId.has_value() && iit->second.ownerKey == MapInstances::guildKey(*pit->second.guildId)) {
        return {};
    }
    const int oldMap = pit->second.position.mapId;
    pit->second.position = outsidePosition(pit->second);
    pit->second.instanceReturn = std::nullopt;
    const auto updated = pit->second;
    return {
        ev::PlayerMoved{updated, oldMap, updated.position.mapId},
        ev::CharacterUpdated{updated},
        warningNotice(updated, "You are no longer a member of that guild, so you were shown out of its hall.")
    };
}

void WorldSimulation::tickInstances(std::vector<WorldSimulationEvent>& out) {
    if (instances.empty()) return;
    if (game.definition().ghost.has_value() && game.definition().ghost->enabled && game.definition().ghost->wipeEndsRun) {
        const auto& lifeId = game.lifeVitalId();
        std::vector<MapInstance> copy;
        for (const auto& [_, inst] : instances) copy.push_back(inst);
        for (const auto& inst : copy) {
            auto tmit = maps.find(inst.templateMapId);
            if (tmit == maps.end() || !tmit->second.generator.has_value()) continue;
            std::vector<std::string> here;
            bool anyAlive = false;
            for (const auto& [pid, p] : players) {
                if (p.position.mapId != inst.mapId) continue;
                here.push_back(pid);
                if (p.isAlive(lifeId) && !p.isGhost) anyAlive = true;
            }
            if (here.empty() || anyAlive) continue;
            for (const auto& fid : here) {
                auto pit = players.find(fid);
                if (pit == players.end() || !pit->second.isGhost) continue;
                if (delegates.releaseGhost) {
                    auto rel = delegates.releaseGhost(*this, fid);
                    out.insert(out.end(), rel.begin(), rel.end());
                }
                if (auto after = players.find(fid); after != players.end()) {
                    out.push_back(tellPlayer(after->second, "Your party was wiped out. The run is over.", "WARN"));
                }
            }
        }
    }
    std::set<int> occupied;
    for (const auto& [_, p] : players) occupied.insert(p.position.mapId);
    std::vector<MapInstance> snapshot;
    for (const auto& [_, inst] : instances) snapshot.push_back(inst);
    for (const auto& inst : snapshot) {
        if (occupied.contains(inst.mapId)) {
            if (inst.emptySinceTick.has_value()) instances[inst.mapId].emptySinceTick = std::nullopt;
        } else if (!inst.emptySinceTick.has_value()) {
            instances[inst.mapId].emptySinceTick = currentTick;
        } else if (currentTick - *inst.emptySinceTick >= instanceSettings.emptyTicks) {
            closeInstance(inst.mapId);
            out.push_back(ev::InstanceClosed{inst.mapId, inst.templateMapId});
        }
    }
}

void WorldSimulation::closeInstance(int mapId) {
    instances.erase(mapId);
    maps.erase(mapId);
    mapNpcs.erase(mapId);
    mapGroundItems.erase(mapId);
    mapProjectiles.erase(mapId);
    mapResources.erase(mapId);
    worldObjects.erase(mapId);
    worldObjectTiles.erase(mapId);
    worldObjectsByKind.erase(mapId);
    dirtyWorldObjectMaps.erase(mapId);
    unlockedDoors.erase(mapId);
    for (auto it = returnPortals.begin(); it != returnPortals.end();) {
        if (it->second.targetMapId == mapId) it = returnPortals.erase(it);
        else ++it;
    }
}

bool WorldSimulation::isStandable(int mapId, int x, int y) const {
    auto mit = maps.find(mapId);
    if (mit == maps.end() || !mit->second.isInBounds(x, y)) return false;
    const auto* cell = mit->second.getCell(x, y);
    if (cell && cell->isBlocked()) return false;
    return !isTileBlockedByObject(mapId, x, y);
}

std::vector<WorldSimulationEvent> WorldSimulation::settlePlayersOn(int mapId, int maxRadius) {
    auto mit = maps.find(mapId);
    if (mit == maps.end()) return {};
    std::vector<WorldSimulationEvent> out;
    for (auto& [id, player] : players) {
        if (player.position.mapId != mapId) continue;
        if (isStandable(mapId, player.position.tileX, player.position.tileY)) continue;
        std::optional<spatial::TileCoord> spot;
        for (int r = 1; r <= maxRadius && !spot.has_value(); ++r) {
            int bestDist = 0;
            for (int dy = -r; dy <= r; ++dy) {
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    const int cx = player.position.tileX + dx;
                    const int cy = player.position.tileY + dy;
                    if (!isStandable(mapId, cx, cy)) continue;
                    const int d2 = dx * dx + dy * dy;
                    if (!spot.has_value() || d2 < bestDist ||
                        (d2 == bestDist && (cy < spot->y || (cy == spot->y && cx < spot->x)))) {
                        spot = spatial::TileCoord{cx, cy};
                        bestDist = d2;
                    }
                }
            }
        }
        if (spot.has_value()) {
            player.position = spatial::WorldPosition::fromTile(mapId, spot->x, spot->y, player.position.direction, mit->second.tileSize);
        } else {
            player.position = outsidePosition(player);
        }
        out.push_back(ev::PlayerMoved{player, mapId, player.position.mapId});
        out.push_back(ev::CharacterUpdated{player});
        out.push_back(tellPlayer(player, "The ground under you changed; you were moved to the nearest open spot.", "INFO"));
    }
    return out;
}

bool WorldSimulation::unloadContentMap(int mapId, std::vector<WorldSimulationEvent>& out) {
    if (MapInstances::isInstanceId(mapId) || !maps.contains(mapId) || mapId == 1) return false;
    for (const auto& [_, cls] : classes) {
        if (cls.startMapId == mapId) return false;
    }
    for (auto& [_, player] : players) {
        if (player.position.mapId != mapId) continue;
        player.position = outsidePosition(player);
        player.instanceReturn = std::nullopt;
        out.push_back(ev::PlayerMoved{player, mapId, player.position.mapId});
        out.push_back(ev::CharacterUpdated{player});
        out.push_back(tellPlayer(player, "That place no longer exists. You were sent back to the start.", "WARNING"));
    }
    const auto objs = worldObjectsOn(mapId);
    for (const auto& obj : objs) {
        eraseWorldObject(obj);
        notifyWorldObject(obj, WorldObjectChange::REMOVED, "map removed", out);
    }
    maps.erase(mapId);
    mapNpcs.erase(mapId);
    mapGroundItems.erase(mapId);
    mapProjectiles.erase(mapId);
    mapResources.erase(mapId);
    unlockedDoors.erase(mapId);
    for (auto it = returnPortals.begin(); it != returnPortals.end();) {
        if (it->second.targetMapId == mapId) it = returnPortals.erase(it);
        else ++it;
    }
    return true;
}

} // namespace morgana::domain::sim
