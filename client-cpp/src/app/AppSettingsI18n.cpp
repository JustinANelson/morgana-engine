#include "app/AppContext.hpp"



void AppContext::toggleCrafting() {
    if (screen != ClientScreen::IN_WORLD) return;
    if (worldState.activeCraftingStation.empty()) {
        worldState.activeCraftingStation = "ANYWHERE";
        craftScrollOffset = 0;
    } else {
        worldState.activeCraftingStation.clear();
    }
}

core::GlyphFamily AppContext::detectGamepadFamily(SDL_Gamepad* pad) {
    if (!pad) return core::GlyphFamily::XBOX;
    switch (SDL_GetGamepadType(pad)) {
        case SDL_GAMEPAD_TYPE_PS3:
        case SDL_GAMEPAD_TYPE_PS4:
        case SDL_GAMEPAD_TYPE_PS5:
            return core::GlyphFamily::PLAYSTATION;
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
            return core::GlyphFamily::NINTENDO;
        default:
            break;
    }
    if (const char* rawName = SDL_GetGamepadName(pad)) {
        std::string lower(rawName);
        for (char& ch : lower) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        if (lower.find("dualsense") != std::string::npos ||
            lower.find("dualshock") != std::string::npos ||
            lower.find("ps5") != std::string::npos ||
            lower.find("ps4") != std::string::npos ||
            lower.find("playstation") != std::string::npos ||
            lower.find("054c") != std::string::npos ||
            lower.find("wireless controller") != std::string::npos) {
            return core::GlyphFamily::PLAYSTATION;
        }
        if (lower.find("nintendo") != std::string::npos ||
            lower.find("switch") != std::string::npos ||
            lower.find("pro controller") != std::string::npos ||
            lower.find("joy-con") != std::string::npos ||
            lower.find("057e") != std::string::npos) {
            return core::GlyphFamily::NINTENDO;
        }
    }
    return core::GlyphFamily::XBOX;
}

void AppContext::triggerRumble(Uint16 lowFreq, Uint16 highFreq, Uint32 durationMs) {
    if (gamepad && rumbleEnabled) {
        SDL_RumbleGamepad(gamepad, lowFreq, highFreq, durationMs);
    }
}

void AppContext::cycleHostileTarget() {
    struct Cand { std::string id; float dist; };
    std::vector<Cand> cands;
    for (const auto& [nid, ne] : worldState.npcs) {
        if (!ne.alive || !isHostileNpc(ne)) continue;
        const float d = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
        if (d <= 14.0f) cands.push_back(Cand{nid, d});
    }
    if (cands.empty()) {
        selectedTargetId.clear();
        lockOnCamEnabled = false;
        return;
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        if (std::abs(a.dist - b.dist) > 0.05f) return a.dist < b.dist;
        return a.id < b.id;
    });
    for (std::size_t i = 0; i < cands.size(); ++i) {
        if (cands[i].id == selectedTargetId) {
            if (i + 1 < cands.size()) {
                selectedTargetId = cands[i + 1].id;
            } else {
                // Cycled through all nearby enemies: unlock completely before wrapping around.
                selectedTargetId.clear();
                lockOnCamEnabled = false;
            }
            return;
        }
    }
    selectedTargetId = cands.front().id;
}

void AppContext::triggerUnstuck() {
    closeActiveModal();
    controllerMenuOpen = false;
    touchState.menuOpen = false;
    if (online && ws.isConnected()) {
        ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/unstuck"}));
    }
}

bool AppContext::closeActiveModal() {
    if (worldState.activeDialogue.has_value()) { worldState.activeDialogue.reset(); return true; }
    if (worldState.offlineTrainingReport.has_value()) { worldState.offlineTrainingReport.reset(); return true; }
    if (worldState.activePicture.has_value()) { worldState.activePicture.reset(); return true; }
    if (worldState.tradeSession.has_value()) {
        if (online && ws.isConnected()) {
            ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
        }
        worldState.tradeSession.reset();
        return true;
    }
    if (worldState.activeShopId > 0) { worldState.activeShopId = 0; return true; }
    if (!worldState.activeCraftingStation.empty()) { worldState.activeCraftingStation.clear(); return true; }
    if (worldState.bankOpen) { worldState.bankOpen = false; return true; }
    if (worldState.guildBankOpen) { worldState.guildBankOpen = false; return true; }
    if (skillsOpen) { skillsOpen = false; return true; }
    if (questsOpen) { questsOpen = false; return true; }
    if (listeningAction.has_value()) { listeningAction.reset(); return true; }
    if (controlsOpen) { controlsOpen = false; return true; }
    if (settingsOpen) { settingsOpen = false; return true; }
    if (appearanceOpen) { appearanceOpen = false; return true; }
    if (worldMapOpen) { worldMapOpen = false; return true; }
    if (socialOpen) { socialOpen = false; return true; }
    if (marketOpen) { marketOpen = false; return true; }
    if (characterOpen) { characterOpen = false; return true; }
    if (inventoryOpen) { inventoryOpen = false; return true; }
    if (controllerMenuOpen) { controllerMenuOpen = false; return true; }
    if (quickChatOpen) { quickChatOpen = false; return true; }
    return false;
}

