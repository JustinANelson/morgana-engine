#pragma once

#include "core/GamepadProfile.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>

namespace morgana::core {

enum class GamepadButton {
    NONE = 0,
    SOUTH,
    EAST,
    WEST,
    NORTH,
    BACK,
    START,
    LEFT_STICK,
    RIGHT_STICK,
    LEFT_SHOULDER,
    RIGHT_SHOULDER,
    DPAD_UP,
    DPAD_DOWN,
    DPAD_LEFT,
    DPAD_RIGHT,
    LEFT_TRIGGER,
    RIGHT_TRIGGER
};

enum class GamepadAction {
    ATTACK = 0,
    INTERACT,
    DODGE_OR_SKILL5,
    HOTBAR_1,
    CYCLE_TARGET,
    INVENTORY,
    CHARACTER,
    SETTINGS,
    QUICK_CHAT,
    ZOOM,
    SKILL_MOD,
    ITEM_MOD,
    COUNT
};

struct GamepadMapping {
    static constexpr std::size_t kActionCount = static_cast<std::size_t>(GamepadAction::COUNT);

    std::array<GamepadButton, kActionCount> bindings{};
    float stickDeadzone = 0.22f;
    float triggerThreshold = 0.37f;
    int glyphOverride = 0; // 0 = Auto, 1 = Xbox, 2 = PlayStation, 3 = Nintendo

    static GamepadMapping defaults();

    GamepadButton buttonFor(GamepadAction action) const;
    std::optional<GamepadAction> actionFor(GamepadButton button, bool includeModifiers = false) const;

    /** Assigns [newButton] to [action]; if another action already holds [newButton], swaps them. */
    void rebind(GamepadAction action, GamepadButton newButton);
    void resetDefaults();
    void clampThresholds();

    GlyphFamily effectiveGlyphFamily(GlyphFamily detected) const;

    static const char* actionLabel(GamepadAction action);
    static const char* actionKey(GamepadAction action);
    static const char* buttonKey(GamepadButton button);
    static GamepadButton buttonFromKey(const std::string& key);
    static const char* buttonLabel(GamepadButton button, GlyphFamily family);
};

} // namespace morgana::core
