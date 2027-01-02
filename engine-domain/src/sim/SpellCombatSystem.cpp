#include "morgana/domain/sim/CombatOps.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace morgana::domain::sim {

namespace {

std::string toUpperAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::toupper(c)));
    return out;
}

std::string capitalizeFirst(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

bool isSupportAlly(const entity::CharacterState& caster, const entity::CharacterState& other) {
    return other.id == caster.id ||
           (caster.partyId.has_value() && caster.partyId == other.partyId) ||
           (caster.guildId.has_value() && caster.guildId == other.guildId);
}

entity::CharacterState pickAllySpellTarget(
    const WorldSimulation& sim,
    const entity::CharacterState& caster,
    const content::SpellDefinition& spell,
    std::optional<std::string_view> targetEntityId
) {
    const auto& lifeId = sim.game.lifeVitalId();
    const int reach = std::max(1, spell.rangeTiles);
    std::vector<entity::CharacterState> inRange;
    for (const auto& [_, p] : sim.players) {
        if (p.position.mapId == caster.position.mapId && p.isAlive(lifeId) && isSupportAlly(caster, p) &&
            p.position.tileCoord().chebyshevDistanceTo(caster.position.tileCoord()) <= reach) {
            inRange.push_back(p);
        }
    }
    if (targetEntityId.has_value()) {
        for (const auto& p : inRange) {
            if (p.id == *targetEntityId) return p;
        }
    }
    if (spell.cleanses) {
        const entity::CharacterState* best = nullptr;
        int bestCount = 0;
        for (const auto& p : inRange) {
            int neg = 0;
            for (const auto& e : p.statusEffects) if (stats::isNegativeStatus(e.type)) ++neg;
            if (neg == 0) continue;
            if (!best || neg > bestCount || (neg == bestCount && p.id < best->id)) {
                best = &p;
                bestCount = neg;
            }
        }
        return best ? *best : caster;
    }
    if (!spell.isHealing) return caster;
    auto missing = [&](const entity::CharacterState& c) -> double {
        auto vit = c.vitals.find(lifeId);
        if (vit == c.vitals.end() || vit->second.max <= 0) return 0.0;
        return 1.0 - static_cast<double>(vit->second.cur) / static_cast<double>(vit->second.max);
    };
    const entity::CharacterState* best = nullptr;
    double bestMissing = 0.0;
    for (const auto& p : inRange) {
        const double m = missing(p);
        if (m <= 0.0) continue;
        if (!best || m > bestMissing || (m == bestMissing && p.id < best->id)) {
            best = &p;
            bestMissing = m;
        }
    }
    return best ? *best : caster;
}

void applySpellEffectToPlayer(
    WorldSimulation& sim,
    const entity::CharacterState& caster,
    const entity::CharacterState& target,
    const content::SpellDefinition& spell,
    const std::map<std::string, int>& casterAttrs,
    std::vector<WorldSimulationEvent>& out
) {
    auto updated = target;
    const auto targetAttrs = target.effectiveAttributes(sim.game.toCore(), sim.items);
    int power = std::max(1, static_cast<int>(sim.game.spellOutput(
        casterAttrs, targetAttrs, spell.basePower, spell.scales, spell.isHealing
    )));
    if (spell.isHealing) {
        power = std::max(1, game::ClassPassive::scale(power, sim.game.definition().passiveOf(caster.classId).healingPercent));
        const auto& lifeId = sim.game.lifeVitalId();
        if (auto vit = updated.vitals.find(lifeId); vit != updated.vitals.end()) {
            const int before = vit->second.cur;
            vit->second = vit->second.heal(power);
            sim.afterHealed(caster, target, std::max(0, vit->second.cur - before));
        }
        out.push_back(ev::FloatingTextEmitted{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            "+" + std::to_string(power), "HEAL", "#22C55E"
        });
    }
    if (spell.cleanses) {
        const size_t before = updated.statusEffects.size();
        updated.statusEffects.erase(
            std::remove_if(updated.statusEffects.begin(), updated.statusEffects.end(),
                [](const stats::ActiveStatusEffect& e) { return stats::isNegativeStatus(e.type); }),
            updated.statusEffects.end()
        );
        if (updated.statusEffects.size() != before) {
            out.push_back(ev::FloatingTextEmitted{
                updated.position.mapId, updated.position.tileX, updated.position.tileY,
                "Cleansed", "HEAL", "#38BDF8"
            });
        }
    }
    if (spell.statusEffectType.has_value() && spell.statusDurationTicks > 0) {
        std::map<std::string, int> mod;
        if (*spell.statusEffectType == stats::StatusEffectType::STAT_BUFF) {
            for (const auto& a : sim.game.definition().attributes) mod[a.id] = spell.statusMagnitude;
        } else if (*spell.statusEffectType == stats::StatusEffectType::STAT_DEBUFF) {
            for (const auto& a : sim.game.definition().attributes) mod[a.id] = -spell.statusMagnitude;
        }
        const std::string effId = "spell-" + std::to_string(spell.id);
        updated.statusEffects.erase(
            std::remove_if(updated.statusEffects.begin(), updated.statusEffects.end(),
                [&](const stats::ActiveStatusEffect& e) { return e.id == effId; }),
            updated.statusEffects.end()
        );
        updated.statusEffects.push_back(stats::ActiveStatusEffect{
            effId, *spell.statusEffectType, caster.id, spell.statusMagnitude, std::move(mod), spell.statusDurationTicks, 20, 20
        });
    }
    if (spell.animationId > 0) {
        out.push_back(ev::AnimationTriggered{
            updated.position.mapId, updated.position.tileX, updated.position.tileY,
            spell.animationId, "", caster.id, spell.id
        });
    }
    sim.players[updated.id] = updated;
}

void applySpellToNpc(
    WorldSimulation& sim,
    const entity::CharacterState& caster,
    const entity::MapNpcInstance& npcTarget,
    const content::SpellDefinition& spell,
    int amount,
    std::vector<WorldSimulationEvent>& out
) {
    auto mit = sim.mapNpcs.find(npcTarget.mapId);
    if (mit == sim.mapNpcs.end()) return;
    int idx = -1;
    for (size_t i = 0; i < mit->second.size(); ++i) {
        if (mit->second[i].instanceId == npcTarget.instanceId) { idx = static_cast<int>(i); break; }
    }
    if (idx < 0) return;
    auto currentNpc = mit->second[static_cast<size_t>(idx)];
    if (spell.statusEffectType.has_value() && spell.statusDurationTicks > 0) {
        const std::string effId = "spell-" + std::to_string(spell.id);
        currentNpc.statusEffects.erase(
            std::remove_if(currentNpc.statusEffects.begin(), currentNpc.statusEffects.end(),
                [&](const stats::ActiveStatusEffect& e) { return e.id == effId; }),
            currentNpc.statusEffects.end()
        );
        currentNpc.statusEffects.push_back(stats::ActiveStatusEffect{
            effId, *spell.statusEffectType, caster.id, spell.statusMagnitude, {}, spell.statusDurationTicks, 20, 20
        });
        mit->second[static_cast<size_t>(idx)] = currentNpc;
    }
    if (spell.animationId > 0) {
        out.push_back(ev::AnimationTriggered{currentNpc.mapId, currentNpc.tileX, currentNpc.tileY, spell.animationId, "", caster.id, spell.id});
    }
    applyDamageToNpc(sim, caster, currentNpc, amount, false, out);
}

void levelUpSpellOnUse(
    WorldSimulation& sim,
    std::string_view characterId,
    const entity::CharacterState& fallbackCaster,
    const content::SpellDefinition& spell,
    std::vector<WorldSimulationEvent>& out
) {
    const int spellLv = fallbackCaster.spellLevel(spell.id);
    if ((spell.baseDamagePercentPerLevel <= 0 && spell.powerPercentPerLevel <= 0 && spell.maxHitCount <= spell.hitCount) ||
        spell.castsPerLevel <= 0 || spellLv >= spell.maxSpellLevel) {
        return;
    }
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    auto latest = pit != sim.players.end() ? pit->second : fallbackCaster;
    const int nextUses = latest.spellUses[spell.id] + 1;
    const int needed = std::max(1, spell.castsPerLevel) * spellLv;
    if (nextUses >= needed) {
        const int newLv = spellLv + 1;
        out.push_back(sim.tellPlayer(latest, spell.name + " leveled up to Lv " + std::to_string(newLv) + "!", "GOOD"));
        latest.spellLevels[spell.id] = newLv;
        latest.spellUses[spell.id] = 0;
    } else {
        latest.spellUses[spell.id] = nextUses;
    }
    sim.players[cid] = latest;
    out.push_back(ev::CharacterUpdated{latest});
}

} // namespace

