#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr std::string_view kCompanionPrefix = "companion-";

std::string companionInstanceId(std::string_view ownerId, int npcId) {
    return std::string(kCompanionPrefix) + std::string(ownerId) + "-" + std::to_string(npcId);
}

int companionDamage(const content::NpcDefinition& def, int ownerLevel) {
    if (!def.companion.has_value()) return 0;
    const auto& traits = *def.companion;
    const int64_t dmg = static_cast<int64_t>(def.attackDamage) * (100 + std::max(0, ownerLevel - 1) * traits.damagePerOwnerLevelPercent) / 100;
    return std::max(1, static_cast<int>(dmg));
}

std::map<std::string, stats::VitalState> goneLife(const sim::WorldSimulation& sim, const entity::MapNpcInstance& n) {
    auto v = n.vitals;
    const auto& lifeId = sim.game.lifeVitalId();
    auto it = v.find(lifeId);
    v[lifeId] = stats::VitalState{0, it != v.end() ? it->second.max : 1};
    return v;
}

int cheb(int ax, int ay, int bx, int by) noexcept {
    return std::max(std::abs(ax - bx), std::abs(ay - by));
}

entity::MapNpcInstance stepFollower(
    sim::WorldSimulation& sim, const entity::CharacterState& owner,
    entity::MapNpcInstance me, std::pair<int, int> target,
    const map::MapDefinition& map, std::vector<entity::MapNpcInstance>& list,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto unlockedIt = sim.unlockedDoors.find(map.id);
    std::set<spatial::TileCoord> unlocked;
    if (unlockedIt != sim.unlockedDoors.end()) {
        for (const auto& [c, _] : unlockedIt->second) unlocked.insert(c);
    }
    std::set<spatial::TileCoord> depleted;
    auto depIt = sim.mapResources.find(map.id);
    if (depIt != sim.mapResources.end()) {
        for (const auto& [c, st] : depIt->second) {
            if (st.depleted) depleted.insert(c);
        }
    }
    auto canTraverseTile = [&](const spatial::TileCoord& from, const spatial::TileCoord& to, spatial::Direction dir) {
        if (!map.isInBounds(to) || !map.isInBounds(from)) return sim::canNpcStepTo(sim, map, from, to, dir);
        return map.canTraverse(from, to, dir, true, unlocked, depleted) && !sim.isTileBlockedByObject(map.id, to.x, to.y);
    };
    auto isHostileAt = [&](int x, int y) {
        for (const auto& o : list) {
            if (o.instanceId != me.instanceId && o.isAlive() && !o.ownerId.has_value() && o.tileX == x && o.tileY == y) return true;
        }
        return false;
    };
    auto path = script::ScriptTileQueries::findPath(map, me.tileX, me.tileY, target.first, target.second, 2048,
        [&](const spatial::TileCoord& from, const spatial::TileCoord& to, spatial::Direction dir) {
            if (to.x == target.first && to.y == target.second) return canTraverseTile(from, to, dir);
            return sim::canNpcStepTo(sim, map, from, to, dir);
        });
    if (!path.has_value()) {
        path = script::ScriptTileQueries::findPath(map, me.tileX, me.tileY, target.first, target.second, 2048,
            [&](const spatial::TileCoord& from, const spatial::TileCoord& to, spatial::Direction dir) {
                return canTraverseTile(from, to, dir) && ((to.x == target.first && to.y == target.second) || !isHostileAt(to.x, to.y));
            });
    }
    if (path.has_value() && !path->empty()) {
        const auto next = (*path)[0];
        const bool isGoalOwner = (next.x == owner.position.tileX && next.y == owner.position.tileY && path->size() == 1);
        if (!isGoalOwner && !isHostileAt(next.x, next.y)) {
            const auto d = spatial::directionFromDelta(std::clamp(next.x - me.tileX, -1, 1), std::clamp(next.y - me.tileY, -1, 1));
            me.tileX = next.x;
            me.tileY = next.y;
            if (d.has_value()) me.direction = *d;
            me.lastMoveTick = sim.currentTick;
            for (auto& n : list) {
                if (n.instanceId == me.instanceId) { n = me; break; }
            }
            out.push_back(sim::ev::NpcUpdated{me});
            return me;
        }
    }

    const int dx = std::clamp(target.first - me.tileX, -1, 1);
    const int dy = std::clamp(target.second - me.tileY, -1, 1);
    const bool horizFirst = std::abs(target.first - me.tileX) >= std::abs(target.second - me.tileY);
    std::vector<spatial::Direction> order;
    auto pushDir = [&](std::optional<spatial::Direction> d) {
        if (d.has_value() && std::find(order.begin(), order.end(), *d) == order.end()) order.push_back(*d);
    };
    pushDir(horizFirst ? spatial::directionFromDelta(dx, 0) : spatial::directionFromDelta(0, dy));
    pushDir(horizFirst ? spatial::directionFromDelta(0, dy) : spatial::directionFromDelta(dx, 0));
    pushDir(horizFirst ? spatial::Direction::UP : spatial::Direction::LEFT);
    pushDir(horizFirst ? spatial::Direction::DOWN : spatial::Direction::RIGHT);

    const int hereDist = std::abs(me.tileX - target.first) + std::abs(me.tileY - target.second);
    const spatial::TileCoord here{me.tileX, me.tileY};
    for (int pass = 0; pass < 2; ++pass) {
        const bool closer = (pass == 0);
        for (const auto dir : order) {
            const spatial::TileCoord next{me.tileX + spatial::directionDx(dir), me.tileY + spatial::directionDy(dir)};
            if (closer && std::abs(next.x - target.first) + std::abs(next.y - target.second) > hereDist) continue;
            if (next.x == owner.position.tileX && next.y == owner.position.tileY) continue;
            bool occ = false;
            for (const auto& o : list) {
                if (o.instanceId != me.instanceId && o.isAlive() && o.tileX == next.x && o.tileY == next.y) { occ = true; break; }
            }
            if (occ) continue;
            if (sim::canNpcStepTo(sim, map, here, next, dir)) {
                me.tileX = next.x;
                me.tileY = next.y;
                me.direction = dir;
                me.lastMoveTick = sim.currentTick;
                for (auto& n : list) {
                    if (n.instanceId == me.instanceId) { n = me; break; }
                }
                out.push_back(sim::ev::NpcUpdated{me});
                return me;
            }
        }
    }
    return me;
}

