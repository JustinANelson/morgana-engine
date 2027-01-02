#include "app/AppContext.hpp"



void AppContext::triggerInteract() {
    if (screen != ClientScreen::IN_WORLD) return;
    if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
        const std::string ctx = touchContextAction();
        const int ptx = static_cast<int>(std::round(localTileX));
        const int pty = static_cast<int>(std::round(localTileY));
        for (const auto& gi : worldState.groundItems) {
            if (std::max(std::abs(gi.tileX - ptx), std::abs(gi.tileY - pty)) <= 1) {
                const std::uint64_t tNow = SDL_GetTicks();
                pickupStartMs = tNow;
                pickupUntilMs = tNow + 340;
                break;
            }
        }
        faceStepForInteract();
        ws.sendText(protocol::encodeClientJson(protocol::PickupPacket{}));
        ws.sendText(protocol::encodeClientJson(protocol::InteractPacket{}));
        if (ctx == "talk" || ctx == "shop" || ctx == "open" || ctx == "use") {
            const std::string label = (ctx == "talk") ? tr("NPC interaction")
                : (ctx == "shop" ? tr("shop interaction") : tr("object interaction"));
            watchdog.expectResponse(SDL_GetTicks(), label);
        }
        if (autoGatherEnabled) {
            for (const auto& [_, rn] : worldState.resources) {
                if (!rn.depleted && (rn.mapId == 0 || rn.mapId == worldState.activeMapId) &&
                    std::max(std::abs(rn.tileX - ptx), std::abs(rn.tileY - pty)) <= 1) {
                    autoGathering = true;
                    autoGatherNodeX = rn.tileX;
                    autoGatherNodeY = rn.tileY;
                    lastAutoGatherMs = SDL_GetTicks();
                    break;
                }
            }
        }
    }
}

void AppContext::selectFirstInventorySlotOnPage() {
    const int base = invPage * 20;
    const int total = static_cast<int>(worldState.inventorySlots.size());
    for (int i = 0; i < 20 && (base + i) < total; ++i) {
        if (worldState.inventorySlots[static_cast<std::size_t>(base + i)].has_value()) {
            selectedInvSlot = base + i;
            return;
        }
    }
    selectedInvSlot = base;
}

void AppContext::toggleInventory() {
    if (screen != ClientScreen::IN_WORLD) return;
    inventoryOpen = !inventoryOpen;
    if (audioEngine) audioEngine->playUiClick();
    if (inventoryOpen) {
        if (selectedInvSlot < 0) selectFirstInventorySlotOnPage();
    } else {
        selectedInvSlot = -1;
        hoveredInvSlot = -1;
        invPage = 0;
        composeTargetSlot = -1;
    }
}

void AppContext::toggleCharacter() {
    if (screen != ClientScreen::IN_WORLD) return;
    characterOpen = !characterOpen;
    if (audioEngine) audioEngine->playUiClick();
    if (characterOpen) worldState.activeShopId = 0;
    else selectedEquipSlot.clear();
}

void AppContext::toggleQuests() {
    if (screen != ClientScreen::IN_WORLD) return;
    questsOpen = !questsOpen;
    if (audioEngine) audioEngine->playUiClick();
}

core::GamepadButton AppContext::sdlButtonToCore(Uint8 btn) {
    switch (btn) {
        case SDL_GAMEPAD_BUTTON_SOUTH: return core::GamepadButton::SOUTH;
        case SDL_GAMEPAD_BUTTON_EAST: return core::GamepadButton::EAST;
        case SDL_GAMEPAD_BUTTON_WEST: return core::GamepadButton::WEST;
        case SDL_GAMEPAD_BUTTON_NORTH: return core::GamepadButton::NORTH;
        case SDL_GAMEPAD_BUTTON_BACK: return core::GamepadButton::BACK;
        case SDL_GAMEPAD_BUTTON_START: return core::GamepadButton::START;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return core::GamepadButton::LEFT_STICK;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return core::GamepadButton::RIGHT_STICK;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return core::GamepadButton::LEFT_SHOULDER;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return core::GamepadButton::RIGHT_SHOULDER;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: return core::GamepadButton::DPAD_UP;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return core::GamepadButton::DPAD_DOWN;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return core::GamepadButton::DPAD_LEFT;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return core::GamepadButton::DPAD_RIGHT;
        default: return core::GamepadButton::NONE;
    }
}

