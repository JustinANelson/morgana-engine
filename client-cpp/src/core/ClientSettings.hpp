#pragma once

#include "core/GamepadMapping.hpp"

#include <map>
#include <optional>
#include <string>

namespace morgana::core {

/**
 * What a player set in one game. Two games on the same device never share these: a camera picked in one does not turn up in
 * the other, which starts from its own `ui` in game.json.
 */
struct GamePrefs {
    bool minimapVisible = true;
    /** The zoom the player picked; empty follows the game's `ui.zoom`. */
    std::optional<int> zoom;
    /** The camera the player picked (0 flat, 1 tilted, 2 steep); empty follows the game's `ui.camera`. */
    std::optional<int> cameraTilt;
    bool ephemeralChat = true;
    bool autoLootEnabled = true;
    bool autoGatherEnabled = true;
    int autoPotionThresholdPercent = 0; // 0 = Off, 35, or 50
    bool operator==(const GamePrefs&) const = default;
};

/** The player's settings on this device. Sound, comfort, language and controller apply to every game; the rest is in [games]. */
struct ClientSettings {
    float bgmVolume = 0.35f;
    float sfxVolume = 0.65f;
    bool muted = false;
    bool screenShakeEnabled = true;
    bool rumbleEnabled = true;
    bool tvSafeArea = false;
    bool colorblindPalette = false;
    bool crtOverlay = false;
    bool reducedMotion = false;
    bool highContrast = false;
    bool soundCaptions = false;
    float uiScale = 1.0f;
    /** BCP 47 language tag the player chose ("fr", "pt-BR", "qps" for the pseudo-language); empty = the system's. */
    std::string language;
    std::string lastServer;
    bool lastUseTls = false;
    std::string lastUsername;
    GamepadMapping gamepadMapping = GamepadMapping::defaults();
    /** By game id. */
    std::map<std::string, GamePrefs> games;
};

std::string serializeClientSettings(const ClientSettings& s);
ClientSettings parseClientSettings(const std::string& jsonText);

} // namespace morgana::core
