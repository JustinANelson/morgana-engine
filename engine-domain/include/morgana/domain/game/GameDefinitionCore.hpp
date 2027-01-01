#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/Formula.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

enum class VitalRole {
    Life,
};

struct AttributeDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.AttributeDefinition"; }

    std::string id;
    std::string name;
    std::string shortName;
    int base = 10;
    int floor = 0;
    std::optional<int> cap = std::nullopt;
    bool allocatable = true;

    int effectiveCap() const noexcept { return cap.value_or(1'000'000); }
    bool operator==(const AttributeDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &AttributeDefinition::id),
            schema::field("name", &AttributeDefinition::name),
            schema::field("short", &AttributeDefinition::shortName),
            schema::field("base", &AttributeDefinition::base),
            schema::field("floor", &AttributeDefinition::floor),
            schema::field("cap", &AttributeDefinition::cap),
            schema::field("allocatable", &AttributeDefinition::allocatable)
        );
    }
};

struct RegenDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.RegenDefinition"; }

    int everyTicks = 40;
    std::string amount;
    bool operator==(const RegenDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("everyTicks", &RegenDefinition::everyTicks),
            schema::field("amount", &RegenDefinition::amount)
        );
    }
};

struct VitalDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.VitalDefinition"; }

    std::string id;
    std::string name;
    std::string shortName;
    std::string color = "#dc2626";
    std::optional<VitalRole> role = std::nullopt;
    std::string maxExpr;
    std::optional<RegenDefinition> regen = std::nullopt;
    bool operator==(const VitalDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &VitalDefinition::id),
            schema::field("name", &VitalDefinition::name),
            schema::field("short", &VitalDefinition::shortName),
            schema::field("color", &VitalDefinition::color),
            schema::field("role", &VitalDefinition::role),
            schema::field("max", &VitalDefinition::maxExpr),
            schema::field("regen", &VitalDefinition::regen)
        );
    }
};

struct ProgressionDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.ProgressionDefinition"; }

    int maxLevel = 50;
    std::optional<std::vector<int64_t>> xpTable = std::nullopt;
    std::optional<std::string> xpExpr = std::nullopt;
    bool operator==(const ProgressionDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("maxLevel", &ProgressionDefinition::maxLevel),
            schema::field("xpTable", &ProgressionDefinition::xpTable),
            schema::field("xpExpr", &ProgressionDefinition::xpExpr)
        );
    }
};

struct CombatDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CombatDefinition"; }

    std::string melee;
    std::string ranged;
    std::string spell;
    std::string critChanceBp;
    std::string dodgeChanceBp;
    std::string damageTaken = "damage";
    std::string module = "realtime";
    bool operator==(const CombatDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("melee", &CombatDefinition::melee),
            schema::field("ranged", &CombatDefinition::ranged),
            schema::field("spell", &CombatDefinition::spell),
            schema::field("critChanceBp", &CombatDefinition::critChanceBp),
            schema::field("dodgeChanceBp", &CombatDefinition::dodgeChanceBp),
            schema::field("damageTaken", &CombatDefinition::damageTaken),
            schema::field("module", &CombatDefinition::module)
        );
    }
};

// Phase 0 core subset of GameDefinition.kt. Additional optional game.json sections are ignored on load.
struct GameDefinitionCore {
    static constexpr int kSchemaVersion = 1;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.GameDefinition"; }