bool AppContext::isCoreButtonHeld(SDL_Gamepad* pad, core::GamepadButton btn, float triggerThreshold) {
    if (!pad) return false;
    const Sint16 trigThresh = static_cast<Sint16>(std::clamp(triggerThreshold, 0.10f, 0.90f) * 32767.0f);
    switch (btn) {
        case core::GamepadButton::NONE: return false;
        case core::GamepadButton::SOUTH: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
        case core::GamepadButton::EAST: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST);
        case core::GamepadButton::WEST: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST);
        case core::GamepadButton::NORTH: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH);
        case core::GamepadButton::BACK: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK);
        case core::GamepadButton::START: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START);
        case core::GamepadButton::LEFT_STICK: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_STICK);
        case core::GamepadButton::RIGHT_STICK: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
        case core::GamepadButton::LEFT_SHOULDER: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        case core::GamepadButton::RIGHT_SHOULDER: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        case core::GamepadButton::DPAD_UP: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP);
        case core::GamepadButton::DPAD_DOWN: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        case core::GamepadButton::DPAD_LEFT: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        case core::GamepadButton::DPAD_RIGHT: return SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        case core::GamepadButton::LEFT_TRIGGER: return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > trigThresh;
        case core::GamepadButton::RIGHT_TRIGGER: return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > trigThresh;
    }
    return false;
}

core::GlyphFamily AppContext::effectiveGlyphFamily() const {
    return gamepadMapping.effectiveGlyphFamily(gamepadFamily);
}

void AppContext::toggleSettings() {
    if (screen != ClientScreen::IN_WORLD) return;
    settingsOpen = !settingsOpen;
    if (audioEngine) audioEngine->playUiClick();
    if (settingsOpen) {
        appearanceOpen = false;
        controlsOpen = false;
        listeningAction.reset();
    }
}

void AppContext::toggleAppearance() {
    if (screen != ClientScreen::IN_WORLD || !appearanceCatalog.has_value()) return;
    appearanceOpen = !appearanceOpen;
    if (audioEngine) audioEngine->playUiClick();
    if (appearanceOpen) settingsOpen = false;
}

void AppContext::toggleWorldMap() {
    if (screen != ClientScreen::IN_WORLD || (!worldMapOpen && !game.ui.menuShows("map"))) return;
    worldMapOpen = !worldMapOpen;
    if (audioEngine) audioEngine->playUiClick();
    if (worldMapOpen && online && ws.isConnected()) {
        ws.sendText(protocol::encodeClientJson(protocol::RequestWorldMapPacket{}));
    }
}

void AppContext::toggleSocial() {
    if (screen != ClientScreen::IN_WORLD || !game.ui.party) return;
    socialOpen = !socialOpen;
    if (audioEngine) audioEngine->playUiClick();
    if (socialOpen && online && ws.isConnected()) {
        ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"REFRESH", "", ""}));
        ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REFRESH", ""}));
        ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"REFRESH", ""}));
        ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"REFRESH", ""}));
    }
}

std::string AppContext::selectedTargetPlayerName() const {
    if (selectedTargetId.empty() || selectedTargetId == worldState.localCharacterId) return "";
    auto it = worldState.players.find(selectedTargetId);
    return it == worldState.players.end() ? "" : it->second.name;
}

std::string AppContext::resolveNpcName(const std::string& rawName, int npcId) const {
    if (!rawName.empty()) return i18n::localizer().localizeContent(rawName);
    if (auto it = npcCatalog.find(npcId); it != npcCatalog.end() && !it->second.name.empty()) {
        return it->second.name;
    }
    return trf("NPC #{npcId}", {{"npcId", std::to_string(npcId)}});
}

int AppContext::resolveNpcSprite(int rawSpriteId, int npcId) const {
    if (rawSpriteId > 0) return rawSpriteId;
    if (auto it = npcCatalog.find(npcId); it != npcCatalog.end() && it->second.spriteId > 0) {
        return it->second.spriteId;
    }
    return 1;
}

render::AuraStyle AppContext::npcAura(int npcId) const {
    const auto it = npcCatalog.find(npcId);
    if (it == npcCatalog.end() || it->second.aura.style.empty()) return {};
    const auto& a = it->second.aura;
    return render::auraStyleFrom(a.style, a.colorHex, a.radiusPixels, a.rings, a.glyphsPerRing, a.turnMillis);
}

