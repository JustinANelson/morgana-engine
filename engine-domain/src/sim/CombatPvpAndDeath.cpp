#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cstdlib>

namespace morgana::domain::sim {

bool characterMayFlyOver(const WorldSimulation& sim, const map::MapDefinition& map) {
    return !sim.game.definition().guildWar.has_value() || sim.game.definition().guildWar->mapId != map.id;
}

entity::MapNpcInstance reflectOntoNpc(
    WorldSimulation& sim,
    const entity::MapNpcInstance& npc,
    const content::NpcDefinition& npcDef,
    const entity::CharacterState& defender,
    int damage,
    std::vector<WorldSimulationEvent>& out
) {
    const int back = damage * characterReflectPercent(defender) / 100;
    if (back <= 0 || !npc.isAlive()) return npc;
    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = npc.vitals.find(lifeId);
    if (vit == npc.vitals.end()) return npc;
    auto hurt = npc;
    hurt.vitals[lifeId] = stats::VitalState{std::max(0, vit->second.cur - back), vit->second.max};
    out.push_back(ev::FloatingTextEmitted{npc.mapId, npc.tileX, npc.tileY, "-" + std::to_string(back), "DAMAGE", "#38BDF8"});
    auto result = !hurt.isAlive(lifeId) ? handleNpcKilled(sim, hurt, npcDef, &defender, out) : hurt;
    out.push_back(ev::NpcUpdated{result});
    return result;
}

entity::CharacterState reflectOntoPlayer(
    WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::CharacterState& defender,
    int damage,
    std::vector<WorldSimulationEvent>& out
) {
    const int back = damage * characterReflectPercent(defender) / 100;
    if (back <= 0) return attacker;
    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = attacker.vitals.find(lifeId);
    if (vit == attacker.vitals.end()) return attacker;
    const int taken = std::min(back, std::max(0, vit->second.cur - 1));
    if (taken <= 0) return attacker;
    out.push_back(ev::FloatingTextEmitted{
        attacker.position.mapId, attacker.position.tileX, attacker.position.tileY,
        "-" + std::to_string(taken), "DAMAGE", "#38BDF8"
    });
    auto hurt = attacker;
    hurt.vitals[lifeId] = stats::VitalState{vit->second.cur - taken, vit->second.max};
    sim.players[hurt.id] = hurt;
    out.push_back(ev::CharacterUpdated{hurt});
    return hurt;
}

int withClassDamage(const WorldSimulation& sim, const entity::CharacterState& attacker, int damage) {
    const auto eq = game::EquipmentPassiveBonuses::resolve(attacker, sim.game.definition(), sim.items);
    const int totalPct = sim.game.definition().passiveOf(attacker.classId).damagePercent + eq.attackDamagePercent;
    return std::max(damage > 0 ? 1 : 0, game::ClassPassive::scale(damage, totalPct));
}

int projectileDamageOn(const WorldSimulation& sim, const entity::CharacterState& target, int damage) {
    return std::max(1, damage - armorOf(sim, target) / 2);
}

int armorOf(const WorldSimulation& sim, const entity::CharacterState& player) {
    const auto eq = game::EquipmentPassiveBonuses::resolve(player, sim.game.definition(), sim.items);
    const int rawArmor = player.equipment.totalArmorDefense(sim.items, sim.game.definition().gearRules()) + eq.armorDefenseBonus;
    return game::ClassPassive::scale(rawArmor, sim.game.definition().passiveOf(player.classId).armorPercent);
}

void applyPvpDamage(
    WorldSimulation& sim,
    const entity::CharacterState& attacker,
    const entity::CharacterState& defender,
    int rawDamage,
    bool isCrit,
    std::vector<WorldSimulationEvent>& out
) {
    const int classDamage = withClassDamage(sim, attacker, rawDamage);
    const int pvpPercent = sim.game.definition().combat.pvpDamagePercent;
    const int damage = (pvpPercent == 100 || classDamage <= 0)
        ? classDamage
        : std::max(1, static_cast<int>(static_cast<int64_t>(classDamage) * pvpPercent / 100));
    auto mit = sim.maps.find(defender.position.mapId);
    if (mit == sim.maps.end() || !map::mapMoralInfo(mit->second.moral).pvpEnabled) return;
    if (!sim.canAttackPlayer(attacker, defender)) return;
    sim.lastPvpCombatTick[attacker.id] = sim.currentTick;
    sim.lastPvpCombatTick[defender.id] = sim.currentTick;

    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = defender.vitals.find(lifeId);
    const int curLife = vit != defender.vitals.end() ? vit->second.cur : 0;
    const int maxLife = vit != defender.vitals.end() ? vit->second.max : 0;
    const int newLife = std::max(0, curLife - damage);
    auto updatedAttacker = attacker;
    auto updatedDefender = defender;
    updatedDefender.vitals[lifeId] = stats::VitalState{newLife, maxLife};

    out.push_back(ev::FloatingTextEmitted{
        defender.position.mapId, defender.position.tileX, defender.position.tileY,
        isCrit ? ("-" + std::to_string(damage) + "!") : ("-" + std::to_string(damage)),
        isCrit ? "CRIT_DAMAGE" : "DAMAGE",
        isCrit ? "#F97316" : "#EF4444"
    });

    updatedDefender = sim.afterStruck(updatedDefender, out);
    if (updatedDefender.isAlive(lifeId) && characterReflectPercent(updatedDefender) > 0) {
        updatedAttacker = reflectOntoPlayer(sim, updatedAttacker, updatedDefender, damage, out);
    }
    if (!updatedDefender.isAlive(lifeId)) {
        const auto& pkRules = sim.game.definition().combat.pk;
        const bool defenderIsInnocent = !defender.isRoguePk && (!pkRules.has_value() || defender.pkPoints < pkRules->redNameThreshold);
        if (mit->second.moral == map::MapMoral::OPEN_PVP && defenderIsInnocent) {
            updatedAttacker.pkPoints += pkRules.has_value() ? pkRules->pointsPerKill : 1;
            updatedAttacker.isRoguePk = true;
            sim.players[updatedAttacker.id] = updatedAttacker;
            out.push_back(ev::CharacterUpdated{updatedAttacker});
        }
        updatedDefender = handlePlayerDeath(sim, updatedDefender, &mit->second, out, attacker.id);
    }
    sim.players[updatedDefender.id] = updatedDefender;
    out.push_back(ev::CharacterUpdated{updatedDefender});
}

entity::CharacterState handlePlayerDeath(
    WorldSimulation& sim,
    const entity::CharacterState& player,
    const map::MapDefinition* map,
    std::vector<WorldSimulationEvent>& out,
    std::optional<std::string_view> killerPlayerId
) {
    if (auto arb = sim.arbitratedDeath(player, out); arb.has_value()) return *arb;
    if (killerPlayerId.has_value() && *killerPlayerId != player.id && sim.modules.isEnabled(OptionalModule::BOUNTIES)) {
        if (sim.delegates.onBountyPlayerKilled) {
            sim.delegates.onBountyPlayerKilled(sim, *killerPlayerId, player, out);
        }
    }
    const int oldMapId = player.position.mapId;
    sim.interruptActivities(player.id, out);
    auto currentInv = player.inventory;
    auto currentEquip = player.equipment;
    const auto& pkRules = sim.game.definition().combat.pk;
    const bool isBlackName = pkRules.has_value() && player.pkPoints >= pkRules->blackNameThreshold;
    const bool isRedName = pkRules.has_value() && player.pkPoints >= pkRules->redNameThreshold;

    if (map && map::mapMoralInfo(map->moral).dropItemsOnDeath) {
        auto& groundList = sim.mapGroundItems[map->id];
        bool dropped = false;
        for (auto& slot : currentInv.slots) {
            if (!slot.has_value()) continue;
            auto iit = sim.items.find(slot->itemId);
            if (iit != sim.items.end() && iit->second.boundOnPickup) continue;
            entity::MapGroundItem g;
            g.instanceId = sim.nextId("drop");
            g.mapId = map->id;
            g.tileX = player.position.tileX;
            g.tileY = player.position.tileY;
            g.stack = *slot;
            g.despawnAtTick = sim.currentTick + sim.game.definition().combat.groundItemDespawnTicks;
            groundList.push_back(std::move(g));
            slot.reset();
            dropped = true;
        }
        if (dropped) out.push_back(ev::GroundItemsChanged{map->id, groundList});
    }

    if (pkRules.has_value() && (isRedName || isBlackName) && map) {
        const int equipDropBp = isBlackName ? pkRules->blackEquipDropChanceBp : pkRules->redEquipDropChanceBp;
        if (equipDropBp > 0 && !currentEquip.equipped.empty()) {
            auto& groundList = sim.mapGroundItems[map->id];
            bool droppedEquip = false;
            for (auto it = currentEquip.equipped.begin(); it != currentEquip.equipped.end();) {
                auto iit = sim.items.find(it->second.itemId);
                if (iit != sim.items.end() && iit->second.boundOnPickup) { ++it; continue; }
                if (sim.rng->rollBasisPoints(equipDropBp)) {
                    entity::MapGroundItem g;
                    g.instanceId = sim.nextId("drop");
                    g.mapId = map->id;
                    g.tileX = player.position.tileX;
                    g.tileY = player.position.tileY;
                    g.stack = it->second;
                    g.despawnAtTick = sim.currentTick + sim.game.definition().combat.groundItemDespawnTicks;
                    groundList.push_back(std::move(g));
                    it = currentEquip.equipped.erase(it);
                    droppedEquip = true;
                } else {
                    ++it;
                }
            }
            if (droppedEquip) out.push_back(ev::GroundItemsChanged{map->id, groundList});
        }
    }

    const auto& ghostOpt = sim.game.definition().ghost;
    const bool ghostEnabled = ghostOpt.has_value() && ghostOpt->enabled;
    std::string wearNotice;
    const int wearPoints = ghostEnabled ? ghostOpt->deathWearPoints : 0;
    if (wearPoints > 0 && sim.game.definition().durability.has_value() &&
        sim.game.definition().durability->enabled && !currentEquip.equipped.empty()) {
        for (auto& [_, st] : currentEquip.equipped) {
            st.durability = std::max(0, st.durability - wearPoints);
        }
        wearNotice = " Your worn gear lost " + std::to_string(wearPoints) + " durability.";
    }

    auto cit = sim.classes.find(player.classId);
    const bool sentToJail = pkRules.has_value() && (isRedName || isBlackName) &&
                            pkRules->jailMapId > 0 && sim.maps.count(pkRules->jailMapId) > 0;
    const bool safeInPlace = map && map::mapMoralInfo(map->moral).safeRespawnInPlace;
    const int respawnMapId = sentToJail ? pkRules->jailMapId
        : (safeInPlace ? oldMapId : (cit != sim.classes.end() ? cit->second.startMapId : 1));
    auto dmit = sim.maps.find(respawnMapId);
    const map::MapDefinition* destMap = dmit != sim.maps.end() ? &dmit->second : map;
    const int respawnX = sentToJail ? pkRules->jailX
        : (safeInPlace ? player.position.tileX : (cit != sim.classes.end() ? cit->second.startX : 12));
    const int respawnY = sentToJail ? pkRules->jailY
        : (safeInPlace ? player.position.tileY : (cit != sim.classes.end() ? cit->second.startY : 9));

    if (sentToJail) {
        out.push_back(ev::ChatEmitted{
            "SYSTEM", respawnMapId, "server", "System",
            player.id, "Your PK crimes landed you in PK Jail!", false, "#E2E8F0", std::nullopt
        });
    }

    if (ghostEnabled && !sentToJail && !safeInPlace) {
        const auto& lifeId = sim.game.lifeVitalId();
        auto ghost = player;
        ghost.inventory = currentInv;
        ghost.equipment = currentEquip;
        ghost.statusEffects.clear();
        ghost.castingSpellId.reset();
        ghost.castFinishTick = 0;
        ghost.castTotalTicks = 0;
        ghost.castTargetEntityId.reset();
        ghost.castTargetTileX = 0;
        ghost.castTargetTileY = 0;
        auto vit = ghost.vitals.find(lifeId);
        ghost.vitals[lifeId] = stats::VitalState{0, vit != ghost.vitals.end() ? vit->second.max : 1};
        ghost.isGhost = true;
        ghost.ghostSinceTick = sim.currentTick;
        out.push_back(ev::PlayerDied{player.id, oldMapId});
        std::string selfRevive;
        if (ghostOpt->selfReviveAfterTicks > 0) {
            selfRevive = " Type /revive after " +
                std::to_string(ghostOpt->selfReviveAfterTicks / sim.game.definition().tickRateHz()) +
                " seconds to get back up where you fell.";
        }
        out.push_back(sim.tellPlayer(
            ghost,
            "You have died." + wearNotice + selfRevive + " Find a healer to revive you, or type /release to return to town.",
            "WARN"
        ));
        return ghost;
    }

    auto pre = player;
    pre.inventory = currentInv;
    pre.equipment = currentEquip;
    auto respawned = respawnedAt(sim, pre, respawnMapId, respawnX, respawnY, destMap);
    out.push_back(ev::PlayerDied{player.id, oldMapId});
    out.push_back(ev::PlayerMoved{respawned, oldMapId, respawned.position.mapId});
    sim.players[respawned.id] = respawned;
    if (sim.delegates.fireCommonEvents) {
        sim.delegates.fireCommonEvents(sim, respawned.id, event::CommonEventTrigger::ON_DEATH, out, [](std::string_view) { return false; });
    }
    auto rit = sim.players.find(respawned.id);
    return rit != sim.players.end() ? rit->second : respawned;
}

entity::CharacterState respawnedAt(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    int mapId,
    int tileX,
    int tileY,
    const map::MapDefinition* destMap
) {
    auto r = player;
    r.statusEffects.clear();
    r.castingSpellId.reset();
    r.castFinishTick = 0;
    r.castTotalTicks = 0;
    r.castTargetEntityId.reset();
    r.castTargetTileX = 0;
    r.castTargetTileY = 0;
    r.isGhost = false;
    r.ghostSinceTick = 0;
    const int w = destMap ? destMap->width : 24;
    const int h = destMap ? destMap->height : 18;
    const int ts = destMap ? destMap->tileSize : spatial::WorldPosition::kDefaultTileSize;
    r.position = spatial::WorldPosition::fromTile(
        mapId, std::clamp(tileX, 0, std::max(0, w - 1)), std::clamp(tileY, 0, std::max(0, h - 1)),
        spatial::Direction::DOWN, ts
    );
    return r.recalculateVitals(sim.game.toCore(), sim.items, true);
}

std::vector<WorldSimulationEvent> selfReviveImpl(WorldSimulation& sim, std::string_view characterId) {
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end() || !pit->second.isGhost) return {};
    const auto& ghost = pit->second;
    const auto& cfg = sim.game.definition().ghost;
    if (!cfg.has_value() || !cfg->enabled || cfg->selfReviveAfterTicks <= 0) {
        return {sim.tellPlayer(ghost, "You need a healer, or /release to go home.", "WARN")};
    }
    const int64_t left = cfg->selfReviveAfterTicks - (sim.currentTick - ghost.ghostSinceTick);
    if (left > 0) {
        const int hz = sim.game.definition().tickRateHz();
        return {sim.tellPlayer(ghost, "You can get up in " + std::to_string((left + hz - 1) / hz) + " seconds.", "INFO")};
    }
    std::vector<WorldSimulationEvent> out;
    reviveGhost(sim, ghost, cfg->selfRevivePercent, out);
    return out;
}