void placeCompanion(
    sim::WorldSimulation& sim, const entity::CharacterState& owner,
    const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    auto& list = sim.mapNpcs[map.id];
    const int ox = owner.position.tileX;
    const int oy = owner.position.tileY;
    const auto card = spatial::directionPrimaryCardinal(owner.position.direction);
    const int fx = spatial::directionDx(card);
    const int fy = spatial::directionDy(card);
    const int bx = -fx, by = -fy;
    const std::vector<std::pair<int, int>> ring = {
        {bx, by}, {fx == 0 ? -1 : bx, fy == 0 ? -1 : by}, {fx == 0 ? 1 : bx, fy == 0 ? 1 : by},
        {fx == 0 ? -1 : 0, fy == 0 ? -1 : 0}, {fx == 0 ? 1 : 0, fy == 0 ? 1 : 0},
        {bx * 2, by * 2}, {fx == 0 ? -1 : fx, fy == 0 ? -1 : fy}, {fx == 0 ? 1 : fx, fy == 0 ? 1 : fy},
        {fx, fy}, {-2, 0}, {2, 0}, {0, 2}, {0, -2}
    };
    std::pair<int, int> spot{ox, oy};
    for (const auto& [dx, dy] : ring) {
        const int x = ox + dx, y = oy + dy;
        const auto* cell = map.getCell(x, y);
        bool occ = false;
        for (const auto& n : list) {
            if (n.isAlive() && n.tileX == x && n.tileY == y) { occ = true; break; }
        }
        if (map.isInBounds(x, y) && (!cell || !cell->isBlocked()) && !occ) { spot = {x, y}; break; }
    }
    const std::string lvKey = "comp_lv_" + std::to_string(def.id - 10);
    const std::string hpKey = "comp_hp_" + std::to_string(def.id - 10);
    auto lvit = owner.variables.find(lvKey);
    auto hpit = owner.variables.find(hpKey);
    const int compLevel = std::clamp(lvit != owner.variables.end() ? lvit->second : owner.level, 1, 99);
    const int bonusHp = std::max(0, hpit != owner.variables.end() ? hpit->second : 0);
    auto vitals = sim.spawnVitalsForNpc(&def, std::nullopt);
    if (compLevel > 1 || bonusHp > 0) {
        const auto& lifeId = sim.game.lifeVitalId();
        auto vit = vitals.find(lifeId);
        if (vit != vitals.end()) {
            const int scaledMax = vit->second.max + (compLevel - 1) * 28 + bonusHp;
            vitals[lifeId] = stats::VitalState{scaledMax, scaledMax};
        }
    }
    entity::MapNpcInstance c;
    c.instanceId = companionInstanceId(owner.id, def.id);
    c.spawnSlotIndex = -1;
    c.npcId = def.id;
    c.mapId = map.id;
    c.tileX = spot.first;
    c.tileY = spot.second;
    c.homeX = spot.first;
    c.homeY = spot.second;
    c.vitals = std::move(vitals);
    c.ownerId = owner.id;
    c.direction = owner.position.direction;
    list.push_back(c);
    out.push_back(sim::ev::NpcUpdated{c});
}

