#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

bool meetsRebirthReq(const sim::WorldSimulation& sim, const entity::CharacterState& player, const content::SpellDefinition& spell) {
    if (spell.rebirthReq <= 0) return true;
    const auto& cfg = sim.game.definition().rebirth;
    if (!cfg.has_value()) return false;
    return cfg->count(player) >= spell.rebirthReq;
}

bool meetsPromotionReq(const sim::WorldSimulation& sim, const entity::CharacterState& player, int required) {
    if (required <= 0) return true;
    const auto& cfg = sim.game.definition().promotion;
    if (!cfg.has_value() || !cfg->enabled) return false;
    return cfg->tierOf(player) >= required;
}

std::string promotionTierName(const sim::WorldSimulation& sim, int required) {
    const auto& cfg = sim.game.definition().promotion;
    return cfg.has_value() ? cfg->nameOf(required) : ("tier " + std::to_string(required));
}

void rebirthCharacter(sim::WorldSimulation& sim, std::string_view characterId, int requestedClassId, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& cfgOpt = sim.game.definition().rebirth;
    if (!cfgOpt.has_value() || !cfgOpt->enabled) return;
    const auto& cfg = *cfgOpt;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    const auto player = pit->second;

    const int count = cfg.count(player);
    if (count >= cfg.maxRebirths) {
        out.push_back(sim.tellPlayer(player, "You have already been reborn the most times possible.", "WARN"));
        return;
    }
    if (player.level < cfg.minLevel) {
        out.push_back(sim.tellPlayer(player, "You must reach level " + std::to_string(cfg.minLevel) + " before you can be reborn.", "WARN"));
        return;
    }
    const int newClassId = (cfg.allowClassChange && requestedClassId > 0 && sim.classes.contains(requestedClassId))
        ? requestedClassId : player.classId;
    auto cit = sim.classes.find(newClassId);
    const content::ClassDefinition* cls = cit != sim.classes.end() ? &cit->second : nullptr;
    const int levelsGained = std::max(0, cfg.resetLevel - 1);

    std::map<std::string, int> attributes;
    for (const auto& a : sim.game.definition().attributes) {
        int base = a.base;
        if (cls) {
            auto bit = cls->baseAttributes.find(a.id);
            if (bit != cls->baseAttributes.end()) base = bit->second;
            auto git = cls->autoStatGrowthPerLevel.find(a.id);
            if (git != cls->autoStatGrowthPerLevel.end()) base += git->second * levelsGained;
        }
        attributes[a.id] = base;
    }
    const int pointsFromLevels = (!cls || !cls->autoStatGrowthPerLevel.empty()) ? 0 : (cls->statPointsPerLevel * levelsGained);
    const int newCount = count + 1;
    const int unspent = pointsFromLevels + cfg.bonusStatPointsPerRebirth * newCount;

    auto tempReborn = player;
    tempReborn.variables[cfg.countVariable] = newCount;
    std::vector<int> knownSpells;
    std::set<int> seenSpells;
    auto addSpell = [&](int id) {
        if (seenSpells.insert(id).second) knownSpells.push_back(id);
    };
    for (const int id : player.knownSpellIds) {
        auto sit = sim.spells.find(id);
        if (sit == sim.spells.end()) continue;
        const auto& sp = sit->second;
        if ((sp.classReqIds.empty() || sp.classReqIds.contains(newClassId)) && meetsRebirthReq(sim, tempReborn, sp)) {
            addSpell(id);
        }
    }
    if (cls) {
        for (const int id : cls->startingSpellIds) addSpell(id);
    }
    for (const auto& [reqCount, ids] : cfg.grantSpellIds) {
        if (reqCount <= newCount) {
            for (const int id : ids) {
                auto sit = sim.spells.find(id);
                if (sit != sim.spells.end() && (sit->second.classReqIds.empty() || sit->second.classReqIds.contains(newClassId))) {
                    addSpell(id);
                }
            }
        }
    }

    auto inventory = player.inventory;
    std::map<item::EquipmentSlot, item::ItemStack> keptEquipment = player.equipment.equipped;
    for (const auto& [slot, stack] : player.equipment.equipped) {
        auto iit = sim.items.find(stack.itemId);
        if (iit == sim.items.end()) continue;
        const auto& def = iit->second;
        const bool fits = def.levelReq <= cfg.resetLevel && (def.classReqIds.empty() || def.classReqIds.contains(newClassId));
        if (fits || slot.id == "AMMO") continue;
        const auto moved = inventory.addStack(def, stack);
        if (moved.overflowAmount == 0) {
            inventory = moved.updatedInventory;
            keptEquipment.erase(slot);
        }
    }

    auto reborn = player;
    reborn.classId = newClassId;
    reborn.level = cfg.resetLevel;
    reborn.xp = 0;
    reborn.attributes = std::move(attributes);
    reborn.unspentStatPoints = unspent;
    reborn.knownSpellIds = std::move(knownSpells);
    reborn.statusEffects.clear();
    reborn.inventory = std::move(inventory);
    reborn.equipment.equipped = std::move(keptEquipment);
    reborn.variables[cfg.countVariable] = newCount;
    reborn = reborn.recalculateVitals(sim.game.toCore(), sim.items, true, sim.game.definition().gearRules());
    sim.players[cid] = reborn;
    out.push_back(sim.tellPlayer(
        reborn,
        "You have been reborn (" + std::to_string(newCount) + "/" + std::to_string(cfg.maxRebirths) +
        ")! Your journey begins anew at level " + std::to_string(cfg.resetLevel) + ".",
        "GOOD"
    ));
    out.push_back(sim::ev::CharacterUpdated{reborn});
}

