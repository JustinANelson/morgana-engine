#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::optional<int64_t> parseLongStrict(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    s = s.substr(a, b - a);
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    bool neg = false;
    if (s[0] == '-') { neg = true; i = 1; }
    else if (s[0] == '+') { i = 1; }
    if (i >= s.size()) return std::nullopt;
    uint64_t val = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c < '0' || c > '9') return std::nullopt;
        const uint64_t d = static_cast<uint64_t>(c - '0');
        if (val > (static_cast<uint64_t>(std::numeric_limits<int64_t>::max()) - d) / 10ULL) return std::nullopt;
        val = val * 10ULL + d;
    }
    return neg ? -static_cast<int64_t>(val) : static_cast<int64_t>(val);
}

const game::RunRulesDefinition* runRules(const sim::WorldSimulation& sim) {
    const auto& r = sim.game.definition().runs;
    return (r.has_value() && r->enabled) ? &(*r) : nullptr;
}

sim::WorldSimulationEvent warn(const entity::CharacterState& player, std::string msg) {
    return sim::ev::ChatEmitted{
        "SYSTEM", player.position.mapId, "system", "System",
        player.id, std::move(msg), false, "#F59E0B", "WARNING"
    };
}

game::PreRunSnapshot snapshotOf(const entity::CharacterState& p) {
    game::PreRunSnapshot s;
    s.level = p.level;
    s.experience = p.xp;
    s.unspentStatPoints = p.unspentStatPoints;
    s.attributes = p.attributes;
    s.inventory = p.inventory;
    s.equipment = p.equipment;
    return s;
}

item::Inventory mergeMetaCurrencies(
    const sim::WorldSimulation& sim,
    const item::Inventory& baseInv,
    const item::Inventory& endInv,
    const std::set<int>& metaItemIds
) {
    auto inv = baseInv;
    for (const int itemId : metaItemIds) {
        auto iit = sim.items.find(itemId);
        if (iit == sim.items.end()) continue;
        const int before = baseInv.totalCountOf(itemId);
        const int after = endInv.totalCountOf(itemId);
        const int gained = std::max(0, after - before);
        if (gained > 0) inv = inv.addItem(iit->second, gained).updatedInventory;
    }
    return inv;
}

spatial::WorldPosition hubPosition(const sim::WorldSimulation& sim, const entity::CharacterState& ch) {
    if (ch.instanceReturn.has_value() &&
        sim.maps.contains(ch.instanceReturn->mapId) &&
        !sim::MapInstances::isInstanceId(ch.instanceReturn->mapId)) {
        return *ch.instanceReturn;
    }
    auto cit = sim.classes.find(ch.classId);
    const int wantedId = cit != sim.classes.end() ? cit->second.startMapId : 1;
    const map::MapDefinition* startMap = nullptr;
    if (auto mit = sim.maps.find(wantedId); mit != sim.maps.end()) {
        startMap = &mit->second;
    } else {
        for (const auto& [mid, m] : sim.maps) {
            if (!sim::MapInstances::isInstanceId(mid)) { startMap = &m; break; }
        }
    }
    const int mapId = startMap ? startMap->id : 1;
    const int x = cit != sim.classes.end() ? cit->second.startX : 12;
    const int y = cit != sim.classes.end() ? cit->second.startY : 9;
    const int ts = startMap ? startMap->tileSize : spatial::WorldPosition::kDefaultTileSize;
    return spatial::WorldPosition::fromTile(mapId, x, y, spatial::Direction::DOWN, ts);
}

bool isOnGeneratedFloor(const sim::WorldSimulation& sim, const entity::CharacterState& p) {
    auto iit = sim.instances.find(p.position.mapId);
    if (iit == sim.instances.end()) return false;
    auto mit = sim.maps.find(iit->second.templateMapId);
    return mit != sim.maps.end() && mit->second.generator.has_value();
}