    int schemaVersion = kSchemaVersion;
    std::string engineApi = "1";
    std::string id;
    std::string name;
    std::string description;
    std::vector<std::string> tags;
    std::optional<std::vector<std::string>> capabilities = std::nullopt;
    std::vector<AttributeDefinition> attributes;
    std::vector<VitalDefinition> vitals;
    ProgressionDefinition progression;
    CombatDefinition combat;
    bool operator==(const GameDefinitionCore&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("schemaVersion", &GameDefinitionCore::schemaVersion),
            schema::field("engineApi", &GameDefinitionCore::engineApi),
            schema::field("id", &GameDefinitionCore::id),
            schema::field("name", &GameDefinitionCore::name),
            schema::field("description", &GameDefinitionCore::description),
            schema::field("tags", &GameDefinitionCore::tags),
            schema::field("capabilities", &GameDefinitionCore::capabilities),
            schema::field("attributes", &GameDefinitionCore::attributes),
            schema::field("vitals", &GameDefinitionCore::vitals),
            schema::field("progression", &GameDefinitionCore::progression),
            schema::field("combat", &GameDefinitionCore::combat)
        );
    }
};

struct BlankGameCore {
    static GameDefinitionCore definition();
};

class CompiledGameCore {
public:
    static CompiledGameCore compile(GameDefinitionCore def);

    const GameDefinitionCore& definition() const noexcept { return def_; }
    const std::string& lifeVitalId() const noexcept { return lifeVitalId_; }
    const std::vector<std::string>& attributeIds() const noexcept { return attributeIds_; }
    const std::vector<std::string>& vitalIds() const noexcept { return vitalIds_; }

    int clampAttribute(std::string_view id, int64_t value) const;

    int64_t vitalMax(std::string_view vitalId,
                     int level,
                     const std::map<std::string, int>& attributes,
                     int64_t bonus = 0) const;

    std::optional<int> regenEveryTicks(std::string_view vitalId) const;
    std::optional<int64_t> regenAmount(std::string_view vitalId,
                                       int level,
                                       const std::map<std::string, int>& attributes) const;

    std::optional<int64_t> xpToNext(int level) const;

    int64_t meleeDamage(const std::map<std::string, int>& attacker,
                        const std::map<std::string, int>& defender,
                        int64_t weapon,
                        int64_t armor,
                        bool crit) const;

    int64_t rangedDamage(const std::map<std::string, int>& attacker,
                         const std::map<std::string, int>& defender,
                         int64_t weapon,
                         int64_t ammo,
                         int64_t armor,
                         bool crit) const;

    int64_t spellOutput(const std::map<std::string, int>& caster,
                        const std::map<std::string, int>& target,
                        int64_t basePower,
                        bool scales,
                        bool heals) const;

    int64_t critChanceBp(const std::map<std::string, int>& attacker) const;
    int64_t dodgeChanceBp(const std::map<std::string, int>& attacker,
                          const std::map<std::string, int>& defender) const;

    bool hasDamageTaken() const noexcept { return damageTaken_.has_value(); }
    int64_t damageTaken(const std::map<std::string, int>& defender, int64_t damage, int64_t armor) const;

private:
    CompiledGameCore(GameDefinitionCore def,
                     std::string lifeVitalId,
                     std::map<std::string, Formula> maxFormulas,
                     std::map<std::string, Formula> regenFormulas,
                     std::optional<Formula> xpFormula,
                     Formula melee,
                     Formula ranged,
                     Formula spell,
                     Formula critChance,
                     Formula dodgeChance,
                     std::optional<Formula> damageTaken);

    GameDefinitionCore def_;
    std::string lifeVitalId_;
    std::vector<std::string> attributeIds_;
    std::vector<std::string> vitalIds_;
    std::map<std::string, AttributeDefinition> attributesById_;
    std::map<std::string, Formula> maxFormulas_;
    std::map<std::string, Formula> regenFormulas_;
    std::optional<Formula> xpFormula_;
    Formula melee_;
    Formula ranged_;
    Formula spell_;
    Formula critChance_;
    Formula dodgeChance_;
    std::optional<Formula> damageTaken_;
};

} // namespace morgana::domain::game

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::game::VitalRole> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.VitalRole"; }
    struct Entry {
        const char* name;
        morgana::domain::game::VitalRole value;
    };
    static constexpr std::array<Entry, 1> entries() noexcept {
        return {{{ "life", morgana::domain::game::VitalRole::Life }}};
    }
};

} // namespace morgana::domain::schema