std::vector<ui::TouchMenuRow> AppContext::buildControllerMenuRows() const {
    std::vector<ui::TouchMenuRow> rows;
    bool hasCustomTrade = false;
    const auto hudSt = customHudState();
    std::vector<int> menuHudIdx;
    if (!game.hud.empty()) {
        menuHudIdx = ui::menuButtons(game.hud, hudSt);
        for (int bi : menuHudIdx) {
            const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
            if (b.id == "trades" || b.label == "Trade" || b.label == i18n::localizer().localizeContent("Trade")) hasCustomTrade = true;
        }
    }
    rows.push_back({"hdr_menu", tr("// MENU"), false, true, false, -1});
    rows.push_back({"bag", tr("Items"), true, false, false, -1});
    rows.push_back({"skills", tr("Skills"), true, false, false, -1});
    rows.push_back({"quests", tr("Quests"), true, false, false, -1});
    rows.push_back({"char", tr("Status"), true, false, false, -1});
    for (int bi : menuHudIdx) {
        const auto& b = game.hud.buttons[static_cast<std::size_t>(bi)];
        rows.push_back({"hud", b.label.empty() ? "?" : b.label, ui::conditionHolds(b.enableWhen, hudSt), false, false, bi});
    }
    rows.push_back({"cmds", tr("Party Commands"), true, false, false, -1});
    rows.push_back({"chat", tr("Quick Chat"), true, false, false, -1});
    if (!worldState.worldMapOverview.empty()) {
        rows.push_back({"map", tr("Map"), true, false, false, -1});
    }
    rows.push_back({"social", tr("Party & Social"), true, false, false, -1});
    if (!hasCustomTrade) {
        rows.push_back({"market", tr("Market"), true, false, false, -1});
    }
    rows.push_back({"hdr_sys", tr("// SYSTEM"), false, true, false, -1});
    rows.push_back({"zoom", tr("Zoom"), true, false, false, -1});
    const std::string glyphName = gamepadMapping.glyphOverride == 1 ? tr("Xbox")
        : gamepadMapping.glyphOverride == 2 ? "PS"
        : gamepadMapping.glyphOverride == 3 ? tr("Switch") : tr("Auto");
    rows.push_back({"glyphs", std::string(tr("Prompts: ")) + glyphName, true, false, false, -1});
    rows.push_back({"hints", std::string(tr("Control Hints: ")) + (gamepadCheatSheetOpen ? tr("On") : tr("Off")), true, false, false, -1});
    rows.push_back({"settings", tr("Settings"), true, false, false, -1});
    rows.push_back({"controls", tr("Controller"), true, false, false, -1});
#ifdef __EMSCRIPTEN__
    rows.push_back({"fullscreen", tr("Fullscreen"), true, false, false, -1});
#endif
    rows.push_back({"mute", (audioEngine && audioEngine->isMuted()) ? tr("Unmute") : tr("Mute"), true, false, false, -1});
    rows.push_back({"unstuck", tr("Unstuck"), true, false, false, -1});
    rows.push_back({"logout", tr("Log Out"), true, false, true, -1});
    return rows;
}

void AppContext::activateControllerMenuRow(const ui::TouchMenuRow& row) {
    if (row.isHeader || !row.enabled) return;
    const bool keepOpen = (row.id == "zoom" || row.id == "mute" || row.id == "glyphs" || row.id == "hints");
    if (!keepOpen) controllerMenuOpen = false;
    if (row.id == "bag") toggleInventory();
    else if (row.id == "skills") toggleSkills();
    else if (row.id == "quests") toggleQuests();
    else if (row.id == "char") toggleCharacter();
    else if (row.id == "hud") runHudButton(row.hudButtonIndex);
    else if (row.id == "cmds") { quickChatOpen = true; quickChatTab = 0; quickChatIdx = 0; }
    else if (row.id == "chat") { quickChatOpen = true; quickChatTab = 1; quickChatIdx = 0; }
    else if (row.id == "map") toggleWorldMap();
    else if (row.id == "social") toggleSocial();
    else if (row.id == "market") toggleMarket();
    else if (row.id == "zoom") { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); }
    else if (row.id == "glyphs") {
        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
        savePersistedSettings();
    }
    else if (row.id == "hints") {
        gamepadCheatSheetOpen = !gamepadCheatSheetOpen;
    }
