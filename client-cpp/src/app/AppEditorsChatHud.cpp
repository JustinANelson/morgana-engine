#include "app/AppContext.hpp"



std::string AppContext::trimCopy(const std::string& v) {
    const std::size_t first = v.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = v.find_last_not_of(" \t\r\n");
    return v.substr(first, last - first + 1);
}

void AppContext::submitLogin() {
    loginServer = trimCopy(loginServer);
    loginUser = trimCopy(loginUser);
    if (loginServer.empty()) {
        statusBanner = tr("Enter a server address (host:port).");
        loginFocus = 0;
        return;
    }
    if (loginUser.empty()) loginUser = tr("Admin");
    savePersistedSettings();
    connectOnline(loginServer, loginTls, loginUser, loginPass);
}

void AppContext::saveEditedMapToServer() {
    if (!mapEditor.hasDraft() || !online || !ws.isConnected()) return;
    nlohmann::json pkt{
        {"pkt", "c_admin_save_map"},
        {"map", world::serializeMapDefinition(mapEditor.draft(), "pkt")}
    };
    ws.sendText(pkt.dump());
    mapEditor.markSaved();
    map = mapEditor.draft();
    clearMinimap();
    clientLog.info("Sent c_admin_save_map for map " + std::to_string(map.id));
}

void AppContext::saveEditedMapLocal() {
    if (!mapEditor.hasDraft()) return;
    const std::string outPath = formatMapPath(gameDir, mapEditor.draft().id);
    std::ofstream out(outPath, std::ios::binary);
    if (out) {
        out << world::serializeMapDefinition(mapEditor.draft(), "_type").dump(2);
        mapEditor.markSaved();
        map = mapEditor.draft();
        clearMinimap();
        clientLog.info("Saved local map to " + outPath);
    }
}

void AppContext::openOrCreateEventAtTile(int targetMapId, int tx, int ty) {
    if (targetMapId <= 0 || tx < 0 || ty < 0) return;
    int maxId = 0;
    for (const auto& [id, ev] : contentCatalog.events) {
        maxId = std::max(maxId, id);
        if (ev.value("mapId", 0) == targetMapId &&
            ev.value("tileX", -1) == tx &&
            ev.value("tileY", -1) == ty) {
            eventEditor.loadEvent(ev);
            editorUi.eventEditorUi().clearSelection();
            showEventEditor = true;
            return;
        }
    }
    eventEditor.createNewEvent(maxId + 1, targetMapId, tx, ty);
    editorUi.eventEditorUi().clearSelection();
    showEventEditor = true;
}

void AppContext::createNewCommonEvent() {
    int maxId = 0;
    for (const auto& [id, ce] : contentCatalog.commonEvents) {
        maxId = std::max(maxId, id);
    }
    eventEditor.createNewCommonEvent(maxId + 1);
    editorUi.eventEditorUi().clearSelection();
    showEventEditor = true;
}

void AppContext::saveEditedEventToServer() {
    if (!eventEditor.hasDraft() || !online || !ws.isConnected()) return;
    const auto pkt = eventEditor.buildSavePacket();
    ws.sendText(pkt.dump());
    const int id = eventEditor.draftId();
    if (id > 0) {
        if (eventEditor.isCommonEvent()) contentCatalog.commonEvents[id] = eventEditor.draft();
        else contentCatalog.events[id] = eventEditor.draft();
    }
    eventEditor.markSaved();
    clientLog.info(std::string("Sent ") + pkt.value("pkt", "") + " for id " + std::to_string(id));
}

void AppContext::saveEditedEventLocal() {
    if (!eventEditor.hasDraft()) return;
    const int id = eventEditor.draftId();
    const std::string outPath = eventEditor.isCommonEvent()
        ? formatCommonEventPath(gameDir, id)
        : formatEventPath(gameDir, id);
    std::ofstream out(outPath, std::ios::binary);
    if (out) {
        out << eventEditor.toDiskJson().dump(4);
        if (id > 0) {
            if (eventEditor.isCommonEvent()) contentCatalog.commonEvents[id] = eventEditor.draft();
            else contentCatalog.events[id] = eventEditor.draft();
        }
        eventEditor.markSaved();
        clientLog.info("Saved local event to " + outPath);
    }
}

void AppContext::testEditedEventOnServer() {
    if (!eventEditor.hasDraft() || !online || !ws.isConnected()) return;
    ws.sendText(eventEditor.buildTestPacket().dump());
    clientLog.info("Sent c_admin_test_event for id " + std::to_string(eventEditor.draftId()));
}

