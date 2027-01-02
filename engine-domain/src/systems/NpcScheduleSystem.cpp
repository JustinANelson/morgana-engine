#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr std::string_view kVillagerPrefix = "villager-";

std::string instanceIdFor(int npcId) {
    return std::string(kVillagerPrefix) + std::to_string(npcId);
}

const game::NpcSchedulesDefinition* schedRules(const sim::WorldSimulation& sim) {
    const auto& r = sim.game.definition().npcSchedules;
    return (r.has_value() && !r->routines.empty()) ? &(*r) : nullptr;
}

std::optional<game::NpcStop> currentStop(const sim::WorldSimulation& sim, int npcId) {
    const auto* r = schedRules(sim);
    if (!r) return std::nullopt;
    const auto time = sim.clockNow();
    if (!time.has_value()) return std::nullopt;
    const auto* routine = r->routineFor(npcId, *time, [&](std::string_view flag) { return worldFlagIsSet(sim, flag); });
    return routine ? routine->stopAt(game::NpcStop::minuteAt(time->timeOfDayPermille)) : std::nullopt;
}

std::optional<entity::MapNpcInstance> findScheduledNpc(const sim::WorldSimulation& sim, int npcId) {
    const std::string id = instanceIdFor(npcId);
    for (const auto& [_, list] : sim.mapNpcs) {
        for (const auto& n : list) {
            if (n.instanceId == id) return n;
        }
    }
    return std::nullopt;
}

void replaceNpc(sim::WorldSimulation& sim, const entity::MapNpcInstance& oldNpc, const entity::MapNpcInstance& newNpc, std::vector<sim::WorldSimulationEvent>& out) {
    if (oldNpc == newNpc) return;
    auto mit = sim.mapNpcs.find(oldNpc.mapId);
    if (mit == sim.mapNpcs.end()) return;
    for (auto& n : mit->second) {
        if (n.instanceId == oldNpc.instanceId) {
            n = newNpc;
            out.push_back(sim::ev::NpcUpdated{newNpc});
            return;
        }
    }
}

void moveTo(
    sim::WorldSimulation& sim, const entity::MapNpcInstance& npc,
    int mapId, int x, int y, spatial::Direction facing, std::vector<sim::WorldSimulationEvent>& out
) {
    if (mapId == npc.mapId) {
        auto next = npc;
        next.tileX = x; next.tileY = y; next.direction = facing; next.lastMoveTick = sim.currentTick;
        replaceNpc(sim, npc, next, out);
        return;
    }
    auto fit = sim.mapNpcs.find(npc.mapId);
    if (fit == sim.mapNpcs.end()) return;
    fit->second.erase(std::remove_if(fit->second.begin(), fit->second.end(), [&](const auto& n) { return n.instanceId == npc.instanceId; }), fit->second.end());
    auto dead = npc;
    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = dead.vitals.find(lifeId);
    dead.vitals[lifeId] = stats::VitalState{0, vit != dead.vitals.end() ? vit->second.max : 1};
    dead.respawnAtTick = 0;
    out.push_back(sim::ev::NpcUpdated{dead});
    auto moved = npc;
    moved.mapId = mapId; moved.tileX = x; moved.tileY = y; moved.homeX = x; moved.homeY = y;
    moved.direction = facing; moved.lastMoveTick = sim.currentTick;
    moved.targetEntityId = std::nullopt; moved.wanderX = -1; moved.wanderY = -1;
    sim.mapNpcs[mapId].push_back(moved);
    out.push_back(sim::ev::NpcUpdated{moved});
}

std::vector<std::pair<spatial::TileCoord, map::tile_attr::Warp>> warpTilesOf(const map::MapDefinition& map) {
    std::vector<std::pair<spatial::TileCoord, map::tile_attr::Warp>> found;
    for (int y = 0; y < map.height; ++y) {
        for (int x = 0; x < map.width; ++x) {
            const auto* cell = map.getCell(x, y);
            if (!cell) continue;
            if (const auto* w = cell->attribute.as<map::tile_attr::Warp>()) {
                found.push_back({spatial::TileCoord{x, y}, *w});
                continue;
            }
            for (const auto& ex : cell->extraAttributes) {
                if (const auto* w = ex.as<map::tile_attr::Warp>()) {
                    found.push_back({spatial::TileCoord{x, y}, *w});
                    break;
                }
            }
        }
    }
    return found;
}

