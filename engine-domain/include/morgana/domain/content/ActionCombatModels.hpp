#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::content {

struct ActionCombatLimits {
    static constexpr int kMaxPhaseTicks = 200;
    static constexpr int kMaxShortName = 8;
    static constexpr int kMaxSkillTicks = 400;
    static constexpr int kMaxCooldownTicks = 100'000;
    static constexpr int kMaxHitboxes = 16;
    static constexpr int kMaxWindows = 8;
    static constexpr int kMaxReachPixels = 640;
    static constexpr int kMaxHitGroup = 15;
    static constexpr int kMaxTargets = 64;
    static constexpr int kMaxDamagePercent = 10'000;
    static constexpr int kMaxReactionTicks = 100;
    static constexpr int kMaxKnockbackPixels = 320;
    static constexpr int kMaxHitStopTicks = 10;
    static constexpr int kMaxProjectileSpeed = 64;
    static constexpr int kMaxProjectileRange = 1280;
    static constexpr int kMaxGuardHoldTicks = 6000;
    static constexpr int kMaxSetSkills = 64;
    static constexpr int kMaxEdges = 256;
    static constexpr int kMaxInputBufferTicks = 20;
    static constexpr int kMaxComboGraceTicks = 20;
};

enum class HitboxShape { CIRCLE, RECT, ARC };
enum class HitReaction { NONE, STAGGER, KNOCKDOWN, AIRBORNE, GRAB };
enum class SkillArmorType { SUPER_ARMOR, INVULNERABLE };
enum class SkillDamageKind { MELEE, RANGED, SPELL };
enum class WeaponSetSlot { MAIN, SUB, AWAKENING };

struct SkillHit {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SkillHit"; }

    SkillDamageKind damageKind = SkillDamageKind::MELEE;
    int damagePercent = 100;
    HitReaction reaction = HitReaction::NONE;
    int reactionTicks = 0;
    int knockbackPixels = 0;
    int hitStopTicks = 0;
    std::optional<stats::StatusEffectType> statusEffectType = std::nullopt;
    int statusMagnitude = 0;
    int statusDurationTicks = 0;
    int chainTargets = 0;
    int chainRadiusPixels = 0;
    int chainDamagePercent = 60;
    int critBonusBp = 0;
    int critScalePercent = 100;
    bool electric = false;
    bool critElectrifies = false;
    int stunTicks = 30;
    bool knockbackRadial = false;
    int pullPixels = 0;

    bool operator==(const SkillHit&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("damageKind", &SkillHit::damageKind),
            schema::field("damagePercent", &SkillHit::damagePercent),
            schema::field("reaction", &SkillHit::reaction),
            schema::field("reactionTicks", &SkillHit::reactionTicks),
            schema::field("knockbackPixels", &SkillHit::knockbackPixels),
            schema::field("hitStopTicks", &SkillHit::hitStopTicks),
            schema::field("statusEffectType", &SkillHit::statusEffectType),
            schema::field("statusMagnitude", &SkillHit::statusMagnitude),
            schema::field("statusDurationTicks", &SkillHit::statusDurationTicks),
            schema::field("chainTargets", &SkillHit::chainTargets),
            schema::field("chainRadiusPixels", &SkillHit::chainRadiusPixels),
            schema::field("chainDamagePercent", &SkillHit::chainDamagePercent),
            schema::field("critBonusBp", &SkillHit::critBonusBp),
            schema::field("critScalePercent", &SkillHit::critScalePercent),
            schema::field("electric", &SkillHit::electric),
            schema::field("critElectrifies", &SkillHit::critElectrifies),
            schema::field("stunTicks", &SkillHit::stunTicks),
            schema::field("knockbackRadial", &SkillHit::knockbackRadial),
            schema::field("pullPixels", &SkillHit::pullPixels)
        );
    }
};

struct SkillProjectile {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SkillProjectile"; }

    int spriteId = 0;
    int speedPixelsPerTick = 12;
    int rangePixels = 224;
    bool pierce = false;
    bool freeAngle = false;
    int angleOffsetDegrees = 0;

