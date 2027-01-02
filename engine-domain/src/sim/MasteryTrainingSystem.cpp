#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"

#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::sim {

namespace {

constexpr int64_t kMillisPerDay = 86'400'000LL;

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::string capitalizeFirst(std::string_view s) {
    std::string out(s);
    if (!out.empty()) out[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

const char* itemTypeName(item::ItemType t) noexcept {
    for (const auto& e : schema::EnumTraits<item::ItemType>::entries()) {
        if (e.value == t) return e.name;
    }
    return "";
}

int skillProgressForHit(
    const WorldSimulation& sim,
    const entity::CharacterState& player,
    const entity::MapNpcInstance& before,
    const game::SkillMasteryConfig& cfg
) {
    auto nit = sim.npcs.find(before.npcId);
    if (nit == sim.npcs.end()) return 0;
    const auto& lifeId = sim.game.lifeVitalId();
    auto bvit = before.vitals.find(lifeId);
    if (bvit == before.vitals.end()) return 0;
    int afterCur = 0;
    auto mit = sim.mapNpcs.find(before.mapId);
    if (mit != sim.mapNpcs.end()) {
        for (const auto& n : mit->second) {
            if (n.instanceId == before.instanceId) {
                if (n.isAlive()) {
                    auto avit = n.vitals.find(lifeId);
                    if (avit != n.vitals.end()) afterCur = avit->second.cur;
                }
                break;
            }
        }
    }
    const int dealt = std::max(0, bvit->second.cur - afterCur);
    if (dealt <= 0) return 0;
    const auto rv = sim.rolledVariant(before);
    const int baseLevel = rv.has_value() ? rv->effectiveLevel(nit->second.level) : nit->second.level;
    const int targetLevel = baseLevel + sim.npcLevelShift(before);
    return cfg.damageProgress(dealt, bvit->second.max, player.level, targetLevel);
}

} // namespace

void onActionCombatHitLanded(
    WorldSimulation& sim,
    std::string_view characterId,
    int actionSkillId,
    std::vector<WorldSimulationEvent>& out,
    const entity::MapNpcInstance* target
) {
    if (!sim.systemOn(optionalModuleKey(OptionalModule::MASTERY_TRAINING))) return;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    const auto player = pit->second;
    const auto* perks = sim.guildLevelPerks(player);
    const int guildPct = perks ? perks->masteryPercent : 0;

    int dealt = 1;
    if (target != nullptr) {
        const auto& lifeId = sim.game.lifeVitalId();
        auto bvit = target->vitals.find(lifeId);
        const int beforeCur = bvit != target->vitals.end() ? bvit->second.cur : 0;
        int afterCur = 0;
        auto mit = sim.mapNpcs.find(target->mapId);
        if (mit != sim.mapNpcs.end()) {
            for (const auto& n : mit->second) {
                if (n.instanceId == target->instanceId) {
                    if (n.isAlive()) {
                        auto avit = n.vitals.find(lifeId);
                        if (avit != n.vitals.end()) afterCur = avit->second.cur;
                    }
                    break;
                }
            }
        }
        dealt = std::max(1, beforeCur - afterCur);
    }

    const auto weaponStack = player.equipment.getActive(item::EquipmentSlot{"WEAPON"}, sim.game.definition().gearRules());
    if (weaponStack.has_value()) {
        auto iit = sim.items.find(weaponStack->itemId);
        if (iit != sim.items.end() && !iit->second.weaponType.empty()) {
            const auto& wpCfg = sim.game.definition().weaponProficiency;
            int weaponProgress = 1;
            if (wpCfg.has_value() && wpCfg->isDamageMode()) {
                weaponProgress = std::max(1, static_cast<int>((static_cast<int64_t>(dealt) * (100 + guildPct)) / 100));
            } else if (guildPct > 0 && sim.rng->nextIntInclusive(1, 100) <= guildPct) {
                weaponProgress = 2;
            }
            awardWeaponMasteryHits(sim, cid, iit->second.weaponType, weaponProgress, out, true);
        }
    }

    awardEquipmentPassivesProgress(
        sim, cid, std::max(1, static_cast<int>((static_cast<int64_t>(dealt) * (100 + guildPct)) / 100)), out, true
    );
    if (actionSkillId <= 0) return;

    const auto& sm = sim.game.definition().skillMastery;
    int base = 1;
    if (sm.has_value() && sm->isDamageMode()) {
        if (target == nullptr) return;
        const auto& curPlayer = sim.players.contains(cid) ? sim.players[cid] : player;
        base = skillProgressForHit(sim, curPlayer, *target, *sm);
    }
    const int points = (guildPct > 0 && base > 0)
        ? std::max(base, static_cast<int>((static_cast<int64_t>(base) * (100 + guildPct)) / 100))
        : base;
    if (points > 0) awardSkillMasteryHits(sim, cid, actionSkillId, points, out, true);
}

std::pair<int, int> awardWeaponMasteryHits(
    WorldSimulation& sim, std::string_view characterId, std::string_view weaponType, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {1, 1};
    auto [updated, startLv, endLv] = applyWeaponMasteryHits(sim, pit->second, weaponType, hits, out, announce);
    if (updated != pit->second) {
        sim.players[cid] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    }
    return {startLv, endLv};
}

std::tuple<entity::CharacterState, int, int> applyWeaponMasteryHits(
    WorldSimulation& sim, const entity::CharacterState& player, std::string_view weaponType, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce
) {
    const auto& cfg = sim.game.definition().weaponProficiency;
    if (!cfg.has_value()) return {player, 1, 1};
    const int startLv = player.weaponProficiencyLevel(weaponType);
    if (!cfg->enabled || weaponType.empty() || hits <= 0 || startLv >= cfg->maxLevel) {
        return {player, startLv, startLv};
    }

    int curLv = startLv;
    int curHits = player.weaponProficiencyHitsFor(weaponType);
    int remaining = hits;
    while (remaining > 0 && curLv < cfg->maxLevel) {
        const int needed = cfg->toNext(curLv);
        const int toNext = std::max(1, needed - curHits);
        if (remaining >= toNext) {
            remaining -= toNext;
            ++curLv;
            curHits = 0;
        } else {
            curHits += remaining;
            remaining = 0;
        }
    }
    if (curLv >= cfg->maxLevel) curHits = 0;

    if (announce && curLv > startLv) {
        std::string typeName;
        for (const auto& wt : cfg->weaponTypes) {
            if (wt.id == weaponType) { typeName = wt.name; break; }
        }
        if (typeName.empty()) typeName = capitalizeFirst(weaponType);
        out.push_back(sim.tellPlayer(player, typeName + " Mastery leveled up to Lv " + std::to_string(curLv) + "!", "GOOD"));
        out.push_back(ev::FloatingTextEmitted{
            player.position.mapId, player.position.tileX, player.position.tileY,
            typeName + " Lv." + std::to_string(curLv), "LEVEL_UP", "#38BDF8", std::nullopt
        });

        std::set<int> matchingSkillIds;
        for (const auto& [_, ws] : sim.weaponSets) {
            bool match = false;
            for (const auto& wt : ws.weaponTypes) {
                if (equalsIgnoreCase(wt, weaponType)) { match = true; break; }
            }
            if (!match) continue;
            for (const auto& e : ws.entries) matchingSkillIds.insert(e.skillId);
            for (const int sid : ws.skillIds) matchingSkillIds.insert(sid);
        }
        for (const int sid : matchingSkillIds) {
            auto sit = sim.actionSkills.find(sid);
            if (sit == sim.actionSkills.end()) continue;
            const int req = sit->second.weaponProficiencyLevelReq;
            if (req >= startLv + 1 && req <= curLv) {
                out.push_back(sim.tellPlayer(
                    player,
                    "Unlocked " + sit->second.name + " (" + typeName + " Proficiency Lv " + std::to_string(req) + ")!",
                    "GOOD"
                ));
            }
        }
    }

    auto updated = player;
    const std::string wtKey(weaponType);
    updated.weaponProficiencyLevels[wtKey] = curLv;
    updated.weaponProficiencyHits[wtKey] = curHits;
    return {updated, startLv, curLv};
}

void awardEquipmentPassivesProgress(
    WorldSimulation& sim, std::string_view characterId, int points,
    std::vector<WorldSimulationEvent>& out, bool announce
) {
    const auto& cfg = sim.game.definition().equipmentPassives;
    if (!cfg.has_value() || !cfg->enabled || cfg->categories.empty() || points <= 0) return;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    auto player = pit->second;

    static const char* const kArmorSlots[] = {"HELMET", "ARMOR", "BOOTS"};
    std::set<std::string> equippedTypes;
    for (const char* slotName : kArmorSlots) {
        auto eq = player.equipment.getActive(item::EquipmentSlot{slotName}, sim.game.definition().gearRules());
        if (!eq.has_value()) continue;
        auto iit = sim.items.find(eq->itemId);
        if (iit != sim.items.end()) equippedTypes.insert(itemTypeName(iit->second.type));
    }
    if (equippedTypes.empty()) return;

    bool changed = false;
    for (const auto& cat : cfg->categories) {
        bool matches = false;
        for (const auto& t : cat.itemTypes) {
            for (const auto& eq : equippedTypes) {
                if (equalsIgnoreCase(eq, t)) { matches = true; break; }
            }
            if (matches) break;
        }
        if (!matches) continue;
        const int startLv = player.equipmentProficiencyLevel(cat.id);
        if (startLv >= cfg->maxLevel) continue;
        int curLv = startLv;
        int curProg = player.equipmentProficiencyHitsFor(cat.id);
        int remaining = points;
        while (remaining > 0 && curLv < cfg->maxLevel) {
            const int needed = cfg->toNext(curLv);
            const int toNext = std::max(1, needed - curProg);
            if (remaining >= toNext) {
                remaining -= toNext;
                ++curLv;
                curProg = 0;
            } else {
                curProg += remaining;
                remaining = 0;
            }
        }
        if (curLv >= cfg->maxLevel) curProg = 0;
        player.equipmentProficiencyLevels[cat.id] = curLv;
        player.equipmentProficiencyHits[cat.id] = curProg;
        changed = true;
        if (announce && curLv > startLv) {
            if (startLv < cat.unlockProficiencyLevel && curLv >= cat.unlockProficiencyLevel) {
                out.push_back(sim.tellPlayer(
                    player,
                    "Unlocked passive: " + cat.passiveName + " (" + cat.name + " Lv " + std::to_string(curLv) + ")!",
                    "GOOD"
                ));
                player = player.recalculateVitals(sim.game.toCore(), sim.items, false, sim.game.definition().gearRules());
            } else {
                out.push_back(sim.tellPlayer(
                    player, cat.name + " Proficiency leveled up to Lv " + std::to_string(curLv) + "!", "GOOD"
                ));
            }
        }
    }
    if (changed) {
        sim.players[cid] = player;
        out.push_back(ev::CharacterUpdated{player});
    }
}

std::pair<int, int> awardSkillMasteryHits(
    WorldSimulation& sim, std::string_view characterId, int actionSkillId, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce
) {
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return {1, 1};
    auto [updated, startLv, endLv] = applySkillMasteryHits(sim, pit->second, actionSkillId, hits, out, announce);
    if (updated != pit->second) {
        sim.players[cid] = updated;
        out.push_back(ev::CharacterUpdated{updated});
    }
    return {startLv, endLv};
}

std::tuple<entity::CharacterState, int, int> applySkillMasteryHits(
    WorldSimulation& sim, const entity::CharacterState& player, int actionSkillId, int hits,
    std::vector<WorldSimulationEvent>& out, bool announce
) {
    const auto& cfg = sim.game.definition().skillMastery;
    if (!cfg.has_value()) return {player, 1, 1};
    const int startLv = player.skillMasteryLevel(actionSkillId);
    if (!cfg->enabled || actionSkillId <= 0 || hits <= 0 || startLv >= cfg->maxLevel) {
        return {player, startLv, startLv};
    }
    int curLv = startLv;
    int curProgress = player.skillMasteryProgressFor(actionSkillId);
    int remaining = hits;
    while (remaining > 0 && curLv < cfg->maxLevel) {
        const int needed = cfg->toNext(curLv);
        const int toNext = std::max(1, needed - curProgress);
        if (remaining >= toNext) {
            remaining -= toNext;
            ++curLv;
            curProgress = 0;
        } else {
            curProgress += remaining;
            remaining = 0;
        }
    }
    if (curLv >= cfg->maxLevel) curProgress = 0;

    if (announce && curLv > startLv) {
        auto sit = sim.actionSkills.find(actionSkillId);
        const std::string skillName = sit != sim.actionSkills.end()
            ? sit->second.name
            : ("Skill #" + std::to_string(actionSkillId));
        out.push_back(sim.tellPlayer(player, skillName + " Mastery leveled up to Lv " + std::to_string(curLv) + "!", "GOOD"));
        out.push_back(ev::FloatingTextEmitted{
            player.position.mapId, player.position.tileX, player.position.tileY,
            skillName + " Lv." + std::to_string(curLv), "LEVEL_UP", "#FBBF24", std::nullopt
        });
    }

    auto updated = player;
    updated.skillMasteryLevels[actionSkillId] = curLv;
    updated.skillMasteryProgress[actionSkillId] = curProgress;
    return {updated, startLv, curLv};
}


} // namespace morgana::domain::sim