std::optional<int> nextMapToward(const sim::WorldSimulation& sim, int fromMapId, int toMapId) {
    if (fromMapId == toMapId) return toMapId;
    std::map<int, int> firstHop;
    std::deque<int> q;
    q.push_back(fromMapId);
    std::set<int> seen{fromMapId};
    while (!q.empty()) {
        const int at = q.front();
        q.pop_front();
        auto mit = sim.maps.find(at);
        if (mit == sim.maps.end()) continue;
        std::set<int> targets;
        for (const auto& [_, w] : warpTilesOf(mit->second)) targets.insert(w.targetMapId);
        for (const int t : targets) {
            if (seen.contains(t) || sim.contentMapId(t) != t || !sim.maps.contains(t)) continue;
            seen.insert(t);
            firstHop[t] = (at == fromMapId) ? t : firstHop[at];
            if (t == toMapId) return firstHop[t];
            q.push_back(t);
        }
    }
    return std::nullopt;
}

void stepToward(
    sim::WorldSimulation& sim, const game::NpcSchedulesDefinition& r, const map::MapDefinition& map,
    const entity::MapNpcInstance& npc, spatial::TileCoord goal, bool arriveBeside,
    const game::NpcStop& stop, std::vector<sim::WorldSimulationEvent>& out
) {
    std::set<spatial::TileCoord> unlocked;
    if (auto it = sim.unlockedDoors.find(map.id); it != sim.unlockedDoors.end()) {
        for (const auto& [c, _] : it->second) unlocked.insert(c);
    }
    std::set<spatial::TileCoord> depleted;
    if (auto it = sim.mapResources.find(map.id); it != sim.mapResources.end()) {
        for (const auto& [c, st] : it->second) { if (st.depleted) depleted.insert(c); }
    }
    auto path = script::ScriptTileQueries::findPath(map, npc.tileX, npc.tileY, goal.x, goal.y, r.maxPathNodes,
        [&](const spatial::TileCoord& from, const spatial::TileCoord& to, spatial::Direction dir) {
            return map.canTraverse(from, to, dir, true, unlocked, depleted) && !sim.isTileBlockedByObject(map.id, to.x, to.y);
        });
    if (!path.has_value()) {
        if (sim.maps.contains(stop.mapId)) moveTo(sim, npc, stop.mapId, stop.x, stop.y, stop.facing.value_or(npc.direction), out);
        return;
    }
    if (path->empty()) return;
    const auto next = (*path)[0];
    const spatial::TileCoord here{npc.tileX, npc.tileY};
    std::optional<spatial::Direction> dir;
    for (const auto d : {spatial::Direction::UP, spatial::Direction::DOWN, spatial::Direction::LEFT, spatial::Direction::RIGHT}) {
        if (here.step(d) == next) { dir = d; break; }
    }
    if (!dir.has_value()) return;
    if (!sim::canNpcStepTo(sim, map, here, next, *dir)) {
        if ((next == goal && arriveBeside) || r.stuckTicks <= 0 || (sim.currentTick - npc.lastMoveTick) < r.stuckTicks) {
            if (npc.direction != *dir) {
                auto faced = npc; faced.direction = *dir;
                replaceNpc(sim, npc, faced, out);
            }
            return;
        }
    }
    auto stepped = npc;
    stepped.tileX = next.x; stepped.tileY = next.y; stepped.direction = *dir; stepped.lastMoveTick = sim.currentTick;
    replaceNpc(sim, npc, stepped, out);
}