void AppContext::toggleMarket() {
    if (screen != ClientScreen::IN_WORLD || (!marketOpen && !menuEntryShown("market"))) return;
    marketOpen = !marketOpen;
    marketScrollOffset = 0;
    if (marketOpen && online && ws.isConnected()) {
        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{"BROWSE", "", -1, 1, 0}));
    }
}

void AppContext::requestTradeWithTarget() {
    if (screen != ClientScreen::IN_WORLD || !online || !ws.isConnected()) return;
    const std::string targetName = selectedTargetPlayerName();
    if (!targetName.empty()) {
        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"REQUEST", targetName, 0, 1}));
    }
}

void AppContext::setCatalog(world::ContentCatalog catalog) {
    // The editors read contentCatalog as sent; only the copies the game shows are translated.
    contentCatalog = catalog;
    tileStandees.load(contentCatalog.rawByFolder["tilesets"]);
    objectSprites.loadTilesets(contentCatalog.rawByFolder["tilesets"]);
    i18n::localizeCatalog(catalog);
    itemCatalog = std::move(catalog.items);
    shopCatalog = std::move(catalog.shops);
    spellCatalog = std::move(catalog.spells);
    questCatalog = std::move(catalog.quests);
    recipeCatalog = std::move(catalog.recipes);
    resourceCatalog = std::move(catalog.resources);
    animationCatalog = std::move(catalog.animations);
    actionSkillCatalog = std::move(catalog.actionSkills);
    weaponSetCatalog = std::move(catalog.weaponSets);
    npcCatalog = std::move(catalog.npcs);
    std::tie(currencyItemId, currencyName) = world::resolveCurrencyItem(itemCatalog);
}

void AppContext::setGame(world::GameMetadata metadata) {
    const bool gameChanged = (game.id != metadata.id);
    if (gameChanged && !game.id.empty()) gamePrefs[game.id] = currentGamePrefs();
    rawGame = metadata;
    i18n::localizeGameMetadata(metadata);
    game = std::move(metadata);
    worldState.tickRateHz = game.tickRateHz;
    if (gameChanged) applyGamePrefs();
    publishGameUi();
    if (game.cameraLock) {
        cameraTilt = game.defaultCameraTilt;
        cameraYawRad = game.defaultCameraYawRad;
        cameraYawTargetRad = game.defaultCameraYawRad;
        cameraTiltDragging = false;
        cameraYawCustomized = false;
    } else {
        if (!cameraTiltChosen) cameraTilt = game.defaultCameraTilt;
        if (gameChanged || !cameraYawCustomized) {
            cameraYawRad = game.defaultCameraYawRad;
            cameraYawTargetRad = game.defaultCameraYawRad;
            cameraYawCustomized = false;
        }
    }
    if (game.appearance.has_value()) {
        appearanceCatalog = game.appearance;
        choice = appearanceCatalog->normalize(choice);
        localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
    }
    clearPreview();
    if (window) SDL_SetWindowTitle(window, ("Morgana Realms C++ (SDL3) - " + game.name).c_str());
}

void AppContext::clearGameContent() {
    assetSync.cancel();
    fetcher.cancel();
    activeManifest.clear();
    library.useServer();
    reloadArt();
    setGame(world::parseGameMetadata(nlohmann::json::object()));
    rawGameDefinition = nlohmann::json::object();
    objectSprites.load(rawGameDefinition);
    setCatalog({});
    appearanceCatalog.reset();
    localBaseLayers.clear();
    mapCache.clear();
    map = {};
    clearMinimap();
    cameraYawCustomized = false;
}

bool AppContext::loadLocalContent(int mapId) {
    library.useLocal(gameDir);
    reloadArt();
    try {
        rawGameDefinition = world::loadRawJsonFile(gameDir + "/game.json");
        objectSprites.load(rawGameDefinition);
        setGame(world::parseGameMetadata(rawGameDefinition));
        setCatalog(world::loadContentCatalog(gameDir));
        map = world::loadMapDefinition(formatMapPath(gameDir, mapId > 0 ? mapId : world::findFirstMapId(gameDir)));
    } catch (const std::exception& ex) {
        std::cerr << "[game] no local game to view offline: " << ex.what() << "\n";
        return false;
    }
    localTileX = camTileX = static_cast<float>(std::max(1, map.width)) * 0.5f;
    localTileY = camTileY = static_cast<float>(std::max(1, map.height)) * 0.5f;
    predPx = localTileX * static_cast<float>(std::max(1, map.tileSize));
    predPy = localTileY * static_cast<float>(std::max(1, map.tileSize));
    return true;
}

