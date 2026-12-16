#include "core/GamepadMapping.hpp"

#include <algorithm>

namespace morgana::core {

GamepadMapping GamepadMapping::defaults() {
    GamepadMapping m;
    m.resetDefaults();
    return m;
}

void GamepadMapping::resetDefaults() {
    bindings[static_cast<std::size_t>(GamepadAction::ATTACK)] = GamepadButton::WEST;
    bindings[static_cast<std::size_t>(GamepadAction::INTERACT)] = GamepadButton::SOUTH;
    bindings[static_cast<std::size_t>(GamepadAction::DODGE_OR_SKILL5)] = GamepadButton::EAST;
    bindings[static_cast<std::size_t>(GamepadAction::HOTBAR_1)] = GamepadButton::NORTH;
    bindings[static_cast<std::size_t>(GamepadAction::CYCLE_TARGET)] = GamepadButton::RIGHT_SHOULDER;
    bindings[static_cast<std::size_t>(GamepadAction::INVENTORY)] = GamepadButton::LEFT_SHOULDER;
    bindings[static_cast<std::size_t>(GamepadAction::CHARACTER)] = GamepadButton::BACK;
    bindings[static_cast<std::size_t>(GamepadAction::SETTINGS)] = GamepadButton::START;
    bindings[static_cast<std::size_t>(GamepadAction::QUICK_CHAT)] = GamepadButton::LEFT_STICK;
    bindings[static_cast<std::size_t>(GamepadAction::ZOOM)] = GamepadButton::RIGHT_STICK;
    bindings[static_cast<std::size_t>(GamepadAction::SKILL_MOD)] = GamepadButton::RIGHT_TRIGGER;
    bindings[static_cast<std::size_t>(GamepadAction::ITEM_MOD)] = GamepadButton::LEFT_TRIGGER;
    stickDeadzone = 0.22f;
    triggerThreshold = 0.37f;
    glyphOverride = 0;
}

void GamepadMapping::clampThresholds() {
    stickDeadzone = std::clamp(stickDeadzone, 0.05f, 0.60f);
    triggerThreshold = std::clamp(triggerThreshold, 0.10f, 0.90f);
    glyphOverride = std::clamp(glyphOverride, 0, 3);
}

GamepadButton GamepadMapping::buttonFor(GamepadAction action) const {
    const auto idx = static_cast<std::size_t>(action);
    if (idx >= kActionCount) return GamepadButton::NONE;
    return bindings[idx];
}

std::optional<GamepadAction> GamepadMapping::actionFor(GamepadButton button, bool includeModifiers) const {
    if (button == GamepadButton::NONE) return std::nullopt;
    for (std::size_t i = 0; i < kActionCount; ++i) {
        const auto act = static_cast<GamepadAction>(i);
        if (!includeModifiers && (act == GamepadAction::SKILL_MOD || act == GamepadAction::ITEM_MOD)) {
            continue;
        }
        if (bindings[i] == button) return act;
    }
    return std::nullopt;
}

void GamepadMapping::rebind(GamepadAction action, GamepadButton newButton) {
    const auto idx = static_cast<std::size_t>(action);
    if (idx >= kActionCount || newButton == GamepadButton::NONE) return;
    const GamepadButton prev = bindings[idx];
    if (prev == newButton) return;
    for (std::size_t i = 0; i < kActionCount; ++i) {
        if (i != idx && bindings[i] == newButton) {
            bindings[i] = prev;
            break;
        }
    }
    bindings[idx] = newButton;
}

GlyphFamily GamepadMapping::effectiveGlyphFamily(GlyphFamily detected) const {
    switch (glyphOverride) {
        case 1: return GlyphFamily::XBOX;
        case 2: return GlyphFamily::PLAYSTATION;
        case 3: return GlyphFamily::NINTENDO;
        default: return detected;
    }
}

const char* GamepadMapping::actionLabel(GamepadAction action) {
    switch (action) {
        case GamepadAction::ATTACK: return "Attack";
        case GamepadAction::INTERACT: return "Interact";
        case GamepadAction::DODGE_OR_SKILL5: return "Skill 5 / Dodge";
        case GamepadAction::HOTBAR_1: return "Hotbar 1";
        case GamepadAction::CYCLE_TARGET: return "Cycle Target";
        case GamepadAction::INVENTORY: return "Inventory";
        case GamepadAction::CHARACTER: return "Character";
        case GamepadAction::SETTINGS: return "Settings";
        case GamepadAction::QUICK_CHAT: return "Quick Chat";
        case GamepadAction::ZOOM: return "Cycle Zoom";
        case GamepadAction::SKILL_MOD: return "Skill Mod";
        case GamepadAction::ITEM_MOD: return "Hotbar Mod";
        case GamepadAction::COUNT: break;
    }
    return "Unknown";
}

const char* GamepadMapping::actionKey(GamepadAction action) {
    switch (action) {
        case GamepadAction::ATTACK: return "attack";
        case GamepadAction::INTERACT: return "interact";
        case GamepadAction::DODGE_OR_SKILL5: return "dodge_or_skill5";
        case GamepadAction::HOTBAR_1: return "hotbar_1";
        case GamepadAction::CYCLE_TARGET: return "cycle_target";
        case GamepadAction::INVENTORY: return "inventory";
        case GamepadAction::CHARACTER: return "character";
        case GamepadAction::SETTINGS: return "settings";
        case GamepadAction::QUICK_CHAT: return "quick_chat";
        case GamepadAction::ZOOM: return "zoom";
        case GamepadAction::SKILL_MOD: return "skill_mod";
        case GamepadAction::ITEM_MOD: return "item_mod";
        case GamepadAction::COUNT: break;
    }
    return "unknown";
}

const char* GamepadMapping::buttonKey(GamepadButton button) {
    switch (button) {
        case GamepadButton::NONE: return "none";
        case GamepadButton::SOUTH: return "south";
        case GamepadButton::EAST: return "east";
        case GamepadButton::WEST: return "west";
        case GamepadButton::NORTH: return "north";
        case GamepadButton::BACK: return "back";
        case GamepadButton::START: return "start";
        case GamepadButton::LEFT_STICK: return "left_stick";
        case GamepadButton::RIGHT_STICK: return "right_stick";
        case GamepadButton::LEFT_SHOULDER: return "left_shoulder";
        case GamepadButton::RIGHT_SHOULDER: return "right_shoulder";
        case GamepadButton::DPAD_UP: return "dpad_up";
        case GamepadButton::DPAD_DOWN: return "dpad_down";
        case GamepadButton::DPAD_LEFT: return "dpad_left";
        case GamepadButton::DPAD_RIGHT: return "dpad_right";
        case GamepadButton::LEFT_TRIGGER: return "left_trigger";
        case GamepadButton::RIGHT_TRIGGER: return "right_trigger";
    }
    return "none";
}

GamepadButton GamepadMapping::buttonFromKey(const std::string& key) {
    if (key == "south") return GamepadButton::SOUTH;
    if (key == "east") return GamepadButton::EAST;
    if (key == "west") return GamepadButton::WEST;
    if (key == "north") return GamepadButton::NORTH;
    if (key == "back") return GamepadButton::BACK;
    if (key == "start") return GamepadButton::START;
    if (key == "left_stick") return GamepadButton::LEFT_STICK;
    if (key == "right_stick") return GamepadButton::RIGHT_STICK;
    if (key == "left_shoulder") return GamepadButton::LEFT_SHOULDER;
    if (key == "right_shoulder") return GamepadButton::RIGHT_SHOULDER;
    if (key == "dpad_up") return GamepadButton::DPAD_UP;
    if (key == "dpad_down") return GamepadButton::DPAD_DOWN;
    if (key == "dpad_left") return GamepadButton::DPAD_LEFT;
    if (key == "dpad_right") return GamepadButton::DPAD_RIGHT;
    if (key == "left_trigger") return GamepadButton::LEFT_TRIGGER;
    if (key == "right_trigger") return GamepadButton::RIGHT_TRIGGER;
    return GamepadButton::NONE;
}

const char* GamepadMapping::buttonLabel(GamepadButton button, GlyphFamily family) {
    const auto g = glyphLabelsFor(family);
    switch (button) {
        case GamepadButton::NONE: return "Unbound";
        case GamepadButton::SOUTH: return g.south;
        case GamepadButton::EAST: return g.east;
        case GamepadButton::WEST: return g.west;
        case GamepadButton::NORTH: return g.north;
        case GamepadButton::BACK: return g.character;
        case GamepadButton::START: return g.menu;
        case GamepadButton::LEFT_STICK: return "L3";
        case GamepadButton::RIGHT_STICK: return "R3";
        case GamepadButton::LEFT_SHOULDER: return g.lb;
        case GamepadButton::RIGHT_SHOULDER: return g.rb;
        case GamepadButton::DPAD_UP: return "D-Up";
        case GamepadButton::DPAD_DOWN: return "D-Down";
        case GamepadButton::DPAD_LEFT: return "D-Left";
        case GamepadButton::DPAD_RIGHT: return "D-Right";
        case GamepadButton::LEFT_TRIGGER: return g.itemMod;
        case GamepadButton::RIGHT_TRIGGER: return g.skillMod;
    }
    return "?";
}

} // namespace morgana::core
