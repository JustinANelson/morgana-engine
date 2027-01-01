#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/access/AccessLevel.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::entity {

enum class HotbarBindingType {
    NONE,
    ITEM,
    SPELL,
};

struct HotbarSlot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.HotbarSlot"; }

    int index = 0;
    HotbarBindingType type = HotbarBindingType::NONE;
    int targetId = 0;

    bool operator==(const HotbarSlot&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("index", &HotbarSlot::index),
            schema::field("type", &HotbarSlot::type),
            schema::field("targetId", &HotbarSlot::targetId)
        );
    }
};

struct AccountDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.AccountDocument"; }

    std::string id;
    std::string username;
    std::string passwordHash;
    access::AccessLevel accessLevel = access::AccessLevel::PLAYER;
    std::set<access::PermissionFlag> extraPermissions;
    bool banned = false;
    int64_t mutedUntilTick = 0;
    std::vector<std::string> characterIds;
    std::set<std::string> tipsSeen;
    bool tipsOff = false;
    int schemaVersion = 1;

    bool operator==(const AccountDocument&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &AccountDocument::id),
            schema::field("username", &AccountDocument::username),
            schema::field("passwordHash", &AccountDocument::passwordHash),
            schema::field("accessLevel", &AccountDocument::accessLevel),
            schema::field("extraPermissions", &AccountDocument::extraPermissions),
            schema::field("banned", &AccountDocument::banned),
            schema::field("mutedUntilTick", &AccountDocument::mutedUntilTick),
            schema::field("characterIds", &AccountDocument::characterIds),
            schema::field("tipsSeen", &AccountDocument::tipsSeen),
            schema::field("tipsOff", &AccountDocument::tipsOff),
            schema::field("schemaVersion", &AccountDocument::schemaVersion)
        );
    }
};

enum class PkMode {
    PEACE,
    TEAM,
    GUILD,
    PK,
};

inline constexpr const char* pkModeLabel(PkMode mode) noexcept {
    switch (mode) {
        case PkMode::PEACE: return "Peace";
        case PkMode::TEAM: return "Team";
        case PkMode::GUILD: return "Guild";
        case PkMode::PK: return "PK";
    }
    return "Peace";
}

enum class Stance {
    SAFE,
    PVE,
    PVP,
};

inline constexpr const char* stanceLabel(Stance stance) noexcept {
    switch (stance) {
        case Stance::SAFE: return "Safe";
        case Stance::PVE: return "PvE";
        case Stance::PVP: return "PvP";
    }
    return "PvE";
}

struct TrainingFocusKind {
    static constexpr const char* kWeapon = "WEAPON";
    static constexpr const char* kSkill = "SKILL";
};

struct CharacterTrainingState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CharacterTrainingState"; }

    std::string focusKind;
    std::string focusId;
    int foodTier = 0;
    int fueledSeconds = 0;
    int capSeconds = 0;
    int64_t lastOnlineEpochMs = 0;
    bool afkActive = false;
    int64_t afkDayIndex = 0;
    int afkUsedSecondsToday = 0;

    int remainingAfkSeconds(int dailyLimitMinutes, int64_t currentDayIndex) const noexcept {
        const int cap = std::max(0, dailyLimitMinutes) * 60;
        const int used = (currentDayIndex > 0 && afkDayIndex == currentDayIndex) ? afkUsedSecondsToday : 0;
        return std::max(0, cap - used);
    }

    bool operator==(const CharacterTrainingState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("focusKind", &CharacterTrainingState::focusKind),
            schema::field("focusId", &CharacterTrainingState::focusId),
            schema::field("foodTier", &CharacterTrainingState::foodTier),
            schema::field("fueledSeconds", &CharacterTrainingState::fueledSeconds),
            schema::field("capSeconds", &CharacterTrainingState::capSeconds),
            schema::field("lastOnlineEpochMs", &CharacterTrainingState::lastOnlineEpochMs),
            schema::field("afkActive", &CharacterTrainingState::afkActive),
            schema::field("afkDayIndex", &CharacterTrainingState::afkDayIndex),
            schema::field("afkUsedSecondsToday", &CharacterTrainingState::afkUsedSecondsToday)
        );
    }
};

