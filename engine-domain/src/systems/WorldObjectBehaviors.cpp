#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <optional>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

int footprintChebyshev(const entity::WorldObject& obj, const game::WorldObjectKind& kind, int x, int y) noexcept {
    const int maxX = obj.tileX + std::max(1, kind.widthTiles) - 1;
    const int maxY = obj.tileY + std::max(1, kind.heightTiles) - 1;
    const int dx = (x < obj.tileX) ? (obj.tileX - x) : (x > maxX ? (x - maxX) : 0);
    const int dy = (y < obj.tileY) ? (obj.tileY - y) : (y > maxY ? (y - maxY) : 0);
    return std::max(dx, dy);
}

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    bool neg = false;
    if (s[0] == '-') { neg = true; i = 1; }
    else if (s[0] == '+') { i = 1; }
    if (i >= s.size()) return std::nullopt;
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        const char c = s[i];
        if (c < '0' || c > '9') return std::nullopt;
        val = val * 10 + (c - '0');
        if (val > static_cast<int64_t>(std::numeric_limits<int>::max()) + (neg ? 1LL : 0LL)) return std::nullopt;
    }
    return static_cast<int>(neg ? -val : val);
}

void tickTurret(
    sim::WorldSimulation& sim,
    const entity::WorldObject& obj,
    const game::WorldObjectKind& kind,
    const game::WorldObjectBehavior& behavior,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto mit = sim.mapNpcs.find(obj.mapId);
    if (mit == sim.mapNpcs.end()) return;
    auto& list = mit->second;
    const auto& lifeId = sim.game.lifeVitalId();

    int bestIdx = -1;
    int bestDist = 0;
    std::string bestId;
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        const auto& npc = list[static_cast<size_t>(i)];
        auto dit = sim.npcs.find(npc.npcId);
        if (dit == sim.npcs.end()) continue;
        if (!npc.isAlive(lifeId) || npc.ownerId.has_value()) continue;
        if (dit->second.behavior != content::NpcBehavior::ATTACK_ON_SIGHT &&
            dit->second.behavior != content::NpcBehavior::GUARD) {
            continue;
        }
        const int dist = footprintChebyshev(obj, kind, npc.tileX, npc.tileY);
        if (dist > behavior.rangeTiles) continue;
        if (bestIdx < 0 || dist < bestDist || (dist == bestDist && npc.instanceId < bestId)) {
            bestIdx = i;
            bestDist = dist;
            bestId = npc.instanceId;
        }
    }
    if (bestIdx < 0) return;
    auto updated = list[static_cast<size_t>(bestIdx)];
    auto dit = sim.npcs.find(updated.npcId);
    if (dit == sim.npcs.end()) return;
    auto vit = updated.vitals.find(lifeId);
    if (vit == updated.vitals.end()) return;
    const int dmg = std::max(1, behavior.damage);
    const int next = std::max(0, vit->second.cur - dmg);
    vit->second.cur = next;
    out.push_back(sim::ev::FloatingTextEmitted{
        obj.mapId, updated.tileX, updated.tileY, "-" + std::to_string(dmg), "DAMAGE", "#F59E0B"
    });
    if (behavior.animationId > 0) {
        out.push_back(sim::ev::AnimationTriggered{obj.mapId, updated.tileX, updated.tileY, behavior.animationId, "", "", 0});
    }
    if (!updated.isAlive(lifeId)) {
        const entity::CharacterState* owner = nullptr;
        if (obj.ownerCharacterId.has_value()) {
            auto pit = sim.players.find(*obj.ownerCharacterId);
            if (pit != sim.players.end()) owner = &pit->second;
        }
        updated = sim::handleNpcKilled(sim, updated, dit->second, owner, out);
    }
    list[static_cast<size_t>(bestIdx)] = updated;
    out.push_back(sim::ev::NpcUpdated{updated});
}