void finishRun(
    sim::WorldSimulation& sim,
    const game::DungeonRunState& run,
    const game::RunRulesDefinition& cfg,
    const std::string& outcome,
    bool extractSuccess,
    const std::vector<std::string>& returnMemberIds,
    std::vector<sim::WorldSimulationEvent>& out
) {
    sim.activeRuns.erase(run.ownerKey);
    const int64_t durationTicks = std::max<int64_t>(0, sim.currentTick - run.startTick);
    const int tickHz = std::max(1, sim.game.definition().tickRateHz());

    for (const auto& mid : returnMemberIds) {
        auto pit = sim.players.find(mid);
        if (pit == sim.players.end()) continue;
        if (pit->second.isGhost) {
            auto evs = sim::releaseGhostImpl(sim, mid);
            out.insert(out.end(), evs.begin(), evs.end());
        } else if (!pit->second.fallen) {
            const int oldMap = pit->second.position.mapId;
            const auto home = hubPosition(sim, pit->second);
            pit->second.position = home;
            pit->second.instanceReturn = std::nullopt;
            for (auto& [_, v] : pit->second.vitals) v.cur = v.max;
            out.push_back(sim::ev::PlayerMoved{pit->second, oldMap, home.mapId});
            out.push_back(sim::ev::CharacterUpdated{pit->second});
        }
    }

    const bool shouldRestore =
        (cfg.stateMode == game::RunStateMode::EXTRACTION && !extractSuccess) ||
        (cfg.stateMode == game::RunStateMode::EPHEMERAL);
    if (shouldRestore) {
        for (const auto& memberId : run.memberIds) {
            auto sit = run.memberSnapshots.find(memberId);
            auto pit = sim.players.find(memberId);
            if (sit == run.memberSnapshots.end() || pit == sim.players.end() || pit->second.fallen) continue;
            const auto& snap = sit->second;
            auto restoredInv = (cfg.stateMode == game::RunStateMode::EPHEMERAL && !cfg.metaCurrencyItemIds.empty())
                ? mergeMetaCurrencies(sim, snap.inventory, pit->second.inventory, cfg.metaCurrencyItemIds)
                : snap.inventory;
            pit->second.level = snap.level;
            pit->second.xp = snap.experience;
            pit->second.unspentStatPoints = snap.unspentStatPoints;
            pit->second.attributes = snap.attributes;
            pit->second.inventory = std::move(restoredInv);
            pit->second.equipment = snap.equipment;
            out.push_back(sim::ev::CharacterUpdated{pit->second});
        }
    }

    const std::string summary = "Run " + outcome + " (Depth " + std::to_string(run.depth) +
        ", Kills " + std::to_string(run.kills) + ", Time " + std::to_string(durationTicks / tickHz) +
        "s, Seed " + std::to_string(run.seed) + ").";
    for (const auto& memberId : run.memberIds) {
        clearRunOnlyBoons(sim, memberId, out);
        auto pit = sim.players.find(memberId);
        if (pit != sim.players.end()) {
            out.push_back(sim.tellPlayer(pit->second, summary, extractSuccess ? "INFO" : "WARN"));
        }
    }
    out.push_back(sim::ev::RunEnded{
        run.runId, run.ownerKey, run.memberIds, outcome,
        run.seed, run.depth, run.kills, run.deaths, durationTicks
    });
}

void spectateCmd(
    sim::WorldSimulation& sim,
    const entity::CharacterState& player,
    const std::optional<std::string>& arg,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const auto& lifeId = sim.game.lifeVitalId();
    if (arg.has_value() && equalsIgnoreCase(*arg, "off")) {
        out.push_back(sim::ev::SpectateChanged{player.id, std::nullopt});
        out.push_back(sim.tellPlayer(player, "Camera back on you.", "INFO"));
        return;
    }
    if (player.isAlive(lifeId) && !player.isGhost) {
        out.push_back(sim.tellPlayer(player, "You can spectate once you have fallen.", "INFO"));
        return;
    }
    std::vector<const entity::CharacterState*> living;
    for (const auto& [pid, p] : sim.players) {
        if (pid != player.id && p.position.mapId == player.position.mapId && p.isAlive(lifeId) && !p.isGhost) {
            living.push_back(&p);
        }
    }
    const entity::CharacterState* target = nullptr;
    if (arg.has_value()) {
        for (const auto* p : living) {
            if (equalsIgnoreCase(p->name, *arg)) { target = p; break; }
        }
    } else if (!living.empty()) {
        auto dist = [&](const entity::CharacterState* o) {
            return std::max(
                std::abs(o->position.tileX - player.position.tileX),
                std::abs(o->position.tileY - player.position.tileY)
            );
        };
        std::sort(living.begin(), living.end(), [&](const entity::CharacterState* a, const entity::CharacterState* b) {
            const int ap = (player.partyId.has_value() && a->partyId == player.partyId) ? 0 : 1;
            const int bp = (player.partyId.has_value() && b->partyId == player.partyId) ? 0 : 1;
            if (ap != bp) return ap < bp;
            const int da = dist(a);
            const int db = dist(b);
            if (da != db) return da < db;
            return a->id < b->id;
        });
        target = living.front();
    }
    if (!target) {
        out.push_back(sim.tellPlayer(
            player,
            arg.has_value() ? ("Nobody called " + *arg + " is standing on this map.") : "Nobody is left standing here to watch.",
            "INFO"
        ));
        return;
    }
    out.push_back(sim::ev::SpectateChanged{player.id, target->id});
    out.push_back(sim.tellPlayer(player, "Spectating " + target->name + ". /spectate off to stop.", "INFO"));
}