#ifdef __EMSCRIPTEN__
    else if (row.id == "fullscreen") {
        EM_ASM({ document.getElementById('fs-btn')?.click(); });
    }
#endif
    else if (row.id == "settings") toggleSettings();
    else if (row.id == "controls") { controlsOpen = true; listeningAction.reset(); focusedControlRow = 0; }
    else if (row.id == "mute") toggleMute();
    else if (row.id == "unstuck") triggerUnstuck();
    else if (row.id == "logout") logout();
}

std::string AppContext::systemLanguage() {
    int count = 0;
    SDL_Locale** locales = SDL_GetPreferredLocales(&count);
    std::string tag;
    if (locales && count > 0 && locales[0] && locales[0]->language) {
        tag = locales[0]->language;
        if (locales[0]->country && *locales[0]->country) tag += std::string("-") + locales[0]->country;
    }
    if (locales) SDL_free(locales);
    return tag;
}

std::string AppContext::effectiveLanguage() const { return languageSetting.empty() ? systemLanguage() : languageSetting; }

std::string AppContext::currentLanguageName() const {
    auto& loc = i18n::localizer();
    const std::string active = loc.language().empty() ? "en" : loc.language();
    std::string name = active;
    for (const auto& l : loc.availableLanguages()) if (l.tag == active) name = l.name;
    if (languageSetting.empty()) return name + " (" + tr("System") + ")";
    return name;
}

std::optional<std::string> AppContext::readTextFile(const std::string& path) {
    std::size_t size = 0;
    void* raw = SDL_LoadFile(path.c_str(), &size);
    if (!raw) return std::nullopt;
    std::string text(static_cast<const char*>(raw), size);
    SDL_free(raw);
    return text;
}

void AppContext::loadEngineLanguages() {
    std::vector<std::string> dirs;
    if (const char* base = SDL_GetBasePath()) {
        dirs.push_back(std::string(base) + "assets/lang");
        dirs.push_back(std::string(base) + "engine_assets/lang");
        dirs.push_back(std::string(base) + "../assets/lang");
    }
    for (const char* d : {"/engine_assets/lang", "engine_assets/lang", "assets/lang", "../assets/lang", "client-cpp/assets/lang"}) dirs.emplace_back(d);
    for (const auto& dir : dirs) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) continue;
        int loaded = 0;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            const auto path = entry.path();
            if (path.extension() != ".json" || path.stem() == "template") continue;
            const auto text = readTextFile(path.string());
            if (!text) continue;
            try {
                i18n::localizer().addEngineCatalog(i18n::Catalog::parseText(*text));
                ++loaded;
            } catch (const std::exception& ex) {
                clientLog.warn("Language file " + path.string() + ": " + ex.what());
            }
        }
        engineLangDir = dir;
        clientLog.info("Loaded " + std::to_string(loaded) + " engine language file(s) from " + dir);
        break;
    }
}

void AppContext::reloadGameLanguages() {
    auto& loc = i18n::localizer();
    loc.clearGameCatalogs();
    std::vector<std::string> paths;
    if (!activeManifest.empty()) {
        for (const auto& e : activeManifest) {
            if (e.path.rfind("lang/", 0) == 0 && e.path != "lang/template.json" && e.path.size() > 10 && e.path.substr(e.path.size() - 5) == ".json") {
                const std::string file = library.resolve(e.path);
                if (!file.empty()) paths.push_back(file);
            }
        }
    } else if (!online && !gameDir.empty()) {
        std::error_code ec;
        const std::filesystem::path dir = std::filesystem::path(gameDir) / "assets" / "lang";
        if (std::filesystem::is_directory(dir, ec)) {
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (entry.path().extension() == ".json" && entry.path().stem() != "template") paths.push_back(entry.path().string());
            }
        }
    }
    std::sort(paths.begin(), paths.end());
    for (const auto& path : paths) {
        const auto text = readTextFile(path);
        if (!text) continue;
        try {
            loc.addGameCatalog(i18n::Catalog::parseText(*text));
        } catch (const std::exception& ex) {
            clientLog.warn("Game language file " + path + ": " + ex.what());
        }
    }
    applyLanguage(true);
}

