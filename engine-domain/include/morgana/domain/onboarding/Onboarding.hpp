#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"

#include <array>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::game {
struct GameDefinition;
} // namespace morgana::domain::game

namespace morgana::domain::onboarding {

enum class TipTrigger {
    WELCOME,
    EQUIPMENT_FOUND,
    STAT_POINTS,
    SKILL_AVAILABLE,
    GEAR_WORN,
    GEAR_BROKEN,
    LOW_HEALTH,
    DEATH,
    LEVEL,
};

inline constexpr bool tipTriggerIsUrgent(TipTrigger t) noexcept {
    return t == TipTrigger::GEAR_BROKEN || t == TipTrigger::LOW_HEALTH || t == TipTrigger::DEATH;
}

struct TipDefinition {
    static constexpr int kMaxTitle = 60;
    static constexpr int kMaxText = 500;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.onboarding.TipDefinition"; }

    std::string id;
    TipTrigger trigger = TipTrigger::WELCOME;
    std::string title;
    std::string text;
    int level = 0;

    bool operator==(const TipDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &TipDefinition::id),
            schema::field("trigger", &TipDefinition::trigger),
            schema::field("title", &TipDefinition::title),
            schema::field("text", &TipDefinition::text),
            schema::field("level", &TipDefinition::level)
        );
    }
};

struct OnboardingConfig {
    static constexpr int kMaxTips = 40;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.onboarding.OnboardingConfig"; }

    bool enabled = true;
    bool defaults = true;
    std::vector<TipDefinition> tips;

    bool operator==(const OnboardingConfig&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("enabled", &OnboardingConfig::enabled),
            schema::field("defaults", &OnboardingConfig::defaults),
            schema::field("tips", &OnboardingConfig::tips)
        );
    }
};

struct OnboardingDefaults {
    static std::vector<TipDefinition> tips(const game::GameDefinition& game);
};

struct OnboardingRules {
    static constexpr int kLowHealthPercent = 30;

    static bool enabled(const game::GameDefinition& game) noexcept;
    static bool spellsShown(const game::GameDefinition& game) noexcept;
    static std::vector<TipDefinition> tips(const game::GameDefinition& game);
    static std::set<TipTrigger> triggersFor(const entity::CharacterState& character,
                                            const game::GameDefinition& game,
                                            const std::map<int, item::ItemDefinition>& items,
                                            const std::vector<content::SpellDefinition>& spells);
    static std::optional<TipDefinition> next(const entity::CharacterState& character,
                                             const std::vector<TipDefinition>& tipList,
                                             const std::set<TipTrigger>& raised,
                                             const std::set<std::string>& seen);
};

} // namespace morgana::domain::onboarding

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::onboarding::TipTrigger> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.onboarding.TipTrigger"; }
    struct Entry {
        const char* name;
        morgana::domain::onboarding::TipTrigger value;
    };
    static constexpr std::array<Entry, 9> entries() noexcept {
        using T = morgana::domain::onboarding::TipTrigger;
        return {{
            {"WELCOME", T::WELCOME}, {"EQUIPMENT_FOUND", T::EQUIPMENT_FOUND},
            {"STAT_POINTS", T::STAT_POINTS}, {"SKILL_AVAILABLE", T::SKILL_AVAILABLE},
            {"GEAR_WORN", T::GEAR_WORN}, {"GEAR_BROKEN", T::GEAR_BROKEN},
            {"LOW_HEALTH", T::LOW_HEALTH}, {"DEATH", T::DEATH}, {"LEVEL", T::LEVEL},
        }};
    }
};

} // namespace morgana::domain::schema
