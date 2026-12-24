#include "app/TickFrame.hpp"

bool AppContext::tickHandleWorldTapRest(TickFrame& tf, float mx, float my, bool fromMouse) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& invRect = tf.invRect; (void)invRect;
    auto& invCloseRect = tf.invCloseRect; (void)invCloseRect;
    auto& invSortRect = tf.invSortRect; (void)invSortRect;
    auto& totalInvPages = tf.totalInvPages; (void)totalInvPages;
    auto& invPrevPageRect = tf.invPrevPageRect; (void)invPrevPageRect;
    auto& invNextPageRect = tf.invNextPageRect; (void)invNextPageRect;
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& bankOpen = tf.bankOpen; (void)bankOpen;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
    auto& invActionSplit = tf.invActionSplit; (void)invActionSplit;
    auto& invUseRect = tf.invUseRect; (void)invUseRect;
    auto& invSellRect = tf.invSellRect; (void)invSellRect;
    auto& invComposeRect = tf.invComposeRect; (void)invComposeRect;
    auto& invDropRect = tf.invDropRect; (void)invDropRect;
    auto& charRect = tf.charRect; (void)charRect;
    auto& charCloseRect = tf.charCloseRect; (void)charCloseRect;
    auto& charUnequipRect = tf.charUnequipRect; (void)charUnequipRect;
    auto& hotbarFirst = tf.hotbarFirst; (void)hotbarFirst;
    auto& craftOpen = tf.craftOpen; (void)craftOpen;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& showHotbar = tf.showHotbar; (void)showHotbar;
    auto& showActionBar = tf.showActionBar; (void)showActionBar;
    auto& setRect = tf.setRect; (void)setRect;
    auto& setCloseRect = tf.setCloseRect; (void)setCloseRect;
    auto& controlsRect = tf.controlsRect; (void)controlsRect;
    auto& controlsCloseRect = tf.controlsCloseRect; (void)controlsCloseRect;
    auto& appRect = tf.appRect; (void)appRect;
    auto& appCloseRect = tf.appCloseRect; (void)appCloseRect;
    auto& bankRect = tf.bankRect; (void)bankRect;
    auto& bankCloseRect = tf.bankCloseRect; (void)bankCloseRect;
    auto& bankBagRect = tf.bankBagRect; (void)bankBagRect;
    auto& bankWithdrawRect = tf.bankWithdrawRect; (void)bankWithdrawRect;
    auto& craftRect = tf.craftRect; (void)craftRect;
    auto& craftCloseRect = tf.craftCloseRect; (void)craftCloseRect;
    auto& craftPrevRect = tf.craftPrevRect; (void)craftPrevRect;
    auto& craftNextRect = tf.craftNextRect; (void)craftNextRect;
    auto& questCloseRect = tf.questCloseRect; (void)questCloseRect;
    auto dockSlotRect = [&](int i) -> SDL_FRect { return tf_dockSlotRect(tf, i); };
    auto hotbarSlotRect = [&](int idx) -> SDL_FRect { return tf_hotbarSlotRect(tf, idx); };
    auto filteredRecipes = [&]() -> std::vector<const world::RecipeSummary*> { return tf_filteredRecipes(tf); };
    (void)fromMouse;
            if (settingsOpen) {
                if (pointInRect(mx, my, setCloseRect)) {
                    settingsOpen = false;
                    return true;
                }
                const SDL_FRect bgmMinus{setRect.x + 170.0f, setRect.y + 52.0f, 28.0f, 24.0f};
                const SDL_FRect bgmPlus{setRect.x + 280.0f, setRect.y + 52.0f, 28.0f, 24.0f};
                const SDL_FRect sfxMinus{setRect.x + 170.0f, setRect.y + 88.0f, 28.0f, 24.0f};
                const SDL_FRect sfxPlus{setRect.x + 280.0f, setRect.y + 88.0f, 28.0f, 24.0f};
                const SDL_FRect muteBtnR{setRect.x + 16.0f, setRect.y + 124.0f, 146.0f, 28.0f};
                const SDL_FRect mmBtnR{setRect.x + 176.0f, setRect.y + 124.0f, 146.0f, 28.0f};
                const SDL_FRect nightBtnR{setRect.x + 16.0f, setRect.y + 158.0f, 146.0f, 28.0f};
                const SDL_FRect zoomBtnR{setRect.x + 176.0f, setRect.y + 158.0f, 146.0f, 28.0f};
                const SDL_FRect chatFadeBtnR{setRect.x + 16.0f, setRect.y + 192.0f, 146.0f, 28.0f};
                const SDL_FRect autoLootBtnR{setRect.x + 176.0f, setRect.y + 192.0f, 146.0f, 28.0f};
                const SDL_FRect shakeBtnR{setRect.x + 16.0f, setRect.y + 226.0f, 146.0f, 28.0f};
                const SDL_FRect rumbleBtnR{setRect.x + 176.0f, setRect.y + 226.0f, 146.0f, 28.0f};
                const SDL_FRect safeBtnR{setRect.x + 16.0f, setRect.y + 260.0f, 146.0f, 28.0f};
                const SDL_FRect appBtnR{setRect.x + 176.0f, setRect.y + 260.0f, 146.0f, 28.0f};
                const SDL_FRect autoPotBtnR{setRect.x + 16.0f, setRect.y + 298.0f, 146.0f, 28.0f};
                const SDL_FRect cbBtnR{setRect.x + 176.0f, setRect.y + 298.0f, 146.0f, 28.0f};
                const SDL_FRect camBtnR{setRect.x + 16.0f, setRect.y + 336.0f, 146.0f, 28.0f};
                const SDL_FRect crtBtnR{setRect.x + 176.0f, setRect.y + 336.0f, 146.0f, 28.0f};
                const SDL_FRect redMotionBtnR{setRect.x + 16.0f, setRect.y + 374.0f, 146.0f, 28.0f};
                const SDL_FRect hcBtnR{setRect.x + 176.0f, setRect.y + 374.0f, 146.0f, 28.0f};
                const SDL_FRect captionsBtnR{setRect.x + 16.0f, setRect.y + 412.0f, 146.0f, 28.0f};
                const SDL_FRect controlsBtnR{setRect.x + 176.0f, setRect.y + 412.0f, 146.0f, 28.0f};
                const SDL_FRect languageBtnR{setRect.x + 16.0f, setRect.y + 450.0f, 306.0f, 28.0f};
                const SDL_FRect logoutBtnR{setRect.x + 16.0f, setRect.y + 488.0f, 306.0f, 30.0f};
                if (pointInRect(mx, my, languageBtnR)) { cycleLanguage(); return true; }
                if (pointInRect(mx, my, camBtnR)) {
                    cycleCameraTilt();
                    return true;
                }
                if (pointInRect(mx, my, crtBtnR)) { crtOverlay = !crtOverlay; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, redMotionBtnR)) {
                    reducedMotion = !reducedMotion;
                    if (reducedMotion) {
                        shakeIntensity = 0.0f;
                        hitStopRemainingSec = 0.0f;
                        screenFlashAlpha = 0.0f;
                        glitchBurstStartMs = 0;
                    }
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, hcBtnR)) {
                    highContrast = !highContrast;
                    render::ui::setHighContrast(highContrast);
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, captionsBtnR)) {
                    soundCaptions = !soundCaptions;
                    if (!soundCaptions) activeCaptions.clear();
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, controlsBtnR)) {
                    controlsOpen = true;
                    settingsOpen = false;
                    listeningAction.reset();
                    focusedControlRow = 0;
                    return true;
                }
                if (audioEngine && pointInRect(mx, my, bgmMinus)) { audioEngine->setBgmVolume(audioEngine->bgmVolume() - 0.1f); savePersistedSettings(); return true; }
                if (audioEngine && pointInRect(mx, my, bgmPlus)) { audioEngine->setBgmVolume(audioEngine->bgmVolume() + 0.1f); savePersistedSettings(); return true; }
                if (audioEngine && pointInRect(mx, my, sfxMinus)) { audioEngine->setSfxVolume(audioEngine->sfxVolume() - 0.1f); savePersistedSettings(); return true; }
                if (audioEngine && pointInRect(mx, my, sfxPlus)) { audioEngine->setSfxVolume(audioEngine->sfxVolume() + 0.1f); savePersistedSettings(); return true; }
                if (pointInRect(mx, my, muteBtnR)) { toggleMute(); return true; }
                if (pointInRect(mx, my, mmBtnR)) { minimapVisible = !minimapVisible; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, nightBtnR)) { nightMode = !nightMode; daylight = nightMode ? 0.35f : 1.0f; return true; }
                if (pointInRect(mx, my, zoomBtnR)) { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); return true; }
                if (pointInRect(mx, my, chatFadeBtnR)) { ephemeralChat = !ephemeralChat; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, autoLootBtnR)) { autoLootEnabled = !autoLootEnabled; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, shakeBtnR)) { screenShakeEnabled = !screenShakeEnabled; if (!screenShakeEnabled) shakeIntensity = 0.0f; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, rumbleBtnR)) { rumbleEnabled = !rumbleEnabled; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, safeBtnR)) { tvSafeArea = !tvSafeArea; savePersistedSettings(); return true; }
                if (pointInRect(mx, my, autoPotBtnR)) {
                    autoPotionThresholdPercent = (autoPotionThresholdPercent == 0) ? 35 : (autoPotionThresholdPercent == 35 ? 50 : 0);
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, cbBtnR)) { colorblindPalette = !colorblindPalette; savePersistedSettings(); return true; }
                if (appearanceCatalog.has_value() && pointInRect(mx, my, appBtnR)) { toggleAppearance(); return true; }
                if (pointInRect(mx, my, logoutBtnR)) { logout(); return true; }
            }
            if (controlsOpen) {
                if (pointInRect(mx, my, controlsCloseRect) || !pointInRect(mx, my, controlsRect)) {
                    listeningAction.reset();
                    controlsOpen = false;
                    return true;
                }
                const SDL_FRect glyphBtnR{controlsRect.x + 16.0f, controlsRect.y + 72.0f, 166.0f, 28.0f};
                const SDL_FRect dzMinusR{controlsRect.x + 286.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                const SDL_FRect dzPlusR{controlsRect.x + 368.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                const SDL_FRect resetBtnR{controlsRect.x + 410.0f, controlsRect.y + 72.0f, 134.0f, 28.0f};
                if (pointInRect(mx, my, glyphBtnR)) {
                    gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, dzMinusR)) {
                    gamepadMapping.stickDeadzone -= 0.05f;
                    gamepadMapping.clampThresholds();
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, dzPlusR)) {
                    gamepadMapping.stickDeadzone += 0.05f;
                    gamepadMapping.clampThresholds();
                    savePersistedSettings();
                    return true;
                }
                if (pointInRect(mx, my, resetBtnR)) {
                    gamepadMapping.resetDefaults();
                    listeningAction.reset();
                    savePersistedSettings();
                    return true;
                }
                const float colW = (controlsRect.w - 44.0f) * 0.5f;
                for (std::size_t i = 0; i < core::GamepadMapping::kActionCount; ++i) {
                    const int col = static_cast<int>(i / 6);
                    const int row = static_cast<int>(i % 6);
                    const float rx = controlsRect.x + 16.0f + static_cast<float>(col) * (colW + 12.0f);
                    const float ry = controlsRect.y + 114.0f + static_cast<float>(row) * 44.0f;
                    const SDL_FRect bindBtnR{rx + colW - 110.0f, ry + 4.0f, 108.0f, 30.0f};
                    if (pointInRect(mx, my, bindBtnR)) {
                        const auto act = static_cast<core::GamepadAction>(i);
                        if (listeningAction.has_value() && *listeningAction == act) {
                            listeningAction.reset();
                        } else {
                            listeningAction = act;
                            focusedControlRow = static_cast<int>(i);
                        }
                        return true;
                    }
                }
                return true;
            }
            if (quickChatOpen) {
                const float qcW = 240.0f;
                const float qcH = 224.0f;
                const SDL_FRect qcRect{(static_cast<float>(sw) - qcW) * 0.5f, (static_cast<float>(sh) - qcH) * 0.5f, qcW, qcH};
                if (!pointInRect(mx, my, qcRect)) {
                    quickChatOpen = false;
                    return true;
                }
                for (int qi = 0; qi < 6; ++qi) {
                    const SDL_FRect rowR{qcRect.x + 12.0f, qcRect.y + 38.0f + static_cast<float>(qi) * 28.0f, qcW - 24.0f, 24.0f};
                    if (pointInRect(mx, my, rowR)) {
                        sendQuickChatRow(qi);
                        return true;
                    }
                }
                return true;
            }
            if (appearanceOpen && appearanceCatalog.has_value()) {
                if (pointInRect(mx, my, appCloseRect)) {
                    appearanceOpen = false;
                    return true;
                }
                auto cycleOption = [&](std::string& idField, const auto& vec, int delta) {
                    if (vec.empty()) return;
                    int cur = 0;
                    for (int i = 0; i < static_cast<int>(vec.size()); ++i) {
                        if (vec[static_cast<std::size_t>(i)].id == idField) { cur = i; break; }
                    }
                    const int next = (cur + delta + static_cast<int>(vec.size())) % static_cast<int>(vec.size());
                    idField = vec[static_cast<std::size_t>(next)].id;
                    applyAppearanceChange();
                };
                for (int row = 0; row < 8; ++row) {
                    const float ry = appRect.y + 46.0f + static_cast<float>(row) * 32.0f;
                    const SDL_FRect prevB{appRect.x + 132.0f, ry, 28.0f, 24.0f};
                    const SDL_FRect nextB{appRect.x + 168.0f, ry, 28.0f, 24.0f};
                    int delta = 0;
                    if (pointInRect(mx, my, prevB)) delta = -1;
                    else if (pointInRect(mx, my, nextB)) delta = 1;
                    if (delta != 0) {
                        if (row == 0) cycleOption(choice.skinColorId, appearanceCatalog->skinTones, delta);
                        else if (row == 1) cycleOption(choice.hairStyleId, appearanceCatalog->hairStyles, delta);
                        else if (row == 2) cycleOption(choice.hairColorId, appearanceCatalog->hairColors, delta);
                        else if (row == 3) cycleOption(choice.shirtStyleId, appearanceCatalog->shirtStyles, delta);
                        else if (row == 4) cycleOption(choice.shirtColorId, appearanceCatalog->shirtColors, delta);
                        else if (row == 5) cycleOption(choice.pantsStyleId, appearanceCatalog->pantsStyles, delta);
                        else if (row == 6) cycleOption(choice.pantsColorId, appearanceCatalog->pantsColors, delta);
                        else if (row == 7) cycleOption(choice.eyeColorId, appearanceCatalog->eyeColors, delta);
                        return true;
                    }
                }
                const SDL_FRect randB{appRect.x + 16.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                const SDL_FRect saveB{appRect.x + appRect.w - 146.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                if (pointInRect(mx, my, randB)) { randomizeAppearance(); applyAppearanceChange(); return true; }
                if (pointInRect(mx, my, saveB)) { appearanceOpen = false; return true; }
            }
            if (bankOpen) {
                if (pointInRect(mx, my, bankCloseRect)) {
                    worldState.bankOpen = false;
                    selectedBankSlot = -1;
                    return true;
                }
                if (pointInRect(mx, my, bankBagRect)) {
                    toggleInventory();
                    return true;
                }
                const float gridX = bankRect.x + 16.0f;
                const float gridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        selectedBankSlot = i;
                        return true;
                    }
                }
                if (selectedBankSlot >= 0 && selectedBankSlot < static_cast<int>(worldState.bankSlots.size()) &&
                    worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)].has_value() &&
                    pointInRect(mx, my, bankWithdrawRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::BankWithdrawPacket{selectedBankSlot, 1}));
                    return true;
                }
            }
            if (craftOpen) {
                if (pointInRect(mx, my, craftCloseRect)) {
                    worldState.activeCraftingStation.clear();
                    craftScrollOffset = 0;
                    return true;
                }
                const auto recipes = filteredRecipes();
                const int total = static_cast<int>(recipes.size());
                const int pageSize = 5;
                if (pointInRect(mx, my, craftPrevRect) && craftScrollOffset > 0) {
                    craftScrollOffset = std::max(0, craftScrollOffset - pageSize);
                    return true;
                }
                if (pointInRect(mx, my, craftNextRect) && craftScrollOffset + pageSize < total) {
                    craftScrollOffset += pageSize;
                    return true;
                }
                for (int row = 0; row < pageSize; ++row) {
                    const int idx = craftScrollOffset + row;
                    if (idx >= total) break;
                    const SDL_FRect craftBtn{craftRect.x + craftRect.w - 76.0f, craftRect.y + 46.0f + static_cast<float>(row) * 48.0f + 8.0f, 62.0f, 28.0f};
                    if (pointInRect(mx, my, craftBtn) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::CraftRecipePacket{recipes[static_cast<std::size_t>(idx)]->id}));
                        return true;
                    }
                }
            }
            if (questsOpen && pointInRect(mx, my, questCloseRect)) {
                questsOpen = false;
                return true;
            }
            if (characterOpen) {
                if (pointInRect(mx, my, charCloseRect)) {
                    toggleCharacter();
                    return true;
                }
                if (worldState.unspentStatPoints > 0 && online && ws.isConnected()) {
                    const int attrCount = std::min(6, static_cast<int>(game.attributes.size()));
                    for (int i = 0; i < attrCount; ++i) {
                        if (!game.attributes[static_cast<std::size_t>(i)].allocatable) continue;
                        const SDL_FRect plusBtn{charRect.x + 122.0f, charRect.y + 42.0f + static_cast<float>(i) * 24.0f, 28.0f, 20.0f};
                        if (pointInRect(mx, my, plusBtn)) {
                            ws.sendText(protocol::encodeClientJson(protocol::AllocateStatPointPacket{game.attributes[static_cast<std::size_t>(i)].id}));
                            return true;
                        }
                    }
                }
                const float eqX = charRect.x + 162.0f;
                const float eqY = charRect.y + 42.0f;
                const auto eqSlots = activeEquipSlots();
                const int eqCount = std::min(12, static_cast<int>(eqSlots.size()));
                for (int i = 0; i < eqCount; ++i) {
                    const int col = i % 3;
                    const int row = i / 3;
                    const SDL_FRect slotRect{eqX + static_cast<float>(col) * 48.0f, eqY + static_cast<float>(row) * 48.0f, 44.0f, 44.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        selectedEquipSlot = eqSlots[static_cast<std::size_t>(i)].id;
                        return true;
                    }
                }
                if (!selectedEquipSlot.empty() && worldState.equipped.contains(selectedEquipSlot) &&
                    pointInRect(mx, my, charUnequipRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::UnequipSlotPacket{selectedEquipSlot}));
                    return true;
                }
                if (worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining) {
                    const SDL_FRect afkBtn{charRect.x + 14.0f, charRect.y + charRect.h - 72.0f, 128.0f, 26.0f};
                    if (pointInRect(mx, my, afkBtn) && online && ws.isConnected()) {
                        worldState.localAfkTraining = !worldState.localAfkTraining;
                        ws.sendText(protocol::encodeClientJson(protocol::ToggleAfkTrainingPacket{worldState.localAfkTraining}));
                        return true;
                    }
                }
            }
            if (inventoryOpen) {
                if (pointInRect(mx, my, invCloseRect)) {
                    toggleInventory();
                    return true;
                }
                if (totalInvPages > 1 && pointInRect(mx, my, invPrevPageRect)) {
                    invPage = (invPage > 0) ? (invPage - 1) : (totalInvPages - 1);
                    return true;
                }
                if (totalInvPages > 1 && pointInRect(mx, my, invNextPageRect)) {
                    invPage = (invPage + 1) % totalInvPages;
                    return true;
                }
                if (pointInRect(mx, my, invSortRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::SortInventoryPacket{}));
                    return true;
                }
                const float gridX = invRect.x + 16.0f;
                const float gridY = invRect.y + 40.0f;
                auto equipScoreDelta = [&](const world::ItemSummary& def, const protocol::InventorySlot& slot, bool& outComparable) -> int {
                    outComparable = false;
                    std::string cmpSlot = def.equipSlot;
                    if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                    if (cmpSlot.empty()) return 0;
                    outComparable = true;
                    int score = def.attackDamage + def.armorDefense;
                    for (const auto& fa : def.fixedAffixes) {
                        if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") score += fa.value;
                    }
                    for (const auto& ra : slot.affixes) {
                        if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") score += ra.value;
                    }
                    auto eqIt = worldState.equipped.find(cmpSlot);
                    if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") eqIt = worldState.equipped.find("WEAPON");
                    if (eqIt == worldState.equipped.end() || eqIt->second.itemId <= 0) return std::max(1, score);
                    if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                        int eqScore = eqDefIt->second.attackDamage + eqDefIt->second.armorDefense;
                        for (const auto& fa : eqDefIt->second.fixedAffixes) {
                            if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") eqScore += fa.value;
                        }
                        for (const auto& ra : eqIt->second.affixes) {
                            if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") eqScore += ra.value;
                        }
                        return score - eqScore;
                    }
                    return 0;
                };
                for (int i = 0; i < 20; ++i) {
                    const int slotIdx = invPage * 20 + i;
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    if (pointInRect(mx, my, slotRect)) {
                        if (composeTargetSlot >= 0) {
                            if (slotIdx != composeTargetSlot &&
                                slotIdx < static_cast<int>(worldState.inventorySlots.size()) &&
                                worldState.inventorySlots[static_cast<std::size_t>(slotIdx)].has_value() &&
                                online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::MergeGearPacket{composeTargetSlot, slotIdx}));
                            }
                            composeTargetSlot = -1;
                        }
                        selectedInvSlot = slotIdx;
                        return true;
                    }
                }
                if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                    worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                    if (pointInRect(mx, my, invUseRect) && online && ws.isConnected()) {
                        composeTargetSlot = -1;
                        ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{selectedInvSlot}));
                        return true;
                    } else if (!invActionSplit && pointInRect(mx, my, invComposeRect)) {
                        composeTargetSlot = (composeTargetSlot == selectedInvSlot) ? -1 : selectedInvSlot;
                        return true;
                    } else if (shopOpen && pointInRect(mx, my, invSellRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, selectedInvSlot, 1}));
                        return true;
                    } else if (bankOpen && pointInRect(mx, my, invSellRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::BankDepositPacket{selectedInvSlot, 1}));
                        return true;
                    } else if (guildBankOpen && pointInRect(mx, my, invSellRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::GuildBankDepositPacket{selectedInvSlot, 1, -1}));
                        return true;
                    } else if (pointInRect(mx, my, invDropRect) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::DropInventorySlotPacket{selectedInvSlot, 1}));
                        return true;
                    }
                }
                if (pointInRect(mx, my, invRect)) {
                    return true;
                }
            }
            if (showHotbar) {
                for (int i = hotbarFirst; i < 10; ++i) {
                    if (pointInRect(mx, my, hotbarSlotRect(i))) {
                        activateHotbarSlot(i, nowMs);
                        return true;
                    }
                }
            }
            if (showActionBar) {
                for (int i = 0; i < 9; ++i) {
                    if (!pointInRect(mx, my, dockSlotRect(i))) continue;
                    if (i == 0) triggerAttack(nowMs);
                    else if (i <= 5) triggerActionSkillIndex(i == 5 ? 5 : i, nowMs);
                    else if (i == 6) activateHotbarSlot(0, nowMs);
                    else if (i == 7) triggerInteract();
                    else cycleHostileTarget();
                    return true;
                }
            }
            if (!touchControlsVisible && game.ui.sceneMode != "ui_only" && !game.hud.hides("menu_dock")) {
                const float safePadX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
                const float safePadY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
                constexpr float btnW = 54.0f;
                constexpr float btnH = 26.0f;
                constexpr float btnGap = 5.0f;
                int visIndices[7];
                int visCount = 0;
                for (int bi = 0; bi < 7; ++bi) {
                    if (menuEntryShown(kDockEntries[bi])) visIndices[visCount++] = bi;
                }
                if (visCount > 0) {
                    const float barStartX = static_cast<float>(sw) - 12.0f - safePadX - (static_cast<float>(visCount) * btnW + static_cast<float>(visCount - 1) * btnGap);
                    const float barY = 10.0f + safePadY;
                    for (int slot = 0; slot < visCount; ++slot) {
                        const int bi = visIndices[slot];
                        const SDL_FRect bRect{barStartX + static_cast<float>(slot) * (btnW + btnGap), barY, btnW, btnH};
                        if (pointInRect(mx, my, bRect)) {
                            switch (bi) {
                                case 0: toggleInventory(); break;
                                case 1: toggleCharacter(); break;
                                case 2: toggleQuests(); break;
                                case 3: toggleSkills(); break;
                                case 4: toggleWorldMap(); break;
                                case 5: toggleSocial(); break;
                                case 6: toggleSettings(); break;
                                default: break;
                            }
                            return true;
                        }
                    }
                }
            }
            if (!modalOpen && ghostReturnBtnRect.w > 0.0f && pointInRect(mx, my, ghostReturnBtnRect)) {
                if (const auto* escBtn = findEscapeHudButton()) {
                    runHudAction(escBtn->action, SDL_GetTicks());
                } else {
                    toggleInventory();
                }
                return true;
            }
            if (!modalOpen && ((questCardRect.w > 0.0f && pointInRect(mx, my, questCardRect)) || pointInRect(mx, my, questCardInfoBtnRect))) {
                toggleQuests();
                return true;
            }
            if (!modalOpen && targetFrameRect.w > 0.0f && pointInRect(mx, my, targetFrameRect)) {
                cycleHostileTarget();
                return true;
            }
            if (!modalOpen) {
                for (const auto& hit : partyCardHits) {
                    if (pointInRect(mx, my, hit.rect)) {
                        if (!hit.entityId.empty() && selectedTargetId != hit.entityId) {
                            selectedTargetId = hit.entityId;
                        } else {
                            toggleSocial();
                        }
                        return true;
                    }
                }
            }
            if (minimapShown() && !inventoryOpen && !modalOpen && map.width > 0 && map.height > 0) {
                const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                if (pointInRect(mx, my, mmBox)) {
                    toggleWorldMap();
                    return true;
                }
            }
            if (phoneStripHitRect.w > 0.0f && pointInRect(mx, my, phoneStripHitRect)) {
                toggleCharacter();
                return true;
            }
            if (online && screen == ClientScreen::IN_WORLD) {
                // Through screenToWorldPx so a tap picks the right tile under the tilted camera too.
                const float ts = static_cast<float>(std::max(1, map.tileSize));
                float tapWx = 0.0f, tapWy = 0.0f;
                if (!screenToWorldPx(mx, my, sw, sh, tapWx, tapWy)) return true;
                const float tapTileX = tapWx / ts - 0.5f;
                const float tapTileY = tapWy / ts - 0.5f;
                std::string bestId;
                float bestDist = 1.15f;
                bool bestFriendly = false;
                float bestFriendlyDist = 999.0f;
                for (const auto& [nid, ne] : worldState.npcs) {
                    if (!ne.alive) continue;
                    float d = std::hypot(ne.visX - tapTileX, ne.visY - tapTileY);
                    if (mapRenderer) {
                        float nsx = 0.0f, nsy = 0.0f, nsk = 1.0f;
                        if (mapRenderer->worldToScreen((ne.visX + 0.5f) * ts, (ne.visY + 0.5f) * ts, nsx, nsy, nsk)) {
                            const float halfW = 24.0f * nsk;
                            const float topH = 60.0f * nsk;
                            const float botH = 10.0f * nsk;
                            if (mx >= nsx - halfW && mx <= nsx + halfW && my >= nsy - topH && my <= nsy + botH) {
                                const float screenNorm = std::hypot((mx - nsx) / std::max(1.0f, halfW), (my - (nsy - topH * 0.45f)) / std::max(1.0f, topH));
                                d = std::min(d, screenNorm * 0.5f);
                            }
                        }
                    }
                    if (d < bestDist) {
                        bestDist = d;
                        bestId = nid;
                        bestFriendly = !isHostileKind(ne);
                        bestFriendlyDist = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
                    }
                }
                for (const auto& [pid, pe] : worldState.players) {
                    if (pid == worldState.localCharacterId) continue;
                    const float d = std::hypot(pe.visX - tapTileX, pe.visY - tapTileY);
                    if (d < bestDist) {
                        bestDist = d;
                        bestId = pid;
                        bestFriendly = false;
                    }
                }
                selectedTargetId = bestId;
                if (!modalOpen && !editorMode) {
                    // Where you can fight, a tap on a monster only targets it: an archer keeps their distance.
                    const auto tapped = worldState.npcs.find(bestId);
                    const bool aimed = fightingAllowed() && tapped != worldState.npcs.end() && isHostileNpc(tapped->second);
                    if (!aimed && world::areaAllows(game.ui.tapToWalkOn, onCombatMap())) {
                        bool hitObj = false;
                        float targetX = tapTileX;
                        float targetY = tapTileY;
                        if (bestFriendly) {
                            auto nit = worldState.npcs.find(bestId);
                            if (nit != worldState.npcs.end()) {
                                targetX = nit->second.visX;
                                targetY = nit->second.visY;
                                hitObj = true;
                            }
                        } else {
                            float bestObjDist = 0.95f;
                            for (const auto& [_, wo] : worldState.worldObjects) {
                                const float d = std::hypot(static_cast<float>(wo.tileX) - tapTileX, static_cast<float>(wo.tileY) - tapTileY);
                                if (d < bestObjDist) {
                                    bestObjDist = d;
                                    targetX = static_cast<float>(wo.tileX);
                                    targetY = static_cast<float>(wo.tileY);
                                    hitObj = true;
                                }
                            }
                        }
                        const float playerDist = std::hypot(targetX - localTileX, targetY - localTileY);
                        if (hitObj && playerDist <= 1.65f) {
                            cancelAutoWalk();
                            faceToward(targetX, targetY);
                            triggerInteract();
                        } else if (playerDist > 0.35f) {
                            autoWalkActive = true;
                            autoWalkInteract = hitObj;
                            autoWalkMapId = worldState.activeMapId;
                            autoWalkTileX = targetX;
                            autoWalkTileY = targetY;
                            autoWalkLastDist = playerDist;
                            autoWalkProgressMs = nowMs;
                        } else {
                            cancelAutoWalk();
                        }
                    } else if (fromMouse) {
                        if (bestFriendly && bestFriendlyDist <= 2.6f) {
                            triggerInteract();
                        } else {
                            hasMousePos = true;
                            lastMouseX = mx;
                            lastMouseY = my;
                            lmbAttackHeld = true;
                            float wx = 0.0f, wy = 0.0f;
                            if (screenToWorldPx(mx, my, sw, sh, wx, wy)) {
                                triggerAttack(nowMs, &wx, &wy);
                            } else {
                                triggerAttack(nowMs);
                            }
                        }
                    }
                }
            }
    return false;
}