std::string classRestrictionMessage(
    const WorldSimulation& sim,
    std::string_view spellName,
    const std::set<int>& classReqIds
) {
    std::string names;
    for (int id : classReqIds) {
        auto cit = sim.classes.find(id);
        if (cit == sim.classes.end()) continue;
        if (!names.empty()) names += " / ";
        names += cit->second.name;
    }
    if (names.empty()) return "Your class cannot use " + std::string(spellName) + ".";
    return std::string(spellName) + " is only for " + names + ".";
}

int weaponProficiencyDamageMultiplierPercent(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    std::string_view weaponType
) {
    const auto& cfg = sim.game.definition().weaponProficiency;
    if (!cfg.has_value() || !cfg->enabled || weaponType.empty()) return 100;
    const int lv = std::min(player.weaponProficiencyLevel(weaponType), cfg->maxLevel);
    return 100 + cfg->bonusPermille(lv) / 10;
}

int64_t skillMasteryDamageMultiplierPercent(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    int skillId
) {
    if (!sim.systemOn(optionalModuleInfo(OptionalModule::MASTERY_TRAINING).configKey)) return 100;
    const auto& cfg = sim.game.definition().skillMastery;
    if (!cfg.has_value() || !cfg->enabled || skillId <= 0) return 100;
    const int lv = std::min(player.skillMasteryLevel(skillId), cfg->maxLevel);
    return 100 + cfg->bonusPermille(lv) / 10;
}