std::vector<WorldSimulationEvent> releaseGhostImpl(WorldSimulation& sim, std::string_view characterId) {
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end() || !pit->second.isGhost) return {};
    const auto ghost = pit->second;
    auto cit = sim.classes.find(ghost.classId);
    const int mapId = cit != sim.classes.end() ? cit->second.startMapId : 1;
    const int sx = cit != sim.classes.end() ? cit->second.startX : 12;
    const int sy = cit != sim.classes.end() ? cit->second.startY : 9;
    auto mit = sim.maps.find(mapId);
    const auto home = respawnedAt(sim, ghost, mapId, sx, sy, mit != sim.maps.end() ? &mit->second : nullptr);
    sim.players[std::string(characterId)] = home;
    return {ev::PlayerMoved{home, ghost.position.mapId, home.position.mapId}, ev::CharacterUpdated{home}};
}

void reviveGhost(
    WorldSimulation& sim,
    const entity::CharacterState& target,
    int percent,
    std::vector<WorldSimulationEvent>& out
) {
    const auto& lifeId = sim.game.lifeVitalId();
    auto vit = target.vitals.find(lifeId);
    if (vit == target.vitals.end()) return;
    const int maxHp = std::max(1, vit->second.max);
    const int hp = static_cast<int>(std::clamp<int64_t>(
        static_cast<int64_t>(vit->second.max) * std::clamp(percent, 1, 100) / 100, 1, maxHp
    ));
    auto revived = target;
    revived.isGhost = false;
    revived.ghostSinceTick = 0;
    revived.vitals[lifeId] = stats::VitalState{hp, vit->second.max};
    sim.players[revived.id] = revived;
    out.push_back(ev::FloatingTextEmitted{
        revived.position.mapId, revived.position.tileX, revived.position.tileY, "Revived", "HEAL", "#22C55E"
    });
    out.push_back(ev::CharacterUpdated{revived});
}

