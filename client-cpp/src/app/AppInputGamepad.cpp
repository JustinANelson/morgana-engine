#include "app/TickFrame.hpp"

void AppContext::tickHandleWorldGamepad(TickFrame& tf, Uint8 btn) {
    auto& sh = tf.sh; (void)sh;
    auto& totalInvPages = tf.totalInvPages; (void)totalInvPages;
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& bankOpen = tf.bankOpen; (void)bankOpen;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
            const bool rtHeld = gamepad && isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
            const bool ltHeld = gamepad && isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::ITEM_MOD), gamepadMapping.triggerThreshold);

            if (controlsOpen && listeningAction.has_value()) {
                const auto mapped = sdlButtonToCore(btn);
                if (mapped != core::GamepadButton::NONE) {
                    gamepadMapping.rebind(*listeningAction, mapped);
                    listeningAction.reset();
                    savePersistedSettings();
                }
            } else if (controlsOpen) {
                const int minRow = -3; // -3: Glyphs, -2: Deadzone, -1: Reset Defaults, 0..kActionCount-1: actions
                const int maxRow = static_cast<int>(core::GamepadMapping::kActionCount) - 1;
                const int span = maxRow - minRow + 1;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedControlRow = (focusedControlRow - minRow + span - 1) % span + minRow;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedControlRow = (focusedControlRow - minRow + 1) % span + minRow;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                    if (focusedControlRow == -3) {
                        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 3) % 4;
                        savePersistedSettings();
                    } else if (focusedControlRow == -2) {
                        gamepadMapping.stickDeadzone -= 0.02f;
                        gamepadMapping.clampThresholds();
                        savePersistedSettings();
                    } else if (focusedControlRow >= 0) {
                        focusedControlRow = (focusedControlRow + 6) % static_cast<int>(core::GamepadMapping::kActionCount);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    if (focusedControlRow == -3) {
                        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
                        savePersistedSettings();
                    } else if (focusedControlRow == -2) {
                        gamepadMapping.stickDeadzone += 0.02f;
                        gamepadMapping.clampThresholds();
                        savePersistedSettings();
                    } else if (focusedControlRow >= 0) {
                        focusedControlRow = (focusedControlRow + 6) % static_cast<int>(core::GamepadMapping::kActionCount);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    if (focusedControlRow == -3) {
                        gamepadMapping.glyphOverride = (gamepadMapping.glyphOverride + 1) % 4;
                        savePersistedSettings();
                    } else if (focusedControlRow == -1) {
                        gamepadMapping.resetDefaults();
                        savePersistedSettings();
                    } else if (focusedControlRow >= 0) {
                        listeningAction = static_cast<core::GamepadAction>(focusedControlRow);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_NORTH) {
                    gamepadMapping.resetDefaults();
                    savePersistedSettings();
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    controlsOpen = false;
                }
            } else if (worldState.activeTextInput.has_value()) {
                const int eid = worldState.activeTextInput->eventId;
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    const std::string val = worldState.textInputDraft;
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, val, false}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, "", true}));
                    }
                }
            } else if (controllerMenuOpen) {
                const auto rows = buildControllerMenuRows();
                const int totalRows = static_cast<int>(rows.size());
                float rowH = 26.0f;
                float gap = 4.0f;
                const float availH = std::max(120.0f, static_cast<float>(sh) - 96.0f);
                const bool twoCols = (totalRows * (rowH + gap) > availH && totalRows > 6);
                const int half = twoCols ? (totalRows + 1) / 2 : totalRows;
                auto isNav = [&](int idx) {
                    return idx >= 0 && idx < totalRows && !rows[static_cast<std::size_t>(idx)].isHeader && rows[static_cast<std::size_t>(idx)].enabled;
                };
                std::vector<int> navIdx;
                navIdx.reserve(rows.size());
                for (int i = 0; i < totalRows; ++i) {
                    if (isNav(i)) navIdx.push_back(i);
                }
                if (navIdx.empty()) {
                    for (int i = 0; i < totalRows; ++i) {
                        if (!rows[static_cast<std::size_t>(i)].isHeader) navIdx.push_back(i);
                    }
                }
                const int n = static_cast<int>(navIdx.size());
                if (n > 0) {
                    int pos = 0;
                    for (int k = 0; k < n; ++k) {
                        if (navIdx[static_cast<std::size_t>(k)] == focusedMenuRow) { pos = k; break; }
                    }
                    focusedMenuRow = navIdx[static_cast<std::size_t>(pos)];
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                        pos = (pos + n - 1) % n;
                        focusedMenuRow = navIdx[static_cast<std::size_t>(pos)];
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                        pos = (pos + 1) % n;
                        focusedMenuRow = navIdx[static_cast<std::size_t>(pos)];
                    } else if (twoCols && (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) {
                        const int curCol = (focusedMenuRow < half) ? 0 : 1;
                        const int curR = (curCol == 0) ? focusedMenuRow : (focusedMenuRow - half);
                        const int targetCol = (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) ? 0 : 1;
                        if (targetCol != curCol) {
                            int bestIdx = focusedMenuRow;
                            int bestDist = 9999;
                            for (int cand : navIdx) {
                                const int cCol = (cand < half) ? 0 : 1;
                                if (cCol != targetCol) continue;
                                const int cR = (cCol == 0) ? cand : (cand - half);
                                const int dist = std::abs(cR - curR);
                                if (dist < bestDist) { bestDist = dist; bestIdx = cand; }
                            }
                            focusedMenuRow = bestIdx;
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                        activateControllerMenuRow(rows[static_cast<std::size_t>(focusedMenuRow)]);
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_BACK || btn == SDL_GAMEPAD_BUTTON_START) {
                    controllerMenuOpen = false;
                }
            } else if (worldState.offlineTrainingReport.has_value()) {
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH || btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.offlineTrainingReport.reset();
                }
            } else if (worldState.activePicture.has_value()) {
                if (btn == SDL_GAMEPAD_BUTTON_SOUTH || btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activePicture.reset();
                }
            } else if (appearanceOpen && appearanceCatalog.has_value()) {
                const int totalApp = 10; // 0..7 appearance rows, 8 Randomize, 9 Done
                focusedAppearanceRow = std::clamp(focusedAppearanceRow, 0, totalApp - 1);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedAppearanceRow = (focusedAppearanceRow + totalApp - 1) % totalApp;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedAppearanceRow = (focusedAppearanceRow + 1) % totalApp;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                    if (focusedAppearanceRow < 8) cycleCreateRow(focusedAppearanceRow + 1, -1);
                    else focusedAppearanceRow = (focusedAppearanceRow == 8) ? 9 : 8;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    if (focusedAppearanceRow < 8) cycleCreateRow(focusedAppearanceRow + 1, +1);
                    else focusedAppearanceRow = (focusedAppearanceRow == 8) ? 9 : 8;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    if (focusedAppearanceRow < 8) cycleCreateRow(focusedAppearanceRow + 1, +1);
                    else if (focusedAppearanceRow == 8) randomizeAppearance();
                    else appearanceOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    appearanceOpen = false;
                }
            } else if (socialOpen) {
                const std::string targetName = selectedTargetPlayerName();
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    const int dir = (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : 3;
                    socialTab = (socialTab + dir) % 4;
                    focusedSocialItem = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    socialOpen = false;
                } else {
                    const int fCount = std::min(6, static_cast<int>(worldState.friends.size()));
                    const int mCount = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                    int count = 4;
                    if (socialTab == 0) count = 4;
                    else if (socialTab == 1) count = 3;
                    else if (socialTab == 2) count = fCount + 3;
                    else if (socialTab == 3) count = mCount + 3;
                    focusedSocialItem = std::clamp(focusedSocialItem, 0, count - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                        focusedSocialItem = (focusedSocialItem + count - 1) % count;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                        focusedSocialItem = (focusedSocialItem + 1) % count;
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        if (socialTab == 0) {
                            if (focusedSocialItem == 0) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"TOGGLE_XP_SHARE", ""}));
                            else if (focusedSocialItem == 1 && !targetName.empty()) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"INVITE", targetName}));
                            else if (focusedSocialItem == 2) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"ACCEPT", ""}));
                            else if (focusedSocialItem == 3) ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"LEAVE", ""}));
                        } else if (socialTab == 1) {
                            if (focusedSocialItem == 0) ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"REFRESH", "", ""}));
                            else if (focusedSocialItem == 1) ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"ACCEPT", "", ""}));
                            else if (focusedSocialItem == 2) ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"LEAVE", "", ""}));
                        } else if (socialTab == 2) {
                            if (focusedSocialItem < fCount) {
                                ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REMOVE", worldState.friends[static_cast<std::size_t>(focusedSocialItem)].name}));
                            } else {
                                const int bi = focusedSocialItem - fCount;
                                if (bi == 0 && !targetName.empty()) ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"ADD", targetName}));
                                else if (bi == 1 && !targetName.empty()) ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"ADD", targetName}));
                                else if (bi == 2) {
                                    ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REFRESH", ""}));
                                    ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"REFRESH", ""}));
                                }
                            }
                        } else if (socialTab == 3) {
                            if (focusedSocialItem < mCount) {
                                selectedMailIdx = focusedSocialItem;
                                const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                                if (!mm.read) ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"READ", mm.id}));
                            } else {
                                const int bi = focusedSocialItem - mCount;
                                if (bi == 0) ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"REFRESH", ""}));
                                else if (bi == 1 && selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                                    const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                                    if (mm.attachedItem.has_value() && !mm.claimed) {
                                        ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"CLAIM", mm.id}));
                                    }
                                } else if (bi == 2 && selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                                    const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                                    ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"DELETE", mm.id}));
                                }
                            }
                        }
                    }
                }
            } else if (marketOpen) {
                const int total = static_cast<int>(worldState.marketListings.size());
                const int pageSize = 6;
                focusedMarketRow = std::clamp(focusedMarketRow, -1, total - 1);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedMarketRow = (focusedMarketRow <= -1) ? (total - 1) : (focusedMarketRow - 1);
                    if (focusedMarketRow >= 0) marketScrollOffset = (focusedMarketRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedMarketRow = (focusedMarketRow >= total - 1) ? -1 : (focusedMarketRow + 1);
                    if (focusedMarketRow >= 0) marketScrollOffset = (focusedMarketRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (focusedMarketRow < 0) {
                        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{"BROWSE", "", -1, 1, 0}));
                    } else if (focusedMarketRow < total) {
                        const auto& ml = worldState.marketListings[static_cast<std::size_t>(focusedMarketRow)];
                        const std::string act = (ml.sellerCharacterId == worldState.localCharacterId) ? "CANCEL" : "BUY";
                        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{act, ml.id, -1, 1, 0}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    marketOpen = false;
                }
            } else if (worldState.tradeSession.has_value()) {
                focusedTradeBtn = std::clamp(focusedTradeBtn, 0, 3);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    focusedTradeBtn = (focusedTradeBtn + 3) % 4;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    focusedTradeBtn = (focusedTradeBtn + 1) % 4;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (focusedTradeBtn == 0) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                            ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"ADD_ITEM", "", selectedInvSlot, 1}));
                        } else if (!inventoryOpen) {
                            toggleInventory();
                        }
                    } else if (focusedTradeBtn == 1) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"LOCK", "", 0, 1}));
                    } else if (focusedTradeBtn == 2) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CONFIRM", "", 0, 1}));
                    } else if (focusedTradeBtn == 3) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST) {
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
                    }
                    worldState.tradeSession.reset();
                }
            } else if (worldState.activeStall.has_value()) {
                const auto& st = *worldState.activeStall;
                const int gCount = std::min(6, static_cast<int>(st.goods.size()));
                const int count = gCount + (st.own ? 1 : 0);
                if (count > 0) {
                    focusedStallItem = std::clamp(focusedStallItem, 0, count - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) focusedStallItem = (focusedStallItem + count - 1) % count;
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focusedStallItem = (focusedStallItem + 1) % count;
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        if (focusedStallItem < gCount) {
                            const auto& g = st.goods[static_cast<std::size_t>(focusedStallItem)];
                            if (st.own) {
                                ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall remove " + std::to_string(g.number)}));
                            } else {
                                ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall buy " + st.ownerName + " " + std::to_string(g.number) + " 1"}));
                            }
                        } else if (st.own) {
                            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", st.open ? "/stall close" : "/stall open"}));
                        }
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeStall.reset();
                }
            } else if (worldState.activeDialogue.has_value()) {
                const auto& dlg = *worldState.activeDialogue;
                const int choiceCount = std::min(kMaxDialogueChoices, static_cast<int>(dlg.choiceLabels.size()));
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && choiceCount > 0) {
                    focusedDialogueChoice = (focusedDialogueChoice + choiceCount - 1) % choiceCount;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && choiceCount > 0) {
                    focusedDialogueChoice = (focusedDialogueChoice + 1) % choiceCount;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    if (choiceCount == 0) {
                        chooseDialogue(-1);
                    } else {
                        chooseDialogue(std::clamp(focusedDialogueChoice, 0, choiceCount - 1));
                    }
                    focusedDialogueChoice = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST) {
                    worldState.activeDialogue.reset();
                    focusedDialogueChoice = 0;
                }
            } else if (settingsOpen) {
                const int numSettings = 22; // 0-1 vol, 2-19 2-col toggles/buttons, 20 Language, 21 Log Out
                const bool hasApp = appearanceCatalog.has_value();
                auto isSettingValid = [&](int idx) { return idx != 11 || hasApp; };
                if (!isSettingValid(focusedSettingIdx)) focusedSettingIdx = 10;
                focusedSettingIdx = std::clamp(focusedSettingIdx, 0, numSettings - 1);
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    do { focusedSettingIdx = (focusedSettingIdx + numSettings - 1) % numSettings; } while (!isSettingValid(focusedSettingIdx));
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    do { focusedSettingIdx = (focusedSettingIdx + 1) % numSettings; } while (!isSettingValid(focusedSettingIdx));
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    if ((focusedSettingIdx == 0 || focusedSettingIdx == 1) && audioEngine) {
                        const float delta = (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) ? 0.1f : -0.1f;
                        if (focusedSettingIdx == 0) audioEngine->setBgmVolume(audioEngine->bgmVolume() + delta);
                        else audioEngine->setSfxVolume(audioEngine->sfxVolume() + delta);
                        savePersistedSettings();
                    } else if (focusedSettingIdx >= 2 && focusedSettingIdx <= 19) {
                        const int flipped = focusedSettingIdx ^ 1;
                        if (isSettingValid(flipped)) focusedSettingIdx = flipped;
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    switch (focusedSettingIdx) {
                        case 2: toggleMute(); break;
                        case 3: minimapVisible = !minimapVisible; savePersistedSettings(); break;
                        case 4: nightMode = !nightMode; daylight = nightMode ? 0.35f : 1.0f; break;
                        case 5: zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); break;
                        case 6: ephemeralChat = !ephemeralChat; savePersistedSettings(); break;
                        case 7: autoLootEnabled = !autoLootEnabled; savePersistedSettings(); break;
                        case 8: screenShakeEnabled = !screenShakeEnabled; if (!screenShakeEnabled) shakeIntensity = 0.0f; savePersistedSettings(); break;
                        case 9: rumbleEnabled = !rumbleEnabled; savePersistedSettings(); triggerRumble(22000, 22000, 90); break;
                        case 10: tvSafeArea = !tvSafeArea; savePersistedSettings(); break;
                        case 11:
                            if (hasApp) {
                                appearanceOpen = true;
                                settingsOpen = false;
                                focusedAppearanceRow = 0;
                            }
                            break;
                        case 12:
                            autoPotionThresholdPercent = (autoPotionThresholdPercent == 0) ? 35 : (autoPotionThresholdPercent == 35 ? 50 : 0);
                            savePersistedSettings();
                            break;
                        case 13: colorblindPalette = !colorblindPalette; savePersistedSettings(); break;
                        case 14:
                            cameraTilt = (cameraTilt + 1) % 3;
                            cameraTiltChosen = true;
                            savePersistedSettings();
                            break;
                        case 15:
                            crtOverlay = !crtOverlay;
                            savePersistedSettings();
                            break;
                        case 16:
                            reducedMotion = !reducedMotion;
                            if (reducedMotion) {
                                shakeIntensity = 0.0f;
                                hitStopRemainingSec = 0.0f;
                                screenFlashAlpha = 0.0f;
                                glitchBurstStartMs = 0;
                            }
                            savePersistedSettings();
                            break;
                        case 17:
                            highContrast = !highContrast;
                            render::ui::setHighContrast(highContrast);
                            savePersistedSettings();
                            break;
                        case 18:
                            soundCaptions = !soundCaptions;
                            if (!soundCaptions) activeCaptions.clear();
                            savePersistedSettings();
                            break;
                        case 19:
                            controlsOpen = true;
                            settingsOpen = false;
                            listeningAction.reset();
                            focusedControlRow = 0;
                            break;
                        case 20:
                            cycleLanguage();
                            break;
                        case 21:
                            settingsOpen = false;
                            logout();
                            break;
                        default: break;
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    settingsOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    settingsOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) skillsOpen = true;
                    else { inventoryOpen = true; if (selectedInvSlot < 0) selectFirstInventorySlotOnPage(); }
                }
            } else if (inventoryOpen) {
                if (selectedInvSlot < 0) selectedInvSlot = 0;
                if (ltHeld) {
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                        if (totalInvPages > 1) {
                            invPage = (invPage > 0) ? (invPage - 1) : (totalInvPages - 1);
                            selectedInvSlot = invPage * 20;
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                        if (totalInvPages > 1) {
                            invPage = (invPage + 1) % totalInvPages;
                            selectedInvSlot = invPage * 20;
                        }
                    } else {
                        int hbSlot = -1;
                        if (btn == SDL_GAMEPAD_BUTTON_WEST) hbSlot = 0;
                        else if (btn == SDL_GAMEPAD_BUTTON_NORTH) hbSlot = 1;
                        else if (btn == SDL_GAMEPAD_BUTTON_EAST) hbSlot = 2;
                        else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) hbSlot = 3;
                        if (hbSlot >= 0 && selectedInvSlot >= 0 &&
                            selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() &&
                            online && ws.isConnected()) {
                            const int itemId = worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)]->itemId;
                            ws.sendText(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{hbSlot, "ITEM", itemId}));
                        }
                    }
                } else {
                    const int pageBase = invPage * 20;
                    const int localIdx = std::clamp(selectedInvSlot - pageBase, 0, 19);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, -1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, +1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, 0, -1);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) selectedInvSlot = pageBase + core::moveGridFocus(localIdx, 5, 20, 0, +1);
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() && online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::UseInventorySlotPacket{selectedInvSlot}));
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_NORTH && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SortInventoryPacket{}));
                    } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() && online && ws.isConnected()) {
                            if (shopOpen) ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, selectedInvSlot, 1}));
                            else if (bankOpen) ws.sendText(protocol::encodeClientJson(protocol::BankDepositPacket{selectedInvSlot, 1}));
                            else if (guildBankOpen) ws.sendText(protocol::encodeClientJson(protocol::GuildBankDepositPacket{selectedInvSlot, 1}));
                            else ws.sendText(protocol::encodeClientJson(protocol::DropInventorySlotPacket{selectedInvSlot, 1}));
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
                        inventoryOpen = false;
                    } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                        inventoryOpen = false;
                        characterOpen = true;
                    }
                }
            } else {
                tickHandleWorldGamepadRest(tf, btn);
            }
}