void registerWeaponHit(
    WorldSimulation& sim,
    std::string_view characterId,
    std::string_view weaponType,
    std::vector<WorldSimulationEvent>& out
) {
    sim.afterAttack(characterId, out);
    awardWeaponProficiencyHit(sim, characterId, weaponType, out);
}

void awardWeaponProficiencyHit(
    WorldSimulation& sim,
    std::string_view characterId,
    std::string_view weaponType,
    std::vector<WorldSimulationEvent>& out
) {
    const auto& cfg = sim.game.definition().weaponProficiency;
    if (!cfg.has_value() || !cfg->enabled || weaponType.empty()) return;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    auto player = pit->second;
    const int curLv = player.weaponProficiencyLevel(weaponType);
    if (curLv >= cfg->maxLevel) return;
    const int needed = cfg->toNext(curLv);
    const int nextHits = player.weaponProficiencyHitsFor(weaponType) + 1;
    std::string typeName = capitalizeFirst(std::string(weaponType));
    for (const auto& wt : cfg->weaponTypes) {
        if (wt.id == weaponType) { typeName = wt.name; break; }
    }
    const std::string wtKey(weaponType);
    if (nextHits >= needed) {
        const int newLv = curLv + 1;
        out.push_back(sim.tellPlayer(player, typeName + " Proficiency leveled up to Lv " + std::to_string(newLv) + "!", "GOOD"));
        out.push_back(ev::FloatingTextEmitted{
            player.position.mapId, player.position.tileX, player.position.tileY,
            typeName + " Lv." + std::to_string(newLv) + "!", "XP", "#FBBF24"
        });
        player.weaponProficiencyLevels[wtKey] = newLv;
        player.weaponProficiencyHits[wtKey] = 0;
    } else {
        player.weaponProficiencyHits[wtKey] = nextHits;
    }
    sim.players[cid] = player;
    out.push_back(ev::CharacterUpdated{player});
}

