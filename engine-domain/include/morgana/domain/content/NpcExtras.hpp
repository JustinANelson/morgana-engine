#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::domain::content {

enum class BossZoneShape {
    AROUND_TARGET,
    AROUND_SELF,
};

struct BossAbility {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.BossAbility"; }

    int spellId = 0;
    BossZoneShape shape = BossZoneShape::AROUND_TARGET;
    int radiusTiles = 2;
    int windUpTicks = 40;
    int cooldownTicks = 160;
    std::string warning;

    bool operator==(const BossAbility&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("spellId", &BossAbility::spellId),
            schema::field("shape", &BossAbility::shape),
            schema::field("radiusTiles", &BossAbility::radiusTiles),
            schema::field("windUpTicks", &BossAbility::windUpTicks),
            schema::field("cooldownTicks", &BossAbility::cooldownTicks),
            schema::field("warning", &BossAbility::warning)
        );
    }
};

struct BossPhase {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.BossPhase"; }

    int fromLifePercent = 100;
    std::string announce;
    int attackPercent = 100;
    int moveSpeedPercent = 100;
    std::vector<int> summonNpcIds;
    std::vector<BossAbility> abilities;

    bool operator==(const BossPhase&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("fromLifePercent", &BossPhase::fromLifePercent),
            schema::field("announce", &BossPhase::announce),
            schema::field("attackPercent", &BossPhase::attackPercent),
            schema::field("moveSpeedPercent", &BossPhase::moveSpeedPercent),
            schema::field("summonNpcIds", &BossPhase::summonNpcIds),
            schema::field("abilities", &BossPhase::abilities)
        );
    }
};

struct BossEncounter {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.BossEncounter"; }

    std::vector<BossPhase> phases;
    int64_t lockoutTicks = 0;
    int enrageAfterTicks = 0;
    int enrageAttackPercent = 150;
    int enrageMoveSpeedPercent = 100;
    std::string enrageAnnounce;

    bool operator==(const BossEncounter&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("phases", &BossEncounter::phases),
            schema::field("lockoutTicks", &BossEncounter::lockoutTicks),
            schema::field("enrageAfterTicks", &BossEncounter::enrageAfterTicks),
            schema::field("enrageAttackPercent", &BossEncounter::enrageAttackPercent),
            schema::field("enrageMoveSpeedPercent", &BossEncounter::enrageMoveSpeedPercent),
            schema::field("enrageAnnounce", &BossEncounter::enrageAnnounce)
        );
    }
};

struct PetTraits {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.PetTraits"; }

    int maxLevel = 20;
    int xpPerLevel = 200;
    int xpSharePercent = 50;
    int damagePerLevelPercent = 10;
    int followDistance = 2;
    bool fights = true;

    bool operator==(const PetTraits&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("maxLevel", &PetTraits::maxLevel),
            schema::field("xpPerLevel", &PetTraits::xpPerLevel),
            schema::field("xpSharePercent", &PetTraits::xpSharePercent),
            schema::field("damagePerLevelPercent", &PetTraits::damagePerLevelPercent),
            schema::field("followDistance", &PetTraits::followDistance),
            schema::field("fights", &PetTraits::fights)
        );
    }
};

struct CompanionTraits {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.CompanionTraits"; }

    int followDistance = 2;
    int engageRangeTiles = 7;
    int attackRangeTiles = 1;
    int damagePerOwnerLevelPercent = 10;
    int attackAnimationId = 0;
    int regroupTiles = 14;
    bool followInSafeZone = true;
    std::optional<int> hidesNpcId = std::nullopt;

    bool operator==(const CompanionTraits&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("followDistance", &CompanionTraits::followDistance),
            schema::field("engageRangeTiles", &CompanionTraits::engageRangeTiles),
            schema::field("attackRangeTiles", &CompanionTraits::attackRangeTiles),
            schema::field("damagePerOwnerLevelPercent", &CompanionTraits::damagePerOwnerLevelPercent),
            schema::field("attackAnimationId", &CompanionTraits::attackAnimationId),
            schema::field("regroupTiles", &CompanionTraits::regroupTiles),
            schema::field("followInSafeZone", &CompanionTraits::followInSafeZone),
            schema::field("hidesNpcId", &CompanionTraits::hidesNpcId)
        );
    }
};

struct NpcAura {
    static constexpr const char* kStyleGlyphRings = "glyph_rings";
    static constexpr const char* kStyleHalo = "halo";
    static constexpr const char* kStylePortalGate = "portal_gate";
    static constexpr int kMinRadius = 8;
    static constexpr int kMaxRadius = 256;
    static constexpr int kMinRings = 1;
    static constexpr int kMaxRings = 4;
    static constexpr int kMinGlyphs = 3;
    static constexpr int kMaxGlyphs = 48;
    static constexpr int kMinTurnMillis = 500;
    static constexpr int kMaxTurnMillis = 120000;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.content.NpcAura"; }

    std::string style = kStyleGlyphRings;
    std::string colorHex = "#7FD4FF";
    int radiusPixels = 40;
    int rings = 3;
    int glyphsPerRing = 12;
    int turnMillis = 8000;

    bool operator==(const NpcAura&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("style", &NpcAura::style),
            schema::field("colorHex", &NpcAura::colorHex),
            schema::field("radiusPixels", &NpcAura::radiusPixels),
            schema::field("rings", &NpcAura::rings),
            schema::field("glyphsPerRing", &NpcAura::glyphsPerRing),
            schema::field("turnMillis", &NpcAura::turnMillis)
        );
    }
};

} // namespace morgana::domain::content

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::content::BossZoneShape> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.content.BossZoneShape"; }
    struct Entry {
        const char* name;
        morgana::domain::content::BossZoneShape value;
    };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using Z = morgana::domain::content::BossZoneShape;
        return {{{"AROUND_TARGET", Z::AROUND_TARGET}, {"AROUND_SELF", Z::AROUND_SELF}}};
    }
};

} // namespace morgana::domain::schema
