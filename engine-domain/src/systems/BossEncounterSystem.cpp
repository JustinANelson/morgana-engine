#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/CombatOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

const content::BossPhase* bossPhase(const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc) {
    auto nit = sim.npcs.find(npc.npcId);
    if (nit == sim.npcs.end() || !nit->second.encounter.has_value()) return nullptr;
    const auto& phases = nit->second.encounter->phases;
    if (phases.empty()) return nullptr;
    const size_t idx = static_cast<size_t>(std::clamp(npc.phaseIndex, 0, static_cast<int>(phases.size()) - 1));
    return &phases[idx];
}

int bossAttackPercent(const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc) {
    const auto* phase = bossPhase(sim, npc);
    if (!phase) return 100;
    int enrage = 100;
    if (npc.enraged) {
        auto nit = sim.npcs.find(npc.npcId);
        if (nit != sim.npcs.end() && nit->second.encounter.has_value()) enrage = nit->second.encounter->enrageAttackPercent;
    }
    return static_cast<int>((static_cast<int64_t>(phase->attackPercent) * enrage) / 100);
}

int bossMoveSpeedPercent(const sim::WorldSimulation& sim, const entity::MapNpcInstance& npc) {
    const auto* phase = bossPhase(sim, npc);
    if (!phase) return 100;
    int enrage = 100;
    if (npc.enraged) {
        auto nit = sim.npcs.find(npc.npcId);
        if (nit != sim.npcs.end() && nit->second.encounter.has_value()) enrage = nit->second.encounter->enrageMoveSpeedPercent;
    }
    return static_cast<int>((static_cast<int64_t>(phase->moveSpeedPercent) * enrage) / 100);
}

void clearBossAdds(sim::WorldSimulation& sim, int mapId, std::vector<sim::WorldSimulationEvent>& out) {
    auto mit = sim.mapNpcs.find(mapId);
    if (mit == sim.mapNpcs.end()) return;
    auto& list = mit->second;
    const auto& lifeId = sim.game.lifeVitalId();
    std::vector<entity::MapNpcInstance> kept;
    kept.reserve(list.size());
    for (const auto& n : list) {
        if (n.spawnSlotIndex < 0 && !n.ownerId.has_value() && n.instanceId.starts_with("add-")) {
            auto dead = n;
            auto vit = dead.vitals.find(lifeId);
            dead.vitals[lifeId] = stats::VitalState{0, vit != dead.vitals.end() ? vit->second.max : 1};
            dead.respawnAtTick = 0;
            out.push_back(sim::ev::NpcUpdated{dead});
        } else {
            kept.push_back(n);
        }
    }
    list = std::move(kept);
}

void summonAdd(
    sim::WorldSimulation& sim, const entity::MapNpcInstance& boss, int npcId,
    const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    auto nit = sim.npcs.find(npcId);
    if (nit == sim.npcs.end()) return;
    auto& list = sim.mapNpcs[map.id];
    std::set<std::pair<int, int>> taken;
    for (const auto& n : list) {
        if (n.isAlive()) taken.insert({n.tileX, n.tileY});
    }
    std::optional<std::pair<int, int>> spot;
    for (int r = 1; r <= 3 && !spot.has_value(); ++r) {
        for (int dx = -r; dx <= r && !spot.has_value(); ++dx) {
            for (int dy = -r; dy <= r && !spot.has_value(); ++dy) {
                const int x = boss.tileX + dx;
                const int y = boss.tileY + dy;
                const auto* cell = map.getCell(x, y);
                if (map.isInBounds(x, y) && !taken.contains({x, y}) && (!cell || !cell->isBlocked())) {
                    spot = {x, y};
                }
            }
        }
    }
    if (!spot.has_value()) return;
    entity::MapNpcInstance add;
    add.instanceId = sim.nextId("add");
    add.spawnSlotIndex = -1;
    add.npcId = npcId;
    add.mapId = map.id;
    add.tileX = spot->first;
    add.tileY = spot->second;
    add.homeX = spot->first;
    add.homeY = spot->second;
    add.vitals = sim.spawnVitalsForNpc(&nit->second, std::nullopt, boss.scale);
    add.scale = boss.scale;
    add.targetEntityId = boss.targetEntityId;
    list.push_back(add);
    out.push_back(sim::ev::NpcUpdated{add});
}