void stepCompanion(
    sim::WorldSimulation& sim, const entity::CharacterState& owner, entity::MapNpcInstance me,
    const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    if (!me.isAlive() || !def.companion.has_value()) return;
    const auto& traits = *def.companion;
    auto& list = sim.mapNpcs[me.mapId];
    const auto& lifeId = sim.game.lifeVitalId();

    const std::string lvKey = "comp_lv_" + std::to_string(def.id - 10);
    const std::string hpKey = "comp_hp_" + std::to_string(def.id - 10);
    const std::string atkKey = "comp_atk_" + std::to_string(def.id - 10);
    auto lvit = owner.variables.find(lvKey);
    auto hpit = owner.variables.find(hpKey);
    auto atkit = owner.variables.find(atkKey);
    const int compLevel = std::clamp(lvit != owner.variables.end() ? lvit->second : owner.level, 1, 99);
    const int bonusHp = std::max(0, hpit != owner.variables.end() ? hpit->second : 0);
    const int bonusAtk = std::max(0, atkit != owner.variables.end() ? atkit->second : 0);

    auto bvit = def.vitals.find(lifeId);
    const int targetMax = (bvit != def.vitals.end() ? bvit->second : 100) + (compLevel - 1) * 28 + bonusHp;
    auto cvit = me.vitals.find(lifeId);
    if (cvit != me.vitals.end() && cvit->second.max < targetMax) {
        const int delta = targetMax - cvit->second.max;
        me.vitals[lifeId] = stats::VitalState{std::min(cvit->second.cur + delta, targetMax), targetMax};
        for (auto& n : list) { if (n.instanceId == me.instanceId) { n = me; break; } }
        out.push_back(sim::ev::NpcUpdated{me});
    }

    const int ox = owner.position.tileX, oy = owner.position.tileY;
    auto oit = owner.variables.find("party_order");
    const int order = oit != owner.variables.end() ? oit->second : 0;
    if (order == 2 && traits.attackRangeTiles >= 3 && owner.isAlive(lifeId) && !owner.isGhost) {
        auto ovit = owner.vitals.find(lifeId);
        if (ovit != owner.vitals.end() && ovit->second.max > 0 && ovit->second.cur * 100 < ovit->second.max * 60 &&
            sim.currentTick - me.lastAttackTick >= def.attackSpeedTicks * 2) {
            const int healAmt = std::max(10, ovit->second.max * 20 / 100);
            auto healedOwner = owner;
            healedOwner.vitals[lifeId].cur = std::min(ovit->second.max, ovit->second.cur + healAmt);
            sim.players[owner.id] = healedOwner;
            if (auto d = spatial::directionFromDelta(std::clamp(ox - me.tileX, -1, 1), std::clamp(oy - me.tileY, -1, 1))) me.direction = *d;
            me.lastAttackTick = sim.currentTick;
            for (auto& n : list) { if (n.instanceId == me.instanceId) { n = me; break; } }
            out.push_back(sim::ev::NpcUpdated{me});
            out.push_back(sim::ev::CharacterUpdated{healedOwner});
            out.push_back(sim::ev::AnimationTriggered{map.id, ox, oy, 15, "", me.instanceId, 0});
            out.push_back(sim::ev::FloatingTextEmitted{map.id, ox, oy, "+" + std::to_string(healAmt), "HEAL", "#4ADE80", owner.id});
            return;
        }
    }

    auto hitTick = owner.variables.find("party_hold_until_tick");
    const bool holdingFire = (hitTick != owner.variables.end() ? hitTick->second : 0) > sim.currentTick;
    const int engageRange = order == 1 ? traits.engageRangeTiles + 2 : traits.engageRangeTiles;
    const int followDist = order == 2 ? 1 : traits.followDistance;
    const bool fighting = !holdingFire && traits.engageRangeTiles > 0 && owner.isAlive(lifeId) && !owner.isGhost;

    const entity::MapNpcInstance* foe = nullptr;
    if (fighting) {
        int bestPri = 99, bestDist = 999999;
        for (const auto& n : list) {
            if (!sim.isHostileNpc(n) || n.ownerId.has_value()) continue;
            if (cheb(n.tileX, n.tileY, ox, oy) > engageRange) continue;
            if (order == 2 && n.targetEntityId != owner.id) continue;
            const int pri = (n.targetEntityId == owner.id) ? 0 : 1;
            const int d = cheb(n.tileX, n.tileY, me.tileX, me.tileY);
            if (!foe || pri < bestPri || (pri == bestPri && (d < bestDist || (d == bestDist && n.instanceId < foe->instanceId)))) {
                foe = &n; bestPri = pri; bestDist = d;
            }
        }
    }

    if (cheb(me.tileX, me.tileY, ox, oy) > traits.regroupTiles) {
        auto dead = me;
        dead.vitals = goneLife(sim, me);
        dead.respawnAtTick = 0;
        list.erase(std::remove_if(list.begin(), list.end(), [&](const auto& n) { return n.instanceId == me.instanceId; }), list.end());
        out.push_back(sim::ev::NpcUpdated{dead});
        placeCompanion(sim, owner, def, map, out);
        return;
    }

    const int dist = std::abs(me.tileX - ox) + std::abs(me.tileY - oy);
    const int64_t stepTicks = dist >= 4 ? 2 : std::clamp(def.moveSpeedTicks, 2, 3);
    if (foe) {
        const entity::MapNpcInstance foeCopy = *foe;
        const int reach = cheb(me.tileX, me.tileY, foeCopy.tileX, foeCopy.tileY);
        const bool losOk = reach <= 1 || script::ScriptTileQueries::lineOfSight(map, me.tileX, me.tileY, foeCopy.tileX, foeCopy.tileY,
            [&](int x, int y) { const auto* c = map.getCell(x, y); return c && c->isBlocked(); });
        if (reach <= traits.attackRangeTiles && losOk) {
            if (sim.currentTick - me.lastAttackTick >= def.attackSpeedTicks) {
                if (auto d = spatial::directionFromDelta(std::clamp(foeCopy.tileX - me.tileX, -1, 1), std::clamp(foeCopy.tileY - me.tileY, -1, 1))) me.direction = *d;
                me.lastAttackTick = sim.currentTick;
                for (auto& n : list) { if (n.instanceId == me.instanceId) { n = me; break; } }
                out.push_back(sim::ev::NpcUpdated{me});
                if (traits.attackAnimationId != 0) {
                    out.push_back(sim::ev::AnimationTriggered{foeCopy.mapId, foeCopy.tileX, foeCopy.tileY, traits.attackAnimationId, "", me.instanceId, 0});
                }
                const int baseDmg = companionDamage(def, compLevel) + bonusAtk;
                const int finalDmg = order == 1 ? std::max(1, baseDmg * 115 / 100) : baseDmg;
                sim::applyDamageToNpc(sim, owner, foeCopy, finalDmg, false, out);
            }
            return;
        }
        if (sim.currentTick - me.lastMoveTick >= stepTicks) {
            (void)stepFollower(sim, owner, me, {foeCopy.tileX, foeCopy.tileY}, map, list, out);
        }
        return;
    }

    if (dist > followDist && sim.currentTick - me.lastMoveTick >= stepTicks) {
        (void)stepFollower(sim, owner, me, {ox, oy}, map, list, out);
    }
}