int computeSpellDamageToNpc(
    const WorldSimulation& sim,
    const entity::CharacterState& caster,
    const std::map<std::string, int>& casterAttrs,
    const entity::MapNpcInstance& npcTarget,
    const content::SpellDefinition& spell
) {
    auto dit = sim.npcs.find(npcTarget.npcId);
    std::map<std::string, int> npcAttrs;
    for (const auto& a : sim.game.definition().attributes) {
        if (dit != sim.npcs.end()) {
            auto ait = dit->second.attributes.find(a.id);
            npcAttrs[a.id] = ait != dit->second.attributes.end() ? ait->second : a.base;
        } else {
            npcAttrs[a.id] = a.base;
        }
    }
    if (spell.baseDamagePercent > 0) {
        const int spellLv = caster.spellLevel(spell.id);
        const auto rules = sim.game.definition().gearRules();
        const auto casterWeapon = caster.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
        const item::ItemDefinition* weaponDef = nullptr;
        if (casterWeapon.has_value()) {
            if (auto iit = sim.items.find(casterWeapon->itemId); iit != sim.items.end()) weaponDef = &iit->second;
        }
        const int64_t weaponDmg = static_cast<int64_t>(
            caster.equipment.weaponBaseDamage(casterWeapon.has_value() ? &(*casterWeapon) : nullptr, sim.items, rules) +
            caster.equipment.rolledAttackDamage(sim.items, rules)
        );
        int64_t ammoDmg = 0;
        if (weaponDef && weaponDef->requiredAmmoItemId > 0) {
            if (auto ait = sim.items.find(weaponDef->requiredAmmoItemId); ait != sim.items.end()) ammoDmg = ait->second.attackDamage;
        }
        const int pct = std::max(1, spell.baseDamagePercent + (spellLv - 1) * spell.baseDamagePercentPerLevel);
        const int64_t baseDmg = (weaponDef && weaponDef->weaponStyle == item::WeaponStyle::RANGED_BOW)
            ? sim.game.rangedDamage(casterAttrs, npcAttrs, weaponDmg, ammoDmg, 0, false)
            : sim.game.meleeDamage(casterAttrs, npcAttrs, weaponDmg, 0, false);
        const int profMult = weaponProficiencyDamageMultiplierPercent(sim, caster, weaponDef ? weaponDef->weaponType : "");
        return std::max(1, static_cast<int>(baseDmg * pct * profMult / 10'000));
    }
    const int64_t baseOut = sim.game.spellOutput(casterAttrs, npcAttrs, spell.basePower, spell.scales, spell.isHealing);
    const int spellLv = caster.spellLevel(spell.id);
    const int64_t lvMult = 100 + static_cast<int64_t>(std::max(0, spellLv - 1)) * spell.powerPercentPerLevel;
    return std::max(1, static_cast<int>(baseOut * lvMult / 100));
}

std::vector<WorldSimulationEvent> playerCastSpellImpl(
    WorldSimulation& sim,
    std::string_view characterId,
    int spellId,
    std::optional<std::string_view> targetEntityId,
    int targetTileX,
    int targetTileY
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {};
    auto caster = pit->second;
    if (!caster.isAlive(sim.game.lifeVitalId())) return {};
    for (const auto& eff : caster.statusEffects) if (eff.preventsActions()) return {};
    if (sim.actionBlocked(characterId, PlayerActivity::CAST)) return {};

    auto sit = sim.spells.find(spellId);
    if (sit == sim.spells.end()) return {};
    const auto& spell = sit->second;
    if (spell.targetType == content::SpellTargetType::DIRECTIONAL_PROJECTILE &&
        !sim.modules.isEnabled(OptionalModule::PROJECTILES)) {
        return {moduleDisabledNotice(caster, OptionalModule::PROJECTILES)};
    }
    if (caster.level < spell.levelReq) {
        return {sim.tellPlayer(caster, spell.name + " requires Lv " + std::to_string(spell.levelReq) + ".", "WARN")};
    }
    if (!spell.classReqIds.empty() && spell.classReqIds.count(caster.classId) == 0) {
        return {sim.tellPlayer(caster, classRestrictionMessage(sim, spell.name, spell.classReqIds), "WARN")};
    }
    if (auto ref = sim.spellRefusal(caster, spell); ref.has_value()) {
        return {sim.tellPlayer(caster, *ref, "WARN")};
    }
    const auto rules = sim.game.definition().gearRules();
    const auto eqWep = caster.equipment.getActive(item::EquipmentSlot{"WEAPON"}, rules);
    std::string eqWepType;
    if (eqWep.has_value()) {
        if (auto iit = sim.items.find(eqWep->itemId); iit != sim.items.end()) eqWepType = iit->second.weaponType;
    }
    if (!spell.weaponTypeReqs.empty() && spell.weaponTypeReqs.count(eqWepType) == 0) {
        std::string needed;
        for (const auto& id : spell.weaponTypeReqs) {
            std::string label = capitalizeFirst(id);
            if (sim.game.definition().weaponProficiency.has_value()) {
                for (const auto& wt : sim.game.definition().weaponProficiency->weaponTypes) {
                    if (wt.id == id) { label = wt.name; break; }
                }
            }
            if (!needed.empty()) needed += " or ";
            needed += label;
        }
        return {sim.tellPlayer(caster, spell.name + " requires a " + needed + " equipped.", "WARN")};
    }
    if (spell.weaponProficiencyLevelReq > 0 && sim.game.definition().weaponProficiency.has_value() &&
        sim.game.definition().weaponProficiency->enabled) {
        if (eqWepType.empty() || caster.weaponProficiencyLevel(eqWepType) < spell.weaponProficiencyLevelReq) {
            return {sim.tellPlayer(caster, spell.name + " requires weapon proficiency Lv " + std::to_string(spell.weaponProficiencyLevelReq) + ".", "WARN")};
        }
    }
    if (auto cdit = caster.spellCooldowns.find(spellId); cdit != caster.spellCooldowns.end() && sim.currentTick < cdit->second) {
        return {};
    }
    if (caster.isCasting()) return {};

    auto newVitals = caster.vitals;
    for (const auto& [vitalId, cost] : spell.costs) {
        auto vit = newVitals.find(vitalId);
        if (vit == newVitals.end()) return {};
        if (vit->second.cur < cost) {
            return {sim.tellPlayer(caster, "Not enough " + toUpperAscii(vitalId) + " for " + spell.name + ".", "WARN")};
        }
        vit->second.cur -= cost;
    }

    if (spell.castTimeTicks > 0) {
        caster.vitals = std::move(newVitals);
        caster.castingSpellId = spellId;
        caster.castFinishTick = sim.currentTick + spell.castTimeTicks;
        caster.castTotalTicks = spell.castTimeTicks;
        caster.castTargetEntityId = targetEntityId.has_value() ? std::optional<std::string>(std::string(*targetEntityId)) : std::nullopt;
        caster.castTargetTileX = targetTileX;
        caster.castTargetTileY = targetTileY;
        sim.players[cid] = caster;
        return {
            ev::SpellCastStarted{cid, spellId, caster.position.mapId, spell.castTimeTicks},
            ev::CharacterUpdated{caster}
        };
    }

    caster.vitals = std::move(newVitals);
    caster.spellCooldowns[spellId] = sim.currentTick + spell.cooldownTicks;
    sim.players[cid] = caster;

    std::vector<WorldSimulationEvent> out;
    out.push_back(ev::SpellCooldownStarted{cid, spellId, spell.cooldownTicks});
    resolveSpellEffect(sim, caster, spell, targetEntityId, targetTileX, targetTileY, out);
    auto liveIt = sim.players.find(cid);
    out.push_back(ev::CharacterUpdated{liveIt != sim.players.end() ? liveIt->second : caster});
    return out;
}

void resolveSpellEffect(
    WorldSimulation& sim,
    const entity::CharacterState& caster,
    const content::SpellDefinition& spell,
    std::optional<std::string_view> targetEntityId,
    int targetTileX,
    int targetTileY,
    std::vector<WorldSimulationEvent>& out
) {
    auto activeCaster = caster;
    const std::string cid = activeCaster.id;
    const int mapId = activeCaster.position.mapId;
    const auto casterAttrs = activeCaster.effectiveAttributes(sim.game.toCore(), sim.items);
    const auto& lifeId = sim.game.lifeVitalId();
    out.push_back(ev::SpellCast{cid, spell.id, mapId});

    std::map<std::string, int> defaultTarget;
    for (const auto& a : sim.game.definition().attributes) defaultTarget[a.id] = a.base;

    auto weaponTypeOf = [&](const entity::CharacterState& c) -> std::string {
        auto w = c.equipment.getEquipped(item::EquipmentSlot{"WEAPON"});
        if (!w.has_value()) return {};
        auto iit = sim.items.find(w->itemId);
        return iit != sim.items.end() ? iit->second.weaponType : std::string{};
    };

    switch (spell.targetType) {
        case content::SpellTargetType::WARP: {
            auto warped = sim.warpedPlayer(activeCaster, spell.warpMapId, spell.warpX, spell.warpY, spatial::Direction::DOWN, out);
            if (warped.has_value()) {
                const int oldMap = activeCaster.position.mapId;
                activeCaster = *warped;
                sim.players[cid] = activeCaster;
                out.push_back(ev::PlayerMoved{activeCaster, oldMap, activeCaster.position.mapId});
                if (sim.delegates.fireMapEntryEvents) sim.delegates.fireMapEntryEvents(sim, cid, out);
            }
            break;
        }
        case content::SpellTargetType::SELF: {
            if (spell.revivePercent > 0) {
                const int reach = std::max(1, spell.rangeTiles);
                const entity::CharacterState* ghost = nullptr;
                int bestDist = 0;
                for (const auto& [_, p] : sim.players) {
                    if (!p.isGhost || p.id == activeCaster.id || p.position.mapId != mapId) continue;
                    const int d = p.position.tileCoord().chebyshevDistanceTo(activeCaster.position.tileCoord());
                    if (d > reach) continue;
                    if (targetEntityId.has_value() && p.id == *targetEntityId) { ghost = &p; break; }
                    if (!ghost || d < bestDist || (d == bestDist && p.id < ghost->id)) {
                        ghost = &p;
                        bestDist = d;
                    }
                }
                if (!ghost) {
                    out.push_back(sim.tellPlayer(activeCaster, "There is no fallen player in range to revive.", "WARN"));
                } else {
                    const auto g = *ghost;
                    reviveGhost(sim, g, spell.revivePercent, out);
                    out.push_back(sim.tellPlayer(g, activeCaster.name + " revived you.", "INFO"));
                }
            } else if (spell.groupTarget) {
                const int reach = std::max(1, spell.rangeTiles);
                std::vector<entity::CharacterState> group;
                for (const auto& [_, p] : sim.players) {
                    if (p.position.mapId == mapId && p.isAlive(lifeId) && isSupportAlly(activeCaster, p) &&
                        p.position.tileCoord().chebyshevDistanceTo(activeCaster.position.tileCoord()) <= reach) {
                        group.push_back(p);
                    }
                }
                for (const auto& m : group) {
                    auto live = sim.players.find(m.id);
                    applySpellEffectToPlayer(sim, activeCaster, live != sim.players.end() ? live->second : m, spell, casterAttrs, out);
                }
            } else {
                const auto recipient = spell.allyTargetable
                    ? pickAllySpellTarget(sim, activeCaster, spell, targetEntityId)
                    : activeCaster;
                applySpellEffectToPlayer(sim, activeCaster, recipient, spell, casterAttrs, out);
            }
            break;
        }
        case content::SpellTargetType::DIRECTIONAL_PROJECTILE: {
            std::optional<spatial::TileCoord> aimCoord;
            if (targetTileX > 0 || targetTileY > 0) {
                aimCoord = spatial::TileCoord{targetTileX, targetTileY};
            } else if (targetEntityId.has_value()) {
                if (auto tp = sim.players.find(std::string(*targetEntityId)); tp != sim.players.end() && tp->second.position.mapId == mapId) {
                    aimCoord = tp->second.position.tileCoord();
                } else if (auto mit = sim.mapNpcs.find(mapId); mit != sim.mapNpcs.end()) {
                    for (const auto& n : mit->second) {
                        if (n.instanceId == *targetEntityId && n.isAlive()) { aimCoord = n.tileCoord(); break; }
                    }
                }
            }
            auto aimDir = activeCaster.position.direction;
            if (aimCoord.has_value() && !(*aimCoord == activeCaster.position.tileCoord())) {
                const int dx = aimCoord->x - activeCaster.position.tileX;
                const int dy = aimCoord->y - activeCaster.position.tileY;
                if (std::abs(dx) >= std::abs(dy)) aimDir = dx >= 0 ? spatial::Direction::RIGHT : spatial::Direction::LEFT;
                else aimDir = dy >= 0 ? spatial::Direction::DOWN : spatial::Direction::UP;
            }
            const int projPower = std::max(1, static_cast<int>(sim.game.spellOutput(casterAttrs, defaultTarget, spell.basePower, spell.scales, false)));
            entity::MapProjectile proj;
            proj.projectileId = sim.nextId("spellproj");
            proj.sourceEntityId = activeCaster.id;
            proj.isFromPlayer = true;
            proj.mapId = mapId;
            proj.currentTileX = activeCaster.position.tileX;
            proj.currentTileY = activeCaster.position.tileY;
            proj.direction = aimDir;
            proj.remainingTiles = std::max(2, spell.rangeTiles);
            proj.spriteId = std::max(1, spell.projectileSpriteId);
            proj.damage = projPower;
            proj.spellId = spell.id;
            proj.ticksPerTile = 1;
            proj.nextStepTick = sim.currentTick + 1;
            proj.pierce = spell.pierce;
            auto& list = sim.mapProjectiles[mapId];
            list.push_back(std::move(proj));
            out.push_back(ev::ProjectilesChanged{mapId, list});
            break;
        }
        case content::SpellTargetType::SINGLE_TARGET: {
            const int reach = std::max(1, spell.rangeTiles);
            auto findNearestHostile = [&]() -> std::optional<entity::MapNpcInstance> {
                auto mit = sim.mapNpcs.find(mapId);
                if (mit == sim.mapNpcs.end()) return std::nullopt;
                const entity::MapNpcInstance* best = nullptr;
                int bestDist = 0;
                for (const auto& n : mit->second) {
                    if (!n.isAlive() || !sim.isHostileNpc(n)) continue;
                    const int d = n.tileCoord().chebyshevDistanceTo(activeCaster.position.tileCoord());
                    if (d > reach) continue;
                    if (!best || d < bestDist || (d == bestDist && n.instanceId < best->instanceId)) {
                        best = &n; bestDist = d;
                    }
                }
                return best ? std::optional<entity::MapNpcInstance>(*best) : std::nullopt;
            };
            std::optional<entity::MapNpcInstance> currentTarget;
            if (auto mit = sim.mapNpcs.find(mapId); mit != sim.mapNpcs.end()) {
                for (const auto& n : mit->second) {
                    if (!n.isAlive() || !(spell.isHealing || sim.isHostileNpc(n))) continue;
                    if ((targetEntityId.has_value() && n.instanceId == *targetEntityId) ||
                        (targetTileX > 0 && targetTileY > 0 && sim.npcOccupiesTile(n, targetTileX, targetTileY))) {
                        currentTarget = n; break;
                    }
                }
                if (!currentTarget.has_value()) {
                    const int fx = activeCaster.position.tileX + spatial::directionDx(activeCaster.position.direction);
                    const int fy = activeCaster.position.tileY + spatial::directionDy(activeCaster.position.direction);
                    for (const auto& n : mit->second) {
                        if (n.isAlive() && (spell.isHealing || sim.isHostileNpc(n)) && sim.npcOccupiesTile(n, fx, fy)) {
                            currentTarget = n; break;
                        }
                    }
                }
                if (!currentTarget.has_value() && !spell.isHealing) currentTarget = findNearestHostile();
            }
            if (currentTarget.has_value()) {
                const int hits = spell.effectiveHitCount(activeCaster.spellLevel(spell.id));
                int landed = 0;
                for (int h = 0; h < hits; ++h) {
                    std::optional<entity::MapNpcInstance> liveTarget;
                    if (auto mit = sim.mapNpcs.find(mapId); mit != sim.mapNpcs.end()) {
                        for (const auto& n : mit->second) {
                            if (n.instanceId == currentTarget->instanceId && n.isAlive()) { liveTarget = n; break; }
                        }
                    }
                    if (!liveTarget.has_value() && !spell.isHealing) liveTarget = findNearestHostile();
                    if (!liveTarget.has_value()) break;
                    currentTarget = liveTarget;
                    const int outVal = computeSpellDamageToNpc(sim, activeCaster, casterAttrs, *liveTarget, spell);
                    applySpellToNpc(sim, activeCaster, *liveTarget, spell, outVal, out);
                    ++landed;
                }
                if (landed > 0) {
                    levelUpSpellOnUse(sim, cid, activeCaster, spell, out);
                    if (spell.baseDamagePercent > 0) {
                        const auto wt = weaponTypeOf(activeCaster);
                        if (!wt.empty()) registerWeaponHit(sim, cid, wt, out);
                    }
                }
            } else if (spell.isHealing) {
                applySpellEffectToPlayer(sim, activeCaster, activeCaster, spell, casterAttrs, out);
            }
            break;
        }
        case content::SpellTargetType::AOE_SELF_CENTERED:
        case content::SpellTargetType::AOE_TARGET_CENTERED:
        case content::SpellTargetType::GROUND_AOE: {
            const bool isGround = spell.targetType == content::SpellTargetType::GROUND_AOE;
            spatial::TileCoord center = activeCaster.position.tileCoord();
            if (isGround) {
                const int reach = std::max(1, spell.rangeTiles);
                const auto ct = activeCaster.position.tileCoord();
                spatial::TileCoord raw = (targetTileX > 0 || targetTileY > 0)
                    ? spatial::TileCoord{targetTileX, targetTileY}
                    : spatial::TileCoord{
                          ct.x + spatial::directionDx(activeCaster.position.direction) * std::min(reach, 3),
                          ct.y + spatial::directionDy(activeCaster.position.direction) * std::min(reach, 3)
                      };
                raw.x = std::clamp(raw.x, ct.x - reach, ct.x + reach);
                raw.y = std::clamp(raw.y, ct.y - reach, ct.y + reach);
                if (auto mit = sim.maps.find(mapId); mit != sim.maps.end()) {
                    raw.x = std::clamp(raw.x, 0, std::max(0, mit->second.width - 1));
                    raw.y = std::clamp(raw.y, 0, std::max(0, mit->second.height - 1));
                }
                center = raw;
            } else if (spell.targetType == content::SpellTargetType::AOE_TARGET_CENTERED) {
                if (targetEntityId.has_value()) {
                    if (auto mit = sim.mapNpcs.find(mapId); mit != sim.mapNpcs.end()) {
                        for (const auto& n : mit->second) {
                            if (sim.isHostileNpc(n) && n.instanceId == *targetEntityId) { center = n.tileCoord(); break; }
                        }
                    }
                } else if (targetTileX > 0 || targetTileY > 0) {
                    center = spatial::TileCoord{targetTileX, targetTileY};
                } else {
                    const int reach = std::max(1, spell.rangeTiles);
                    const entity::MapNpcInstance* best = nullptr;
                    int bestDist = 0;
                    if (auto mit = sim.mapNpcs.find(mapId); mit != sim.mapNpcs.end()) {
                        for (const auto& n : mit->second) {
                            if (!sim.isHostileNpc(n)) continue;
                            const int d = n.tileCoord().chebyshevDistanceTo(activeCaster.position.tileCoord());
                            if (d > reach) continue;
                            if (!best || d < bestDist || (d == bestDist && n.instanceId < best->instanceId)) {
                                best = &n; bestDist = d;
                            }
                        }
                    }
                    if (best) center = best->tileCoord();
                }
            }
            const int radius = std::max(1, spell.aoeRadiusTiles);
            if (isGround && spell.isHealing) {
                std::vector<entity::CharacterState> allies;
                for (const auto& [_, p] : sim.players) {
                    if (p.position.mapId == mapId && p.isAlive(lifeId) && isSupportAlly(activeCaster, p) &&
                        p.position.tileCoord().chebyshevDistanceTo(center) <= radius) {
                        allies.push_back(p);
                    }
                }
                if (spell.maxTargets > 0 && static_cast<int>(allies.size()) > spell.maxTargets) {
                    allies.resize(static_cast<size_t>(spell.maxTargets));
                }
                for (const auto& m : allies) {
                    auto live = sim.players.find(m.id);
                    applySpellEffectToPlayer(sim, activeCaster, live != sim.players.end() ? live->second : m, spell, casterAttrs, out);
                }
                if (allies.empty() && spell.animationId > 0) {
                    out.push_back(ev::AnimationTriggered{mapId, center.x, center.y, spell.animationId, "", activeCaster.id, spell.id});
                }
                if (!allies.empty()) levelUpSpellOnUse(sim, cid, activeCaster, spell, out);
            } else {
                std::vector<entity::MapNpcInstance> candidates;
                if (auto mit = sim.mapNpcs.find(mapId); mit != sim.mapNpcs.end()) {
                    for (const auto& n : mit->second) {
                        if (sim.isHostileNpc(n) && n.tileCoord().chebyshevDistanceTo(center) <= radius) {
                            candidates.push_back(n);
                        }
                    }
                }
                std::sort(candidates.begin(), candidates.end(), [&](const auto& a, const auto& b) {
                    const int da = a.tileCoord().chebyshevDistanceTo(center);
                    const int db = b.tileCoord().chebyshevDistanceTo(center);
                    return da != db ? da < db : a.instanceId < b.instanceId;
                });
                if (spell.maxTargets > 0 && static_cast<int>(candidates.size()) > spell.maxTargets) {
                    candidates.resize(static_cast<size_t>(spell.maxTargets));
                }
                for (const auto& t : candidates) {
                    const int outVal = computeSpellDamageToNpc(sim, activeCaster, casterAttrs, t, spell);
                    applySpellToNpc(sim, activeCaster, t, spell, outVal, out);
                }
                if (candidates.empty() && spell.animationId > 0) {
                    out.push_back(ev::AnimationTriggered{mapId, center.x, center.y, spell.animationId, "", activeCaster.id, spell.id});
                }
                if (!candidates.empty()) {
                    levelUpSpellOnUse(sim, cid, activeCaster, spell, out);
                    if (spell.baseDamagePercent > 0) {
                        const auto wt = weaponTypeOf(activeCaster);
                        if (!wt.empty()) registerWeaponHit(sim, cid, wt, out);
                    }
                }
            }
            break;
        }
    }
}

} // namespace morgana::domain::sim