class NpcScheduleSystemImpl final : public sim::TickParticipant, public sim::MonsterBehavior, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::NPC_SCHEDULES); }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    bool holdsStill(sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const content::NpcDefinition& def) override {
        if (!npc.instanceId.starts_with(kVillagerPrefix)) return false;
        const auto* r = schedRules(sim);
        return r && r->npcIds().contains(def.id);
    }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto* r = schedRules(sim);
        if (!r) return;
        for (const int npcId : r->npcIds()) {
            auto dit = sim.npcs.find(npcId);
            if (dit == sim.npcs.end()) continue;
            const auto stop = currentStop(sim, npcId);
            if (!stop.has_value()) continue;
            const auto npc = findScheduledNpc(sim, npcId);
            if (!npc.has_value()) {
                if (!sim.maps.contains(stop->mapId)) continue;
                script::effect::SpawnNpc eff;
                eff.mapId = stop->mapId; eff.npcId = npcId; eff.x = stop->x; eff.y = stop->y;
                eff.instanceId = instanceIdFor(npcId);
                (void)sim.spawnScriptNpc(eff, out);
                if (auto placed = findScheduledNpc(sim, npcId)) {
                    auto faced = *placed;
                    faced.direction = stop->facing.value_or(placed->direction);
                    faced.lastMoveTick = sim.currentTick;
                    replaceNpc(sim, *placed, faced, out);
                }
                continue;
            }
            if (sim.currentTick - npc->lastMoveTick < std::max(1, dit->second.moveSpeedTicks)) continue;
            auto mit = sim.maps.find(npc->mapId);
            if (mit == sim.maps.end()) continue;
            const auto& map = mit->second;
            const spatial::TileCoord here{npc->tileX, npc->tileY};
            if (sim.contentMapId(npc->mapId) == stop->mapId) {
                const spatial::TileCoord goal{stop->x, stop->y};
                if (here == goal) {
                    if (stop->facing.has_value() && npc->direction != *stop->facing) {
                        auto faced = *npc; faced.direction = *stop->facing; faced.lastMoveTick = sim.currentTick;
                        replaceNpc(sim, *npc, faced, out);
                    }
                    continue;
                }
                stepToward(sim, *r, map, *npc, goal, true, *stop, out);
                continue;
            }
            const auto nextMap = nextMapToward(sim, sim.contentMapId(npc->mapId), stop->mapId);
            if (!nextMap.has_value()) {
                if (sim.maps.contains(stop->mapId)) moveTo(sim, *npc, stop->mapId, stop->x, stop->y, stop->facing.value_or(npc->direction), out);
                continue;
            }
            std::vector<std::pair<spatial::TileCoord, map::tile_attr::Warp>> warps;
            for (const auto& pair : warpTilesOf(map)) { if (pair.second.targetMapId == *nextMap) warps.push_back(pair); }
            if (warps.empty()) {
                if (sim.maps.contains(stop->mapId)) moveTo(sim, *npc, stop->mapId, stop->x, stop->y, stop->facing.value_or(npc->direction), out);
                continue;
            }
            bool crossed = false;
            for (const auto& [tc, w] : warps) {
                if (tc == here && sim.maps.contains(w.targetMapId)) {
                    moveTo(sim, *npc, w.targetMapId, w.targetX, w.targetY, w.targetDirection.value_or(npc->direction), out);
                    crossed = true;
                    break;
                }
            }
            if (crossed) continue;
            auto goal = warps[0].first;
            int bestD = goal.manhattanDistanceTo(here);
            for (const auto& [tc, _] : warps) {
                const int d = tc.manhattanDistanceTo(here);
                if (d < bestD || (d == bestD && (tc.y < goal.y || (tc.y == goal.y && tc.x < goal.x)))) {
                    goal = tc; bestD = d;
                }
            }
            stepToward(sim, *r, map, *npc, goal, false, *stop, out);
        }
    }
};

} // namespace

std::optional<script::ScriptNpcSchedule> npcScheduleView(const sim::WorldSimulation& sim, int npcId) {
    const auto stop = currentStop(sim, npcId);
    if (!stop.has_value()) return std::nullopt;
    const auto at = findScheduledNpc(sim, npcId);
    script::ScriptNpcSchedule view;
    view.npcId = npcId;
    view.stopAt = stop->at;
    view.stopMapId = stop->mapId;
    view.stopX = stop->x;
    view.stopY = stop->y;
    if (at.has_value()) {
        view.instanceId = at->instanceId;
        view.mapId = at->mapId;
        view.x = at->tileX;
        view.y = at->tileY;
    }
    return view;
}

std::shared_ptr<sim::SystemObject> makeNpcScheduleSystem() {
    static auto inst = std::make_shared<NpcScheduleSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