std::string AppContext::resolveActiveMusicTrack() const {
    if (musicOverrideActive) return musicOverrideTrack;
    const int tx = static_cast<int>(std::floor(localTileX));
    const int ty = static_cast<int>(std::floor(localTileY));
    for (auto it = map.regions.rbegin(); it != map.regions.rend(); ++it) {
        if (!it->bgmTrackId.empty() && it->contains(tx, ty)) return it->bgmTrackId;
    }
    return map.bgmTrackId;
}

std::string AppContext::resolveAmbientTrack() const {
    if (ambientOverrideActive) return ambientOverrideTrack;
    const int tx = static_cast<int>(std::floor(localTileX));
    const int ty = static_cast<int>(std::floor(localTileY));
    for (auto it = map.regions.rbegin(); it != map.regions.rend(); ++it) {
        if (!it->ambientTrackId.empty() && it->contains(tx, ty)) return it->ambientTrackId;
    }
    if (!map.ambientTrackId.empty()) return map.ambientTrackId;
    if (!map.indoors) {
        if (map.weather == "STORM") {
            if (audioEngine && audioEngine->hasAsset("sounds/storm.ogg")) return "storm";
            return "rain";
        }
        if (map.weather == "RAIN") return "rain";
    }
    return "";
}

void AppContext::syncRegionAudio(float fadeSec) {
    if (!audioEngine) return;
    const std::string wantBgm = resolveActiveMusicTrack();
    if (wantBgm != audioEngine->currentMusicTrackId()) {
        audioEngine->playMusic(wantBgm, fadeSec);
    }
    const std::string wantAmb = resolveAmbientTrack();
    if (wantAmb != audioEngine->currentAmbientTrackId()) {
        audioEngine->playAmbient(wantAmb, fadeSec);
    }
}

void AppContext::spawnGrassRustleFx(float tileX, float tileY, const world::MapCell& cell) {
    if (audioEngine) {
        audioEngine->playGrassRustle(cell.tallGrassSoundId);
    }
    if (reducedMotion || worldState.particles.size() >= 240) return;
    auto parseRgb = [](const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
        const std::size_t s = (!hex.empty() && hex[0] == '#') ? 1 : 0;
        if (hex.size() - s < 6) return;
        auto nib = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return 0;
        };
        r = static_cast<Uint8>((nib(hex[s]) << 4) | nib(hex[s + 1]));
        g = static_cast<Uint8>((nib(hex[s + 2]) << 4) | nib(hex[s + 3]));
        b = static_cast<Uint8>((nib(hex[s + 4]) << 4) | nib(hex[s + 5]));
    };
    Uint8 br = 62, bg = 142, bb = 65;
    Uint8 tr = 116, tg = 195, tb = 101;
    parseRgb(cell.tallGrassColorHex, br, bg, bb);
    parseRgb(cell.tallGrassTipColorHex, tr, tg, tb);
    for (int i = 0; i < 4 && worldState.particles.size() < 240; ++i) {
        const bool tip = (i & 1) != 0;
        state::ParticleEntry leaf;
        leaf.tileX = tileX + ((rng() % 9) - 4) * 0.06f;
        leaf.tileY = tileY + 0.08f + ((rng() % 5) - 2) * 0.04f;
        leaf.vx = ((rng() % 11) - 5) * 0.14f;
        leaf.vy = -0.35f - (rng() % 5) * 0.09f;
        leaf.size = 2.8f + (rng() % 2) * 0.9f;
        leaf.r = tip ? tr : br;
        leaf.g = tip ? tg : bg;
        leaf.b = tip ? tb : bb;
        leaf.durationSec = 0.42f + (rng() % 3) * 0.06f;
        worldState.particles.push_back(leaf);
    }
}