    bool operator==(const SkillProjectile&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("spriteId", &SkillProjectile::spriteId),
            schema::field("speedPixelsPerTick", &SkillProjectile::speedPixelsPerTick),
            schema::field("rangePixels", &SkillProjectile::rangePixels),
            schema::field("pierce", &SkillProjectile::pierce),
            schema::field("freeAngle", &SkillProjectile::freeAngle),
            schema::field("angleOffsetDegrees", &SkillProjectile::angleOffsetDegrees)
        );
    }
};

struct SkillHitbox {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SkillHitbox"; }

    int fromTick = 0;
    int toTick = 0;
    HitboxShape shape = HitboxShape::ARC;
    int forwardPixels = 0;
    int sidePixels = 0;
    int radiusPixels = 0;
    int arcDegrees = 0;
    int lengthPixels = 0;
    int widthPixels = 0;
    int hitGroup = 0;
    int maxTargets = 0;
    SkillHit hit;
    std::optional<SkillProjectile> projectile = std::nullopt;
    bool groundTarget = false;
    int maxRangePixels = 0;

    bool operator==(const SkillHitbox&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("fromTick", &SkillHitbox::fromTick),
            schema::field("toTick", &SkillHitbox::toTick),
            schema::field("shape", &SkillHitbox::shape),
            schema::field("forwardPixels", &SkillHitbox::forwardPixels),
            schema::field("sidePixels", &SkillHitbox::sidePixels),
            schema::field("radiusPixels", &SkillHitbox::radiusPixels),
            schema::field("arcDegrees", &SkillHitbox::arcDegrees),
            schema::field("lengthPixels", &SkillHitbox::lengthPixels),
            schema::field("widthPixels", &SkillHitbox::widthPixels),
            schema::field("hitGroup", &SkillHitbox::hitGroup),
            schema::field("maxTargets", &SkillHitbox::maxTargets),
            schema::field("hit", &SkillHitbox::hit),
            schema::field("projectile", &SkillHitbox::projectile),
            schema::field("groundTarget", &SkillHitbox::groundTarget),
            schema::field("maxRangePixels", &SkillHitbox::maxRangePixels)
        );
    }
};

struct SkillArmorWindow {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SkillArmorWindow"; }

    int fromTick = 0;
    int toTick = 0;
    SkillArmorType type = SkillArmorType::SUPER_ARMOR;

    bool operator==(const SkillArmorWindow&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("fromTick", &SkillArmorWindow::fromTick),
            schema::field("toTick", &SkillArmorWindow::toTick),
            schema::field("type", &SkillArmorWindow::type)
        );
    }
};

struct SkillMove {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SkillMove"; }

    int fromTick = 0;
    int toTick = 0;
    int forwardPixels = 0;
    int sidePixels = 0;
    bool toAim = false;
    int maxPixels = 0;
    int minPixels = 0;

    bool operator==(const SkillMove&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("fromTick", &SkillMove::fromTick),
            schema::field("toTick", &SkillMove::toTick),
            schema::field("forwardPixels", &SkillMove::forwardPixels),
            schema::field("sidePixels", &SkillMove::sidePixels),
            schema::field("toAim", &SkillMove::toAim),
            schema::field("maxPixels", &SkillMove::maxPixels),
            schema::field("minPixels", &SkillMove::minPixels)
        );
    }
};

struct SkillGuard {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.SkillGuard"; }

    int arcDegrees = 120;
    int maxHoldTicks = 0;
    std::map<std::string, int> blockCosts;
    int damageReductionPercent = 100;

    bool operator==(const SkillGuard&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("arcDegrees", &SkillGuard::arcDegrees),
            schema::field("maxHoldTicks", &SkillGuard::maxHoldTicks),
            schema::field("blockCosts", &SkillGuard::blockCosts),
            schema::field("damageReductionPercent", &SkillGuard::damageReductionPercent)
        );
    }
};

