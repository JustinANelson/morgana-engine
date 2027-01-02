#include "morgana/domain/sim/WorldSimulation.hpp"

#include "morgana/domain/game/GameProgressionRules.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace morgana::domain::sim {

namespace {

constexpr float kSubTileBoxLeft = 0.32f;
constexpr float kSubTileBoxRight = 0.68f;
constexpr float kSubTileBoxTop = 0.42f;
constexpr float kSubTileBoxBottom = 0.78f;

std::set<spatial::TileCoord> unlockedKeys(const std::map<int, std::map<spatial::TileCoord, int64_t>>& m, int mapId) {
    std::set<spatial::TileCoord> out;
    if (auto it = m.find(mapId); it != m.end()) {
        for (const auto& [k, _] : it->second) out.insert(k);
    }
    return out;
}

std::set<spatial::TileCoord> depletedKeys(const std::map<int, std::map<spatial::TileCoord, entity::MapResourceState>>& m, int mapId) {
    std::set<spatial::TileCoord> out;
    if (auto it = m.find(mapId); it != m.end()) {
        for (const auto& [k, v] : it->second) {
            if (v.depleted) out.insert(k);
        }
    }
    return out;
}

} // namespace

std::optional<spatial::Direction> stepDirection(float dx, float dy) noexcept {
    const float len = std::hypot(dx, dy);
    if (len < 1e-4f) return std::nullopt;
    auto axis = [len](float v) noexcept -> int {
        if (v / len > 0.25f) return 1;
        if (v / len < -0.25f) return -1;
        return 0;
    };
    return spatial::directionFromDelta(axis(dx), axis(dy));
}

bool WorldSimulation::moveAllowedNow(std::string_view characterId, spatial::MovementMode mode) const {
    auto pit = players.find(std::string(characterId));
    if (pit == players.end()) return false;
    const auto effective = modules.isEnabled(OptionalModule::SUB_TILE_MOVEMENT) ? mode : spatial::MovementMode::GRID_LOCKED;
    return !MovementRules::isTooSoon(pit->second.lastMoveTick, currentTick, effective, game.definition().tickRateHz());
}

std::vector<WorldSimulationEvent> WorldSimulation::movePlayer(
    std::string_view characterId, spatial::Direction direction,
    spatial::MovementMode mode, float deltaPixelsX, float deltaPixelsY
) {
    const auto effective = modules.isEnabled(OptionalModule::SUB_TILE_MOVEMENT) ? mode : spatial::MovementMode::GRID_LOCKED;
    return movePlayerImpl(characterId, direction, effective, deltaPixelsX, deltaPixelsY);
}

