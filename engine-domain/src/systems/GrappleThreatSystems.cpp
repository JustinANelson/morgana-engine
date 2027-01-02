#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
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

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') { if (s.size() == 1) return std::nullopt; i = 1; }
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return std::nullopt;
        val = val * 10 + (s[i] - '0');
        if (val > static_cast<int64_t>(std::numeric_limits<int>::max()) + 1) return std::nullopt;
    }
    if (s[0] == '-') val = -val;
    return static_cast<int>(val);
}

bool threatOn(const sim::WorldSimulation& sim) {
    return sim.game.definition().combat.npcs.threatSwitchPercent >= 100;
}

entity::MapNpcInstance withThreat(const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const std::string& cid, int amount) {
    if (!threatOn(sim) || amount <= 0) return npc;
    auto updated = npc;
    auto it = updated.threat.find(cid);
    const int64_t next = static_cast<int64_t>(it != updated.threat.end() ? it->second : 0) + amount;
    updated.threat[cid] = static_cast<int>(std::min<int64_t>(next, std::numeric_limits<int>::max()));
    return updated;
}

std::optional<std::string> threatTarget(
    const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const std::optional<std::string>& currentId
) {
    const auto& lifeId = sim.game.lifeVitalId();
    std::string topId;
    int topVal = -1;
    std::optional<int> currentVal;
    for (const auto& [id, t] : npc.threat) {
        if (t <= 0) continue;
        auto pit = sim.players.find(id);
        if (pit == sim.players.end() || !pit->second.isAlive(lifeId) || !sim.isOnOrNearMap(pit->second, npc.mapId)) {
            continue;
        }
        if (t > topVal || (t == topVal && id < topId)) {
            topVal = t;
            topId = id;
        }
        if (currentId.has_value() && id == *currentId) currentVal = t;
    }
    if (topVal < 0) return std::nullopt;
    if (!currentVal.has_value() || topId == *currentId) return topId;
    const int switchAt = sim.game.definition().combat.npcs.threatSwitchPercent;
    return (static_cast<int64_t>(topVal) * 100 > static_cast<int64_t>(*currentVal) * switchAt)
        ? std::optional<std::string>(topId) : currentId;
}

class GrappleSystemImpl final : public sim::ChatCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::GRAPPLE); }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "grapple") return false;
        const int range = parts.size() >= 2 ? parseIntStrict(parts[1]).value_or(6) : 6;
        auto evs = grappleCharacter(sim, player.id, range);
        out.insert(out.end(), evs.begin(), evs.end());
        return true;
    }
};

class ThreatSystemImpl final : public sim::MonsterBehavior, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::THREAT); }

    entity::MapNpcInstance retarget(sim::WorldSimulation& sim, const entity::MapNpcInstance& npc) override {
        if (!threatOn(sim) || npc.threat.empty()) return npc;
        const auto wanted = threatTarget(sim, npc, npc.targetEntityId);
        auto updated = npc;
        if (!wanted.has_value()) {
            updated.threat.clear();
        } else {
            updated.targetEntityId = wanted;
        }
        return updated;
    }

    entity::MapNpcInstance onTaunted(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const entity::CharacterState& taunter
    ) override {
        if (!threatOn(sim)) return npc;
        int most = 0;
        for (const auto& [_, t] : npc.threat) most = std::max(most, t);
        const int64_t lifted = static_cast<int64_t>(most) * sim.game.definition().combat.npcs.tauntThreatPercent / 100;
        auto it = npc.threat.find(taunter.id);
        if (it != npc.threat.end() && it->second >= lifted) return npc;
        auto updated = npc;
        updated.threat[taunter.id] = std::max(1, static_cast<int>(std::min<int64_t>(lifted, std::numeric_limits<int>::max())));
        return updated;
    }

    std::optional<entity::MapNpcInstance> onHit(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const entity::CharacterState& attacker, int damage
    ) override {
        if (!threatOn(sim)) return std::nullopt;
        auto wt = withThreat(sim, npc, attacker.id, damage);
        wt.targetEntityId = threatTarget(sim, wt, npc.targetEntityId).value_or(attacker.id);
        return wt;
    }

    void afterHeal(
        sim::WorldSimulation& sim, const entity::CharacterState& healer, const entity::CharacterState& healed, int amount
    ) override {
        const int percent = sim.game.definition().combat.npcs.healThreatPercent;
        if (!threatOn(sim) || percent <= 0 || amount <= 0) return;
        auto mit = sim.mapNpcs.find(healer.position.mapId);
        if (mit == sim.mapNpcs.end()) return;
        for (auto& npc : mit->second) {
            if (!npc.isAlive() || (npc.targetEntityId != healed.id && !npc.threat.contains(healed.id))) continue;
            npc = withThreat(sim, npc, healer.id, amount * percent / 100);
        }
    }
};

} // namespace