struct ActionSkillDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ActionSkillDefinition"; }

    int id = 0;
    std::string name;
    std::string description;
    std::string shortName;
    int iconId = 1;
    int levelReq = 1;
    int weaponProficiencyLevelReq = 0;
    std::string ultimateStyle;
    int startupTicks = 2;
    int activeTicks = 2;
    int recoveryTicks = 6;
    std::optional<int> cancelFromTick = std::nullopt;
    std::map<std::string, int> costs;
    int cooldownTicks = 0;
    bool aimLock = true;
    std::vector<SkillHitbox> hitboxes;
    std::vector<SkillArmorWindow> armor;
    std::vector<SkillMove> moves;
    std::optional<SkillGuard> guard = std::nullopt;
    int animationId = 0;
    std::string soundId;
    std::string effect;
    int schemaVersion = ContentSchema::kCurrentVersion;

    int totalTicks() const noexcept { return startupTicks + activeTicks + recoveryTicks; }
    int activeFromTick() const noexcept { return startupTicks; }
    int recoveryFromTick() const noexcept { return startupTicks + activeTicks; }
    int effectiveCancelFromTick() const noexcept { return cancelFromTick.value_or(recoveryFromTick()); }
    bool isFree() const noexcept;

    bool operator==(const ActionSkillDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ActionSkillDefinition::id),
            schema::field("name", &ActionSkillDefinition::name),
            schema::field("description", &ActionSkillDefinition::description),
            schema::field("shortName", &ActionSkillDefinition::shortName),
            schema::field("iconId", &ActionSkillDefinition::iconId),
            schema::field("levelReq", &ActionSkillDefinition::levelReq),
            schema::field("weaponProficiencyLevelReq", &ActionSkillDefinition::weaponProficiencyLevelReq),
            schema::field("ultimateStyle", &ActionSkillDefinition::ultimateStyle),
            schema::field("startupTicks", &ActionSkillDefinition::startupTicks),
            schema::field("activeTicks", &ActionSkillDefinition::activeTicks),
            schema::field("recoveryTicks", &ActionSkillDefinition::recoveryTicks),
            schema::field("cancelFromTick", &ActionSkillDefinition::cancelFromTick),
            schema::field("costs", &ActionSkillDefinition::costs),
            schema::field("cooldownTicks", &ActionSkillDefinition::cooldownTicks),
            schema::field("aimLock", &ActionSkillDefinition::aimLock),
            schema::field("hitboxes", &ActionSkillDefinition::hitboxes),
            schema::field("armor", &ActionSkillDefinition::armor),
            schema::field("moves", &ActionSkillDefinition::moves),
            schema::field("guard", &ActionSkillDefinition::guard),
            schema::field("animationId", &ActionSkillDefinition::animationId),
            schema::field("soundId", &ActionSkillDefinition::soundId),
            schema::field("effect", &ActionSkillDefinition::effect),
            schema::field("schemaVersion", &ActionSkillDefinition::schemaVersion)
        );
    }
};

struct ComboEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ComboEntry"; }

    std::string input;
    int skillId = 0;

    bool operator==(const ComboEntry&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("input", &ComboEntry::input),
            schema::field("skillId", &ComboEntry::skillId)
        );
    }
};

struct ComboEdge {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.ComboEdge"; }

    int fromSkillId = 0;
    std::string input;
    int toSkillId = 0;
    int windowTicks = 8;
    bool requiresHit = false;

    bool operator==(const ComboEdge&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("fromSkillId", &ComboEdge::fromSkillId),
            schema::field("input", &ComboEdge::input),
            schema::field("toSkillId", &ComboEdge::toSkillId),
            schema::field("windowTicks", &ComboEdge::windowTicks),
            schema::field("requiresHit", &ComboEdge::requiresHit)
        );
    }
};

