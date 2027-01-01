#pragma once

#include "morgana/domain/script/ScriptEffect.hpp"

#include <array>
#include <string_view>

namespace morgana::domain::script {

struct ScriptCapability {
    static constexpr std::string_view kDamage = "damage";
    static constexpr std::string_view kHeal = "heal";
    static constexpr std::string_view kInventory = "inventory";
    static constexpr std::string_view kTeleport = "teleport";
    static constexpr std::string_view kStatus = "status";
    static constexpr std::string_view kMessage = "message";
    static constexpr std::string_view kVisual = "visual";
    static constexpr std::string_view kProjectile = "projectile";
    static constexpr std::string_view kProgression = "progression";
    static constexpr std::string_view kVital = "vital";
    static constexpr std::string_view kState = "state";
    static constexpr std::string_view kTiles = "tiles";
    static constexpr std::string_view kEvents = "events";

    static constexpr std::array<std::string_view, 13> kAll = {
        kDamage, kHeal, kInventory, kTeleport, kStatus, kMessage, kVisual,
        kProjectile, kProgression, kVital, kState, kTiles, kEvents
    };

    static std::string_view requiredCapability(const ScriptEffect& effect) noexcept;
};

} // namespace morgana::domain::script