void tickAura(
    sim::WorldSimulation& sim,
    const entity::WorldObject& obj,
    const game::WorldObjectKind& kind,
    const game::WorldObjectBehavior& behavior,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const int delta = behavior.amount;
    if (delta == 0) return;
    const auto& lifeId = sim.game.lifeVitalId();
    const std::string vitalId = behavior.vitalId.empty() ? lifeId : behavior.vitalId;

    if (behavior.target == game::WorldObjectBehaviorTarget::kEnemies) {
        auto mit = sim.mapNpcs.find(obj.mapId);
        if (mit == sim.mapNpcs.end()) return;
        auto& list = mit->second;
        for (size_t i = 0; i < list.size(); ++i) {
            auto npc = list[i];
            auto dit = sim.npcs.find(npc.npcId);
            if (dit == sim.npcs.end()) continue;
            if (!npc.isAlive(lifeId) || npc.ownerId.has_value()) continue;
            if (dit->second.behavior != content::NpcBehavior::ATTACK_ON_SIGHT &&
                dit->second.behavior != content::NpcBehavior::GUARD) {
                continue;
            }
            if (footprintChebyshev(obj, kind, npc.tileX, npc.tileY) > behavior.rangeTiles) continue;
            auto vit = npc.vitals.find(vitalId);
            if (vit == npc.vitals.end()) continue;
            const int next = std::clamp(vit->second.cur + delta, 0, vit->second.max);
            if (next == vit->second.cur) continue;
            vit->second.cur = next;
            if (behavior.animationId > 0) {
                out.push_back(sim::ev::AnimationTriggered{obj.mapId, npc.tileX, npc.tileY, behavior.animationId, "", "", 0});
            }
            if (!npc.isAlive(lifeId)) {
                const entity::CharacterState* owner = nullptr;
                if (obj.ownerCharacterId.has_value()) {
                    auto pit = sim.players.find(*obj.ownerCharacterId);
                    if (pit != sim.players.end()) owner = &pit->second;
                }
                npc = sim::handleNpcKilled(sim, npc, dit->second, owner, out);
            }
            list[i] = npc;
            out.push_back(sim::ev::NpcUpdated{npc});
        }
        return;
    }

    const entity::CharacterState* owner = nullptr;
    if (obj.ownerCharacterId.has_value()) {
        auto oit = sim.players.find(*obj.ownerCharacterId);
        if (oit != sim.players.end()) owner = &oit->second;
    }
    std::vector<std::string> candidateIds;
    for (const auto& [pid, p] : sim.players) {
        if (p.position.mapId != obj.mapId || !p.isAlive(lifeId)) continue;
        if (footprintChebyshev(obj, kind, p.position.tileX, p.position.tileY) > behavior.rangeTiles) continue;
        bool match = false;
        if (behavior.target == game::WorldObjectBehaviorTarget::kOwner) {
            match = obj.ownerCharacterId.has_value() && pid == *obj.ownerCharacterId;
        } else if (behavior.target == game::WorldObjectBehaviorTarget::kAllies) {
            match = (obj.ownerCharacterId.has_value() && pid == *obj.ownerCharacterId) ||
                    (owner && owner->partyId.has_value() && p.partyId == owner->partyId) ||
                    (obj.ownerGuildId.has_value() && p.guildId == obj.ownerGuildId);
        } else if (behavior.target == game::WorldObjectBehaviorTarget::kPlayers) {
            match = true;
        }
        if (match) candidateIds.push_back(pid);
    }
    for (const auto& pid : candidateIds) {
        auto pit = sim.players.find(pid);
        if (pit == sim.players.end()) continue;
        auto vit = pit->second.vitals.find(vitalId);
        if (vit == pit->second.vitals.end()) continue;
        const int next = std::clamp(vit->second.cur + delta, 0, vit->second.max);
        if (next == vit->second.cur) continue;
        vit->second.cur = next;
        if (behavior.animationId > 0) {
            out.push_back(sim::ev::AnimationTriggered{
                obj.mapId, pit->second.position.tileX, pit->second.position.tileY, behavior.animationId, "", "", 0
            });
        }
        out.push_back(sim::ev::CharacterUpdated{pit->second});
    }
}

void tickProducer(
    sim::WorldSimulation& sim,
    const entity::WorldObject& obj,
    const game::WorldObjectKind& kind,
    const game::WorldObjectBehavior& behavior,
    std::vector<sim::WorldSimulationEvent>& out
) {
    int cur = 0;
    if (auto it = obj.data.find(behavior.outputKey); it != obj.data.end()) {
        if (auto parsed = parseIntStrict(it->second)) cur = *parsed;
    }
    if (cur >= behavior.outputCap) return;
    const int next = std::min(behavior.outputCap, cur + behavior.outputAmount);
    auto nextData = obj.data;
    nextData[behavior.outputKey] = std::to_string(next);
    if (next >= behavior.outputCap && !behavior.readyLook.empty() && kind.look(behavior.readyLook) != nullptr) {
        nextData[game::WorldObjectKind::kLookKey] = behavior.readyLook;
    }
    (void)worldStateSetData(sim, obj.id, nextData, out);
}

void tickDecay(
    sim::WorldSimulation& sim,
    const entity::WorldObject& obj,
    const game::WorldObjectBehavior& behavior,
    std::vector<sim::WorldSimulationEvent>& out
) {
    const int dmg = std::max(1, behavior.damage);
    if (obj.hp <= dmg) {
        (void)worldStateRemove(sim, obj.id, "decayed", out);
    } else {
        (void)worldStateDamage(sim, obj.id, dmg, out);
    }
}

} // namespace

void runObjectBehavior(
    sim::WorldSimulation& sim,
    const entity::WorldObject& obj,
    const game::WorldObjectKind& kind,
    const game::WorldObjectBehavior& behavior,
    std::vector<sim::WorldSimulationEvent>& out
) {
    if (behavior.kind == game::WorldObjectBehaviorKind::kTurret) {
        tickTurret(sim, obj, kind, behavior, out);
    } else if (behavior.kind == game::WorldObjectBehaviorKind::kAura) {
        tickAura(sim, obj, kind, behavior, out);
    } else if (behavior.kind == game::WorldObjectBehaviorKind::kProducer) {
        tickProducer(sim, obj, kind, behavior, out);
    } else if (behavior.kind == game::WorldObjectBehaviorKind::kDecay) {
        tickDecay(sim, obj, behavior, out);
    }
}

} // namespace morgana::domain::systems