struct CharacterLifeskillState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.CharacterLifeskillState"; }

    std::map<std::string, int> levels;
    std::map<std::string, int> progress;
    std::set<std::string> journeymanBranches;
    std::set<std::string> grandmasterBranches;

    int levelOf(std::string_view id) const {
        auto it = levels.find(std::string(id));
        return std::max(1, it == levels.end() ? 1 : it->second);
    }

    int progressOf(std::string_view id) const {
        auto it = progress.find(std::string(id));
        return std::max(0, it == progress.end() ? 0 : it->second);
    }

    int branchLevelOf(std::string_view branchId, int apprenticeMaxLevel = 5) const {
        const std::string key(branchId);
        if (!journeymanBranches.contains(key)) return 0;
        auto it = levels.find(key);
        const int fallback = apprenticeMaxLevel + 1;
        return std::max(fallback, it == levels.end() ? fallback : it->second);
    }

    bool operator==(const CharacterLifeskillState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("levels", &CharacterLifeskillState::levels),
            schema::field("progress", &CharacterLifeskillState::progress),
            schema::field("journeymanBranches", &CharacterLifeskillState::journeymanBranches),
            schema::field("grandmasterBranches", &CharacterLifeskillState::grandmasterBranches)
        );
    }
};

struct Friendship {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.Friendship"; }

    int points = 0;
    int64_t talkedDay = -1;
    int64_t giftDay = -1;
    int giftsToday = 0;
    int64_t giftWeek = -1;
    int giftsThisWeek = 0;

    bool talkedOn(int64_t day) const noexcept { return talkedDay == day; }
    int giftsOn(int64_t day) const noexcept { return (giftDay == day) ? giftsToday : 0; }
    int giftsInWeek(int64_t week) const noexcept { return (giftWeek == week) ? giftsThisWeek : 0; }

    bool operator==(const Friendship&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("points", &Friendship::points),
            schema::field("talkedDay", &Friendship::talkedDay),
            schema::field("giftDay", &Friendship::giftDay),
            schema::field("giftsToday", &Friendship::giftsToday),
            schema::field("giftWeek", &Friendship::giftWeek),
            schema::field("giftsThisWeek", &Friendship::giftsThisWeek)
        );
    }
};

struct PetState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.PetState"; }

    int level = 1;
    int xp = 0;
    std::string name;

    bool operator==(const PetState&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("level", &PetState::level),
            schema::field("xp", &PetState::xp),
            schema::field("name", &PetState::name)
        );
    }
};

struct BossZone {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.BossZone"; }

    int centerX = 0;
    int centerY = 0;
    int radius = 0;
    int64_t resolveTick = 0;
    int spellId = 0;

    bool operator==(const BossZone&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("centerX", &BossZone::centerX),
            schema::field("centerY", &BossZone::centerY),
            schema::field("radius", &BossZone::radius),
            schema::field("resolveTick", &BossZone::resolveTick),
            schema::field("spellId", &BossZone::spellId)
        );
    }
};

struct NpcScale {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.entity.NpcScale"; }

    int hpPercent = 100;
    int attackPercent = 100;
    int xpPercent = 100;
    int levelBonus = 0;
    int dropRatePercent = 100;

    bool operator==(const NpcScale&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("hpPercent", &NpcScale::hpPercent),
            schema::field("attackPercent", &NpcScale::attackPercent),
            schema::field("xpPercent", &NpcScale::xpPercent),
            schema::field("levelBonus", &NpcScale::levelBonus),
            schema::field("dropRatePercent", &NpcScale::dropRatePercent)
        );
    }
};

} // namespace morgana::domain::entity

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::entity::HotbarBindingType> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.entity.HotbarBindingType"; }
    struct Entry { const char* name; morgana::domain::entity::HotbarBindingType value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using H = morgana::domain::entity::HotbarBindingType;
        return {{{"NONE", H::NONE}, {"ITEM", H::ITEM}, {"SPELL", H::SPELL}}};
    }
};

template <>
struct EnumTraits<morgana::domain::entity::PkMode> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.entity.PkMode"; }
    struct Entry { const char* name; morgana::domain::entity::PkMode value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using P = morgana::domain::entity::PkMode;
        return {{{"PEACE", P::PEACE}, {"TEAM", P::TEAM}, {"GUILD", P::GUILD}, {"PK", P::PK}}};
    }
};

template <>
struct EnumTraits<morgana::domain::entity::Stance> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.game.Stance"; }
    struct Entry { const char* name; morgana::domain::entity::Stance value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using S = morgana::domain::entity::Stance;
        return {{{"SAFE", S::SAFE}, {"PVE", S::PVE}, {"PVP", S::PVP}}};
    }
};

} // namespace morgana::domain::schema