WorldSimulationEvent moduleDisabledNotice(const entity::CharacterState& player, OptionalModule module) {
    return ev::FloatingTextEmitted{
        player.position.mapId, player.position.tileX, player.position.tileY,
        std::string(optionalModuleInfo(module).displayName) + " disabled",
        "MISS_DODGE", "#94A3B8"
    };
}

void chargeXpGauge(WorldSimulation& sim, std::string_view characterId) {
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) return;
    auto updated = pit->second;
    bool changed = false;
    if (sim.game.definition().xpGauge.has_value() && sim.game.definition().xpGauge->enabled) {
        const auto& gauge = *sim.game.definition().xpGauge;
        auto vit = updated.vitals.find(gauge.vitalId);
        if (vit != updated.vitals.end() && gauge.gainPerKill > 0) {
            vit->second.cur = std::min(vit->second.max, vit->second.cur + gauge.gainPerKill);
            changed = true;
        }
    }
    for (auto& eff : updated.statusEffects) {
        if (eff.id.starts_with("spell-")) {
            const std::string num = eff.id.substr(6);
            int spellId = 0;
            bool ok = !num.empty();
            for (unsigned char c : num) {
                if (c < '0' || c > '9') { ok = false; break; }
                spellId = spellId * 10 + (c - '0');
            }
            if (ok) {
                auto sit = sim.spells.find(spellId);
                if (sit != sim.spells.end() && sit->second.killExtendTicks > 0) {
                    eff.remainingTicks += sit->second.killExtendTicks;
                    changed = true;
                }
            }
        }
    }
    if (changed) pit->second = updated;
}

