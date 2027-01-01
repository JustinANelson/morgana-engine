#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/sim/RandomSource.hpp"

#include <array>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::item {

struct ItemDefinition;

struct EquipmentSlot {
    std::string id;

    const std::string& name() const noexcept { return id; }
    bool operator==(const EquipmentSlot&) const = default;
    bool operator<(const EquipmentSlot& o) const noexcept { return id < o.id; }
};

enum class AffixPosition {
    PREFIX,
    SUFFIX,
};

enum class AffixStat {
    ATTRIBUTE,
    VITAL_MAX,
    ATTACK_DAMAGE,
    ARMOR_DEFENSE,
    CRIT_CHANCE_BP,
    DODGE_CHANCE_BP,
    LIFE_LEECH_PERCENT,
    MAGIC_FIND_PERCENT,
};

struct RarityDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.RarityDefinition"; }

    std::string id;
    std::string name;
    std::string color = "#ffffff";
    int weight = 0;
    int minItemLevel = 1;
    int affixesMin = 0;
    int affixesMax = 0;
    int priceMultiplierPercent = 100;
    bool unlabeled = false;
    int socketChanceBasisPoints = 0;
    int statPercent = 0;

    bool operator==(const RarityDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &RarityDefinition::id),
            schema::field("name", &RarityDefinition::name),
            schema::field("color", &RarityDefinition::color),
            schema::field("weight", &RarityDefinition::weight),
            schema::field("minItemLevel", &RarityDefinition::minItemLevel),
            schema::field("affixesMin", &RarityDefinition::affixesMin),
            schema::field("affixesMax", &RarityDefinition::affixesMax),
            schema::field("priceMultiplierPercent", &RarityDefinition::priceMultiplierPercent),
            schema::field("unlabeled", &RarityDefinition::unlabeled),
            schema::field("socketChanceBasisPoints", &RarityDefinition::socketChanceBasisPoints),
            schema::field("statPercent", &RarityDefinition::statPercent)
        );
    }
};

struct AffixDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.AffixDefinition"; }

    std::string id;
    std::string name;
    AffixPosition position = AffixPosition::SUFFIX;
    AffixStat stat = AffixStat::ATTRIBUTE;
    std::string statId;
    int min = 0;
    int max = 0;
    int weight = 100;
    int minItemLevel = 1;
    int maxItemLevel = 1000;
    std::set<EquipmentSlot> slots;

    bool operator==(const AffixDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &AffixDefinition::id),
            schema::field("name", &AffixDefinition::name),
            schema::field("position", &AffixDefinition::position),
            schema::field("stat", &AffixDefinition::stat),
            schema::field("statId", &AffixDefinition::statId),
            schema::field("min", &AffixDefinition::min),
            schema::field("max", &AffixDefinition::max),
            schema::field("weight", &AffixDefinition::weight),
            schema::field("minItemLevel", &AffixDefinition::minItemLevel),
            schema::field("maxItemLevel", &AffixDefinition::maxItemLevel),
            schema::field("slots", &AffixDefinition::slots)
        );
    }
};

struct LootRules {
    static constexpr int kMaxRarities = 12;
    static constexpr int kMaxAffixes = 400;
    static constexpr int kMaxAffixesPerItem = 8;
    static constexpr int kMaxItemLevel = 1000;
    static constexpr int kMaxWeight = 1'000'000;
    static constexpr int kMaxAffixValue = 100'000;
    static constexpr int kMaxPriceMultiplierPercent = 100'000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.LootRules"; }

    std::vector<RarityDefinition> rarities;
    std::vector<AffixDefinition> affixes;

    const RarityDefinition* rarity(std::string_view id) const noexcept;
    std::optional<std::string> topRarityId() const;
    const AffixDefinition* affix(std::string_view id) const noexcept;

    bool operator==(const LootRules&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("rarities", &LootRules::rarities),
            schema::field("affixes", &LootRules::affixes)
        );
    }
};

