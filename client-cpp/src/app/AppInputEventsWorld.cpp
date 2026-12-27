#include "app/TickFrame.hpp"

void AppContext::tickHandleEventRest(TickFrame& tf, const SDL_Event& ev) {
    auto& consumedByTouchUi = tf.consumedByTouchUi; (void)consumedByTouchUi;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& pw = tf.pw; (void)pw;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& anyTouchModalOpen = tf.anyTouchModalOpen; (void)anyTouchModalOpen;
    auto& touchCtx = tf.touchCtx; (void)touchCtx;
    auto& touchLayout = tf.touchLayout; (void)touchLayout;
    auto& touchMenuRows = tf.touchMenuRows; (void)touchMenuRows;
    auto& isForgeUi = tf.isForgeUi; (void)isForgeUi;
            if (ev.type == SDL_EVENT_FINGER_DOWN) {
                touchSeen = true;
                for (auto it = fingerLastMs.begin(); it != fingerLastMs.end();) {
                    if (nowMs > it->second + 4000ULL) {
                        fingers.erase(it->first);
                        it = fingerLastMs.erase(it);
                    } else {
                        ++it;
                    }
                }
                const float fx = ev.tfinger.x * static_cast<float>(sw);
                const float fy = ev.tfinger.y * static_cast<float>(sh);
                hasMousePos = true;
                lastMouseX = fx;
                lastMouseY = fy;
                if (handlePluginCanvasPointer(tf, 0, fx, fy)) {
                    return;
                }
                touchHoldActive = true;
                touchHoldStartMs = nowMs;
                touchHoldX = fx;
                touchHoldY = fy;
                bool consumedByTouchUi = false;
#ifndef __EMSCRIPTEN__
                if (touchControlsVisible) {
                    const std::int64_t fid = static_cast<std::int64_t>(ev.tfinger.fingerID);
                    if (anyTouchModalOpen) {
                        touchState.resetAll();
                        touchDx = 0.0f;
                        touchDy = 0.0f;
                        touchCamActive = false;
                        endCameraTiltDrag();
                    } else if (touchState.menuOpen) {
                        const auto drawer = ui::computeTouchMenuDrawer(touchLayout, static_cast<float>(sh), touchMenuRows);
                        for (std::size_t ri = 0; ri < touchMenuRows.size(); ++ri) {
                            const auto& row = touchMenuRows[ri];
                            if (row.isHeader || !row.enabled || !drawer.rowRects[ri].contains(fx, fy)) continue;
                            if (row.id == "chat") { chatOpen = true; chatDraft.clear(); }
                            else activateControllerMenuRow(row);
                            if (row.id != "zoom" && row.id != "mute") touchState.menuOpen = false;
                            consumedByTouchUi = true;
                            break;
                        }
                        if (!consumedByTouchUi) {
                            touchState.menuOpen = false;
                            consumedByTouchUi = true;
                        }
                    } else {
                        const auto hit = touchState.hitTestButton(touchLayout, fx, fy);
                        if (hit == ui::TouchButtonId::MenuBtn) {
                            touchState.menuOpen = true;
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Atk) {
                            touchState.startAtkHold(fid, nowMs);
                            lastCombatInputMs = nowMs;
                            triggerAttack(nowMs);
                            consumedByTouchUi = true;
                        } else if (hit >= ui::TouchButtonId::Skill1 && hit <= ui::TouchButtonId::Skill5) {
                            const int sIdx = static_cast<int>(hit) - static_cast<int>(ui::TouchButtonId::Skill1) + 1;
                            lastCombatInputMs = nowMs;
                            triggerActionSkillIndex(sIdx, nowMs);
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Context) {
                            if (touchCtx == "tgt") {
                                cycleHostileTarget();
                                if (cameraTilt != 0 && !selectedTargetId.empty()) lockOnCamEnabled = true;
                            } else {
                                triggerInteract();
                            }
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Potion) {
                            activateHotbarSlot(0, nowMs);
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::Potion2) {
                            activateHotbarSlot(1, nowMs);
                            consumedByTouchUi = true;
                        } else if (hit == ui::TouchButtonId::CmdToggle) {
                            touchState.cmdWheelOpen = !touchState.cmdWheelOpen;
                            consumedByTouchUi = true;
                        } else if (hit >= ui::TouchButtonId::CmdSlice) {
                            sendWheelCommand(static_cast<int>(hit) - static_cast<int>(ui::TouchButtonId::CmdSlice));
                            consumedByTouchUi = true;
                        } else if (!touchState.joyActive && touchState.inJoyArea(touchLayout, fx, fy)) {
                            if (!tapCustomHud(fx, fy)) {
                                touchState.startJoystick(fid, fx, fy);
                                touchDx = touchState.moveX;
                                touchDy = touchState.moveY;
                            }
                            consumedByTouchUi = true;
                        } else if (!touchState.camJoyPending && !touchState.camJoyActive && cameraTilt != 0 && touchState.inCamJoyArea(touchLayout, fx, fy)) {
                            if (!tapCustomHud(fx, fy)) {
                                touchState.beginCamJoystick(fid, fx, fy);
                            }
                            consumedByTouchUi = true;
                        }
                    }
                }
#endif
                if (!consumedByTouchUi) {
                    if (anyTouchModalOpen) {
                        pinchStartDist = 0.0f;
                        tickHandleWorldTap(tf, fx, fy, false);
                    } else {
                        fingers[ev.tfinger.fingerID] = SDL_FPoint{fx, fy};
                        fingerLastMs[ev.tfinger.fingerID] = nowMs;
                        if (fingers.size() == 2) {
                            // A second finger starts a pinch rather than a second tap.
                            const SDL_FPoint a = fingers.begin()->second, b = std::next(fingers.begin())->second;
                            pinchStartDist = std::hypot(a.x - b.x, a.y - b.y);
                        } else if (fingers.size() == 1) {
                            tickHandleWorldTap(tf, fx, fy, false);
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_FINGER_MOTION) {
                const float fx = ev.tfinger.x * static_cast<float>(sw);
                const float fy = ev.tfinger.y * static_cast<float>(sh);
                lastMouseX = fx;
                lastMouseY = fy;
                if (handlePluginCanvasPointer(tf, 1, fx, fy)) {
                    return;
                }
                const std::int64_t fid = static_cast<std::int64_t>(ev.tfinger.fingerID);
                if (touchState.joyActive && fid == touchState.joyFingerId) {
                    touchState.updateJoystick(fx, fy);
                    touchDx = touchState.moveX;
                    touchDy = touchState.moveY;
                } else if ((touchState.camJoyPending || touchState.camJoyActive) && fid == touchState.camJoyFingerId) {
                    touchState.updateCamJoystick(fx, fy);
                    if (touchState.camJoyActive && cameraTilt != 0 && !game.cameraLock) {
                        touchCamActive = true;
                        lockOnCamEnabled = false;
                        beginCameraTiltDrag();
                        cameraYawCustomized = true;
                        cameraYawTargetRad += touchState.camDeltaX * 0.0065f;
                        cameraTiltDragTarget = std::clamp(cameraTiltDragTarget + touchState.camDeltaY * 0.0030f, 0.35f, 1.0f);
                    }
                } else if (touchState.atkHeld && fid == touchState.atkFingerId) {
                    // Attack finger stays bound to the ATK button.
                } else {
                    auto it = fingers.find(ev.tfinger.fingerID);
                    if (it != fingers.end()) {
                        it->second = SDL_FPoint{fx, fy};
                        fingerLastMs[ev.tfinger.fingerID] = nowMs;
                        if (!modalOpen && fingers.size() == 2 && pinchStartDist > 0.0f) {
                            const SDL_FPoint a = fingers.begin()->second, b = std::next(fingers.begin())->second;
                            const float d = std::hypot(a.x - b.x, a.y - b.y);
                            const int delta = core::WorldZoom::pinchDelta(pinchStartDist, d);
                            if (delta != 0) {
                                const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                                zoomSetting = core::WorldZoom::step(current, delta);
                                savePersistedSettings();
                                pinchStartDist = d;
                            }
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_FINGER_UP || ev.type == SDL_EVENT_FINGER_CANCELED) {
                const float upFx = ev.tfinger.x * static_cast<float>(sw);
                const float upFy = ev.tfinger.y * static_cast<float>(sh);
                handlePluginCanvasPointer(tf, 2, upFx, upFy);
                touchHoldActive = false;
                const std::int64_t fid = static_cast<std::int64_t>(ev.tfinger.fingerID);
                if (touchState.joyActive && fid == touchState.joyFingerId) {
                    touchState.resetJoystick();
                    touchDx = 0.0f;
                    touchDy = 0.0f;
                }
                if ((touchState.camJoyPending || touchState.camJoyActive) && fid == touchState.camJoyFingerId) {
                    if (touchState.camJoyPending && !touchState.camJoyActive) {
                        const float fx = ev.tfinger.x * static_cast<float>(sw);
                        const float fy = ev.tfinger.y * static_cast<float>(sh);
                        tickHandleWorldTap(tf, fx, fy, false);
                    }
                    if (touchCamActive || touchState.camJoyActive) {
                        endCameraTiltDrag();
                    }
                    touchCamActive = false;
                    touchState.resetCamJoystick();
                }
                if (touchState.atkHeld && fid == touchState.atkFingerId) {
                    touchState.stopAtkHold();
                }
                fingers.erase(ev.tfinger.fingerID);
                fingerLastMs.erase(ev.tfinger.fingerID);
                if (fingers.size() < 2 && pinchStartDist > 0.0f) {
                    pinchStartDist = 0.0f;
                    savePersistedSettings();
                }
            } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                if (ev.key.key == SDLK_F7 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    cycleCameraTilt();
                }
                if (ev.key.key == SDLK_F8 && !chatOpen && !worldState.activeTextInput.has_value() && !modalOpen && !editorMode && cameraTilt != 0) {
                    actionCamEnabled = !actionCamEnabled;
#ifndef __EMSCRIPTEN__
                    SDL_SetWindowRelativeMouseMode(window, actionCamEnabled);
#endif
                }
                if (ev.key.key == SDLK_F3 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    debugOverlay = !debugOverlay;
                }
                if (ev.key.key == SDLK_F4 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    debugBounds = !debugBounds;
                }
                if (ev.key.key == SDLK_F1 && !chatOpen && !worldState.activeTextInput.has_value()) {
                    if (editorMode && (mapEditor.isDirty() || eventEditor.isDirty() || contentEditor.isDirty())) {
                        editorUi.requestClose();
                    } else {
                        editorMode = !editorMode;
                        editorStrokeActive = false;
                        mapEditor.cancelRect();
                        if (editorMode && (!mapEditor.hasDraft() || mapEditor.draft().id != map.id)) {
                            mapEditor.load(map);
                        }
                    }
                } else if (editorMode && (ev.key.mod & SDL_KMOD_CTRL)) {
                    const bool targetContent = showContentEditor && contentEditor.hasDraft() && contentEditor.isDirty();
                    const bool targetEvent = !targetContent && showEventEditor && eventEditor.hasDraft() &&
                        (eventEditor.isDirty() || mapEditor.tool == editor::MapEditorTool::EVENT);
                    if (ev.key.key == SDLK_Z) {
                        if (showContentEditor && contentEditor.hasDraft() && contentEditor.canUndo() && editorUi.wantCaptureKeyboard()) {
                            contentEditor.undo();
                            editorUi.contentEditorUi().clearRawCache();
                        } else if (targetEvent && eventEditor.canUndo()) {
                            eventEditor.undo();
                            editorUi.eventEditorUi().clearSelection();
                        } else if (mapEditor.undo()) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    } else if (ev.key.key == SDLK_Y) {
                        if (showContentEditor && contentEditor.hasDraft() && contentEditor.canRedo() && editorUi.wantCaptureKeyboard()) {
                            contentEditor.redo();
                            editorUi.contentEditorUi().clearRawCache();
                        } else if (targetEvent && eventEditor.canRedo()) {
                            eventEditor.redo();
                            editorUi.eventEditorUi().clearSelection();
                        } else if (mapEditor.redo()) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    } else if (ev.key.key == SDLK_S) {
                        if (targetContent) saveEditedContentToServer();
                        else if (targetEvent) saveEditedEventToServer();
                        else saveEditedMapToServer();
                    } else if (ev.key.key == SDLK_C && !editorUi.wantCaptureKeyboard() && editorHoverTileX >= 0 && editorHoverTileY >= 0) {
                        mapEditor.copyRect(editorHoverTileX, editorHoverTileY, editorHoverTileX, editorHoverTileY);
                    } else if (ev.key.key == SDLK_V && !editorUi.wantCaptureKeyboard()) {
                        const auto* lpP = worldState.localPlayer();
                        const int px = editorHoverTileX >= 0 ? editorHoverTileX : (lpP ? static_cast<int>(std::lround(lpP->targetX)) : 0);
                        const int py = editorHoverTileY >= 0 ? editorHoverTileY : (lpP ? static_cast<int>(std::lround(lpP->targetY)) : 0);
                        if (mapEditor.pasteAt(px, py)) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    }
                } else if (editorMode && editorUi.wantCaptureKeyboard()) {
                    // ImGui input field owns the keyboard.
                } else if (editorMode && !(ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT))) {
                    switch (ev.key.key) {
                        case SDLK_B: mapEditor.tool = editor::MapEditorTool::BRUSH; break;
                        case SDLK_E: mapEditor.tool = editor::MapEditorTool::ERASER; break;
                        case SDLK_G: mapEditor.tool = editor::MapEditorTool::FLOOD_FILL; break;
                        case SDLK_I: mapEditor.tool = editor::MapEditorTool::EYEDROPPER; break;
                        case SDLK_R: mapEditor.tool = editor::MapEditorTool::RECTANGLE; break;
                        case SDLK_K: mapEditor.tool = editor::MapEditorTool::BLOCK_ATTR; break;
                        case SDLK_L: mapEditor.tool = editor::MapEditorTool::LIGHT; break;
                        case SDLK_W: mapEditor.tool = editor::MapEditorTool::WARP; break;
                        case SDLK_N: mapEditor.tool = editor::MapEditorTool::NPC_SPAWN; break;
                        case SDLK_A: mapEditor.tool = editor::MapEditorTool::ATTRIBUTE; break;
                        case SDLK_1: mapEditor.layer = world::MapLayer::GROUND; break;
                        case SDLK_2: mapEditor.layer = world::MapLayer::MASK_1; break;
                        case SDLK_3: mapEditor.layer = world::MapLayer::MASK_2; break;
                        case SDLK_4: mapEditor.layer = world::MapLayer::FRINGE_1; break;
                        case SDLK_5: mapEditor.layer = world::MapLayer::FRINGE_2; break;
                        default: break;
                    }
                } else if (worldState.activeTextInput.has_value()) {
                    const int eid = worldState.activeTextInput->eventId;
                    if (ev.key.key == SDLK_ESCAPE) {
                        worldState.activeTextInput.reset();
                        worldState.textInputDraft.clear();
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, "", true}));
                        }
                    } else if (ev.key.key == SDLK_BACKSPACE && !worldState.textInputDraft.empty()) {
                        i18n::utf8::popBack(worldState.textInputDraft);
                    } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                        const std::string val = worldState.textInputDraft;
                        worldState.activeTextInput.reset();
                        worldState.textInputDraft.clear();
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, val, false}));
                        }
                    }
                } else if (worldState.activePluginWindow.has_value() && isForgeUi) {
                    if (ev.key.key == SDLK_ESCAPE) {
                        const std::string wid = worldState.activePluginWindow->id;
                        worldState.activePluginWindow.reset();
                        worldState.pluginInputValues.clear();
                        forgeStep = 0;
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                        }
                    }
                } else if (worldState.activePluginWindow.has_value()) {
                    const auto& pw = *worldState.activePluginWindow;
                    if (ev.key.key == SDLK_ESCAPE && pw.closable) {
                        const std::string wid = pw.id;
                        worldState.activePluginWindow.reset();
                        worldState.pluginInputValues.clear();
                        if (online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                        }
                    } else if (ev.key.key == SDLK_TAB && !pw.inputs.empty()) {
                        activePluginInputIdx = (activePluginInputIdx + 1) % static_cast<int>(pw.inputs.size());
                    } else if (ev.key.key == SDLK_BACKSPACE && !pw.inputs.empty()) {
                        const int idx = std::clamp(activePluginInputIdx, 0, static_cast<int>(pw.inputs.size()) - 1);
                        std::string& val = worldState.pluginInputValues[pw.inputs[static_cast<std::size_t>(idx)].id];
                        if (!val.empty()) i18n::utf8::popBack(val);
                    }
                } else if (chatOpen) {
                    if (ev.key.key == SDLK_ESCAPE) {
                        chatOpen = false;
                        chatDraft.clear();
                    } else if (ev.key.key == SDLK_TAB) {
                        chatChannelIdx = (chatChannelIdx + 1) % 4;
                    } else if (ev.key.key == SDLK_BACKSPACE && !chatDraft.empty()) {
                        i18n::utf8::popBack(chatDraft);
                    } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                        sendChatMessage(chatDraft);
                        chatOpen = false;
                        chatDraft.clear();
                    }
                } else if (worldState.activeDialogue.has_value()) {
                    const auto& dlg = *worldState.activeDialogue;
                    if (ev.key.key == SDLK_ESCAPE) {
                        worldState.activeDialogue.reset();
                    } else if (dlg.choiceLabels.empty() && (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER || ev.key.key == SDLK_SPACE || ev.key.key == SDLK_E)) {
                        chooseDialogue(-1);
                    } else if (!dlg.choiceLabels.empty() && ev.key.key >= SDLK_1 && ev.key.key <= SDLK_9) {
                        const int idx = static_cast<int>(ev.key.key - SDLK_1);
                        if (idx < std::min(kMaxDialogueChoices, static_cast<int>(dlg.choiceLabels.size()))) chooseDialogue(idx);
                    }
                } else {
                    if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_AC_BACK) {
                        if (touchState.menuOpen) {
                            touchState.menuOpen = false;
                        } else if (quickChatOpen) {
                            quickChatOpen = false;
                        } else if (worldState.offlineTrainingReport.has_value()) {
                            worldState.offlineTrainingReport.reset();
                        } else if (worldState.activePicture.has_value()) {
                            worldState.activePicture.reset();
                        } else if (worldState.tradeSession.has_value()) {
                            if (online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1}));
                            }
                            worldState.tradeSession.reset();
                        } else if (worldState.activeStall.has_value()) {
                            worldState.activeStall.reset();
                        } else if (marketOpen) {
                            marketOpen = false;
                        } else if (skillsOpen) {
                            skillsOpen = false;
                        } else if (worldState.guildBankOpen) {
                            worldState.guildBankOpen = false;
                            selectedGuildBankSlot = -1;
                        } else if (socialOpen) {
                            socialOpen = false;
                        } else if (worldMapOpen) {
                            worldMapOpen = false;
                        } else if (appearanceOpen) {
                            appearanceOpen = false;
                        } else if (settingsOpen) {
                            settingsOpen = false;
                        } else if (worldState.activeShopId > 0) {
                            worldState.activeShopId = 0;
                            shopScrollOffset = 0;
                        } else if (!worldState.activeCraftingStation.empty()) {
                            worldState.activeCraftingStation.clear();
                            craftScrollOffset = 0;
                        } else if (worldState.bankOpen) {
                            worldState.bankOpen = false;
                            selectedBankSlot = -1;
                        } else if (questsOpen) {
                            questsOpen = false;
                        } else if (characterOpen) {
                            characterOpen = false;
                            selectedEquipSlot.clear();
                        } else if (inventoryOpen) {
                            inventoryOpen = false;
                            selectedInvSlot = -1;
                            hoveredInvSlot = -1;
                            invPage = 0;
                        } else if (chatExpanded) {
                            chatExpanded = false;
                        } else if (!selectedTargetId.empty()) {
                            selectedTargetId.clear();
                        } else {
                            settingsOpen = true;
                        }
                    } else if (quickChatOpen) {
                        if (ev.key.key == SDLK_UP) quickChatIdx = (quickChatIdx + 5) % 6;
                        else if (ev.key.key == SDLK_DOWN) quickChatIdx = (quickChatIdx + 1) % 6;
                        else if (ev.key.key == SDLK_V) quickChatOpen = false;
                        else if (ev.key.key >= SDLK_1 && ev.key.key <= SDLK_6) {
                            sendQuickChatRow(static_cast<int>(ev.key.key - SDLK_1));
                        } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            sendQuickChatRow(quickChatIdx);
                        }
                    } else if (touchState.cmdWheelOpen && ev.key.key >= SDLK_1 && ev.key.key <= SDLK_6) {
                        sendWheelCommand(static_cast<int>(ev.key.key - SDLK_1));
                    } else if (runHudKey(ev.key.key, SDL_GetTicks())) {
                        // A key the game's own HUD binds (`hud.buttons[].key`) wins over the engine's binding.
                    } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                        if (chatAllowedHere()) {
                            chatOpen = true;
                            chatDraft.clear();
                        }
                    } else if (ev.key.key == SDLK_I) toggleInventory();
                    else if (ev.key.key == SDLK_V && !modalOpen) {
                        quickChatOpen = true;
                        quickChatTab = 1;
                        quickChatIdx = 0;
                    }
                    else if (!modalOpen && !game.ui.commandWheel.key.empty() && commandWheelShown() &&
                             ev.key.key == static_cast<SDL_Keycode>(std::tolower(static_cast<unsigned char>(game.ui.commandWheel.key[0])))) {
                        touchState.cmdWheelOpen = !touchState.cmdWheelOpen;
                    }
                    else if (ev.key.key == SDLK_P) toggleCharacter();
                    else if (ev.key.key == SDLK_Q) {
                        if (game.actionCombat) { if (!modalOpen) triggerActionToken("Q", nowMs); }
                        else toggleQuests();
                    }
                    else if (ev.key.key == SDLK_J) toggleQuests();
                    else if (ev.key.key == SDLK_K) toggleCrafting();
                    else if (ev.key.key == SDLK_O) toggleSettings();
                    else if (ev.key.key == SDLK_G) toggleAppearance();
                    else if (ev.key.key == SDLK_L) toggleSocial();
                    else if (ev.key.key == SDLK_B) toggleMarket();
                    else if (ev.key.key == SDLK_U) toggleSkills();
                    else if (ev.key.key == SDLK_T && !modalOpen) requestTradeWithTarget();
                    else if (ev.key.key == SDLK_TAB && !modalOpen) {
                        cycleHostileTarget();
                    }
                    else if (ev.key.key == SDLK_M) {
                        if (ev.key.mod & SDL_KMOD_SHIFT) {
                            minimapVisible = !minimapVisible;
                            savePersistedSettings();
                        } else {
                            toggleWorldMap();
                        }
                    }
                    else if (ev.key.key == SDLK_R && game.actionCombat && !modalOpen) activateHotbarSlot(0, nowMs);
                    else if (ev.key.key == SDLK_E && !modalOpen) triggerInteract();
                    else if (ev.key.key == SDLK_Z) { zoomSetting = core::WorldZoom::nextSetting(zoomSetting); savePersistedSettings(); }
                    else if (ev.key.key == SDLK_MINUS && !modalOpen) {
                        const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                        zoomSetting = core::WorldZoom::step(current, -1);
                        savePersistedSettings();
                    }
                    else if (ev.key.key == SDLK_EQUALS && !modalOpen) {
                        const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                        zoomSetting = core::WorldZoom::step(current, 1);
                        savePersistedSettings();
                    }
                    else if (ev.key.key == SDLK_N) { nightMode = !nightMode; daylight = nightMode ? 0.35f : 1.0f; }
                    else if (ev.key.key == SDLK_HOME && !modalOpen && cameraTilt != 0 && !game.cameraLock) {
                        constexpr float kTwoPi = 6.28318530718f;
                        cameraYawTargetRad = game.defaultCameraYawRad + std::round((cameraYawTargetRad - game.defaultCameraYawRad) / kTwoPi) * kTwoPi;
                        lockOnCamEnabled = false;
                    }
                    else if (ev.key.key == SDLK_F && game.actionCombat && !modalOpen) triggerActionToken("F", nowMs);
                    else if (ev.key.key == SDLK_LSHIFT && game.actionCombat && !modalOpen) triggerActionToken("SPACE", nowMs);
                    else if (ev.key.key == SDLK_SPACE && !modalOpen) {
                        if (game.physics.mode != "TOP_DOWN" && online && ws.isConnected() && !ev.key.repeat) {
                            const bool* ks = SDL_GetKeyboardState(nullptr);
                            const bool holdDown = ks && (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN]);
                            ws.sendText(protocol::encodeClientJson(protocol::JumpToPacket{0, holdDown ? 1 : 0}));
                        } else if (game.actionCombat) triggerActionToken("SPACE", nowMs);
                        else triggerAttack(nowMs);
                    }
                    else if ((ev.key.key == SDLK_LCTRL || ev.key.key == SDLK_RCTRL) &&
                             !ev.key.repeat && !modalOpen && !editorMode) {
                        triggerAttack(nowMs);
                    }
                    else if (ev.key.key >= SDLK_1 && ev.key.key <= SDLK_9) {
                        const int hbIdx = static_cast<int>(ev.key.key - SDLK_1);
                        if (inventoryOpen && selectedInvSlot >= 0 &&
                            selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() &&
                            online && ws.isConnected()) {
                            const int itemId = worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)]->itemId;
                            ws.sendText(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{hbIdx, "ITEM", itemId}));
                        } else if (game.actionCombat && hbIdx >= 0 && hbIdx < 4 && !modalOpen) {
                            triggerActionSkillIndex(hbIdx + 1, nowMs);
                        } else if (!modalOpen) {
                            activateHotbarSlot(hbIdx, nowMs);
                        }
                    } else if (ev.key.key == SDLK_0) {
                        if (inventoryOpen && selectedInvSlot >= 0 &&
                            selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value() &&
                            online && ws.isConnected()) {
                            const int itemId = worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)]->itemId;
                            ws.sendText(protocol::encodeClientJson(protocol::SetHotbarSlotPacket{9, "ITEM", itemId}));
                        } else if (!modalOpen) {
                            activateHotbarSlot(9, nowMs);
                        }
                    } else if (ev.key.key == SDLK_H && appearanceCatalog.has_value() && !appearanceCatalog->hairStyles.empty()) {
                        hairIdx = (hairIdx + 1) % static_cast<int>(appearanceCatalog->hairStyles.size());
                        choice.hairStyleId = appearanceCatalog->hairStyles[static_cast<std::size_t>(hairIdx)].id;
                        applyAppearanceChange();
                    } else if (ev.key.key == SDLK_C) {
                        randomizeAppearance();
                        if (online && ws.isConnected() && screen == ClientScreen::IN_WORLD && !worldState.localCharacterId.empty()) {
                            ws.sendText(protocol::encodeClientJson(protocol::UpdateAppearancePacket{choice}));
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                tickHandleWorldGamepad(tf, ev.gbutton.button);
}
}