void promoteCharacter(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) {
    const auto& cfgOpt = sim.game.definition().promotion;
    if (!cfgOpt.has_value() || !cfgOpt->enabled) return;
    const auto& cfg = *cfgOpt;
    const std::string cid(characterId);
    auto pit = sim.players.find(cid);
    if (pit == sim.players.end()) return;
    const auto player = pit->second;

    const int tier = cfg.tierOf(player);
    if (tier < 0 || static_cast<size_t>(tier) >= cfg.tiers.size()) {
        out.push_back(sim.tellPlayer(player, "You have reached the highest rank, " + cfg.nameOf(tier, player.classId) + ".", "WARN"));
        return;
    }
    const auto& next = cfg.tiers[static_cast<size_t>(tier)];
    if (player.level < next.minLevel) {
        auto cnit = next.classNames.find(player.classId);
        const std::string& nextName = cnit != next.classNames.end() ? cnit->second : next.name;
        out.push_back(sim.tellPlayer(
            player, "You must reach level " + std::to_string(next.minLevel) + " to become a " + nextName + ".", "WARN"
        ));
        return;
    }

    auto promoted = player;
    std::set<int> seen(promoted.knownSpellIds.begin(), promoted.knownSpellIds.end());
    auto tryLearn = [&](int id) {
        auto sit = sim.spells.find(id);
        if (sit != sim.spells.end() && !seen.contains(id) &&
            (sit->second.classReqIds.empty() || sit->second.classReqIds.contains(player.classId))) {
            seen.insert(id);
            promoted.knownSpellIds.push_back(id);
        }
    };
    for (const int id : next.grantSpellIds) tryLearn(id);
    auto cgit = next.classGrantSpellIds.find(player.classId);
    if (cgit != next.classGrantSpellIds.end()) {
        for (const int id : cgit->second) tryLearn(id);
    }
    promoted.unspentStatPoints += next.bonusStatPoints;
    promoted.variables[cfg.variable] = tier + 1;
    sim.players[cid] = promoted;
    out.push_back(sim.tellPlayer(promoted, "You have been promoted to " + cfg.nameOf(tier + 1, player.classId) + "!", "GOOD"));
    out.push_back(sim::ev::CharacterUpdated{promoted});
}

class RebirthSystemImpl final : public sim::RequirementGate, public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::REBIRTH); }

    std::optional<std::string> spellRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& player, const content::SpellDefinition& spell
    ) override {
        if (meetsRebirthReq(sim, player, spell)) return std::nullopt;
        return spell.name + " requires " + std::to_string(spell.rebirthReq) + " rebirth(s).";
    }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        const auto* rb = std::get_if<event::cmd::Rebirth>(&cmd.data);
        if (!rb) return false;
        rebirthCharacter(sim, characterId, rb->classId, out);
        return true;
    }
};

class PromotionSystemImpl final : public sim::RequirementGate, public sim::EventCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::PROMOTION); }

    std::optional<std::string> spellRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& player, const content::SpellDefinition& spell
    ) override {
        if (meetsPromotionReq(sim, player, spell.promotionReq)) return std::nullopt;
        return spell.name + " requires the rank " + promotionTierName(sim, spell.promotionReq) + ".";
    }

    std::optional<std::string> itemRefusal(
        sim::WorldSimulation& sim, const entity::CharacterState& player, const item::ItemDefinition& item
    ) override {
        if (meetsPromotionReq(sim, player, item.promotionReq)) return std::nullopt;
        return item.name + " requires the rank " + promotionTierName(sim, item.promotionReq) + ".";
    }

    bool handle(
        sim::WorldSimulation& sim, std::string_view characterId, const event::EventCommand& cmd,
        std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (!std::holds_alternative<event::cmd::Promote>(cmd.data)) return false;
        promoteCharacter(sim, characterId, out);
        return true;
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeRebirthSystem() {
    static auto inst = std::make_shared<RebirthSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makePromotionSystem() {
    static auto inst = std::make_shared<PromotionSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