std::vector<std::string> AppContext::systemFallbackFonts(const std::string& lang) {
    std::vector<std::string> cjkJa, cjkZh, cjkKo, other;
#if defined(_WIN32)
    const std::string w = "C:/Windows/Fonts/";
    cjkJa = {w + "YuGothM.ttc", w + "meiryo.ttc", w + "msgothic.ttc"};
    cjkZh = {w + "msyh.ttc", w + "msjh.ttc", w + "simsun.ttc"};
    cjkKo = {w + "malgun.ttf", w + "gulim.ttc"};
    other = {w + "segoeui.ttf", w + "arial.ttf", w + "tahoma.ttf", w + "Nirmala.ttf", w + "seguisym.ttf"};
#elif defined(__ANDROID__)
    const std::string a = "/system/fonts/";
    cjkJa = {a + "NotoSansCJK-Regular.ttc"};
    cjkZh = {a + "NotoSansCJK-Regular.ttc", a + "NotoSansSC-Regular.otf"};
    cjkKo = {a + "NotoSansCJK-Regular.ttc"};
    other = {a + "Roboto-Regular.ttf", a + "NotoSans-Regular.ttf", a + "NotoNaskhArabic-Regular.ttf",
             a + "NotoSansDevanagari-Regular.ttf", a + "NotoSansThai-Regular.ttf", a + "NotoSansHebrew-Regular.ttf"};
#elif defined(__APPLE__)
    cjkJa = {"/System/Library/Fonts/Hiragino Sans GB.ttc"};
    cjkZh = {"/System/Library/Fonts/PingFang.ttc", "/System/Library/Fonts/Hiragino Sans GB.ttc"};
    cjkKo = {"/System/Library/Fonts/AppleSDGothicNeo.ttc"};
    other = {"/System/Library/Fonts/Helvetica.ttc", "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
             "/Library/Fonts/Arial Unicode.ttf"};
#elif !defined(__EMSCRIPTEN__)
    const std::vector<std::string> noto = {"/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc", "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc"};
    cjkJa = noto;
    cjkZh = noto;
    cjkKo = noto;
    other = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
             "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf", "/usr/share/fonts/noto/NotoSans-Regular.ttf",
             "/usr/share/fonts/truetype/freefont/FreeSans.ttf"};
#endif
    const std::string primary = lang.substr(0, lang.find('-'));
    std::vector<std::string> out = other;
    auto addAll = [&](const std::vector<std::string>& v) {
        for (const auto& f : v) if (std::find(out.begin(), out.end(), f) == out.end()) out.push_back(f);
    };
    if (primary == "ja") { addAll(cjkJa); addAll(cjkZh); addAll(cjkKo); }
    else if (primary == "ko") { addAll(cjkKo); addAll(cjkJa); addAll(cjkZh); }
    else { addAll(cjkZh); addAll(cjkJa); addAll(cjkKo); }
    return out;
}

void AppContext::rebuildFonts() {
    if (!uiFont || !renderer) return;
    std::vector<std::string> chain;
    for (const auto& f : i18n::localizer().fonts()) {
        // A game's language file names a font in its own assets ("fonts/NotoSansJP.ttf"); the engine's may too.
        const std::string resolved = library.resolve(f);
        if (!resolved.empty()) chain.push_back(resolved);
        if (!engineLangDir.empty()) chain.push_back(engineLangDir + "/../" + f);
        chain.push_back(f);
    }
    if (!engineFontPath.empty()) chain.push_back(engineFontPath);
    const auto fallbacks = systemFallbackFonts(i18n::localizer().language());
    if (!chain.empty() && uiFont->setFonts(renderer, chain, 13.0f)) {
        gUiFont = uiFont.get();
        for (const auto& f : fallbacks) uiFont->addLazyFallback(f);
    }
    editorUi.setFonts(chain, fallbacks, i18n::localizer().language());
}

void AppContext::applyLanguage(bool force) {
    auto& loc = i18n::localizer();
    const auto before = loc.revision();
    loc.setLanguage(effectiveLanguage());
    if (!force && loc.revision() == before) return;
    rebuildFonts();
    // Translate again from the copies as sent.
    world::GameMetadata g = rawGame;
    i18n::localizeGameMetadata(g);
    game.name = g.name;
    game.attributes = g.attributes;
    game.vitals = g.vitals;
    game.equipmentSlots = g.equipmentSlots;
    game.equipmentPassives = g.equipmentPassives;
    game.hud = g.hud;
    if (g.appearance) appearanceCatalog = g.appearance;
    world::ContentCatalog c = contentCatalog;
    setCatalog(std::move(c));
}