struct WeaponSetDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.WeaponSetDefinition"; }

    int id = 0;
    std::string name;
    std::string description;
    WeaponSetSlot slot = WeaponSetSlot::MAIN;
    std::set<int> classIds;
    std::set<std::string> weaponTypes;
    int levelReq = 1;
    int inputBufferTicks = 6;
    std::vector<int> skillIds;
    std::vector<ComboEntry> entries;
    std::vector<ComboEdge> edges;
    int empowerSkillId = 0;
    int empoweredSkillId = 0;
    int momentumPerDodge = 34;
    int empowerTicks = 200;
    bool empowerOnCrit = false;
    int empowerChancePercent = 100;
    int empowerCooldownTicks = 0;
    int schemaVersion = ContentSchema::kCurrentVersion;

    bool operator==(const WeaponSetDefinition&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &WeaponSetDefinition::id),
            schema::field("name", &WeaponSetDefinition::name),
            schema::field("description", &WeaponSetDefinition::description),
            schema::field("slot", &WeaponSetDefinition::slot),
            schema::field("classIds", &WeaponSetDefinition::classIds),
            schema::field("weaponTypes", &WeaponSetDefinition::weaponTypes),
            schema::field("levelReq", &WeaponSetDefinition::levelReq),
            schema::field("inputBufferTicks", &WeaponSetDefinition::inputBufferTicks),
            schema::field("skillIds", &WeaponSetDefinition::skillIds),
            schema::field("entries", &WeaponSetDefinition::entries),
            schema::field("edges", &WeaponSetDefinition::edges),
            schema::field("empowerSkillId", &WeaponSetDefinition::empowerSkillId),
            schema::field("empoweredSkillId", &WeaponSetDefinition::empoweredSkillId),
            schema::field("momentumPerDodge", &WeaponSetDefinition::momentumPerDodge),
            schema::field("empowerTicks", &WeaponSetDefinition::empowerTicks),
            schema::field("empowerOnCrit", &WeaponSetDefinition::empowerOnCrit),
            schema::field("empowerChancePercent", &WeaponSetDefinition::empowerChancePercent),
            schema::field("empowerCooldownTicks", &WeaponSetDefinition::empowerCooldownTicks),
            schema::field("schemaVersion", &WeaponSetDefinition::schemaVersion)
        );
    }
};

struct InputTokens {
    static constexpr std::array<const char*, 2> kModifiers = {"SHIFT", "CTRL"};
    static constexpr std::array<const char*, 4> kDirections = {"FORWARD", "BACK", "LEFT", "RIGHT"};
    static constexpr std::array<const char*, 7> kKeys = {"LMB", "RMB", "SPACE", "Q", "E", "F", "TAB"};

    static std::optional<std::string> canonical(std::string_view text);
    static bool isValid(std::string_view text);
};

} // namespace morgana::domain::content

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::content::HitboxShape> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.HitboxShape"; }
    struct Entry { const char* name; morgana::domain::content::HitboxShape value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using H = morgana::domain::content::HitboxShape;
        return {{{"CIRCLE", H::CIRCLE}, {"RECT", H::RECT}, {"ARC", H::ARC}}};
    }
};

template <>
struct EnumTraits<morgana::domain::content::HitReaction> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.HitReaction"; }
    struct Entry { const char* name; morgana::domain::content::HitReaction value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using R = morgana::domain::content::HitReaction;
        return {{{"NONE", R::NONE}, {"STAGGER", R::STAGGER}, {"KNOCKDOWN", R::KNOCKDOWN}, {"AIRBORNE", R::AIRBORNE}, {"GRAB", R::GRAB}}};
    }
};

template <>
struct EnumTraits<morgana::domain::content::SkillArmorType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.SkillArmorType"; }
    struct Entry { const char* name; morgana::domain::content::SkillArmorType value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using A = morgana::domain::content::SkillArmorType;
        return {{{"SUPER_ARMOR", A::SUPER_ARMOR}, {"INVULNERABLE", A::INVULNERABLE}}};
    }
};

template <>
struct EnumTraits<morgana::domain::content::SkillDamageKind> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.SkillDamageKind"; }
    struct Entry { const char* name; morgana::domain::content::SkillDamageKind value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using D = morgana::domain::content::SkillDamageKind;
        return {{{"MELEE", D::MELEE}, {"RANGED", D::RANGED}, {"SPELL", D::SPELL}}};
    }
};

template <>
struct EnumTraits<morgana::domain::content::WeaponSetSlot> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.WeaponSetSlot"; }
    struct Entry { const char* name; morgana::domain::content::WeaponSetSlot value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using W = morgana::domain::content::WeaponSetSlot;
        return {{{"MAIN", W::MAIN}, {"SUB", W::SUB}, {"AWAKENING", W::AWAKENING}}};
    }
};

} // namespace morgana::domain::schema