void resolveBossZone(
    sim::WorldSimulation& sim, const entity::MapNpcInstance& boss, const content::NpcDefinition& def,
    const entity::BossZone& zone, const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    auto sit = sim.spells.find(zone.spellId);
    if (sit == sim.spells.end()) return;
    const auto& spell = sit->second;
    const auto& lifeId = sim.game.lifeVitalId();
    const int attackPercent = bossAttackPercent(sim, boss);
    std::map<std::string, int> npcAttrs;
    for (const auto& a : sim.game.definition().attributes) {
        auto ait = def.attributes.find(a.id);
        npcAttrs[a.id] = ait != def.attributes.end() ? ait->second : a.base;
    }

    std::vector<std::string> victimIds;
    for (const auto& [pid, p] : sim.players) {
        if (p.position.mapId == map.id && p.isAlive(lifeId) &&
            std::max(std::abs(p.position.tileX - zone.centerX), std::abs(p.position.tileY - zone.centerY)) <= zone.radius) {
            victimIds.push_back(pid);
        }
    }
    for (const auto& pid : victimIds) {
        auto pit = sim.players.find(pid);
        if (pit == sim.players.end()) continue;
        auto hit = pit->second;
        const int64_t baseRaw = sim.game.spellOutput(
            npcAttrs, hit.effectiveAttributes(sim.game.toCore(), sim.items, sim.game.definition().gearRules()),
            spell.basePower, spell.scales, false
        );
        const int base = std::max(1, static_cast<int>(baseRaw));
        const int scalePct = boss.scale.has_value() ? boss.scale->attackPercent : 100;
        const int scaled = std::max(1, static_cast<int>((static_cast<int64_t>(base) * scalePct / 100) * attackPercent / 100));
        const int dmg = sim::actionDefence(sim, hit, zone.centerX, zone.centerY, scaled, out);
        auto vit = hit.vitals.find(lifeId);
        const int cur = vit != hit.vitals.end() ? vit->second.cur : 0;
        const int left = std::max(0, cur - dmg);
        hit.vitals[lifeId] = stats::VitalState{left, vit != hit.vitals.end() ? vit->second.max : left};
        out.push_back(sim::ev::FloatingTextEmitted{
            map.id, hit.position.tileX, hit.position.tileY, "-" + std::to_string(dmg), "DAMAGE", "#EF4444", std::nullopt
        });
        if (spell.statusEffectType.has_value() && spell.statusDurationTicks > 0) {
            stats::ActiveStatusEffect se;
            se.id = sim.nextId("status");
            se.type = *spell.statusEffectType;
            se.sourceEntityId = boss.instanceId;
            se.magnitude = spell.statusMagnitude;
            se.remainingTicks = spell.statusDurationTicks;
            se.tickInterval = 20;
            hit.statusEffects.push_back(se);
        }
        if (spell.animationId > 0) {
            out.push_back(sim::ev::AnimationTriggered{
                map.id, hit.position.tileX, hit.position.tileY, spell.animationId, "", boss.instanceId, spell.id
            });
        }
        hit = sim.afterStruck(hit, out);
        if (!hit.isAlive(lifeId)) hit = sim::handlePlayerDeath(sim, hit, &map, out);
        sim.players[hit.id] = hit;
        out.push_back(sim::ev::CharacterUpdated{hit});
    }
}

