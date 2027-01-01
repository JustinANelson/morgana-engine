#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <tuple>

namespace morgana::domain::stats {

struct VitalState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.stats.VitalState"; }

    int cur = 0;
    int max = 0;

    int current() const noexcept { return cur; }
    bool isAlive() const noexcept { return cur > 0; }

    VitalState applyDamage(int amount) const noexcept {
        const int dmg = std::max(0, amount);
        return VitalState{std::max(0, cur - dmg), max};
    }

    VitalState heal(int amount) const noexcept {
        const int amt = std::max(0, amount);
        return VitalState{std::min(max, cur + amt), max};
    }

    bool operator==(const VitalState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("cur", &VitalState::cur),
            schema::field("max", &VitalState::max)
        );
    }
};

enum class StatusEffectType {
    DOT_POISON,
    DOT_BURN,
    DOT_BLEED,
    HOT_REGEN,
    STUN,
    ROOT,
    SLOW,
    HASTE,
    SHIELD,
    STAT_BUFF,
    STAT_DEBUFF,
    FLY,
    REFLECT,
    TAUNT,
};

inline constexpr bool isNegativeStatus(StatusEffectType type) noexcept {
    switch (type) {
        case StatusEffectType::DOT_POISON:
        case StatusEffectType::DOT_BURN:
        case StatusEffectType::DOT_BLEED:
        case StatusEffectType::STUN:
        case StatusEffectType::ROOT:
        case StatusEffectType::SLOW:
        case StatusEffectType::STAT_DEBUFF:
        case StatusEffectType::TAUNT:
            return true;
        case StatusEffectType::HOT_REGEN:
        case StatusEffectType::HASTE:
        case StatusEffectType::SHIELD:
        case StatusEffectType::STAT_BUFF:
        case StatusEffectType::FLY:
        case StatusEffectType::REFLECT:
            return false;
    }
    return false;
}

struct ActiveStatusEffect {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.stats.ActiveStatusEffect"; }

    std::string id;
    StatusEffectType type = StatusEffectType::DOT_POISON;
    std::string sourceEntityId;
    int magnitude = 0;
    std::map<std::string, int> attributeModifiers;
    int remainingTicks = 0;
    int tickInterval = 20;
    int ticksUntilNextPulse = 20;

    bool preventsMovement() const noexcept {
        return type == StatusEffectType::STUN || type == StatusEffectType::ROOT;
    }

    bool preventsActions() const noexcept {
        return type == StatusEffectType::STUN;
    }

    bool operator==(const ActiveStatusEffect&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ActiveStatusEffect::id),
            schema::field("type", &ActiveStatusEffect::type),
            schema::field("sourceEntityId", &ActiveStatusEffect::sourceEntityId),
            schema::field("magnitude", &ActiveStatusEffect::magnitude),
            schema::field("attributeModifiers", &ActiveStatusEffect::attributeModifiers),
            schema::field("remainingTicks", &ActiveStatusEffect::remainingTicks),
            schema::field("tickInterval", &ActiveStatusEffect::tickInterval),
            schema::field("ticksUntilNextPulse", &ActiveStatusEffect::ticksUntilNextPulse)
        );
    }
};

} // namespace morgana::domain::stats

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::stats::StatusEffectType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.stats.StatusEffectType"; }
    struct Entry {
        const char* name;
        morgana::domain::stats::StatusEffectType value;
    };
    static constexpr std::array<Entry, 14> entries() noexcept {
        using S = morgana::domain::stats::StatusEffectType;
        return {{
            {"DOT_POISON", S::DOT_POISON}, {"DOT_BURN", S::DOT_BURN}, {"DOT_BLEED", S::DOT_BLEED},
            {"HOT_REGEN", S::HOT_REGEN}, {"STUN", S::STUN}, {"ROOT", S::ROOT},
            {"SLOW", S::SLOW}, {"HASTE", S::HASTE}, {"SHIELD", S::SHIELD},
            {"STAT_BUFF", S::STAT_BUFF}, {"STAT_DEBUFF", S::STAT_DEBUFF},
            {"FLY", S::FLY}, {"REFLECT", S::REFLECT}, {"TAUNT", S::TAUNT},
        }};
    }
};

} // namespace morgana::domain::schema