void AppContext::selectContentRecord(editor::ContentKind kind, int id) {
    const auto& meta = editor::contentKindMeta(kind);
    if (kind == editor::ContentKind::GAME_RULES) {
        if (rawGameDefinition.is_object() && !rawGameDefinition.empty()) {
            contentEditor.load(kind, rawGameDefinition);
        } else {
            contentEditor.createNew(kind, 0);
        }
        return;
    }
    if (kind == editor::ContentKind::MODULES) {
        std::vector<std::string> disabled;
        if (rawGameDefinition.contains("disabledModules") && rawGameDefinition["disabledModules"].is_array()) {
            for (const auto& v : rawGameDefinition["disabledModules"]) {
                if (v.is_string()) disabled.push_back(v.get<std::string>());
            }
        }
        contentEditor.loadModules(disabled);
        return;
    }
    auto mapIt = contentCatalog.rawByFolder.find(meta.folderKey);
    if (mapIt != contentCatalog.rawByFolder.end() && !mapIt->second.empty()) {
        if (id > 0) {
            auto recIt = mapIt->second.find(id);
            if (recIt != mapIt->second.end()) {
                contentEditor.load(kind, recIt->second);
                return;
            }
        } else {
            int minId = 0;
            for (const auto& [rid, _] : mapIt->second) {
                if (minId == 0 || rid < minId) minId = rid;
            }
            if (minId > 0) {
                contentEditor.load(kind, mapIt->second.at(minId));
                return;
            }
        }
    }
    contentEditor.clear();
}

void AppContext::createContentRecord(editor::ContentKind kind) {
    const auto& meta = editor::contentKindMeta(kind);
    if (meta.isSingleton) {
        selectContentRecord(kind, 0);
        return;
    }
    int maxId = 0;
    auto mapIt = contentCatalog.rawByFolder.find(meta.folderKey);
    if (mapIt != contentCatalog.rawByFolder.end()) {
        for (const auto& [id, _] : mapIt->second) maxId = std::max(maxId, id);
    }
    contentEditor.createNew(kind, maxId + 1);
}

void AppContext::duplicateContentRecord() {
    if (!contentEditor.hasDraft()) return;
    const auto kind = contentEditor.kind();
    const auto& meta = editor::contentKindMeta(kind);
    if (meta.isSingleton) return;
    int maxId = 0;
    auto mapIt = contentCatalog.rawByFolder.find(meta.folderKey);
    if (mapIt != contentCatalog.rawByFolder.end()) {
        for (const auto& [id, _] : mapIt->second) maxId = std::max(maxId, id);
    }
    nlohmann::json copy = contentEditor.draft();
    copy["id"] = maxId + 1;
    if (copy.contains("name") && copy["name"].is_string()) {
        copy["name"] = trf("{copy} (Copy)", {{"copy", copy["name"].get<std::string>()}});
    }
    contentEditor.load(kind, copy);
}

void AppContext::saveEditedContentToServer() {
    if (!contentEditor.hasDraft() || !online || !ws.isConnected()) return;
    const auto pkt = contentEditor.buildSavePacket();
    ws.sendText(pkt.dump());
    const auto kind = contentEditor.kind();
    const auto& meta = editor::contentKindMeta(kind);
    if (kind == editor::ContentKind::GAME_RULES) {
        rawGameDefinition = contentEditor.draft();
        objectSprites.load(rawGameDefinition);
    } else if (kind == editor::ContentKind::MODULES) {
        rawGameDefinition["disabledModules"] = contentEditor.draft().value("disabled", nlohmann::json::array());
    } else if (contentEditor.draftId() > 0) {
        contentCatalog.rawByFolder[meta.folderKey][contentEditor.draftId()] = contentEditor.draft();
        tileStandees.load(contentCatalog.rawByFolder["tilesets"]);
    }
    contentEditor.markSaved();
    clientLog.info(std::string("Sent ") + pkt.value("pkt", "") + " for id " + std::to_string(contentEditor.draftId()));
}

void AppContext::saveEditedContentLocal() {
    if (!contentEditor.hasDraft() || contentEditor.kind() == editor::ContentKind::MODULES) return;
    const std::string outPath = contentEditor.formatDiskPath(gameDir);
    if (outPath.empty()) return;
    std::ofstream out(outPath, std::ios::binary);
    if (out) {
        out << contentEditor.toDiskJson().dump(4);
        const auto kind = contentEditor.kind();
        const auto& meta = editor::contentKindMeta(kind);
        if (kind == editor::ContentKind::GAME_RULES) {
            rawGameDefinition = contentEditor.draft();
        objectSprites.load(rawGameDefinition);
        } else if (contentEditor.draftId() > 0) {
            contentCatalog.rawByFolder[meta.folderKey][contentEditor.draftId()] = contentEditor.draft();
            tileStandees.load(contentCatalog.rawByFolder["tilesets"]);
        }
        contentEditor.markSaved();
        clientLog.info("Saved local content to " + outPath);
    }
}

