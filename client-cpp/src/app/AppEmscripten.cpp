#include "app/AppContext.hpp"

#ifdef __EMSCRIPTEN__
extern "C" {

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_move(float dx, float dy) {
    if (!gApp) return;
    gApp->touchDx = std::clamp(dx, -1.0f, 1.0f);
    gApp->touchDy = std::clamp(dy, -1.0f, 1.0f);
}

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_aim(float dx, float dy, int active) {
    if (!gApp) return;
    gApp->touchAimDx = std::clamp(dx, -1.0f, 1.0f);
    gApp->touchAimDy = std::clamp(dy, -1.0f, 1.0f);
    gApp->touchAimActive = (active != 0);
}

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_cam(float dxPx, float dyPx, int active) {
    if (!gApp) return;
    if (active != 0) {
        if (gApp->cameraTilt != 0 && !gApp->game.cameraLock) {
            gApp->touchCamActive = true;
            gApp->lockOnCamEnabled = false;
            gApp->beginCameraTiltDrag();
            gApp->cameraYawCustomized = true;
            gApp->cameraYawTargetRad += dxPx * 0.0065f;
            gApp->cameraTiltDragTarget = std::clamp(gApp->cameraTiltDragTarget + dyPx * 0.0030f, 0.35f, 1.0f);
        }
    } else if (gApp->touchCamActive) {
        gApp->touchCamActive = false;
        gApp->endCameraTiltDrag();
    }
}

EMSCRIPTEN_KEEPALIVE void morgana_set_touch_visible(int visible) {
    if (!gApp) return;
    gApp->touchControlsVisible = (visible != 0);
}

EMSCRIPTEN_KEEPALIVE void morgana_set_gamepad_active(int active) {
    if (!gApp) return;
    const bool b = (active != 0);
    gApp->gamepadActive = b;
    gApp->prevGamepadActiveForWeb = b;
    if (b) gApp->gamepadDisconnectUntilMs = 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_trigger_attack() {
    if (!gApp) return;
    gApp->triggerAttack(SDL_GetTicks());
}

EMSCRIPTEN_KEEPALIVE void morgana_trigger_interact() {
    if (!gApp) return;
    gApp->triggerInteract();
}

/** Runs the game HUD button at [index] (a `menu` button, listed as a row of the phone Menu). */
EMSCRIPTEN_KEEPALIVE void morgana_hud_button(int index) {
    if (!gApp) return;
    gApp->runHudButton(index);
}

/** The VFS path of an icon from the connected game (or empty if missing). */
EMSCRIPTEN_KEEPALIVE const char* morgana_icon_path(int iconId) {
    static std::string buf;
    if (!gApp || iconId <= 0) { buf.clear(); return buf.c_str(); }
    buf = gApp->library.resolve("icons/" + std::to_string(iconId) + ".png");
    return buf.c_str();
}

/** The web shell's joystick area asks first: 1 when (x, y), in CSS pixels of the canvas, hit a game HUD button. */
EMSCRIPTEN_KEEPALIVE int morgana_hud_tap(float x, float y) {
    if (!gApp) return 0;
    return gApp->tapCustomHud(x, y) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_cycle_target() {
    if (!gApp) return;
    gApp->cycleHostileTarget();
    if (gApp->cameraTilt != 0 && !gApp->selectedTargetId.empty()) {
        gApp->lockOnCamEnabled = true;
    }
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_inventory() {
    if (!gApp) return;
    gApp->toggleInventory();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_character() {
    if (!gApp) return;
    gApp->toggleCharacter();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_quests() {
    if (!gApp) return;
    gApp->toggleQuests();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_crafting() {
    if (!gApp) return;
    gApp->toggleCrafting();
}

EMSCRIPTEN_KEEPALIVE int morgana_toggle_mute() {
    if (!gApp) return 0;
    return gApp->toggleMute() ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_settings() {
    if (!gApp) return;
    gApp->toggleSettings();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_world_map() {
    if (!gApp) return;
    gApp->toggleWorldMap();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_social() {
    if (!gApp) return;
    gApp->toggleSocial();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_market() {
    if (!gApp) return;
    gApp->toggleMarket();
}

EMSCRIPTEN_KEEPALIVE void morgana_trigger_skill(int index) {
    if (!gApp) return;
    gApp->triggerActionSkillIndex(index, SDL_GetTicks());
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_skills() {
    if (!gApp) return;
    gApp->toggleSkills();
}

EMSCRIPTEN_KEEPALIVE void morgana_assign_skill_slot(int slotIdx, int entryIdx) {
    if (!gApp) return;
    gApp->assignSkillSlot(slotIdx, entryIdx);
}

EMSCRIPTEN_KEEPALIVE void morgana_use_hotbar(int index) {
    if (!gApp) return;
    gApp->activateHotbarSlot(index, SDL_GetTicks());
}

EMSCRIPTEN_KEEPALIVE void morgana_send_chat(const char* text) {
    if (!gApp || !text) return;
    gApp->sendChatMessage(std::string(text));
}

EMSCRIPTEN_KEEPALIVE void morgana_cycle_zoom() {
    if (!gApp) return;
    gApp->zoomSetting = core::WorldZoom::nextSetting(gApp->zoomSetting);
    gApp->savePersistedSettings();
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_night() {
    if (!gApp) return;
    gApp->nightMode = !gApp->nightMode;
    gApp->daylight = gApp->nightMode ? 0.35f : 1.0f;
}

// The page's name text box (see __morganaEditName in web/index.html) reports each change, Enter and closing.
EMSCRIPTEN_KEEPALIVE void morgana_set_char_name(const char* text) {
    if (!gApp || !text) return;
    gApp->setCharName(std::string(text));
}

EMSCRIPTEN_KEEPALIVE void morgana_submit_char_name() {
    if (!gApp) return;
    gApp->sendCreateCharacter();
}

EMSCRIPTEN_KEEPALIVE void morgana_name_box_closed() {
    if (!gApp) return;
    gApp->nameFocused = false;
}

EMSCRIPTEN_KEEPALIVE void morgana_logout() {
    if (!gApp) return;
    gApp->logout();
}

EMSCRIPTEN_KEEPALIVE void morgana_connect(const char* spec, int useTls, const char* user, const char* pass) {
    if (!gApp) return;
    gApp->connectOnline(spec ? spec : "localhost:7002", useTls != 0, user ? user : "", pass ? pass : "");
}

EMSCRIPTEN_KEEPALIVE void morgana_play_offline() {
    if (!gApp) return;
    gApp->startOffline();
}

EMSCRIPTEN_KEEPALIVE const char* morgana_desktop_state() {
    static std::string buf;
    if (!gApp) {
        buf = "{}";
        return buf.c_str();
    }
    const auto* lp = gApp->worldState.localPlayer();
    int unread = 0;
    nlohmann::json mails = nlohmann::json::array();
    for (const auto& mm : gApp->worldState.mailInbox) {
        if (!mm.read) ++unread;
        std::string att;
        if (mm.attachedItem.has_value()) {
            auto iit = gApp->itemCatalog.find(mm.attachedItem->itemId);
            const std::string iname = (iit != gApp->itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(mm.attachedItem->itemId)}}));
            att = iname + " x" + std::to_string(mm.attachedItem->amount);
        }
        mails.push_back({
            {"id", mm.id},
            {"sender", mm.senderName},
            {"subject", mm.subject},
            {"body", mm.body},
            {"read", mm.read ? 1 : 0},
            {"claimed", mm.claimed ? 1 : 0},
            {"attachment", att}
        });
    }
    // The game's desktop (`ui.desktop`) names the variables and items it shows.
    const nlohmann::json& desk = gApp->game.ui.desktop;
    auto deskText = [&](const char* key) { return desk.is_object() ? desk.value(key, std::string()) : std::string(); };
    const auto stageIt = gApp->worldState.variables.find(deskText("stageVariable"));
    const int stage = stageIt != gApp->worldState.variables.end() ? static_cast<int>(stageIt->second) : 0;
    const int gold = (gApp->currencyItemId > 0) ? gApp->worldState.countItem(gApp->currencyItemId) : 0;
    nlohmann::json counters = nlohmann::json::array();
    if (desk.is_object() && desk.contains("counters") && desk["counters"].is_array()) {
        for (const auto& c : desk["counters"]) {
            const int n = gApp->worldState.countItem(c.value("itemId", 0));
            if (n > 0) counters.push_back({{"label", c.value("label", "")}, {"count", n}});
        }
    }
    const std::string replyPrefix = desk.is_object() ? desk.value("replyVariablePrefix", std::string("reply_")) : std::string();
    nlohmann::json replied = nlohmann::json::object();
    for (const auto& [vk, vv] : gApp->worldState.variables) {
        if (!replyPrefix.empty() && vk.rfind(replyPrefix, 0) == 0 && vv > 0) {
            replied[vk.substr(replyPrefix.size())] = 1;
        }
    }
    const int bgmPct = gApp->audioEngine ? static_cast<int>(std::round(gApp->audioEngine->bgmVolume() * 100.0f)) : 0;
    const int sfxPct = gApp->audioEngine ? static_cast<int>(std::round(gApp->audioEngine->sfxVolume() * 100.0f)) : 0;
    int winW = 1280, winH = 720;
    float winDensity = 1.0f;
    if (gApp->window) {
        SDL_GetWindowSize(gApp->window, &winW, &winH);
        winDensity = SDL_GetWindowDisplayScale(gApp->window);
    }
    const int resolvedZoom = gApp->zoomSetting == 0
        ? core::WorldZoom::resolve(gApp->zoomSetting, winW, winH, winDensity)
        : gApp->zoomSetting;
    nlohmann::json settingsObj = {
        {"bgmPct", bgmPct},
        {"sfxPct", sfxPct},
        {"muted", (gApp->audioEngine && gApp->audioEngine->isMuted()) ? 1 : 0},
        {"minimap", gApp->minimapVisible ? 1 : 0},
        {"night", gApp->nightMode ? 1 : 0},
        {"zoomLabel", core::WorldZoom::label(resolvedZoom)},
        {"chatFade", gApp->ephemeralChat ? 1 : 0},
        {"autoLoot", gApp->autoLootEnabled ? 1 : 0},
        {"shake", gApp->screenShakeEnabled ? 1 : 0},
        {"rumble", gApp->rumbleEnabled ? 1 : 0},
        {"safeArea", gApp->tvSafeArea ? 1 : 0},
        {"autoPot", gApp->autoPotionThresholdPercent},
        {"colorblind", gApp->colorblindPalette ? 1 : 0},
        {"cameraTilt", gApp->cameraTilt},
        {"crt", gApp->crtOverlay ? 1 : 0},
        {"reducedMotion", gApp->reducedMotion ? 1 : 0},
        {"highContrast", gApp->highContrast ? 1 : 0},
        {"captions", gApp->soundCaptions ? 1 : 0},
        {"controlHints", gApp->gamepadCheatSheetOpen ? 1 : 0},
        {"language", gApp->currentLanguageName()},
        {"languageTag", i18n::localizer().language()},
        {"version", std::string(MORGANA_CLIENT_VERSION) + "-" + MORGANA_BUILD_SHA}
    };
    nlohmann::json j = {
        {"unreadMail", unread},
        {"stage", stage},
        {"level", gApp->worldState.localLevel},
        {"name", lp ? lp->name : gApp->username},
        {"gold", gold},
        {"counters", counters},
        {"replied", replied},
        {"inTown", gApp->onCombatMap() ? 0 : 1},
        {"crt", gApp->crtOverlay ? 1 : 0},
        {"gameName", gApp->game.name.empty() ? tr("World") : gApp->game.name},
        {"mails", mails},
        {"settings", settingsObj}
    };
    buf = j.dump();
    return buf.c_str();
}

EMSCRIPTEN_KEEPALIVE void morgana_mail_action(const char* action, const char* mailId) {
    if (!gApp || !action || !gApp->online || !gApp->ws.isConnected()) return;
    gApp->ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{action, mailId ? mailId : ""}));
}

EMSCRIPTEN_KEEPALIVE void morgana_toggle_crt() {
    if (!gApp) return;
    gApp->crtOverlay = !gApp->crtOverlay;
    gApp->savePersistedSettings();
}

EMSCRIPTEN_KEEPALIVE void morgana_setting_action(const char* key, int delta) {
    if (!gApp || !key) return;
    const std::string k(key);
    if (k == "bgm" && gApp->audioEngine) {
        gApp->audioEngine->setBgmVolume(gApp->audioEngine->bgmVolume() + static_cast<float>(delta) * 0.1f);
        gApp->savePersistedSettings();
    } else if (k == "sfx" && gApp->audioEngine) {
        gApp->audioEngine->setSfxVolume(gApp->audioEngine->sfxVolume() + static_cast<float>(delta) * 0.1f);
        gApp->savePersistedSettings();
    } else if (k == "mute") {
        gApp->toggleMute();
    } else if (k == "minimap") {
        gApp->minimapVisible = !gApp->minimapVisible;
        gApp->savePersistedSettings();
    } else if (k == "night") {
        gApp->nightMode = !gApp->nightMode;
        gApp->daylight = gApp->nightMode ? 0.35f : 1.0f;
    } else if (k == "zoom") {
        gApp->zoomSetting = core::WorldZoom::nextSetting(gApp->zoomSetting);
        gApp->savePersistedSettings();
    } else if (k == "chatFade") {
        gApp->ephemeralChat = !gApp->ephemeralChat;
        gApp->savePersistedSettings();
    } else if (k == "autoLoot") {
        gApp->autoLootEnabled = !gApp->autoLootEnabled;
        gApp->savePersistedSettings();
    } else if (k == "shake") {
        gApp->screenShakeEnabled = !gApp->screenShakeEnabled;
        if (!gApp->screenShakeEnabled) gApp->shakeIntensity = 0.0f;
        gApp->savePersistedSettings();
    } else if (k == "rumble") {
        gApp->rumbleEnabled = !gApp->rumbleEnabled;
        gApp->savePersistedSettings();
    } else if (k == "safeArea") {
        gApp->tvSafeArea = !gApp->tvSafeArea;
        gApp->savePersistedSettings();
    } else if (k == "autoPot") {
        gApp->autoPotionThresholdPercent = (gApp->autoPotionThresholdPercent == 0) ? 35 : (gApp->autoPotionThresholdPercent == 35 ? 50 : 0);
        gApp->savePersistedSettings();
    } else if (k == "colorblind") {
        gApp->colorblindPalette = !gApp->colorblindPalette;
        gApp->savePersistedSettings();
    } else if (k == "cameraTilt") {
        gApp->cycleCameraTilt();
    } else if (k == "crt") {
        gApp->crtOverlay = !gApp->crtOverlay;
        gApp->savePersistedSettings();
    } else if (k == "reducedMotion") {
        gApp->reducedMotion = !gApp->reducedMotion;
        if (gApp->reducedMotion) {
            gApp->shakeIntensity = 0.0f;
            gApp->hitStopRemainingSec = 0.0f;
            gApp->screenFlashAlpha = 0.0f;
            gApp->glitchBurstStartMs = 0;
        }
        gApp->savePersistedSettings();
    } else if (k == "highContrast") {
        gApp->highContrast = !gApp->highContrast;
        render::ui::setHighContrast(gApp->highContrast);
        gApp->savePersistedSettings();
    } else if (k == "captions") {
        gApp->soundCaptions = !gApp->soundCaptions;
        if (!gApp->soundCaptions) gApp->activeCaptions.clear();
        gApp->savePersistedSettings();
    } else if (k == "controlHints") {
        gApp->gamepadCheatSheetOpen = !gApp->gamepadCheatSheetOpen;
    } else if (k == "language") {
        gApp->cycleLanguage();
    }
}

EMSCRIPTEN_KEEPALIVE void morgana_wheel_command(int index) {
    if (gApp) gApp->sendWheelCommand(index);
}

EMSCRIPTEN_KEEPALIVE void morgana_run_command(const char* cmd) {
    if (!gApp || !cmd) return;
    gApp->sendChatMessage(std::string(cmd));
}

EMSCRIPTEN_KEEPALIVE const char* morgana_probe() {
    static std::string buf;
    if (!gApp) {
        buf = "{\"ready\":false}";
        return buf.c_str();
    }
    const char* screenStr = "UNKNOWN";
    switch (gApp->screen) {
        case ClientScreen::LOGIN: screenStr = "LOGIN"; break;
        case ClientScreen::CONNECTING: screenStr = "CONNECTING"; break;
        case ClientScreen::CHARACTER_SELECT: screenStr = "CHARACTER_SELECT"; break;
        case ClientScreen::IN_WORLD: screenStr = "IN_WORLD"; break;
        case ClientScreen::AUTH_FAILED: screenStr = "AUTH_FAILED"; break;
    }
    const auto* lp = gApp->worldState.localPlayer();
    const float px = lp ? lp->visX : gApp->localTileX;
    const float py = lp ? lp->visY : gApp->localTileY;
    const int gold = (gApp->currencyItemId > 0) ? gApp->worldState.countItem(gApp->currencyItemId) : 0;

    nlohmann::json playerObj = {
        {"name", lp ? lp->name : gApp->username},
        {"x", px},
        {"y", py},
        {"tileX", static_cast<int>(std::floor(px + 0.5f))},
        {"tileY", static_cast<int>(std::floor(py + 0.5f))},
        {"hp", gApp->worldState.localHp},
        {"maxHp", gApp->worldState.localMaxHp},
        {"mp", gApp->worldState.localMp},
        {"maxMp", gApp->worldState.localMaxMp},
        {"stamina", gApp->worldState.localStamina},
        {"maxStamina", gApp->worldState.localMaxStamina},
        {"level", gApp->worldState.localLevel},
        {"xp", gApp->worldState.localXp},
        {"xpToNext", gApp->worldState.localXpToNext},
        {"gold", gold},
        {"isGhost", gApp->worldState.localIsGhost},
        {"moving", lp ? lp->moving : false}
    };

    struct NpcDist { const state::NpcEntity* npc; float dist; };
    std::vector<NpcDist> nearNpcs;
    nearNpcs.reserve(gApp->worldState.npcs.size());
    for (const auto& [_, ne] : gApp->worldState.npcs) {
        if (!ne.alive) continue;
        const float dx = ne.visX - px;
        const float dy = ne.visY - py;
        nearNpcs.push_back({&ne, std::sqrt(dx * dx + dy * dy)});
    }
    std::sort(nearNpcs.begin(), nearNpcs.end(), [](const NpcDist& a, const NpcDist& b) {
        return a.dist < b.dist;
    });
    nlohmann::json npcsArr = nlohmann::json::array();
    const std::size_t maxNpcs = std::min<std::size_t>(nearNpcs.size(), 80);
    for (std::size_t i = 0; i < maxNpcs; ++i) {
        const auto* ne = nearNpcs[i].npc;
        npcsArr.push_back({
            {"id", ne->instanceId},
            {"npcId", ne->npcId},
            {"name", ne->name},
            {"x", ne->visX},
            {"y", ne->visY},
            {"hp", ne->hp},
            {"maxHp", ne->maxHp},
            {"ownerId", ne->ownerId},
            {"dist", nearNpcs[i].dist}
        });
    }

    nlohmann::json groundArr = nlohmann::json::array();
    const std::size_t maxGround = std::min<std::size_t>(gApp->worldState.groundItems.size(), 10);
    for (std::size_t i = 0; i < maxGround; ++i) {
        const auto& gi = gApp->worldState.groundItems[i];
        groundArr.push_back({
            {"itemId", gi.itemId},
            {"x", gi.tileX},
            {"y", gi.tileY},
            {"amount", gi.quantity}
        });
    }

    nlohmann::json dlgJson = nullptr;
    if (gApp->worldState.activeDialogue.has_value()) {
        const auto& d = *gApp->worldState.activeDialogue;
        dlgJson = {
            {"eventId", d.eventId},
            {"speaker", d.speakerName},
            {"text", d.dialogueText},
            {"choices", d.choiceLabels}
        };
    }

    nlohmann::json plugJson = nullptr;
    if (gApp->worldState.activePluginWindow.has_value()) {
        const auto& pw = *gApp->worldState.activePluginWindow;
        nlohmann::json btns = nlohmann::json::array();
        for (const auto& b : pw.buttons) {
            btns.push_back({{"id", b.id}, {"label", b.label}, {"enabled", b.enabled}});
        }
        plugJson = {
            {"id", pw.id},
            {"title", pw.title},
            {"buttons", btns}
        };
    }

    nlohmann::json chatArr = nlohmann::json::array();
    const std::size_t chatTotal = gApp->worldState.chatLog.size();
    const std::size_t chatStart = chatTotal > 8 ? chatTotal - 8 : 0;
    for (std::size_t i = chatStart; i < chatTotal; ++i) {
        chatArr.push_back(gApp->worldState.chatLog[i].message);
    }

    nlohmann::json warpsArr = nlohmann::json::array();
    {
        const auto* m = gApp->mapCache.find(gApp->worldState.activeMapId);
        if (!m) m = &gApp->map;
        for (int wy = 0; wy < m->height; ++wy) {
            for (int wx = 0; wx < m->width; ++wx) {
                const auto* mc = m->cellAt(wx, wy);
                if (!mc || !mc->isWarp) continue;
                int targetMapId = 0;
                for (const auto& attr : mc->attributes) {
                    if (attr.is_object() && attr.value("_type", "") == "Warp") {
                        targetMapId = attr.value("targetMapId", 0);
                        break;
                    }
                }
                warpsArr.push_back({{"x", wx}, {"y", wy}, {"targetMapId", targetMapId}});
            }
        }
    }

    nlohmann::json j = {
        {"ready", true},
        {"screen", screenStr},
        {"inWorld", gApp->screen == ClientScreen::IN_WORLD},
        {"connected", gApp->ws.isConnected()},
        {"statusBanner", gApp->statusBanner},
        {"mapId", gApp->worldState.activeMapId},
        {"mapName", gApp->map.name},
        {"mapWidth", gApp->map.width},
        {"mapHeight", gApp->map.height},
        {"inCombatMap", gApp->onCombatMap()},
        {"game", gApp->game.id},
        {"fighting", gApp->fightingAllowed()},
        {"chat", gApp->chatAllowedHere()},
        {"cameraTilt", gApp->cameraTilt},
        {"zoom", gApp->zoomSetting},
        {"daylight", gApp->sceneDaylight(SDL_GetTicks())},
        {"clock", gApp->game.clock.present ? gApp->game.clock.at(gApp->serverTickEstimate.at(SDL_GetTicks())).clockText() : std::string()},
        {"player", playerObj},
        {"npcs", npcsArr},
        {"warps", warpsArr},
        {"groundItems", groundArr},
        {"dialogue", dlgJson},
        {"pluginWindow", plugJson},
        {"activeShopId", gApp->worldState.activeShopId},
        {"modalOpen", gApp->prevModalOpen},
        {"recentChat", chatArr}
    };
    buf = j.dump();
    return buf.c_str();
}

EMSCRIPTEN_KEEPALIVE int morgana_is_walkable(int x, int y) {
    if (!gApp) return 0;
    const auto* m = gApp->mapCache.find(gApp->worldState.activeMapId);
    if (!m) m = &gApp->map;
    if (x < 0 || y < 0 || x >= m->width || y >= m->height) return 0;
    const auto* c = m->cellAt(x, y);
    return (c && !c->blocked) ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE void morgana_choose_dialogue(int choiceIndex) {
    if (!gApp) return;
    gApp->chooseDialogue(choiceIndex);
}

EMSCRIPTEN_KEEPALIVE void morgana_plugin_click(const char* buttonId) {
    if (!gApp || !gApp->worldState.activePluginWindow.has_value() || !gApp->ws.isConnected()) return;
    gApp->sendPluginAction(gApp->worldState.activePluginWindow->id, buttonId ? buttonId : "");
}

EMSCRIPTEN_KEEPALIVE void morgana_close_modal() {
    if (!gApp) return;
    gApp->closeActiveModal();
}

} // extern "C"

void emscriptenTick(void* arg) {
    auto* ctx = static_cast<AppContext*>(arg);
    if (!ctx) return;
    try {
        ctx->tick();
    } catch (const std::exception& ex) {
        // An uncaught exception aborts the whole wasm module and freezes the page; say what it was instead.
        std::cerr << "[error] frame failed: " << ex.what() << "\n";
    }
    if (!ctx->running) {
        emscripten_cancel_main_loop();
        gApp = nullptr;
        ctx->shutdown();
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* morgana_ui_telemetry_json() {
    static std::string buf;
    buf = gApp ? gApp->uiTelemetry.toJson() : "{}";
    return buf.c_str();
}
#endif