void AppContext::spawnWaterSplashFx(float tileX, float tileY, const world::MapCell& cell) {
    if (audioEngine) {
        audioEngine->playWaterSplash(cell.shallowWaterSoundId);
    }
    if (reducedMotion || worldState.particles.size() >= 240) return;
    auto parseRgb = [](const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
        const std::size_t s = (!hex.empty() && hex[0] == '#') ? 1 : 0;
        if (hex.size() - s < 6) return;
        auto nib = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return 0;
        };
        r = static_cast<Uint8>((nib(hex[s]) << 4) | nib(hex[s + 1]));
        g = static_cast<Uint8>((nib(hex[s + 2]) << 4) | nib(hex[s + 3]));
        b = static_cast<Uint8>((nib(hex[s + 4]) << 4) | nib(hex[s + 5]));
    };
    Uint8 wr = 58, wg = 142, wb = 194;
    Uint8 fr = 188, fg = 232, fb = 255;
    parseRgb(cell.shallowWaterColorHex, wr, wg, wb);
    parseRgb(cell.shallowWaterFoamColorHex, fr, fg, fb);
    for (int i = 0; i < 5 && worldState.particles.size() < 240; ++i) {
        const bool foam = (i & 1) == 0;
        state::ParticleEntry drop;
        drop.tileX = tileX + ((rng() % 7) - 3) * 0.05f;
        drop.tileY = tileY + 0.14f + ((rng() % 3) - 1) * 0.03f;
        drop.vx = ((rng() % 11) - 5) * 0.16f;
        drop.vy = -0.45f - (rng() % 5) * 0.10f;
        drop.size = 2.4f + (rng() % 2) * 0.8f;
        drop.r = foam ? fr : wr;
        drop.g = foam ? fg : wg;
        drop.b = foam ? fb : wb;
        drop.durationSec = 0.34f + (rng() % 3) * 0.05f;
        worldState.particles.push_back(drop);
    }
}

std::string AppContext::surfaceTagAt(int tx, int ty) const {
    const auto* cell = map.cellAt(tx, ty);
    if (!cell) return "";
    const auto& ground = cell->layers[static_cast<std::size_t>(world::MapLayer::GROUND)];
    if (!ground.has_value()) return "";
    const auto itFolder = contentCatalog.rawByFolder.find("tilesets");
    if (itFolder == contentCatalog.rawByFolder.end()) return "";
    const auto itTs = itFolder->second.find(ground->tilesetId);
    if (itTs == itFolder->second.end() || !itTs->second.contains("tiles") || !itTs->second["tiles"].is_array()) return "";
    for (const auto& t : itTs->second["tiles"]) {
        if (t.value("tileX", -1) != ground->srcTileX || t.value("tileY", -1) != ground->srcTileY) continue;
        if (!t.contains("tags") || !t["tags"].is_array() || t["tags"].empty()) break;
        for (const char* preferred : {"grass", "wood", "stone", "water", "snow", "soil", "sand", "dirt"}) {
            for (const auto& tag : t["tags"]) {
                if (tag.is_string() && tag.get<std::string>() == preferred) return preferred;
            }
        }
        if (t["tags"][0].is_string()) return t["tags"][0].get<std::string>();
    }
    return "";
}

void AppContext::reloadArt() {
    reloadGameLanguages();
    if (assets) assets->clear();
    if (mapRenderer) mapRenderer->clearArtCache();
    clearPreview();
    if (audioEngine) {
        audioEngine->reset();
        syncRegionAudio(0.4f);
    }
}

void AppContext::useServerArt(const nlohmann::json& manifest, const std::string& baseUrl, bool batching) {
    auto entries = assets::parseManifest(manifest);
    if (entries.empty() || baseUrl.empty() || entries == activeManifest) return;
    activeManifest = std::move(entries);
    library.setManifest(activeManifest);
    fetcher.cancel();
    assetSync.start(library, activeManifest, assets::resolveAssetBaseUrl(baseUrl, connectHost, connectPort, connectTls), batching);
    std::cout << "[assets] " << activeManifest.size() << " files in the manifest, " << assetSync.totalFiles() << " to download\n";
    reloadArt();
}

void AppContext::pumpAssets() {
    if (!assetSync.busy()) return;
#ifdef __EMSCRIPTEN__
    // The cache is read from IndexedDB at start; wait for it so cached files are not fetched again.
    if (!EM_ASM_INT({ return Module.morganaCacheReady ? 1 : 0; })) return;
#endif
    bool ok = false;
    std::string body;
    if (fetcher.poll(ok, body)) {
        assetSync.deliver(library, ok, body);
        if (!assetSync.busy()) {
            std::cout << "[assets] downloaded " << assetSync.doneFiles() << " files (" << assetSync.doneBytes() / 1024
                      << " KB), " << assetSync.failedFiles() << " failed\n";
            persistCache();
            reloadArt();
        }
    }
    if (!fetcher.busy()) {
        if (const auto url = assetSync.nextUrl()) fetcher.get(*url);
    }
}