bool AppContext::toggleMute() {
    if (!audioEngine) return false;
    audioEngine->setMuted(!audioEngine->isMuted());
    savePersistedSettings();
    return audioEngine->isMuted();
}

void AppContext::sendChatMessage(const std::string& msg) {
    if (msg.empty() || !online || !ws.isConnected() || screen != ClientScreen::IN_WORLD) return;
    ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{kChatChannels[chatChannelIdx % 4], msg}));
}

AppContext::QuickSlotInfo AppContext::resolveQuickSlot(int slotIndex, std::uint64_t nowMs) const {
    QuickSlotInfo out;
    if (slotIndex >= 0 && slotIndex < static_cast<int>(worldState.hotbar.size())) {
        const auto& hs = worldState.hotbar[static_cast<std::size_t>(slotIndex)];
        if (hs.targetId > 0) {
            out.type = hs.type;
            out.targetId = hs.targetId;
            if (hs.type == "ITEM") {
                if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) out.iconId = iit->second.iconId;
                out.count = worldState.countItem(hs.targetId);
            } else if (hs.type == "SPELL") {
                if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) out.iconId = sit->second.iconId;
                if (auto cdIt = worldState.spellCooldownUntilMs.find(hs.targetId);
                    cdIt != worldState.spellCooldownUntilMs.end() && cdIt->second > nowMs) {
                    out.cdSec = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                }
            }
            return out;
        }
    }
    if (slotIndex != 0 && slotIndex != 1) return out;
    auto isHealConsumable = [](const world::ItemSummary& item) {
        std::string hay = item.name + " " + item.description;
        for (char& ch : hay) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        return hay.find("hp") != std::string::npos || hay.find("heal") != std::string::npos ||
               hay.find("patch") != std::string::npos || hay.find("restore") != std::string::npos ||
               hay.find("potion") != std::string::npos || hay.find("tonic") != std::string::npos ||
               hay.find("elixir") != std::string::npos;
    };
    int slot0Id = 0;
    if (slotIndex == 1) {
        slot0Id = resolveQuickSlot(0, nowMs).targetId;
    }
    int fallbackId = 0;
    int fallbackIcon = 0;
    for (const auto& slOpt : worldState.inventorySlots) {
        if (!slOpt.has_value() || slOpt->itemId <= 0 || slOpt->amount <= 0) continue;
        auto iit = itemCatalog.find(slOpt->itemId);
        if (iit == itemCatalog.end() || iit->second.type != "CONSUMABLE") continue;
        if (slotIndex == 1 && slOpt->itemId == slot0Id) continue;
        if (slotIndex == 0 && isHealConsumable(iit->second)) {
            out.type = "ITEM";
            out.targetId = slOpt->itemId;
            out.iconId = iit->second.iconId;
            out.count = worldState.countItem(slOpt->itemId);
            return out;
        }
        if (fallbackId == 0) {
            fallbackId = slOpt->itemId;
            fallbackIcon = iit->second.iconId;
        }
    }
    if (fallbackId > 0) {
        out.type = "ITEM";
        out.targetId = fallbackId;
        out.iconId = fallbackIcon;
        out.count = worldState.countItem(fallbackId);
    }
    return out;
}

void AppContext::activateHotbarSlot(int index, std::uint64_t nowMs) {
    if (screen != ClientScreen::IN_WORLD || !online || !ws.isConnected()) return;
    std::string hType;
    int hTarget = 0;
    if (index >= 0 && index < static_cast<int>(worldState.hotbar.size())) {
        hType = worldState.hotbar[static_cast<std::size_t>(index)].type;
        hTarget = worldState.hotbar[static_cast<std::size_t>(index)].targetId;
    }
    if (hTarget <= 0 && (index == 0 || index == 1)) {
        const auto q = resolveQuickSlot(index, nowMs);
        hType = q.type;
        hTarget = q.targetId;
    }
    if (hType == "ITEM" && hTarget > 0) {
        for (int i = 0; i < static_cast<int>(worldState.inventorySlots.size()); ++i) {
            const auto& slotOpt = worldState.inventorySlots[static_cast<std::size_t>(i)];
            if (slotOpt.has_value() && slotOpt->itemId == hTarget) {
                ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{i}));
                return;
            }
        }
    } else if (hType == "SPELL" && hTarget > 0) {
        const int tx = static_cast<int>(std::floor(localTileX + 0.5f));
        const int ty = static_cast<int>(std::floor(localTileY + 0.5f));
        ws.sendText(protocol::encodeClientJson(protocol::CastSpellPacket{hTarget, selectedTargetId, tx, ty}));
    }
}