class CompanionSystemImpl final : public sim::TickParticipant, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::COMPANIONS); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        for (auto& [_, list] : sim.mapNpcs) {
            std::vector<entity::MapNpcInstance> kept;
            kept.reserve(list.size());
            for (const auto& n : list) {
                bool stale = false;
                if (n.instanceId.starts_with(kCompanionPrefix)) {
                    auto oit = n.ownerId.has_value() ? sim.players.find(*n.ownerId) : sim.players.end();
                    if (oit == sim.players.end() ||
                        std::find(oit->second.companionNpcIds.begin(), oit->second.companionNpcIds.end(), n.npcId) == oit->second.companionNpcIds.end()) {
                        stale = true;
                    }
                }
                if (stale) {
                    auto dead = n;
                    dead.vitals = goneLife(sim, n);
                    dead.respawnAtTick = 0;
                    out.push_back(sim::ev::NpcUpdated{dead});
                } else {
                    kept.push_back(n);
                }
            }
            list = std::move(kept);
        }

        std::vector<std::string> ownerIds;
        for (const auto& [id, p] : sim.players) {
            if (!p.companionNpcIds.empty()) ownerIds.push_back(id);
        }
        for (const auto& oid : ownerIds) {
            auto oit = sim.players.find(oid);
            if (oit == sim.players.end()) continue;
            const auto owner = oit->second;
            auto mit = sim.maps.find(owner.position.mapId);
            if (mit == sim.maps.end()) continue;
            const auto& map = mit->second;
            for (const int npcId : owner.companionNpcIds) {
                auto nit = sim.npcs.find(npcId);
                if (nit == sim.npcs.end() || !nit->second.companion.has_value()) continue;
                const auto& def = nit->second;
                const std::string cid = companionInstanceId(owner.id, npcId);
                std::optional<entity::MapNpcInstance> live;
                for (const auto& [__, list] : sim.mapNpcs) {
                    for (const auto& n : list) {
                        if (n.instanceId == cid) { live = n; break; }
                    }
                    if (live.has_value()) break;
                }
                if (!def.companion->followInSafeZone && map.moral == map::MapMoral::SAFE_ZONE) {
                    if (live.has_value()) {
                        auto& oldList = sim.mapNpcs[live->mapId];
                        oldList.erase(std::remove_if(oldList.begin(), oldList.end(), [&](const auto& n) { return n.instanceId == cid; }), oldList.end());
                        auto dead = *live;
                        dead.vitals = goneLife(sim, *live);
                        dead.respawnAtTick = 0;
                        out.push_back(sim::ev::NpcUpdated{dead});
                    }
                    continue;
                }
                if (live.has_value() && live->mapId != map.id) {
                    auto& oldList = sim.mapNpcs[live->mapId];
                    oldList.erase(std::remove_if(oldList.begin(), oldList.end(), [&](const auto& n) { return n.instanceId == cid; }), oldList.end());
                    auto dead = *live;
                    dead.vitals = goneLife(sim, *live);
                    dead.respawnAtTick = 0;
                    out.push_back(sim::ev::NpcUpdated{dead});
                    live = std::nullopt;
                }
                if (!live.has_value()) placeCompanion(sim, owner, def, map, out);
                else stepCompanion(sim, owner, *live, def, map, out);
            }
        }
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeCompanionSystem() {
    static auto inst = std::make_shared<CompanionSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
