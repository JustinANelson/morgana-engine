#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <array>
#include <set>

namespace morgana::domain::access {

enum class PermissionFlag {
    CHAT,
    PARTY,
    GUILD,
    TRADE,
    KICK_MUTE,
    WARP_TO_PLAYER,
    SUMMON_PLAYER,
    BAN_PLAYER,
    WARP_TO_MAP,
    EDIT_MAP,
    EDIT_CONTENT,
    SPAWN_ITEM,
    SET_ACCESS,
    SERVER_MAINTENANCE,
    NARRATE,
};

enum class AccessLevel {
    PLAYER = 0,
    MONITOR = 1,
    MAPPER = 2,
    DEVELOPER = 3,
    OWNER = 4,
};

inline constexpr int accessRank(AccessLevel level) noexcept {
    return static_cast<int>(level);
}

inline constexpr const char* accessTitle(AccessLevel level) noexcept {
    switch (level) {
        case AccessLevel::PLAYER: return "Player";
        case AccessLevel::MONITOR: return "Monitor";
        case AccessLevel::MAPPER: return "Mapper";
        case AccessLevel::DEVELOPER: return "Developer";
        case AccessLevel::OWNER: return "Owner";
    }
    return "Player";
}

inline constexpr const char* accessNameplateColorHex(AccessLevel level) noexcept {
    switch (level) {
        case AccessLevel::PLAYER: return "#FFFFFF";
        case AccessLevel::MONITOR: return "#38BDF8";
        case AccessLevel::MAPPER: return "#4ADE80";
        case AccessLevel::DEVELOPER: return "#C084FC";
        case AccessLevel::OWNER: return "#FACC15";
    }
    return "#FFFFFF";
}

inline std::set<PermissionFlag> defaultPermissions(AccessLevel level) {
    std::set<PermissionFlag> perms = {
        PermissionFlag::CHAT,
        PermissionFlag::PARTY,
        PermissionFlag::GUILD,
        PermissionFlag::TRADE,
    };
    if (accessRank(level) >= accessRank(AccessLevel::MONITOR)) {
        perms.insert(PermissionFlag::KICK_MUTE);
        perms.insert(PermissionFlag::WARP_TO_PLAYER);
        perms.insert(PermissionFlag::SUMMON_PLAYER);
        perms.insert(PermissionFlag::NARRATE);
    }
    if (accessRank(level) >= accessRank(AccessLevel::MAPPER)) {
        perms.insert(PermissionFlag::WARP_TO_MAP);
        perms.insert(PermissionFlag::EDIT_MAP);
    }
    if (accessRank(level) >= accessRank(AccessLevel::DEVELOPER)) {
        perms.insert(PermissionFlag::EDIT_CONTENT);
        perms.insert(PermissionFlag::SPAWN_ITEM);
        perms.insert(PermissionFlag::BAN_PLAYER);
    }
    if (level == AccessLevel::OWNER) {
        perms.insert(PermissionFlag::SET_ACCESS);
        perms.insert(PermissionFlag::SERVER_MAINTENANCE);
    }
    return perms;
}

inline constexpr bool hasAtLeast(AccessLevel level, AccessLevel other) noexcept {
    return accessRank(level) >= accessRank(other);
}

inline bool hasPermission(AccessLevel level,
                          PermissionFlag flag,
                          const std::set<PermissionFlag>& extraPermissions = {},
                          const std::set<PermissionFlag>& revokedPermissions = {}) {
    if (revokedPermissions.contains(flag) && level != AccessLevel::OWNER) {
        return false;
    }
    if (extraPermissions.contains(flag)) {
        return true;
    }
    const auto defaults = defaultPermissions(level);
    return defaults.contains(flag);
}

inline bool canOpenAdminPanel(AccessLevel level,
                              const std::set<PermissionFlag>& extraPermissions = {}) {
    return hasAtLeast(level, AccessLevel::MAPPER) ||
           extraPermissions.contains(PermissionFlag::EDIT_MAP) ||
           extraPermissions.contains(PermissionFlag::EDIT_CONTENT);
}

inline constexpr AccessLevel accessLevelFromRank(int rank) noexcept {
    if (rank >= accessRank(AccessLevel::OWNER)) return AccessLevel::OWNER;
    switch (rank) {
        case 0: return AccessLevel::PLAYER;
        case 1: return AccessLevel::MONITOR;
        case 2: return AccessLevel::MAPPER;
        case 3: return AccessLevel::DEVELOPER;
        default: return AccessLevel::PLAYER;
    }
}

} // namespace morgana::domain::access

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::access::PermissionFlag> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.access.PermissionFlag"; }
    struct Entry {
        const char* name;
        morgana::domain::access::PermissionFlag value;
    };
    static constexpr std::array<Entry, 15> entries() noexcept {
        using F = morgana::domain::access::PermissionFlag;
        return {{
            {"CHAT", F::CHAT}, {"PARTY", F::PARTY}, {"GUILD", F::GUILD}, {"TRADE", F::TRADE},
            {"KICK_MUTE", F::KICK_MUTE}, {"WARP_TO_PLAYER", F::WARP_TO_PLAYER},
            {"SUMMON_PLAYER", F::SUMMON_PLAYER}, {"BAN_PLAYER", F::BAN_PLAYER},
            {"WARP_TO_MAP", F::WARP_TO_MAP}, {"EDIT_MAP", F::EDIT_MAP},
            {"EDIT_CONTENT", F::EDIT_CONTENT}, {"SPAWN_ITEM", F::SPAWN_ITEM},
            {"SET_ACCESS", F::SET_ACCESS}, {"SERVER_MAINTENANCE", F::SERVER_MAINTENANCE},
            {"NARRATE", F::NARRATE},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::access::AccessLevel> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.access.AccessLevel"; }
    struct Entry {
        const char* name;
        morgana::domain::access::AccessLevel value;
    };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using L = morgana::domain::access::AccessLevel;
        return {{
            {"PLAYER", L::PLAYER}, {"MONITOR", L::MONITOR}, {"MAPPER", L::MAPPER},
            {"DEVELOPER", L::DEVELOPER}, {"OWNER", L::OWNER},
        }};
    }
};

} // namespace morgana::domain::schema