void AppContext::persistCache() {
#ifdef __EMSCRIPTEN__
    EM_ASM({ FS.syncfs(false, function(error) { if (error) console.warn('[assets] cache not saved', error); }); });
#endif
}

void AppContext::applyArtUpdate(const protocol::GameArtUpdatedPacket& update) {
    auto entries = assets::parseManifest(update.manifest);
    if (entries.empty()) return;
    const auto bytes = assets::decodeBase64(update.dataBase64);
    for (const auto& entry : entries) {
        if (entry.path == update.path && bytes) library.store(entry, *bytes);
    }
    activeManifest = std::move(entries);
    library.setManifest(activeManifest);
    persistCache();
    reloadArt();
}

void AppContext::drawAssetProgress() {
    if (!online || !assetSync.busy()) return;
    int w = 0, h = 0;
    SDL_GetCurrentRenderOutputSize(renderer, &w, &h);
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
    const bool cover = screen == ClientScreen::IN_WORLD;
    if (cover) {
        SDL_SetRenderDrawColor(renderer, 16, 20, 30, 255);
        SDL_RenderClear(renderer);
    }
    const float barW = std::min(360.0f, static_cast<float>(w) - 32.0f);
    const float x = (static_cast<float>(w) - barW) * 0.5f;
    // Short screens (phones): the menu panel reaches the bottom, so a thin bar on the edge and the text in its header.
    const bool edge = !cover && static_cast<float>(h) / std::max(0.5f, SDL_GetWindowPixelDensity(window)) < 480.0f;
    const float y = cover ? static_cast<float>(h) * 0.5f : static_cast<float>(h) - (edge ? 6.0f : 28.0f);
    const float part = assetSync.totalFiles() > 0
        ? static_cast<float>(assetSync.doneFiles() + assetSync.failedFiles()) / static_cast<float>(assetSync.totalFiles())
        : 0.0f;
    const SDL_FRect track{x, y, barW, 8.0f};
    const SDL_FRect fill{x, y, barW * std::clamp(part, 0.0f, 1.0f), 8.0f};
    SDL_SetRenderDrawColor(renderer, 40, 52, 78, 255);
    SDL_RenderFillRect(renderer, &track);
    if (render::ui::skinMode() == render::ui::SkinMode::Tactical) SDL_SetRenderDrawColor(renderer, 255, 94, 26, 255);
    else SDL_SetRenderDrawColor(renderer, 90, 170, 110, 255);
    SDL_RenderFillRect(renderer, &fill);
    if (edge) return;
    SDL_SetRenderDrawColor(renderer, 230, 238, 252, 255);
    drawScaledDebugText(renderer, x, y - 16.0f, 1.0f,
        trf("Downloading game art {doneFiles} / {totalFiles}", {{"doneFiles", std::to_string(assetSync.doneFiles())}, {"totalFiles", std::to_string(assetSync.totalFiles())}}));
}