ui::HudSourceState AppContext::customHudState() const {
    ui::HudSourceState s;
    s.level = worldState.localLevel;
    s.xp = worldState.localXp;
    s.xpToNext = worldState.localXpToNext;
    s.points = worldState.unspentStatPoints;
    if (const auto* lp = worldState.localPlayer()) s.name = lp->name;
    s.map = map.name;
    s.combat = fightingAllowed();
    if (worldState.localIsGhost) s.shownElsewhere = game.ui.ghostReturnButton;
    s.position = std::to_string(static_cast<int>(std::floor(localTileX + 0.5f))) + ", " +
        std::to_string(static_cast<int>(std::floor(localTileY + 0.5f)));
    for (const auto& [id, v] : worldState.vitals) s.vitals[id] = ui::HudSourceState::Vital{v.cur, v.max};
    s.attributes = worldState.attributes;
    s.variables = worldState.variables;
    s.switches = worldState.switches;
    s.stringVariables = worldState.stringVariables;
    s.knowsSpell = [this](int spellId) {
        return std::find(worldState.knownSpellIds.begin(), worldState.knownSpellIds.end(), spellId) != worldState.knownSpellIds.end();
    };
    s.itemCount = [this](int itemId) {
        int n = 0;
        for (const auto& slot : worldState.inventorySlots) {
            if (slot.has_value() && slot->itemId == itemId) n += slot->amount;
        }
        return n;
    };
    if (game.clock.present && serverTickEstimate.known) {
        s.hasClock = true;
        s.clock = game.clock.at(serverTickEstimate.at(SDL_GetTicks()));
    }
    return s;
}

float AppContext::sceneDaylight(std::uint64_t nowMs) const {
    if (online && game.clock.present && game.clock.def.dayNight && serverTickEstimate.known) {
        if (map.indoors) return 1.0f;
        return static_cast<float>(game.clock.at(serverTickEstimate.at(nowMs)).light) / 1000.0f;
    }
    return daylight;
}

void AppContext::runHudAction(const std::string& action, std::uint64_t nowMs) {
    if (screen != ClientScreen::IN_WORLD) return;
    const auto colon = action.find(':');
    const std::string kind = colon == std::string::npos ? action : action.substr(0, colon);
    const std::string arg = colon == std::string::npos ? "" : action.substr(colon + 1);
    auto toInt = [](const std::string& v) { try { return std::stoi(v); } catch (...) { return 0; } };
    if (kind == "command") {
        if (online && ws.isConnected() && !arg.empty()) {
            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", arg}));
        }
    } else if (kind == "input") {
        triggerActionToken(arg, nowMs);
    } else if (kind == "hotbar") {
        activateHotbarSlot(toInt(arg) - 1, nowMs);
    } else if (kind == "spell") {
        if (online && ws.isConnected() && toInt(arg) > 0) {
            const int tx = static_cast<int>(std::floor(localTileX + 0.5f));
            const int ty = static_cast<int>(std::floor(localTileY + 0.5f));
            ws.sendText(protocol::encodeClientJson(protocol::CastSpellPacket{toInt(arg), selectedTargetId, tx, ty}));
        }
    } else if (kind == "item") {
        const int itemId = toInt(arg);
        for (int i = 0; i < static_cast<int>(worldState.inventorySlots.size()); ++i) {
            const auto& slot = worldState.inventorySlots[static_cast<std::size_t>(i)];
            if (slot.has_value() && slot->itemId == itemId && online && ws.isConnected()) {
                ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{i}));
                break;
            }
        }
    } else if (kind == "do") {
        if (arg == "interact" || arg == "pickup") triggerInteract();
        else if (arg == "target") cycleHostileTarget();
        else if (arg == "attack") triggerActionToken("LMB", nowMs);
        else std::cerr << "[hud] action not supported yet: " << action << "\n";
    } else if (kind == "open") {
        if (arg == "inventory") toggleInventory();
        else if (arg == "character") toggleCharacter();
        else if (arg == "quests") toggleQuests();
        else if (arg == "menu") toggleGameMenu();
        else if (arg == "settings" || arg == "controls") toggleSettings();
        else if (arg == "world_map" || arg == "minimap") toggleWorldMap();
        else if (arg == "crafting") toggleCrafting();
        else if (arg == "market") toggleMarket();
        else if (arg == "party" || arg == "guild" || arg == "friends") toggleSocial();
        else if (arg == "spells" || arg == "mastery") toggleSkills();
        else if (arg == "chat") {
            if (!chatAllowedHere()) return;
            // On touch the log opens first; its Say button brings up the keyboard.
            if (touchControlsVisible) { chatExpanded = !chatExpanded; chatScrollOffset = 0; }
            else { chatOpen = true; chatDraft.clear(); }
        }
        else std::cerr << "[hud] action not supported yet: " << action << "\n";
    }
}