entity::MapNpcInstance tickBossEncounter(
    sim::WorldSimulation& sim, const entity::MapNpcInstance& boss,
    const content::NpcDefinition& def, const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
) {
    if (!def.encounter.has_value() || def.encounter->phases.empty()) return boss;
    const auto& encounter = *def.encounter;
    auto npc = boss;

    if (npc.zone.has_value() && sim.currentTick >= npc.zone->resolveTick) {
        const auto zone = *npc.zone;
        resolveBossZone(sim, npc, def, zone, map, out);
        npc.zone = std::nullopt;
    }

    auto vit = npc.vitals.find(sim.game.lifeVitalId());
    const int percent = (vit == npc.vitals.end() || vit->second.max <= 0) ? 100 : static_cast<int>((static_cast<int64_t>(vit->second.cur) * 100) / vit->second.max);
    int reached = 0;
    for (size_t i = 0; i < encounter.phases.size(); ++i) {
        if (percent <= encounter.phases[i].fromLifePercent) reached = static_cast<int>(i);
    }
    if (reached > npc.phaseIndex) {
        npc.phaseIndex = reached;
        const auto& phase = encounter.phases[static_cast<size_t>(reached)];
        if (!phase.announce.empty()) {
            out.push_back(sim::ev::ChatEmitted{
                "SYSTEM", map.id, npc.instanceId, def.name, std::nullopt, phase.announce, false, "#F87171", "WARNING"
            });
        }
        for (const int addId : phase.summonNpcIds) summonAdd(sim, npc, addId, map, out);
        out.push_back(sim::ev::NpcUpdated{npc});
        for (auto* o : sim.bossObservers) {
            if (sim.isOn(o)) o->onBossPhase(sim, npc, reached, out);
        }
    }

    if (npc.fightStartTick < 0 && npc.targetEntityId.has_value()) npc.fightStartTick = sim.currentTick;
    if (encounter.enrageAfterTicks > 0 && !npc.enraged && npc.fightStartTick >= 0 &&
        sim.currentTick - npc.fightStartTick >= encounter.enrageAfterTicks) {
        npc.enraged = true;
        out.push_back(sim::ev::ChatEmitted{
            "SYSTEM", map.id, npc.instanceId, def.name, std::nullopt,
            encounter.enrageAnnounce.empty() ? (def.name + " is enraged!") : encounter.enrageAnnounce,
            false, "#F87171", "WARNING"
        });
        out.push_back(sim::ev::NpcUpdated{npc});
        for (auto* o : sim.bossObservers) {
            if (sim.isOn(o)) o->onBossEnraged(sim, npc, out);
        }
    }

    if (npc.targetEntityId.has_value() && !npc.zone.has_value()) {
        auto pit = sim.players.find(*npc.targetEntityId);
        if (pit != sim.players.end() && pit->second.isAlive(sim.game.lifeVitalId()) && pit->second.position.mapId == map.id) {
            const auto& phase = encounter.phases[static_cast<size_t>(std::clamp(npc.phaseIndex, 0, static_cast<int>(encounter.phases.size()) - 1))];
            for (const auto& ability : phase.abilities) {
                auto rit = npc.abilityReadyTicks.find(ability.spellId);
                const int64_t readyAt = rit != npc.abilityReadyTicks.end() ? rit->second : 0;
                auto sit = sim.spells.find(ability.spellId);
                if (sim.currentTick >= readyAt && sit != sim.spells.end()) {
                    const int cx = (ability.shape == content::BossZoneShape::AROUND_SELF) ? npc.tileX : pit->second.position.tileX;
                    const int cy = (ability.shape == content::BossZoneShape::AROUND_SELF) ? npc.tileY : pit->second.position.tileY;
                    const std::string label = ability.warning.empty() ? sit->second.name : ability.warning;
                    out.push_back(sim::ev::BossTelegraph{map.id, cx, cy, ability.radiusTiles, ability.windUpTicks, label});
                    out.push_back(sim::ev::FloatingTextEmitted{
                        map.id, npc.tileX, npc.tileY, label.empty() ? "..." : label, "CAST", "#F87171", std::nullopt
                    });
                    npc.zone = entity::BossZone{cx, cy, ability.radiusTiles, sim.currentTick + std::max(1, ability.windUpTicks), ability.spellId};
                    npc.abilityReadyTicks[ability.spellId] = sim.currentTick + std::max(1, ability.cooldownTicks);
                    break;
                }
            }
        }
    }
    return npc;
}

class BossEncounterSystemImpl final : public sim::MonsterBehavior, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::BOSS_ENCOUNTERS); }

    void beforeMap(
        sim::WorldSimulation& sim, int mapId, const std::vector<entity::MapNpcInstance>& monsters,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        bool hasPotentialAdd = false;
        bool activeBoss = false;
        for (const auto& n : monsters) {
            if (n.spawnSlotIndex < 0 && !n.ownerId.has_value()) hasPotentialAdd = true;
            if (n.isAlive()) {
                auto nit = sim.npcs.find(n.npcId);
                if (nit != sim.npcs.end() && nit->second.encounter.has_value() &&
                    (n.targetEntityId.has_value() || n.phaseIndex > 0)) {
                    activeBoss = true;
                }
            }
        }
        if (hasPotentialAdd && !activeBoss) clearBossAdds(sim, mapId, out);
    }

    entity::MapNpcInstance step(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& npc, const content::NpcDefinition& def,
        const map::MapDefinition& map, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        return def.encounter.has_value() ? tickBossEncounter(sim, npc, def, map, out) : npc;
    }

    std::optional<game::EnemyVariantDefinition> adjustVariant(
        sim::WorldSimulation& sim, const entity::MapNpcInstance& npc,
        const std::optional<game::EnemyVariantDefinition>& variant
    ) override {
        if (!bossPhase(sim, npc)) return variant;
        const int attack = bossAttackPercent(sim, npc);
        const int move = bossMoveSpeedPercent(sim, npc);
        if (attack == 100 && move == 100) return variant;
        game::EnemyVariantDefinition base = variant.has_value() ? *variant : game::EnemyVariantDefinition{"phase", "", 0};
        base.attackPercent = base.attackPercent * attack / 100;
        base.moveSpeedPercent = base.moveSpeedPercent * move / 100;
        return base;
    }

    bool mayBeElite(sim::WorldSimulation& /*sim*/, const content::NpcDefinition& def) override {
        return !def.encounter.has_value();
    }

    int64_t killLockoutTicks(sim::WorldSimulation& /*sim*/, const content::NpcDefinition& def) override {
        return def.encounter.has_value() ? def.encounter->lockoutTicks : 0;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeBossEncounterSystem() {
    static auto inst = std::make_shared<BossEncounterSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