void AppContext::cycleLanguage() {
    const auto langs = i18n::localizer().availableLanguages();
    std::vector<std::string> order{""};
    for (const auto& l : langs) order.push_back(l.tag);
    auto it = std::find(order.begin(), order.end(), languageSetting);
    languageSetting = (it == order.end() || std::next(it) == order.end()) ? order.front() : *std::next(it);
    applyLanguage();
    savePersistedSettings();
}

void AppContext::savePersistedSettings() const {
    core::ClientSettings s;
    if (audioEngine) {
        s.bgmVolume = audioEngine->bgmVolume();
        s.sfxVolume = audioEngine->sfxVolume();
        s.muted = audioEngine->isMuted();
    }
    s.minimapVisible = minimapVisible;
    s.zoomSetting = zoomSetting;
    s.ephemeralChat = ephemeralChat;
    s.autoLootEnabled = autoLootEnabled;
    s.autoGatherEnabled = autoGatherEnabled;
    s.autoPotionThresholdPercent = autoPotionThresholdPercent;
    s.screenShakeEnabled = screenShakeEnabled;
    s.cameraTilt = cameraTilt;
    s.cameraTiltChosen = cameraTiltChosen;
    s.rumbleEnabled = rumbleEnabled;
    s.tvSafeArea = tvSafeArea;
    s.colorblindPalette = colorblindPalette;
    s.crtOverlay = crtOverlay;
    s.reducedMotion = reducedMotion;
    s.highContrast = highContrast;
    s.soundCaptions = soundCaptions;
    s.language = languageSetting;
    s.uiScale = uiScale;
    s.lastServer = loginServer;
    s.lastUseTls = loginTls;
    s.lastUsername = loginUser;
    s.gamepadMapping = gamepadMapping;
    const std::string json = core::serializeClientSettings(s);
#ifdef __EMSCRIPTEN__
    EM_ASM({
        try { localStorage.setItem('morgana_settings_v1', UTF8ToString($0)); } catch (e) {}
    }, json.c_str());
#else
    if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
        std::ofstream out(std::string(pref) + "morgana_settings.json", std::ios::binary);
        if (out) out << json;
        SDL_free(pref);
    }
#endif
}

void AppContext::loadPersistedSettings() {
    std::string raw;
#ifdef __EMSCRIPTEN__
    if (char* ptr = reinterpret_cast<char*>(EM_ASM_PTR({
        try {
            var v = localStorage.getItem('morgana_settings_v1');
            return v ? stringToNewUTF8(v) : 0;
        } catch (e) { return 0; }
    }))) {
        raw = ptr;
        std::free(ptr);
    }
#else
    if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
        std::ifstream in(std::string(pref) + "morgana_settings.json", std::ios::binary);
        if (in) {
            raw.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        SDL_free(pref);
    }
#endif
    if (raw.empty()) return;
    const auto s = core::parseClientSettings(raw);
    if (audioEngine) {
        audioEngine->setBgmVolume(s.bgmVolume);
        audioEngine->setSfxVolume(s.sfxVolume);
        audioEngine->setMuted(s.muted);
    }
    minimapVisible = s.minimapVisible;
    zoomSetting = s.zoomSetting;
    ephemeralChat = s.ephemeralChat;
    autoLootEnabled = s.autoLootEnabled;
    autoGatherEnabled = s.autoGatherEnabled;
    autoPotionThresholdPercent = s.autoPotionThresholdPercent;
    screenShakeEnabled = s.screenShakeEnabled;
    cameraTilt = s.cameraTilt;
    cameraTiltChosen = s.cameraTiltChosen;
    rumbleEnabled = s.rumbleEnabled;
    tvSafeArea = s.tvSafeArea;
    colorblindPalette = s.colorblindPalette;
    crtOverlay = s.crtOverlay;
    reducedMotion = s.reducedMotion;
    highContrast = s.highContrast;
    soundCaptions = s.soundCaptions;
    languageSetting = s.language;
    render::ui::setHighContrast(highContrast);
    uiScale = s.uiScale;
    gamepadMapping = s.gamepadMapping;
    if (!s.lastServer.empty()) loginServer = s.lastServer;
    loginTls = s.lastUseTls;
    if (!s.lastUsername.empty()) loginUser = s.lastUsername;
}