std::vector<WorldSimulationEvent> WorldSimulation::movePlayerImpl(
    std::string_view characterId, spatial::Direction direction,
    spatial::MovementMode mode, float deltaPixelsX, float deltaPixelsY
) {
    const std::string id(characterId);
    auto pit = players.find(id);
    if (pit == players.end()) return {};
    auto player = pit->second;
    const auto& lifeId = game.lifeVitalId();
    if (!player.isAlive(lifeId) && !player.isGhost) return {};
    for (const auto& st : player.statusEffects) {
        if (st.preventsMovement()) return {};
    }
    if (actionBlocked(id, PlayerActivity::MOVE)) return {};

    std::vector<WorldSimulationEvent> out;
    if (player.isCasting()) {
        const int interruptedSpellId = player.castingSpellId.value_or(0);
        player.castingSpellId = std::nullopt;
        player.castFinishTick = 0;
        player.castTotalTicks = 0;
        player.castTargetEntityId = std::nullopt;
        player.castTargetTileX = 0;
        player.castTargetTileY = 0;
        players[id] = player;
        out.push_back(ev::SpellCastInterrupted{id, interruptedSpellId, player.position.mapId, "moved"});
        out.push_back(ev::CharacterUpdated{player});
    }

    auto mit = maps.find(player.position.mapId);
    if (mit == maps.end()) return out;
    const auto currentMap = mit->second;

    if (delegates.isSideViewPhysics && delegates.isSideViewPhysics(*this)) {
        const float ix = deltaPixelsX != 0.0f ? std::clamp(deltaPixelsX, -1.0f, 1.0f) : static_cast<float>(spatial::directionDx(direction));
        const float iy = deltaPixelsY != 0.0f ? std::clamp(deltaPixelsY, -1.0f, 1.0f) : static_cast<float>(spatial::directionDy(direction));
        if (delegates.setKinematicInput) delegates.setKinematicInput(*this, id, ix, iy);
        spatial::Direction facing = player.position.direction;
        if (ix < -0.1f) facing = spatial::Direction::LEFT;
        else if (ix > 0.1f) facing = spatial::Direction::RIGHT;
        auto updated = player;
        updated.position.direction = facing;
        updated.lastMoveTick = currentTick;
        players[id] = updated;
        if (facing != player.position.direction) out.push_back(ev::CharacterUpdated{updated});
        return out;
    }

    const int tickRate = game.definition().tickRateHz();
    if (MovementRules::isTooSoon(player.lastMoveTick, currentTick, mode, tickRate)) {
        if (!out.empty()) return out;
        return {ev::CharacterUpdated{player}};
    }

    std::optional<std::string> sprintDrainVitalId;
    spatial::TileCoord targetCoord;
    spatial::WorldPosition newPosCandidate = player.position;
    float clampedDxVal = 0.0f;
    float clampedDyVal = 0.0f;

    if (mode == spatial::MovementMode::SUB_TILE && (deltaPixelsX != 0.0f || deltaPixelsY != 0.0f)) {
        const auto& def = game.definition();
        const bool hasSprint = def.sprint.has_value() && def.sprint->enabled;
        bool hasStamina = true;
        if (hasSprint) {
            auto vit = player.vitals.find(def.sprint->staminaVitalId);
            hasStamina = vit != player.vitals.end() && vit->second.cur > 0;
        }
        const int eqMovePct = game::EquipmentPassiveBonuses::resolve(player, def, items).moveSpeedPercent;
        const int basePct = game::ClassPassive::scale(
            player.equipment.mountSpeedPercent(items),
            def.passiveOf(player.classId).moveSpeedPercent + eqMovePct
        );
        const auto lim = MovementRules::limitStep(
            deltaPixelsX, deltaPixelsY,
            hasSprint ? std::optional<int>(def.sprint->speedPercent) : std::nullopt,
            hasStamina, basePct, tickRate
        );
        clampedDxVal = lim.dx;
        clampedDyVal = lim.dy;
        if (lim.sprinting && hasSprint && def.sprint->stepsPerStamina > 0 &&
            (currentTick % def.sprint->stepsPerStamina == 0)) {
            sprintDrainVitalId = def.sprint->staminaVitalId;
        }
        const float nextPx = player.position.pixelX + clampedDxVal;
        const float nextPy = player.position.pixelY + clampedDyVal;
        const float ts = static_cast<float>(currentMap.tileSize);
        const int nextTileX = static_cast<int>(std::floor((nextPx + ts * 0.5f) / ts));
        const int nextTileY = static_cast<int>(std::floor((nextPy + ts * 0.5f) / ts));
        targetCoord = {nextTileX, nextTileY};
        newPosCandidate.tileX = nextTileX;
        newPosCandidate.tileY = nextTileY;
        newPosCandidate.pixelX = nextPx;
        newPosCandidate.pixelY = nextPy;
        newPosCandidate.direction = direction;
    } else {
        targetCoord = player.position.tileCoord().step(direction);
        newPosCandidate = player.position.withTile(targetCoord.x, targetCoord.y, currentMap.tileSize, direction);
    }

    // 1a. Seamless world crossing
    if (!currentMap.isInBounds(targetCoord) && layout.isPlaced(currentMap.id)) {
        const auto crossing = layout.crossing(currentMap, targetCoord.x, targetCoord.y);
        if (!crossing.has_value()) return {};
        const auto& dest = *crossing->map;
        const spatial::TileCoord destCoord{crossing->tileX, crossing->tileY};
        if (const auto* c = dest.getCell(destCoord); c && c->isBlocked()) return {};
        if (auto nit = mapNpcs.find(dest.id); nit != mapNpcs.end()) {
            for (const auto& n : nit->second) {
                if (n.isAlive() && !n.ownerId.has_value() && n.tileX == destCoord.x && n.tileY == destCoord.y) return {};
            }
        }
        spatial::WorldPosition pos = (mode == spatial::MovementMode::SUB_TILE)
            ? spatial::WorldPosition{
                dest.id, destCoord.x, destCoord.y,
                newPosCandidate.pixelX + static_cast<float>(crossing->shiftTilesX * dest.tileSize),
                newPosCandidate.pixelY + static_cast<float>(crossing->shiftTilesY * dest.tileSize),
                direction, newPosCandidate.zLevel, newPosCandidate.altitudePx
            }
            : spatial::WorldPosition::fromTile(dest.id, destCoord.x, destCoord.y, direction, dest.tileSize);
        if (!dest.supportsZLevel(destCoord, pos.zLevel)) pos.zLevel = 0;
        auto moved = player;
        moved.position = pos;
        moved.movementMode = mode;
        moved.lastMoveTick = currentTick;
        players[id] = moved;
        out.push_back(ev::PlayerMoved{moved, currentMap.id, dest.id});
        out.push_back(ev::CharacterUpdated{moved});
        if (delegates.checkQuestVisitMap) delegates.checkQuestVisitMap(*this, moved, dest.id, out);
        if (delegates.fireMapEntryEvents) delegates.fireMapEntryEvents(*this, id, out);
        return out;
    }

    // 1. N/S/E/W neighbor crossing
    if (!currentMap.isInBounds(targetCoord)) {
        spatial::Direction borderDir = spatial::directionPrimaryCardinal(direction);
        if (targetCoord.y < 0) borderDir = spatial::Direction::UP;
        else if (targetCoord.y >= currentMap.height) borderDir = spatial::Direction::DOWN;
        else if (targetCoord.x < 0) borderDir = spatial::Direction::LEFT;
        else if (targetCoord.x >= currentMap.width) borderDir = spatial::Direction::RIGHT;
        const int neighborId = currentMap.neighbors.neighborFor(borderDir);
        auto nit = maps.find(neighborId);
        if (nit != maps.end()) {
            const auto& nb = nit->second;
            int dx = std::clamp(targetCoord.x, 0, nb.width - 1);
            int dy = std::clamp(targetCoord.y, 0, nb.height - 1);
            if (borderDir == spatial::Direction::LEFT) dx = nb.width - 1;
            else if (borderDir == spatial::Direction::RIGHT) dx = 0;
            if (borderDir == spatial::Direction::UP) dy = nb.height - 1;
            else if (borderDir == spatial::Direction::DOWN) dy = 0;
            if (const auto* c = nb.getCell(dx, dy); !c || !c->isBlocked()) {
                auto moved = player;
                moved.position = spatial::WorldPosition::fromTile(nb.id, dx, dy, direction, nb.tileSize);
                moved.movementMode = mode;
                moved.lastMoveTick = currentTick;
                players[id] = moved;
                out.push_back(ev::PlayerMoved{moved, currentMap.id, nb.id});
                out.push_back(ev::CharacterUpdated{moved});
                if (delegates.checkQuestVisitMap) delegates.checkQuestVisitMap(*this, moved, nb.id, out);
                if (delegates.fireMapEntryEvents) delegates.fireMapEntryEvents(*this, id, out);
                return out;
            }
        }
        return {};
    }

    // 2. Traversal checks
    const bool zLevelsOn = modules.isEnabled(OptionalModule::Z_LEVELS);
    const auto unlocked = unlockedKeys(unlockedDoors, currentMap.id);
    const auto depleted = depletedKeys(mapResources, currentMap.id);
    spatial::Direction moveStepDir = direction;
    if (mode == spatial::MovementMode::SUB_TILE) {
        if (auto sd = stepDirection(clampedDxVal, clampedDyVal); sd.has_value()) moveStepDir = *sd;
    }
    const bool flyingFree = characterIsFlying(player) && mayFlyOver(currentMap);
    const spatial::TileCoord from = player.position.tileCoord();

    if (mode == spatial::MovementMode::SUB_TILE && !flyingFree) {
        const float ts = static_cast<float>(currentMap.tileSize);
        const int zLv = player.position.zLevel;
        auto cellBlocked = [&](int cx, int cy) {
            const spatial::TileCoord to{cx, cy};
            if (to == from) return false;
            return !currentMap.canTraverse(from, to, direction, false, unlocked, depleted, zLv, zLevelsOn);
        };
        const float curPx = player.position.pixelX;
        const float curPy = player.position.pixelY;
        const int curLx = static_cast<int>(std::floor((curPx + ts * kSubTileBoxLeft) / ts));
        const int curRx = static_cast<int>(std::floor((curPx + ts * kSubTileBoxRight) / ts));
        const int curTy = static_cast<int>(std::floor((curPy + ts * kSubTileBoxTop) / ts));
        const int curBy = static_cast<int>(std::floor((curPy + ts * kSubTileBoxBottom) / ts));
        const float curCx = curPx + ts * 0.5f;
        const float curCy = curPy + ts * 0.5f;
        auto boxBlocked = [&](float candPx, float candPy) {
            const int lx = static_cast<int>(std::floor((candPx + ts * kSubTileBoxLeft) / ts));
            const int rx = static_cast<int>(std::floor((candPx + ts * kSubTileBoxRight) / ts));
            const int ty = static_cast<int>(std::floor((candPy + ts * kSubTileBoxTop) / ts));
            const int by = static_cast<int>(std::floor((candPy + ts * kSubTileBoxBottom) / ts));
            const float candCx = candPx + ts * 0.5f;
            const float candCy = candPy + ts * 0.5f;
            auto cornerBlocked = [&](int cx, int cy) {
                if (!cellBlocked(cx, cy)) return false;
                if (cx >= curLx && cx <= curRx && cy >= curTy && cy <= curBy) {
                    const float ccx = (static_cast<float>(cx) + 0.5f) * ts;
                    const float ccy = (static_cast<float>(cy) + 0.5f) * ts;
                    if (std::hypot(candCx - ccx, candCy - ccy) > std::hypot(curCx - ccx, curCy - ccy) + 0.01f) {
                        return false;
                    }
                }
                return true;
            };
            return cornerBlocked(lx, ty) || cornerBlocked(rx, ty) ||
                   cornerBlocked(lx, by) || cornerBlocked(rx, by);
        };
        if (boxBlocked(newPosCandidate.pixelX, newPosCandidate.pixelY)) {
            if (deltaPixelsX != 0.0f && deltaPixelsY != 0.0f) {
                const auto horiz = movePlayerImpl(id, deltaPixelsX < 0.0f ? spatial::Direction::LEFT : spatial::Direction::RIGHT, mode, deltaPixelsX, 0.0f);
                if (players[id].lastMoveTick == currentTick) { out.insert(out.end(), horiz.begin(), horiz.end()); return out; }
                const auto vert = movePlayerImpl(id, deltaPixelsY < 0.0f ? spatial::Direction::UP : spatial::Direction::DOWN, mode, 0.0f, deltaPixelsY);
                out.insert(out.end(), vert.begin(), vert.end());
                return out;
            }
            auto turned = player;
            turned.position.direction = direction;
            players[id] = turned;
            out.push_back(ev::CharacterUpdated{turned});
            return out;
        }
    }

    if (targetCoord != from) {
        bool npcAtTarget = isTileBlockedByObject(currentMap.id, targetCoord.x, targetCoord.y);
        if (!npcAtTarget) {
            if (auto nit = mapNpcs.find(currentMap.id); nit != mapNpcs.end()) {
                for (const auto& n : nit->second) {
                    if (n.isAlive() && !n.ownerId.has_value() && npcOccupiesTile(n, targetCoord.x, targetCoord.y) &&
                        (!zLevelsOn || player.position.zLevel == 0)) {
                        npcAtTarget = true;
                        break;
                    }
                }
            }
        }
        const bool isDiag = targetCoord.x != from.x && targetCoord.y != from.y;
        bool traversable = flyingFree ? currentMap.isInBounds(targetCoord)
            : currentMap.canTraverse(from, targetCoord, moveStepDir, false, unlocked, depleted, player.position.zLevel, zLevelsOn);
        if (!flyingFree && traversable && isDiag) {
            const auto hd = targetCoord.x > from.x ? spatial::Direction::RIGHT : spatial::Direction::LEFT;
            const auto vd = targetCoord.y > from.y ? spatial::Direction::DOWN : spatial::Direction::UP;
            traversable = currentMap.canTraverse(from, {targetCoord.x, from.y}, hd, false, unlocked, depleted, player.position.zLevel, zLevelsOn) &&
                          currentMap.canTraverse(from, {from.x, targetCoord.y}, vd, false, unlocked, depleted, player.position.zLevel, zLevelsOn);
        }
        if ((!traversable || npcAtTarget) && mode == spatial::MovementMode::SUB_TILE &&
            deltaPixelsX != 0.0f && deltaPixelsY != 0.0f) {
            const auto horiz = movePlayerImpl(id, deltaPixelsX < 0.0f ? spatial::Direction::LEFT : spatial::Direction::RIGHT, mode, deltaPixelsX, 0.0f);
            if (players[id].lastMoveTick == currentTick) { out.insert(out.end(), horiz.begin(), horiz.end()); return out; }
            const auto vert = movePlayerImpl(id, deltaPixelsY < 0.0f ? spatial::Direction::UP : spatial::Direction::DOWN, mode, 0.0f, deltaPixelsY);
            out.insert(out.end(), vert.begin(), vert.end());
            return out;
        }
        if (!traversable || npcAtTarget) {
            auto turned = player;
            turned.position.direction = direction;
            players[id] = turned;
            out.push_back(ev::CharacterUpdated{turned});
            return out;
        }
    }

    auto updated = player;
    updated.position = newPosCandidate;
    updated.movementMode = mode;
    updated.lastMoveTick = currentTick;
    if (sprintDrainVitalId.has_value()) {
        if (auto vit = updated.vitals.find(*sprintDrainVitalId); vit != updated.vitals.end() && vit->second.cur > 0) {
            vit->second.cur -= 1;
        }
    }

    const int oldMapId = currentMap.id;
    if (const auto* destCell = currentMap.getCell(targetCoord)) {
        const auto allAttrs = destCell->attributes();
        std::vector<map::TileAttribute> attrsToRun;
        if (const auto* warp = destCell->find<map::tile_attr::Warp>()) {
            attrsToRun.push_back(*warp);
        } else {
            std::set<size_t> seenKinds;
            for (const auto& a : allAttrs) {
                if (seenKinds.insert(a.data.index()).second) attrsToRun.push_back(a);
            }
        }
        for (const auto& attr : attrsToRun) {
            if (const auto* w = attr.as<map::tile_attr::Warp>()) {
                const auto warped = warpedPlayer(updated, w->targetMapId, w->targetX, w->targetY, w->targetDirection.value_or(direction), out);
                if (warped.has_value()) {
                    updated = *warped;
                    const int destMapId = updated.position.mapId;
                    players[id] = updated;
                    if (updated.position.mapId == currentMap.id &&
                        (updated.position.tileX != player.position.tileX || updated.position.tileY != player.position.tileY)) {
                        if (delegates.fireRegionEvents) {
                            delegates.fireRegionEvents(*this, id, currentMap.id, player.position.tileX, player.position.tileY, updated.position.tileX, updated.position.tileY, out);
                        }
                    }
                    out.push_back(ev::PlayerMoved{updated, oldMapId, destMapId});
                    out.push_back(ev::CharacterUpdated{updated});
                    if (delegates.checkQuestVisitMap) delegates.checkQuestVisitMap(*this, updated, destMapId, out);
                    if (delegates.fireMapEntryEvents) delegates.fireMapEntryEvents(*this, id, out);
                    return out;
                }
            } else if (const auto* sl = attr.as<map::tile_attr::Slide>()) {
                const auto sc = targetCoord.step(sl->direction);
                if (currentMap.isInBounds(sc)) {
                    if (const auto* scell = currentMap.getCell(sc); !scell || !scell->isBlocked()) {
                        updated.position = spatial::WorldPosition::fromTile(currentMap.id, sc.x, sc.y, sl->direction, currentMap.tileSize, updated.position.zLevel);
                    }
                }
            } else if (const auto* zg = attr.as<map::tile_attr::ZGateway>()) {
                if (zLevelsOn && (!zg->direction.has_value() || *zg->direction == direction)) {
                    updated.position.zLevel = std::clamp(zg->targetZ, 0, 3);
                }
            } else if (const auto* sh = attr.as<map::tile_attr::ShopTile>()) {
                shopSessions[id] = ShopSession{sh->shopId, updated.position.mapId, updated.position.tileX, updated.position.tileY};
                out.push_back(ev::OpenUiRequested{id, "SHOP", sh->shopId, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
            } else if (attr.is<map::tile_attr::BankTile>()) {
                out.push_back(ev::OpenUiRequested{id, "BANK", 0, content::CraftingStationType::ANYWHERE, 0, "", "", {}});
            }
        }
    }

    if (updated.position.zLevel > 0 && !currentMap.supportsZLevel(updated.position.tileCoord(), updated.position.zLevel)) {
        updated.position.zLevel = 0;
    }
    players[id] = updated;
    if (updated.position.mapId == currentMap.id &&
        (updated.position.tileX != player.position.tileX || updated.position.tileY != player.position.tileY)) {
        if (delegates.fireRegionEvents) {
            delegates.fireRegionEvents(*this, id, currentMap.id, player.position.tileX, player.position.tileY, updated.position.tileX, updated.position.tileY, out);
        }
    }
    out.push_back(ev::PlayerMoved{updated, oldMapId, updated.position.mapId});
    out.push_back(ev::CharacterUpdated{updated});

    const int cmid = contentMapId(updated.position.mapId);
    for (const auto& [_, evDef] : events) {
        if (evDef.mapId == cmid && evDef.tileX == updated.position.tileX && evDef.tileY == updated.position.tileY) {
            if (delegates.runTouchEvent) delegates.runTouchEvent(*this, updated, evDef, out);
            break;
        }
    }
    if (auto after = players.find(id); after != players.end() &&
        after->second.position.mapId == oldMapId &&
        !(after->second.position.tileCoord() == player.position.tileCoord())) {
        for (auto* obs : tileEntryObservers) {
            if (isOn(obs)) obs->onEnterTile(*this, after->second, out);
        }
    }
    return out;
}

} // namespace morgana::domain::sim