struct RolledAffix {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.RolledAffix"; }

    std::string id;
    AffixStat stat = AffixStat::ATTRIBUTE;
    std::string statId;
    int value = 0;

    bool operator==(const RolledAffix&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &RolledAffix::id),
            schema::field("stat", &RolledAffix::stat),
            schema::field("statId", &RolledAffix::statId),
            schema::field("value", &RolledAffix::value)
        );
    }
};

struct ItemRolls {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.item.ItemRolls"; }

    std::string rarity;
    int itemLevel = 1;
    std::vector<RolledAffix> affixes;

    bool operator==(const ItemRolls&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("rarity", &ItemRolls::rarity),
            schema::field("itemLevel", &ItemRolls::itemLevel),
            schema::field("affixes", &ItemRolls::affixes)
        );
    }
};

struct ItemRoller {
    static bool canRoll(const ItemDefinition& def);

    static std::optional<ItemRolls> roll(const ItemDefinition& def,
                                         int itemLevel,
                                         const LootRules* rules,
                                         sim::RandomSource& rng);

    static std::vector<int> rollDropSockets(const ItemRolls* rolls,
                                            const LootRules* rules,
                                            int maxSockets,
                                            sim::RandomSource& rng);

    static std::optional<ItemRolls> rollAtRarity(const ItemDefinition& def,
                                                 int itemLevel,
                                                 const LootRules* rules,
                                                 const RarityDefinition& rarity,
                                                 sim::RandomSource& rng);
};

struct ItemRollText {
    using StatNameFn = std::function<std::string(AffixStat, const std::string&)>;

    static std::string displayName(const ItemDefinition& def,
                                   const ItemRolls* rolls,
                                   const LootRules* rules,
                                   int plus = 0);

    static std::optional<std::string> color(const ItemRolls* rolls, const LootRules* rules);

    static std::vector<std::string> affixLines(
        const ItemRolls* rolls,
        const StatNameFn& statName = [](AffixStat, const std::string& id) { return id; });

    static int price(int basePrice, const ItemRolls* rolls, const LootRules* rules, int plus = 0);
};

} // namespace morgana::domain::item

namespace morgana::domain::schema {

template <>
struct StringValueTraits<morgana::domain::item::EquipmentSlot> {
    static std::string toString(const morgana::domain::item::EquipmentSlot& s) { return s.id; }
    static morgana::domain::item::EquipmentSlot fromString(std::string_view sv) { return {std::string(sv)}; }
};

template <>
struct EnumTraits<morgana::domain::item::AffixPosition> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.item.AffixPosition"; }
    struct Entry {
        const char* name;
        morgana::domain::item::AffixPosition value;
    };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using P = morgana::domain::item::AffixPosition;
        return {{{"PREFIX", P::PREFIX}, {"SUFFIX", P::SUFFIX}}};
    }
};

template <>
struct EnumTraits<morgana::domain::item::AffixStat> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.item.AffixStat"; }
    struct Entry {
        const char* name;
        morgana::domain::item::AffixStat value;
    };
    static constexpr std::array<Entry, 8> entries() noexcept {
        using S = morgana::domain::item::AffixStat;
        return {{
            {"ATTRIBUTE", S::ATTRIBUTE}, {"VITAL_MAX", S::VITAL_MAX},
            {"ATTACK_DAMAGE", S::ATTACK_DAMAGE}, {"ARMOR_DEFENSE", S::ARMOR_DEFENSE},
            {"CRIT_CHANCE_BP", S::CRIT_CHANCE_BP}, {"DODGE_CHANCE_BP", S::DODGE_CHANCE_BP},
            {"LIFE_LEECH_PERCENT", S::LIFE_LEECH_PERCENT}, {"MAGIC_FIND_PERCENT", S::MAGIC_FIND_PERCENT},
        }};
    }
};

} // namespace morgana::domain::schema
