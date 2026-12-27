#include "app/TickFrame.hpp"

// What the connected game decides about the client's own controls and menus (`ui` and `hud.hide` in game.json), and the
// player's settings for that game. Nothing here names a game: a feature a game did not ask for is off or plain.

void AppContext::updateEnemyNear(std::uint64_t nowMs) {
    if (game.ui.fightOn != "near_enemies" || onCombatMap()) { enemyNearUntilMs = 0; return; }
    const float range = static_cast<float>(game.ui.fightRangeTiles);
    for (const auto& [_, ne] : worldState.npcs) {
        if (!isHostileNpc(ne) || std::hypot(ne.visX - localTileX, ne.visY - localTileY) > range) continue;
        enemyNearUntilMs = nowMs + 2500ULL; // the buttons do not flicker when it steps in and out of range
        return;
    }
    if (nowMs >= enemyNearUntilMs) enemyNearUntilMs = 0;
}

bool AppContext::fightingAllowed() const {
    if (game.ui.sceneMode == "ui_only") return false;
    if (worldState.localIsGhost) return false; // a fallen player cannot fight; the buttons would cover the way back up
    return game.ui.combat && world::areaAllows(game.ui.fightOn, onCombatMap(), enemyNearUntilMs > 0);
}

bool AppContext::chatAllowedHere() const {
    return game.ui.chat && !game.hud.hides("chat") && world::areaAllows(game.ui.chatOn, onCombatMap());
}

bool AppContext::minimapShown() const {
    if (game.ui.sceneMode == "ui_only") return false;
    return minimapVisible && game.ui.minimap && !game.hud.hides("minimap");
}

bool AppContext::menuEntryShown(const std::string& id) const {
    if (!game.ui.menuShows(id)) return false;
    if (id == "map") return !worldState.worldMapOverview.empty();
    if (id == "crafting") {
        // Recipes made at a station are found there; the menu lists only what can be made anywhere.
        return std::any_of(recipeCatalog.begin(), recipeCatalog.end(), [](const auto& r) {
            return r.second.stationType.empty() || r.second.stationType == "ANYWHERE";
        });
    }
    if (id == "market") return world::areaAllows(game.ui.marketOn, onCombatMap());
    if (id == "chat") return chatAllowedHere();
    return true;
}

int AppContext::companionsNear() const {
    int n = 0;
    for (const auto& [id, ne] : worldState.npcs) {
        if (ne.alive && id.rfind("companion-", 0) == 0) ++n;
    }
    return n;
}

bool AppContext::commandWheelShown() const {
    const auto& w = game.ui.commandWheel;
    if (!w.present() || (w.needsCompanion && companionsNear() == 0)) return false;
    return ui::conditionHolds(w.showWhen, customHudState());
}

std::string AppContext::commandWheelBadge() const {
    const auto& w = game.ui.commandWheel;
    const auto it = worldState.variables.find(w.badgeVariable);
    return w.badge(it != worldState.variables.end() ? static_cast<int>(it->second) : 0);
}

void AppContext::sendWheelCommand(int index) {
    const auto& cmds = game.ui.commandWheel.commands;
    if (index >= 0 && index < static_cast<int>(cmds.size())) sendChatMessage(cmds[static_cast<std::size_t>(index)].command);
    touchState.cmdWheelOpen = false;
}

void AppContext::sendQuickChatRow(int index) {
    if (quickChatTab == 0) sendWheelCommand(index);
    else if (index >= 0 && index < 6) sendChatMessage(tr(kQuickChatPresets[index]));
    quickChatOpen = false;
}

void AppContext::cycleCameraTilt() {
    if (game.cameraLock) return;
    cameraTilt = (cameraTilt + 1) % 3;
    cameraTiltChosen = true;
    savePersistedSettings();
}

core::GamePrefs AppContext::currentGamePrefs() const {
    core::GamePrefs p;
    p.minimapVisible = minimapVisible;
    if (zoomSetting != game.ui.defaultZoom) p.zoom = zoomSetting;
    if (cameraTiltChosen) p.cameraTilt = cameraTilt;
    p.ephemeralChat = ephemeralChat;
    p.autoLootEnabled = autoLootEnabled;
    p.autoGatherEnabled = autoGatherEnabled;
    p.autoPotionThresholdPercent = autoPotionThresholdPercent;
    return p;
}

void AppContext::applyGamePrefs() {
    const auto it = gamePrefs.find(game.id);
    const core::GamePrefs p = it != gamePrefs.end() ? it->second : core::GamePrefs{};
    minimapVisible = p.minimapVisible;
    zoomSetting = p.zoom.value_or(game.ui.defaultZoom);
    cameraTiltChosen = p.cameraTilt.has_value() && !game.cameraLock;
    cameraTilt = cameraTiltChosen ? *p.cameraTilt : game.defaultCameraTilt;
    worldState.cameraFx.resetForMap(game.ui.cameraMode, localTileX, localTileY);
    ephemeralChat = p.ephemeralChat;
    autoLootEnabled = p.autoLootEnabled;
    autoGatherEnabled = p.autoGatherEnabled;
    autoPotionThresholdPercent = p.autoPotionThresholdPercent;
}

void AppContext::publishGameUi() const {
#ifdef __EMSCRIPTEN__
    // The page has no game of its own either: it lists, words and shows what this says.
    nlohmann::json wheel = nullptr;
    if (game.ui.commandWheel.present()) {
        wheel = {{"label", game.ui.commandWheel.label}, {"key", game.ui.commandWheel.key}, {"commands", nlohmann::json::array()}};
        for (const auto& c : game.ui.commandWheel.commands) {
            wheel["commands"].push_back({{"label", c.label}, {"short", c.shortLabel}, {"color", c.color}});
        }
    }
    nlohmann::json hidden = nlohmann::json::array();
    for (const char* piece : {"touch_buttons", "menu_button", "movement_stick"}) if (game.hud.hides(piece)) hidden.push_back(piece);
    const nlohmann::json j = {
        {"id", game.id}, {"name", game.name}, {"skin", game.uiSkin}, {"sceneMode", game.ui.sceneMode}, {"cameraMode", game.ui.cameraMode}, {"multiSelect", game.ui.multiSelect}, {"twinStickAim", game.ui.twinStickAim}, {"cameraYawFollow", game.ui.cameraYawFollow}, {"hide", hidden},
        {"buttons", game.ui.buttonLabels}, {"icons", game.ui.buttonIcons}, {"menu", game.ui.menuLabels}, {"wheel", wheel}, {"desktop", game.ui.desktop},
        {"cameraLock", game.cameraLock}
    };
    const std::string text = j.dump();
    EM_ASM({ window.__morganaSetGameUi?.(UTF8ToString($0)); }, text.c_str());
#endif
}