void AppContext::applyContent(const protocol::ServerPacket& pkt) {
    const auto keepMap = [this](const nlohmann::json& sent) {
        try {
            mapCache.put(world::parseMapDefinition(sent));
        } catch (const std::exception& ex) {
            std::cerr << "[map] " << ex.what() << "\n";
        }
    };
    if (const auto* list = std::get_if<protocol::CharacterListPacket>(&pkt)) {
        if (!list->gameName.empty()) game.name = rawGame.name = list->gameName; // rawGame: a language change reads it again
        if (!list->uiSkin.empty()) game.uiSkin = list->uiSkin;
        if (list->sprites.is_object()) game.sprites = world::parseSpriteProfile(list->sprites);
        useServerArt(list->assetManifest, list->assetBaseUrl, list->assetBatch);
    } else if (const auto* auth = std::get_if<protocol::AuthResultPacket>(&pkt)) {
        if (!auth->success) return;
        // A new server session sends its maps again.
        mapCache.clear();
        map = {};
        clearMinimap();
        if (auth->gameDefinition.is_object()) {
            rawGameDefinition = auth->gameDefinition;
            objectSprites.load(rawGameDefinition);
            setGame(world::parseGameMetadata(auth->gameDefinition));
        }
        if (auth->catalog.is_object()) setCatalog(world::parseContentCatalog(auth->catalog));
        useServerArt(auth->assetManifest, auth->assetBaseUrl, auth->assetBatch);
        std::cout << "[content] " << game.name << ": " << itemCatalog.size() << " items, "
                  << npcCatalog.size() << " npcs, " << questCatalog.size() << " quests from the server\n";
    } else if (const auto* snapshot = std::get_if<protocol::MapStateSnapshotPacket>(&pkt)) {
        for (const auto& sent : snapshot->maps) keepMap(sent);
        serverTickEstimate.observe(snapshot->serverTick, SDL_GetTicks());
    } else if (const auto* updated = std::get_if<protocol::MapDefinitionUpdatedPacket>(&pkt)) {
        keepMap(updated->map);
        if (mapEditor.savePending && mapEditor.hasDraft() && updated->map.value("id", -1) == mapEditor.draft().id) {
            mapEditor.markSaved();
            map = mapEditor.draft();
            clearMinimap();
        }
    } else if (const auto* content = std::get_if<protocol::ContentCatalogUpdatedPacket>(&pkt)) {
        setCatalog(world::parseContentCatalog(content->catalog));
        if (eventEditor.savePending) eventEditor.markSaved();
        if (contentEditor.savePending) {
            const auto kind = contentEditor.kind();
            if (kind == editor::ContentKind::GAME_RULES) {
                rawGameDefinition = contentEditor.draft();
                objectSprites.load(rawGameDefinition);
            } else if (kind == editor::ContentKind::MODULES) {
                rawGameDefinition["disabledModules"] = contentEditor.draft().value("disabled", nlohmann::json::array());
            } else {
                tileStandees.load(contentCatalog.rawByFolder["tilesets"]);
                objectSprites.loadTilesets(contentCatalog.rawByFolder["tilesets"]);
            }
            contentEditor.markSaved();
        }
    } else if (const auto* art = std::get_if<protocol::GameArtUpdatedPacket>(&pkt)) {
        applyArtUpdate(*art);
    } else if (const auto* tiles = std::get_if<protocol::MapTilesChangedPacket>(&pkt)) {
        // The map on screen is patched through worldState.pendingTileChanges; this keeps the cached copy in step.
        mapCache.applyTileChanges(tiles->mapId, tiles->changes);
    }
}

bool AppContext::showActiveMap() {
    const auto* cached = mapCache.find(worldState.activeMapId);
    if (!cached || (cached->id == map.id && cached->revision == map.revision)) return false;
    const bool moved = cached->id != map.id;
    map = *cached;
    if (!moved) invalidateMinimapFor(map.id);
    if (moved && mapTransitionPending) {
        mapTransitionPending = false;
        mapTransitionStartMs = SDL_GetTicks();
    }
    if (moved) {
        std::cout << "[map] " << map.id << " " << map.name << " " << map.width << "x" << map.height << " from the server\n";
        musicOverrideActive = false;
        musicOverrideTrack.clear();
        ambientOverrideActive = false;
        ambientOverrideTrack.clear();
        lastAudioRegionTileX = -999;
        lastAudioRegionTileY = -999;
        syncRegionAudio(1.2f);
    }
    return moved;
}

void AppContext::resetSessionUi() {
    autoGathering = false;
    chatOpen = false;
    chatExpanded = false;
    chatScrollOffset = 0;
    chatDraft.clear();
    inventoryOpen = false;
    characterOpen = false;
    questsOpen = false;
    settingsOpen = false;
    appearanceOpen = false;
    worldMapOpen = false;
    socialOpen = false;
    marketOpen = false;
    skillsOpen = false;
    selectedInvSlot = -1;
    hoveredInvSlot = -1;
    invPage = 0;
    selectedBankSlot = -1;
    selectedGuildBankSlot = -1;
    selectedEquipSlot.clear();
    selectedTargetId.clear();
    controllerMenuOpen = false;
    focusedMenuRow = 0;
    quickChatOpen = false;
    quickChatTab = 0;
    focusedShopRow = 0;
    focusedCraftRow = 0;
    focusedQuestIdx = 0;
    focusedSkillIdx = 0;
    focusedCharIdx = 0;
    focusedAppearanceRow = 0;
    focusedSocialItem = 0;
    focusedMarketRow = -1;
    focusedTradeBtn = 0;
    focusedStallItem = 0;
    focusedCreateRow = 0;
    deleteCharConfirmUntilMs = 0;
    menuNavDirX = 0;
    menuNavDirY = 0;
    menuNavNextRepeatMs = 0;
    unackedMoves.clear();
    watchdog.reset();
}

