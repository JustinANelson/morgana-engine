#include "core/ClientSettings.hpp"
#include "core/WorldZoom.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>

namespace morgana::core {

static int normalizeAutoPotThreshold(int v) {
    if (v >= 45) return 50;
    if (v >= 20) return 35;
    return 0;
}

std::string serializeClientSettings(const ClientSettings& s) {
    nlohmann::json bindingsJson = nlohmann::json::object();
    for (std::size_t i = 0; i < GamepadMapping::kActionCount; ++i) {
        const auto act = static_cast<GamepadAction>(i);
        bindingsJson[GamepadMapping::actionKey(act)] = GamepadMapping::buttonKey(s.gamepadMapping.buttonFor(act));
    }
    GamepadMapping gm = s.gamepadMapping;
    gm.clampThresholds();
    nlohmann::json j{
        {"bgmVolume", std::clamp(s.bgmVolume, 0.0f, 1.0f)},
        {"sfxVolume", std::clamp(s.sfxVolume, 0.0f, 1.0f)},
        {"muted", s.muted},
        {"minimapVisible", s.minimapVisible},
        {"zoomSetting", std::clamp(s.zoomSetting, WorldZoom::SETTING_MIN, WorldZoom::MAX)},
        {"ephemeralChat", s.ephemeralChat},
        {"autoLootEnabled", s.autoLootEnabled},
        {"autoGatherEnabled", s.autoGatherEnabled},
        {"autoPotionThresholdPercent", normalizeAutoPotThreshold(s.autoPotionThresholdPercent)},
        {"screenShakeEnabled", s.screenShakeEnabled},
        {"rumbleEnabled", s.rumbleEnabled},
        {"tvSafeArea", s.tvSafeArea},
        {"colorblindPalette", s.colorblindPalette},
        {"crtOverlay", s.crtOverlay},
        {"reducedMotion", s.reducedMotion},
        {"highContrast", s.highContrast},
        {"soundCaptions", s.soundCaptions},
        {"language", s.language},
        {"cameraTilt", std::clamp(s.cameraTilt, 0, 2)},
        {"cameraTiltChosen", s.cameraTiltChosen},
        {"uiScale", std::clamp(s.uiScale, 1.0f, 1.5f)},
        {"lastServer", s.lastServer},
        {"lastUseTls", s.lastUseTls},
        {"lastUsername", s.lastUsername},
        {"gamepadMapping", {
            {"bindings", bindingsJson},
            {"stickDeadzone", gm.stickDeadzone},
            {"triggerThreshold", gm.triggerThreshold},
            {"glyphOverride", gm.glyphOverride}
        }}
    };
    return j.dump(2);
}

ClientSettings parseClientSettings(const std::string& jsonText) {
    ClientSettings s;
    if (jsonText.empty()) return s;
    try {
        const auto j = nlohmann::json::parse(jsonText);
        if (!j.is_object()) return s;
        s.bgmVolume = std::clamp(j.value("bgmVolume", s.bgmVolume), 0.0f, 1.0f);
        s.sfxVolume = std::clamp(j.value("sfxVolume", s.sfxVolume), 0.0f, 1.0f);
        s.muted = j.value("muted", s.muted);
        s.minimapVisible = j.value("minimapVisible", s.minimapVisible);
        s.zoomSetting = std::clamp(j.value("zoomSetting", s.zoomSetting), WorldZoom::SETTING_MIN, WorldZoom::MAX);
        s.ephemeralChat = j.value("ephemeralChat", s.ephemeralChat);
        s.autoLootEnabled = j.value("autoLootEnabled", s.autoLootEnabled);
        s.autoGatherEnabled = j.value("autoGatherEnabled", s.autoGatherEnabled);
        s.autoPotionThresholdPercent = normalizeAutoPotThreshold(
            j.value("autoPotionThresholdPercent", s.autoPotionThresholdPercent));
        s.screenShakeEnabled = j.value("screenShakeEnabled", s.screenShakeEnabled);
        s.rumbleEnabled = j.value("rumbleEnabled", s.rumbleEnabled);
        s.tvSafeArea = j.value("tvSafeArea", s.tvSafeArea);
        s.cameraTilt = std::clamp(j.value("cameraTilt", s.cameraTilt), 0, 2);
        s.cameraTiltChosen = j.value("cameraTiltChosen", s.cameraTiltChosen);
        s.colorblindPalette = j.value("colorblindPalette", s.colorblindPalette);
        s.crtOverlay = j.value("crtOverlay", s.crtOverlay);
        s.reducedMotion = j.value("reducedMotion", s.reducedMotion);
        s.highContrast = j.value("highContrast", s.highContrast);
        s.soundCaptions = j.value("soundCaptions", s.soundCaptions);
        if (j.contains("language") && j["language"].is_string()) s.language = j["language"].get<std::string>();
        s.uiScale = std::clamp(j.value("uiScale", s.uiScale), 1.0f, 1.5f);
        if (j.contains("lastServer") && j["lastServer"].is_string()) {
            s.lastServer = j["lastServer"].get<std::string>();
        }
        if (j.contains("lastUseTls") && j["lastUseTls"].is_boolean()) {
            s.lastUseTls = j["lastUseTls"].get<bool>();
        }
        if (j.contains("lastUsername") && j["lastUsername"].is_string()) {
            s.lastUsername = j["lastUsername"].get<std::string>();
        }
        if (j.contains("gamepadMapping") && j["gamepadMapping"].is_object()) {
            const auto& gm = j["gamepadMapping"];
            s.gamepadMapping.stickDeadzone = gm.value("stickDeadzone", s.gamepadMapping.stickDeadzone);
            s.gamepadMapping.triggerThreshold = gm.value("triggerThreshold", s.gamepadMapping.triggerThreshold);
            s.gamepadMapping.glyphOverride = gm.value("glyphOverride", s.gamepadMapping.glyphOverride);
            s.gamepadMapping.clampThresholds();
            if (gm.contains("bindings") && gm["bindings"].is_object()) {
                const auto& b = gm["bindings"];
                for (std::size_t i = 0; i < GamepadMapping::kActionCount; ++i) {
                    const auto act = static_cast<GamepadAction>(i);
                    const char* k = GamepadMapping::actionKey(act);
                    if (b.contains(k) && b[k].is_string()) {
                        const auto btn = GamepadMapping::buttonFromKey(b[k].get<std::string>());
                        if (btn != GamepadButton::NONE) {
                            s.gamepadMapping.bindings[i] = btn;
                        }
                    }
                }
            }
        }
    } catch (...) {
        return ClientSettings{};
    }
    return s;
}

} // namespace morgana::core