// The Menu a game opens from its own button (`open:menu`): the page's drawer in a browser, the touch drawer in the native
// client, and the Settings window (which has the rest) where there is no drawer.
void AppContext::toggleGameMenu() {
#ifdef __EMSCRIPTEN__
    EM_ASM({ window.__morganaToggleMenu?.(); });
#else
    if (touchControlsVisible) touchState.menuOpen = !touchState.menuOpen;
    else toggleSettings();
#endif
}

bool AppContext::hudShowsAction(const std::string& action) const {
    for (const auto& pl : customHudLayout) {
        for (const auto& w : pl.widgets) {
            if (w.kind == ui::HudWidgetKind::BUTTON && game.hud.buttons[static_cast<std::size_t>(w.index)].action == action) return true;
        }
    }
    return false;
}

bool AppContext::handleChatTap(float mx, float my) {
    if (!chatAllowedHere()) return false;
    if (lastChatBoxRect.w <= 0.0f || lastChatBoxRect.h <= 0.0f) return false;
    auto inR = [&](const SDL_FRect& r) {
        return r.w > 0.0f && r.h > 0.0f && mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h;
    };
    if (!inR(lastChatBoxRect)) return false;
    if (!chatExpanded) {
        if (!inR(chatExpandBtnRect)) return false;
        chatExpanded = true;
        chatScrollOffset = 0;
        return true;
    }
    if (inR(chatCloseBtnRect)) {
        chatExpanded = false;
        chatOpen = false;
        chatScrollOffset = 0;
        return true;
    }
    if (inR(chatUpBtnRect)) {
        const int maxLines = touchControlsVisible ? 8 : 12;
        const int maxOff = std::max(0, static_cast<int>(worldState.chatLog.size()) - maxLines);
        chatScrollOffset = std::min(maxOff, chatScrollOffset + 3);
        return true;
    }
    if (inR(chatDownBtnRect)) {
        chatScrollOffset = std::max(0, chatScrollOffset - 3);
        return true;
    }
#ifdef __EMSCRIPTEN__
    if (touchControlsVisible) {
        EM_ASM({ window.__morganaOpenMobileChat?.(); });
        return true;
    }
#endif
    chatOpen = true;
    return true;
}

bool AppContext::tapCustomHud(float x, float y) {
    if (screen != ClientScreen::IN_WORLD || prevModalOpen || (worldState.activeShopId > 0) ||
        worldState.activeTextInput.has_value() || worldState.activePluginWindow.has_value() ||
        worldState.activeDialogue.has_value()) {
        return false;
    }
    for (const auto& pl : customHudLayout) {
        for (const auto& w : pl.widgets) {
            if (w.kind != ui::HudWidgetKind::BUTTON) continue;
            if (x < w.x || x > w.x + w.w || y < w.y || y > w.y + w.h) continue;
            if (w.enabled) runHudAction(game.hud.buttons[static_cast<std::size_t>(w.index)].action, SDL_GetTicks());
            return true;
        }
    }
    if (handleChatTap(x, y)) return true;
    return false;
}

bool AppContext::runHudKey(SDL_Keycode key, std::uint64_t nowMs) {
    if (game.hud.buttons.empty()) return false;
    const std::string pressed = SDL_GetKeyName(key);
    if (pressed.empty()) return false;
    const auto state = customHudState();
    for (const auto& b : game.hud.buttons) {
        if (b.key.empty() || ui::sdlKeyName(b.key) != pressed) continue;
        if (!ui::conditionHolds(b.showWhen, state)) continue;
        if (ui::conditionHolds(b.enableWhen, state)) runHudAction(b.action, nowMs);
        return true;
    }
    return false;
}

void AppContext::chooseDialogue(int choiceIndex) {
    if (!worldState.activeDialogue.has_value()) return;
    const int eventId = worldState.activeDialogue->eventId;
    worldState.activeDialogue.reset();
    if (online && ws.isConnected()) {
        ws.sendText(protocol::encodeClientJson(protocol::SelectDialogueChoicePacket{eventId, choiceIndex}));
        watchdog.expectResponse(SDL_GetTicks(), tr("dialogue choice"));
    }
}