std::vector<sim::WorldSimulationEvent> grappleCharacter(sim::WorldSimulation& sim, std::string_view characterId, int maxRange) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    const auto player = pit->second;
    if (!sim.systemOn(sim::optionalModuleKey(sim::OptionalModule::GRAPPLE))) {
        return {sim.tellPlayer(player, "Grappling is not enabled in this realm.", "WARNING")};
    }
    if (!player.isAlive(sim.game.lifeVitalId()) && !player.isGhost) return {};
    for (const auto& se : player.statusEffects) {
        if (se.preventsMovement()) return {};
    }
    if (sim.actionBlocked(cid, sim::PlayerActivity::MOVE)) return {};
    auto mit = sim.maps.find(player.position.mapId);
    if (mit == sim.maps.end()) return {};
    const auto& map = mit->second;
    const auto dir = spatial::directionPrimaryCardinal(player.position.direction);
    const auto origin = player.position.tileCoord();
    const int range = std::clamp(maxRange, 1, 16);
    const bool zLevelsOn = sim.modules.isEnabled(sim::OptionalModule::Z_LEVELS);
    const int dx = spatial::directionDx(dir);
    const int dy = spatial::directionDy(dir);

    auto prevCoord = origin;
    for (int step = 1; step <= range; ++step) {
        const spatial::TileCoord coord{origin.x + dx * step, origin.y + dy * step};
        if (!map.isInBounds(coord)) break;
        const auto* cell = map.getCell(coord);
        if (!cell) break;
        bool hasAnchor = cell->attribute.is<map::tile_attr::GrappleAnchor>();
        if (!hasAnchor) {
            for (const auto& ex : cell->extraAttributes) {
                if (ex.is<map::tile_attr::GrappleAnchor>()) { hasAnchor = true; break; }
            }
        }
        if (hasAnchor) {
            std::optional<spatial::TileCoord> landing;
            if (!cell->isBlocked()) landing = coord;
            else if (step > 1) landing = prevCoord;
            const auto* landingCell = landing.has_value() ? map.getCell(*landing) : nullptr;
            if (!landing.has_value() || !landingCell || landingCell->isBlocked()) {
                return {sim.tellPlayer(player, "Grapple landing is blocked.", "WARNING")};
            }
            bool occupiedByNpc = false;
            auto nit = sim.mapNpcs.find(map.id);
            if (nit != sim.mapNpcs.end()) {
                for (const auto& npc : nit->second) {
                    if (npc.isAlive() && sim.npcOccupiesTile(npc, landing->x, landing->y) && (!zLevelsOn || player.position.zLevel == 0)) {
                        occupiedByNpc = true;
                        break;
                    }
                }
            }
            if (occupiedByNpc || sim.isTileBlockedByObject(map.id, landing->x, landing->y)) {
                return {sim.tellPlayer(player, "Grapple landing is occupied.", "WARNING")};
            }
            auto updated = player;
            updated.position = spatial::WorldPosition::fromTile(
                map.id, landing->x, landing->y, player.position.direction, map.tileSize, player.position.zLevel
            );
            updated.lastMoveTick = sim.currentTick;
            sim.players[cid] = updated;
            return {
                sim::ev::SkillEffect{
                    map.id, coord.x, coord.y, "TETHER",
                    static_cast<float>(origin.x), static_cast<float>(origin.y),
                    static_cast<float>(coord.x), static_cast<float>(coord.y),
                    24.0f, 0, 9, ""
                },
                sim::ev::PlayerMoved{updated, map.id, map.id},
                sim::ev::CharacterUpdated{updated}
            };
        }
        prevCoord = coord;
    }
    return {sim.tellPlayer(player, "No grapple anchor in range.", "WARNING")};
}

std::shared_ptr<sim::SystemObject> makeGrappleSystem() {
    static auto inst = std::make_shared<GrappleSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeThreatSystem() {
    static auto inst = std::make_shared<ThreatSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
