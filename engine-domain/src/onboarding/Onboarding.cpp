#include "morgana/domain/onboarding/Onboarding.hpp"
#include "morgana/domain/game/GameDefinition.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::domain::onboarding {

namespace {

bool isBlank(std::string_view sv) noexcept {
    for (char c : sv) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool classAllows(const std::set<int>& required, int classId) noexcept {
    return required.empty() || required.contains(classId);
}

bool wearableGearUnworn(const entity::CharacterState& character,
                        const std::map<int, item::ItemDefinition>& items) {
    using item::ItemType;
    for (const auto& stackOpt : character.inventory.slots) {
        if (!stackOpt.has_value()) continue;
        auto it = items.find(stackOpt->itemId);
        if (it == items.end()) continue;
        const auto& def = it->second;
        const bool isGear = def.type == ItemType::WEAPON || def.type == ItemType::SHIELD ||
                            def.type == ItemType::HELMET || def.type == ItemType::ARMOR ||
                            def.type == ItemType::BOOTS;
        if (!isGear || !isBlank(def.equipSlot)) continue;
        const auto slot = def.equipmentSlotOrNull();
        if (!slot.has_value()) continue;
        if (def.levelReq > character.level || !classAllows(def.classReqIds, character.classId)) continue;
        if (!character.equipment.getEquipped(*slot).has_value()) return true;
    }
    return false;
}

} // namespace

std::vector<TipDefinition> OnboardingDefaults::tips(const game::GameDefinition& game) {
    std::vector<TipDefinition> out;
    out.push_back(TipDefinition{
        "welcome", TipTrigger::WELCOME, "Welcome!",
        "Move with the arrow keys or WASD. Press {key:INTERACT} to talk to people and use what is in front of you, "
        "{key:ATTACK} to attack, and {key:PICK_UP} to pick things up. {key:CONTROLS} lists every key.",
        0
    });
    out.push_back(TipDefinition{
        "gear", TipTrigger::EQUIPMENT_FOUND, "You can wear that",
        "You are carrying gear you are not wearing. Open your inventory ({key:INVENTORY}), pick the item and choose Equip.",
        0
    });
    bool hasAllocatable = false;
    for (const auto& a : game.attributes) {
        if (a.allocatable) {
            hasAllocatable = true;
            break;
        }
    }
    if (hasAllocatable) {
        out.push_back(TipDefinition{
            "stat_points", TipTrigger::STAT_POINTS, "Points to spend",
            "You have unspent points. Open your character ({key:CHARACTER}), go to the Stats tab and press +1 beside the "
            "attribute you want to grow.",
            0
        });
    }
    if (OnboardingRules::spellsShown(game)) {
        out.push_back(TipDefinition{
            "skills", TipTrigger::SKILL_AVAILABLE, "New {abilities}",
            "You are ready to learn {abilities}. Open the {abilities} window ({key:SPELLBOOK}) to see them, and put the ones "
            "you want on your quickbar to use them with the number keys.",
            0
        });
    }
    if (game.durability.has_value() && game.durability->enabled) {
        out.push_back(TipDefinition{
            "gear_worn", TipTrigger::GEAR_WORN, "Gear wears down",
            "Fighting wears your gear down. Its condition shows in your inventory. Have it repaired by a smith or armourer "
            "for a fee before it breaks, because broken gear stops working.",
            0
        });
        out.push_back(TipDefinition{
            "gear_broken", TipTrigger::GEAR_BROKEN, "Something broke",
            "A piece of your gear broke and no longer counts. Visit a smith or armourer to repair it.",
            0
        });
    }
    out.push_back(TipDefinition{
        "low_health", TipTrigger::LOW_HEALTH, "Low health",
        "Your health is low. Use a healing item from your quickbar, step away from the fight, or rest before going on.",
        0
    });
    if (game.ghost.has_value() && game.ghost->enabled) {
        const auto& ghost = *game.ghost;
        std::string text =
            "You are a ghost now. You can walk, but you cannot fight, cast, use items or trade. A healer who can revive "
            "will bring you back where you stand, or type /release to return home with full health.";
        if (ghost.autoReleaseTicks > 0) {
            text += " You are sent home on your own after about " +
                    std::to_string(ghost.autoReleaseTicks / game.tickRateHz()) + " seconds.";
        }
        if (ghost.selfReviveAfterTicks > 0) {
            text += " After " + std::to_string(ghost.selfReviveAfterTicks / game.tickRateHz()) +
                    " seconds you can also type /revive to get up where you fell.";
        }
        out.push_back(TipDefinition{"death", TipTrigger::DEATH, "You died", std::move(text), 0});
    } else {
        out.push_back(TipDefinition{
            "death", TipTrigger::DEATH, "You were defeated",
            "You were sent back to where you return after defeat. Be careful, since dying can cost you something. Heal up and try again.",
            0
        });
    }
    return out;
}

bool OnboardingRules::enabled(const game::GameDefinition& game) noexcept {
    return !game.onboarding.has_value() || game.onboarding->enabled;
}

bool OnboardingRules::spellsShown(const game::GameDefinition& game) noexcept {
    const bool spells = !game.ui.has_value() || game.ui->spells;
    const bool combat = !game.ui.has_value() || game.ui->combat;
    return spells && combat;
}

std::vector<TipDefinition> OnboardingRules::tips(const game::GameDefinition& game) {
    if (!game.onboarding.has_value()) return OnboardingDefaults::tips(game);
    const auto& config = *game.onboarding;
    if (!config.enabled) return {};

    // Preserve insertion order while allowing overrides/removals (matching Kotlin LinkedHashMap).
    std::vector<TipDefinition> ordered;
    auto upsert = [&](const TipDefinition& tip) {
        for (size_t i = 0; i < ordered.size(); ++i) {
            if (ordered[i].id == tip.id) {
                if (isBlank(tip.text)) {
                    ordered.erase(ordered.begin() + static_cast<std::ptrdiff_t>(i));
                } else {
                    ordered[i] = tip;
                }
                return;
            }
        }
        if (!isBlank(tip.text)) ordered.push_back(tip);
    };

    if (config.defaults) {
        for (const auto& t : OnboardingDefaults::tips(game)) upsert(t);
    }
    for (const auto& t : config.tips) upsert(t);
    return ordered;
}

std::set<TipTrigger> OnboardingRules::triggersFor(const entity::CharacterState& character,
                                                  const game::GameDefinition& game,
                                                  const std::map<int, item::ItemDefinition>& items,
                                                  const std::vector<content::SpellDefinition>& spells) {
    std::set<TipTrigger> out;
    if (character.isGhost) return out;
    if (character.unspentStatPoints > 0) out.insert(TipTrigger::STAT_POINTS);
    if (spellsShown(game)) {
        for (const auto& s : spells) {
            if (s.levelReq <= character.level && classAllows(s.classReqIds, character.classId) &&
                std::find(character.knownSpellIds.begin(), character.knownSpellIds.end(), s.id) == character.knownSpellIds.end()) {
                out.insert(TipTrigger::SKILL_AVAILABLE);
                break;
            }
        }
    }
    if (game.durability.has_value() && game.durability->enabled) {
        for (const auto& [slot, stack] : character.equipment.equipped) {
            (void)slot;
            if (stack.durability < 100) out.insert(TipTrigger::GEAR_WORN);
            if (stack.durability <= 0) out.insert(TipTrigger::GEAR_BROKEN);
        }
    }
    std::optional<std::string> lifeId;
    for (const auto& v : game.vitals) {
        if (v.role == game::VitalRole::Life) {
            lifeId = v.id;
            break;
        }
    }
    if (lifeId.has_value()) {
        auto it = character.vitals.find(*lifeId);
        if (it != character.vitals.end()) {
            const auto& life = it->second;
            if (life.cur > 0 && life.max > 0 &&
                static_cast<int64_t>(life.cur) * 100LL < static_cast<int64_t>(life.max) * kLowHealthPercent) {
                out.insert(TipTrigger::LOW_HEALTH);
            }
        }
    }
    if (wearableGearUnworn(character, items)) out.insert(TipTrigger::EQUIPMENT_FOUND);
    return out;
}

std::optional<TipDefinition> OnboardingRules::next(const entity::CharacterState& character,
                                                   const std::vector<TipDefinition>& tipList,
                                                   const std::set<TipTrigger>& raised,
                                                   const std::set<std::string>& seen) {
    std::optional<TipDefinition> firstNormal;
    for (const auto& tip : tipList) {
        if (seen.contains(tip.id)) continue;
        const bool due = (tip.trigger == TipTrigger::LEVEL)
            ? (tip.level > 0 && character.level >= tip.level)
            : raised.contains(tip.trigger);
        if (!due) continue;
        if (tipTriggerIsUrgent(tip.trigger)) return tip;
        if (!firstNormal.has_value()) firstNormal = tip;
    }
    return firstNormal;
}

} // namespace morgana::domain::onboarding
