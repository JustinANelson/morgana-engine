#pragma once

#include "core/GamepadMapping.hpp"

#include <string>

namespace morgana::core {

struct ClientSettings {
    float bgmVolume = 0.35f;
    float sfxVolume = 0.65f;
    bool muted = false;
    bool minimapVisible = true;
    int zoomSetting = 0;
    bool ephemeralChat = true;
    bool autoLootEnabled = true;
    bool autoGatherEnabled = true;
    int autoPotionThresholdPercent = 0; // 0 = Off, 35, or 50
    bool screenShakeEnabled = true;
    bool rumbleEnabled = true;
    bool tvSafeArea = false;
    bool colorblindPalette = false;
    bool crtOverlay = false;
    bool reducedMotion = false;
    bool highContrast = false;
    bool soundCaptions = false;
    int cameraTilt = 0; // 0 flat (top-down), 1 tilted, 2 steep
    bool cameraTiltChosen = false; // the player picked [cameraTilt]; otherwise the game's `ui.camera` is used
    float uiScale = 1.0f;
    /** BCP 47 language tag the player chose ("fr", "pt-BR", "qps" for the pseudo-language); empty = the system's. */
    std::string language;
    std::string lastServer;
    bool lastUseTls = false;
    std::string lastUsername;
    GamepadMapping gamepadMapping = GamepadMapping::defaults();
};

std::string serializeClientSettings(const ClientSettings& s);
ClientSettings parseClientSettings(const std::string& jsonText);

} // namespace morgana::core