void AppContext::logout() {
    ws.disconnect();
    offlineHost.reset();
    offlineSessionActive = false;
    offlineTickAccumSec = 0.0f;
    resumeToken.clear();
    sessionResumable = false;
    online = false;
    charSyncedOnce = false;
    worldState = state::WorldState{};
    resetSessionUi();
    clearGameContent();
    lastSkillSyncJson.clear();
    touchState.resetAll();
    touchDx = 0.0f;
    touchDy = 0.0f;
#ifdef __EMSCRIPTEN__
    screen = ClientScreen::AUTH_FAILED;
    statusBanner = tr("Signed out.");
    EM_ASM({ window.__morganaOnLogout?.(); });
#else
    screen = ClientScreen::LOGIN;
    loginFocus = 2;
    statusBanner = tr("Logged out.");
#endif
}

void AppContext::connectOnline(const std::string& spec, bool useTls, const std::string& user, const std::string& pass) {
    ws.disconnect();
    offlineHost.reset();
    offlineSessionActive = false;
    offlineTickAccumSec = 0.0f;
    resumeToken.clear();
    sessionResumable = false;
    charSyncedOnce = false;
    worldState = state::WorldState{};
    resetSessionUi();
    touchState.resetAll();
    touchDx = 0.0f;
    touchDy = 0.0f;
    clearGameContent();
    lastNotifiedScreen = ClientScreen::CONNECTING;
    username = user.empty() ? tr("Admin") : user;
    std::string host;
    int port = 7002;
    if (parseHostPort(spec, host, port) && ws.connect(host, port, useTls)) {
        online = true;
        connectHost = host;
        connectPort = port;
        connectTls = useTls;
        screen = ClientScreen::CONNECTING;
        statusBanner = trf("Authenticating as {username}...", {{"username", username}});
        authenticatingBanner = statusBanner;
        ws.sendText(protocol::encodeClientJson(protocol::AuthenticatePacket{username, pass.empty() ? "password" : pass}));
    } else {
        online = true;
        screen = ClientScreen::AUTH_FAILED;
        statusBanner = trf("Failed to connect to {spec}: {lastError}", {{"spec", spec}, {"lastError", ws.lastError()}});
    }
}

void AppContext::startOffline() {
    ws.disconnect();
    offlineHost.reset();
    offlineSessionActive = false;
    offlineTickAccumSec = 0.0f;
    resumeToken.clear();
    sessionResumable = false;
    online = false;
    charSyncedOnce = false;
    worldState = state::WorldState{};
    resetSessionUi();
    touchState.resetAll();
    touchDx = 0.0f;
    touchDy = 0.0f;
    clearGameContent();
    library.useLocal(gameDir);
    reloadArt();
    auto host = std::make_unique<offline::OfflineWorldHost>();
    const auto res = host->loadGameDir(gameDir, username.empty() ? "Hero" : username);
    if (res.ok) {
        offlineHost = std::move(host);
        offlineSessionActive = true;
        online = true;
        offline::OfflineWorldHost* rawHost = offlineHost.get();
        ws.attachLoopback(
            [rawHost](std::string_view payload) { return rawHost && rawHost->sendClientJson(payload); },
            [rawHost](std::vector<std::string>& out) {
                if (!rawHost) return;
                auto drained = rawHost->drainServerJson();
                for (auto& msg : drained) out.push_back(std::move(msg));
            }
        );
        screen = ClientScreen::CONNECTING;
        statusBanner.clear();
        std::cout << "[offline] started in-process world (" << gameDir
                  << ", map=" << res.startMapId
                  << ", scripts=" << res.loadedScripts << ")\n";
        return;
    }
    std::cerr << "[offline] falling back to static map viewer: " << res.error << "\n";
    loadLocalContent(0);
    screen = ClientScreen::IN_WORLD;
    statusBanner.clear();
}