std::optional<int> rollOffHandStrike(
    WorldSimulation& sim,
    std::string_view characterId,
    const std::map<std::string, int>& attackerAttrs,
    const std::map<std::string, int>& defenderAttrs,
    int64_t armor
) {
    const auto& dw = sim.game.definition().dualWield;
    if (!dw.has_value()) return std::nullopt;
    auto pit = sim.players.find(std::string(characterId));
    if (pit == sim.players.end()) return std::nullopt;
    const auto& player = pit->second;
    if (!dw->allows(player.classId)) return std::nullopt;
    const auto rules = sim.game.definition().gearRules();
    const auto offStack = player.equipment.getActiveOffHandWeapon(sim.items, rules);
    if (!offStack.has_value()) return std::nullopt;
    auto iit = sim.items.find(offStack->itemId);
    if (iit == sim.items.end()) return std::nullopt;
    if (!sim.rng->rollBasisPoints(dw->strikeChancePercent * 100)) return std::nullopt;
    const int64_t raw = sim.game.meleeDamage(
        attackerAttrs, defenderAttrs,
        static_cast<int64_t>(player.equipment.weaponDamageOf(*offStack, sim.items, rules)),
        armor, false
    );
    const int profMult = weaponProficiencyDamageMultiplierPercent(sim, player, iit->second.weaponType);
    return std::max(1, static_cast<int>(raw * dw->damagePercent / 100 * profMult / 100));
}

} // namespace morgana::domain::sim