class RunLifecycleSystemImpl final
    : public sim::GameSystem,
      public sim::CombatArbiter,
      public sim::TickParticipant,
      public sim::KillObserver,
      public sim::ChatCommandHandler {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::RUN_LIFECYCLE);
    }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    std::optional<entity::CharacterState> deathOutcome(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* cfg = runRules(sim);
        if (!cfg) return std::nullopt;
        const auto ownerKey = sim::MapInstances::ownerKey(player);
        if (auto rit = sim.activeRuns.find(ownerKey); rit != sim.activeRuns.end()) {
            rit->second.deaths += 1;
        }
        if (cfg->permadeath == game::PermadeathMode::OFF) return std::nullopt;
        auto mit = sim.maps.find(player.position.mapId);
        if (mit != sim.maps.end() && mit->second.moral == map::MapMoral::SAFE_ZONE) return std::nullopt;

        const auto& lifeId = sim.game.lifeVitalId();
        auto fallen = player;
        if (auto vit = fallen.vitals.find(lifeId); vit != fallen.vitals.end()) vit->second.cur = 0;
        fallen.isGhost = false;
        fallen.fallen = true;
        fallen.statusEffects.clear();
        sim.players[player.id] = fallen;
        out.push_back(sim::ev::CharacterUpdated{fallen});
        const std::string msg = (cfg->permadeath == game::PermadeathMode::LOCK)
            ? (fallen.name + " has fallen permanently and entered the Hall of the Fallen.")
            : (fallen.name + " has fallen permanently.");
        out.push_back(warn(fallen, msg));
        out.push_back(sim::ev::CharacterPermadeath{fallen.id, fallen.name, cfg->permadeath});
        return fallen;
    }

    void onKillReward(
        sim::WorldSimulation& sim,
        const entity::CharacterState& killer,
        int64_t /*xpReward*/,
        std::vector<sim::WorldSimulationEvent>& /*out*/
    ) override {
        if (!runRules(sim)) return;
        auto iit = sim.instances.find(killer.position.mapId);
        if (iit == sim.instances.end()) return;
        auto mit = sim.maps.find(iit->second.templateMapId);
        if (mit == sim.maps.end() || !mit->second.generator.has_value()) return;
        if (auto rit = sim.activeRuns.find(iit->second.ownerKey); rit != sim.activeRuns.end()) {
            rit->second.kills += 1;
        }
    }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        const auto* cfg = runRules(sim);
        if (!cfg) return;
        const int tickHz = std::max(1, sim.game.definition().tickRateHz());
        const auto& lifeId = sim.game.lifeVitalId();

        for (const auto& [_, player] : sim.players) {
            auto iit = sim.instances.find(player.position.mapId);
            if (iit == sim.instances.end()) continue;
            auto mit = sim.maps.find(iit->second.templateMapId);
            if (mit == sim.maps.end() || !mit->second.generator.has_value()) continue;
            const auto& inst = iit->second;
            auto rit = sim.activeRuns.find(inst.ownerKey);
            if (rit == sim.activeRuns.end()) {
                game::DungeonRunState run;
                run.runId = sim.nextId("run");
                run.ownerKey = inst.ownerKey;
                run.seed = inst.seed;
                run.startTick = sim.currentTick;
                run.timeLimitTicks = cfg->timeLimitTicks;
                run.depth = 1;
                run.floorsVisited = {cfg->floorKey(inst.mapId, inst.templateMapId)};
                run.memberIds = {player.id};
                if (cfg->stateMode != game::RunStateMode::PERSISTENT) {
                    run.memberSnapshots[player.id] = snapshotOf(player);
                }
                const std::string timerNote = cfg->timeLimitTicks > 0
                    ? (" Time limit: " + std::to_string(cfg->timeLimitTicks / tickHz) + "s.")
                    : std::string{};
                const int64_t seedVal = run.seed;
                sim.activeRuns[inst.ownerKey] = std::move(run);
                out.push_back(sim.tellPlayer(player, "Run started (seed " + std::to_string(seedVal) + ")." + timerNote, "INFO"));
            } else {
                auto& run = rit->second;
                run.memberIds.insert(player.id);
                if (cfg->stateMode != game::RunStateMode::PERSISTENT && !run.memberSnapshots.contains(player.id)) {
                    run.memberSnapshots[player.id] = snapshotOf(player);
                }
                const int floor = cfg->floorKey(inst.mapId, inst.templateMapId);
                if (run.floorsVisited.insert(floor).second) {
                    run.depth = std::max(run.depth, static_cast<int>(run.floorsVisited.size()));
                }
            }
        }

        std::vector<std::string> keys;
        keys.reserve(sim.activeRuns.size());
        for (const auto& [k, _] : sim.activeRuns) keys.push_back(k);

        for (const auto& ownerKey : keys) {
            auto rit = sim.activeRuns.find(ownerKey);
            if (rit == sim.activeRuns.end()) continue;
            const auto run = rit->second;
            std::vector<std::string> inDungeon;
            bool anyOnlineAlive = false;
            bool anyDungeonAlive = false;
            bool anyOffline = false;
            for (const auto& mid : run.memberIds) {
                auto pit = sim.players.find(mid);
                if (pit == sim.players.end()) {
                    anyOffline = true;
                    continue;
                }
                if (!pit->second.fallen && pit->second.isAlive(lifeId)) anyOnlineAlive = true;
                if (isOnGeneratedFloor(sim, pit->second)) {
                    inDungeon.push_back(mid);
                    if (pit->second.isAlive(lifeId) && !pit->second.isGhost) anyDungeonAlive = true;
                }
            }
            if (run.timeLimitTicks > 0 && sim.currentTick - run.startTick >= run.timeLimitTicks) {
                finishRun(sim, run, *cfg, "TIMEOUT", false, inDungeon, out);
                continue;
            }
            if (cfg->wipeEndsRun && !inDungeon.empty() && !anyDungeonAlive) {
                finishRun(sim, run, *cfg, "WIPED", false, inDungeon, out);
                continue;
            }
            if (inDungeon.empty() && cfg->disconnectGraceTicks > 0 && anyOffline) {
                int64_t since = run.emptySinceTick;
                if (since < 0) {
                    since = sim.currentTick;
                    sim.activeRuns[ownerKey].emptySinceTick = since;
                }
                if (sim.currentTick - since < cfg->disconnectGraceTicks) continue;
            }
            if (!inDungeon.empty() && run.emptySinceTick >= 0) {
                sim.activeRuns[ownerKey].emptySinceTick = -1;
            }
            if (inDungeon.empty()) {
                finishRun(sim, run, *cfg, anyOnlineAlive ? "EXTRACTED" : "ABANDONED", anyOnlineAlive, {}, out);
            }
        }
    }

    bool handle(
        sim::WorldSimulation& sim,
        const entity::CharacterState& player,
        const std::vector<std::string>& parts,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty()) return false;
        const std::string cmd = lowerCopy(parts[0]);
        const auto* cfg = runRules(sim);
        const int tickHz = std::max(1, sim.game.definition().tickRateHz());

        if (cmd == "spectate") {
            std::optional<std::string> arg = parts.size() > 1 ? std::optional<std::string>(parts[1]) : std::nullopt;
            spectateCmd(sim, player, arg, out);
            return true;
        }
        if (cmd == "run") {
            if (!cfg) {
                out.push_back(sim.tellPlayer(player, "Dungeon run tracking is not enabled in this realm.", "INFO"));
                return true;
            }
            auto rit = sim.activeRuns.find(sim::MapInstances::ownerKey(player));
            if (rit == sim.activeRuns.end()) {
                std::string hint;
                if (auto cs = sim.customRunSeeds.find(player.id); cs != sim.customRunSeeds.end()) {
                    hint = " Next run seed: " + std::to_string(cs->second) + ".";
                }
                out.push_back(sim.tellPlayer(player, "No active dungeon run." + hint, "INFO"));
            } else {
                const auto& r = rit->second;
                const int64_t elapsed = (sim.currentTick - r.startTick) / tickHz;
                const std::string timerPart = r.timeLimitTicks > 0
                    ? (" | Time left: " + std::to_string(std::max<int64_t>(0, r.timeLimitTicks - (sim.currentTick - r.startTick)) / tickHz) + "s")
                    : (" | Elapsed: " + std::to_string(elapsed) + "s");
                out.push_back(sim.tellPlayer(
                    player,
                    "Run " + r.runId + " | Depth " + std::to_string(r.depth) + " | Kills " +
                        std::to_string(r.kills) + " | Seed " + std::to_string(r.seed) + timerPart,
                    "INFO"
                ));
            }
            return true;
        }
        if (cmd == "seed") {
            if (!cfg || !cfg->allowCustomSeed) {
                out.push_back(warn(player, "Custom run seeds are not enabled in this realm."));
                return true;
            }
            if (parts.size() < 2 || parts[1].empty()) {
                auto cs = sim.customRunSeeds.find(player.id);
                out.push_back(sim.tellPlayer(
                    player,
                    cs != sim.customRunSeeds.end()
                        ? ("Current custom run seed: " + std::to_string(cs->second) + ". Use /seed clear to reset.")
                        : "No custom run seed set. Usage: /seed <number>",
                    "INFO"
                ));
                return true;
            }
            if (equalsIgnoreCase(parts[1], "clear") || parts[1] == "0") {
                sim.customRunSeeds.erase(player.id);
                out.push_back(sim.tellPlayer(player, "Cleared custom run seed; future runs will use random seeds.", "INFO"));
                return true;
            }
            const auto parsed = parseLongStrict(parts[1]);
            if (!parsed.has_value()) {
                out.push_back(warn(player, "Usage: /seed <whole number> or /seed clear"));
            } else {
                sim.customRunSeeds[player.id] = *parsed;
                out.push_back(sim.tellPlayer(player, "Next dungeon run seed set to " + std::to_string(*parsed) + ".", "INFO"));
            }
            return true;
        }
        if (cmd == "abandon") {
            if (!cfg) {
                out.push_back(sim.tellPlayer(player, "Dungeon run tracking is not enabled in this realm.", "INFO"));
                return true;
            }
            auto rit = sim.activeRuns.find(sim::MapInstances::ownerKey(player));
            if (rit == sim.activeRuns.end()) {
                out.push_back(sim.tellPlayer(player, "You are not in an active dungeon run.", "INFO"));
                return true;
            }
            const auto run = rit->second;
            std::vector<std::string> inDungeon;
            for (const auto& mid : run.memberIds) {
                auto pit = sim.players.find(mid);
                if (pit != sim.players.end() && isOnGeneratedFloor(sim, pit->second)) inDungeon.push_back(mid);
            }
            finishRun(sim, run, *cfg, "ABANDONED", false, inDungeon, out);
            return true;
        }
        if (cmd == "return") {
            const auto ownerKey = sim::MapInstances::ownerKey(player);
            auto portIt = sim.returnPortals.find(ownerKey);
            if (portIt == sim.returnPortals.end()) {
                out.push_back(sim.tellPlayer(player, "You have no open return portal.", "INFO"));
                return true;
            }
            const auto portal = portIt->second;
            auto mit = sim.maps.find(portal.targetMapId);
            auto iit = sim.instances.find(portal.targetMapId);
            if (mit == sim.maps.end() || iit == sim.instances.end()) {
                sim.returnPortals.erase(portIt);
                out.push_back(warn(player, "Your return portal has collapsed."));
                return true;
            }
            const int oldMap = player.position.mapId;
            const auto destPos = spatial::WorldPosition::fromTile(
                mit->second.id,
                std::clamp(portal.targetX, 0, mit->second.width - 1),
                std::clamp(portal.targetY, 0, mit->second.height - 1),
                player.position.direction,
                mit->second.tileSize
            );
            auto pit = sim.players.find(player.id);
            if (pit == sim.players.end()) return true;
            if (!sim::MapInstances::isInstanceId(oldMap)) pit->second.instanceReturn = pit->second.position;
            pit->second.position = destPos;
            iit->second.memberIds.insert(player.id);
            out.push_back(sim::ev::PlayerMoved{pit->second, oldMap, mit->second.id});
            out.push_back(sim::ev::CharacterUpdated{pit->second});
            out.push_back(sim.tellPlayer(pit->second, "You step back through the return portal.", "INFO"));
            return true;
        }
        return false;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeRunLifecycleSystem() {
    static auto inst = std::make_shared<RunLifecycleSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
