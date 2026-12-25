#include "app/TickFrame.hpp"
#include "app/AppTacticsUi.hpp"

void AppContext::tickPollEvents(TickFrame& tf) {
    auto& gateLayout = tf.gateLayout; (void)gateLayout;
    auto& forgeLayout = tf.forgeLayout; (void)forgeLayout;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& pw = tf.pw; (void)pw;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& mouseToLogicalX = tf.mouseToLogicalX; (void)mouseToLogicalX;
    auto& mouseToLogicalY = tf.mouseToLogicalY; (void)mouseToLogicalY;
    auto& statusBackBtnRect = tf.statusBackBtnRect; (void)statusBackBtnRect;
    auto& nameBoxRect = tf.nameBoxRect; (void)nameBoxRect;
    auto& invRect = tf.invRect; (void)invRect;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& plugLayout = tf.plugLayout; (void)plugLayout;
    auto& isGateUi = tf.isGateUi; (void)isGateUi;
    auto& isForgeUi = tf.isForgeUi; (void)isForgeUi;
    auto& density = tf.density; (void)density;
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
            if (editorMode && screen == ClientScreen::IN_WORLD) {
                editorUi.processEvent(ev);
            }
            if (morgana::app::handleTacticsEvent(*this, ev, sw, sh, mouseToLogicalX, mouseToLogicalY, modalOpen)) {
                continue;
            }
            if (ev.type == SDL_EVENT_KEY_DOWN ||
                (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID)) {
                gamepadActive = false;
                gamepadDisconnectUntilMs = 0;
            } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                gamepadActive = true;
                gamepadDisconnectUntilMs = 0;
            } else if (ev.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
                if (std::abs(ev.gaxis.value) > 8500) {
                    gamepadActive = true;
                    gamepadDisconnectUntilMs = 0;
                }
                if (controlsOpen && listeningAction.has_value()) {
                    const bool isLt = (ev.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
                    const bool isRt = (ev.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
                    if (isLt) {
                        const bool down = ev.gaxis.value > 16000;
                        if (down && !ltWasDownForRebind) {
                            gamepadMapping.rebind(*listeningAction, core::GamepadButton::LEFT_TRIGGER);
                            listeningAction.reset();
                            savePersistedSettings();
                        }
                        ltWasDownForRebind = down;
                    } else if (isRt) {
                        const bool down = ev.gaxis.value > 16000;
                        if (down && !rtWasDownForRebind) {
                            gamepadMapping.rebind(*listeningAction, core::GamepadButton::RIGHT_TRIGGER);
                            listeningAction.reset();
                            savePersistedSettings();
                        }
                        rtWasDownForRebind = down;
                    }
                }
            }

            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
                lmbAttackHeld = false;
                fingers.clear();
                fingerLastMs.clear();
                pinchStartDist = 0.0f;
                touchState.resetAll();
                touchDx = 0.0f;
                touchDy = 0.0f;
            } else if (ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND || ev.type == SDL_EVENT_DID_ENTER_BACKGROUND) {
                lmbAttackHeld = false;
                fingers.clear();
                fingerLastMs.clear();
                pinchStartDist = 0.0f;
                if (audioEngine) audioEngine->setSuspended(true);
                touchState.resetAll();
                touchDx = 0.0f;
                touchDy = 0.0f;
            } else if (ev.type == SDL_EVENT_WILL_ENTER_FOREGROUND || ev.type == SDL_EVENT_DID_ENTER_FOREGROUND) {
                if (audioEngine) audioEngine->setSuspended(false);
                lastMs = SDL_GetTicks();
                if (online && !ws.isActive() && sessionResumable && !resumeToken.empty()) {
                    reconnectAttempts = 0;
                    nextReconnectMs = 0;
                }
            } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED && !gamepad) {
                gamepad = SDL_OpenGamepad(ev.gdevice.which);
                gamepadFamily = detectGamepadFamily(gamepad);
                gamepadDisconnectUntilMs = 0;
            } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED && gamepad) {
                SDL_CloseGamepad(gamepad);
                gamepad = nullptr;
                if (gamepadActive) {
                    gamepadDisconnectUntilMs = nowMs + 5000ULL;
                }
            } else if (screen == ClientScreen::LOGIN) {
                auto activeLoginField = [&]() -> std::string* {
                    if (loginFocus == 0) return &loginServer;
                    if (loginFocus == 1) return &loginUser;
                    if (loginFocus == 2) return &loginPass;
                    return nullptr;
                };
                auto maxLoginFieldLen = [&]() -> std::size_t {
                    if (loginFocus == 0) return 128;
                    if (loginFocus == 1) return 32;
                    return 64;
                };
                if (ev.type == SDL_EVENT_TEXT_INPUT) {
                    if (localHostUi.loginTab == 1 && host::LocalServerHost::isSupported()) {
                        handleLocalWorldsText(ev.text.text ? ev.text.text : "");
                    } else if (std::string* dst = activeLoginField()) {
                        const std::string added = ev.text.text ? ev.text.text : "";
                        const std::size_t cap = maxLoginFieldLen();
                        for (char ch : added) {
                            if (ch >= 32 && ch < 127 && dst->size() < cap) dst->push_back(ch);
                        }
                    }
                } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    tickHandleLoginGamepad(tf, ev.gbutton.button);
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                    tickHandleLoginTap(tf, ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY);
                } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    touchSeen = true;
                    tickHandleLoginTap(tf, ev.tfinger.x * static_cast<float>(sw), ev.tfinger.y * static_cast<float>(sh));
                } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                    if (localHostUi.loginTab == 1 && host::LocalServerHost::isSupported()) {
                        handleLocalWorldsKey(ev.key.key, ev.key.repeat != 0);
                    } else if (ev.key.key == SDLK_BACKSPACE) {
                        if (std::string* dst = activeLoginField(); dst && !dst->empty()) {
                            i18n::utf8::popBack(*dst);
                        }
                    } else if (!ev.key.repeat) {
                        if (ev.key.key == SDLK_TAB) {
                            loginFocus = (loginFocus + 1) % 3;
                        } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            if (loginFocus >= 0 && loginFocus < 2) {
                                ++loginFocus;
                            } else {
                                loginFocus = -1;
                                submitLogin();
                            }
                        } else if (ev.key.key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {
                            if (std::string* dst = activeLoginField()) {
                                if (char* clip = SDL_GetClipboardText()) {
                                    const std::size_t cap = maxLoginFieldLen();
                                    for (const char* p = clip; *p && dst->size() < cap; ++p) {
                                        if (*p >= 32 && *p < 127) dst->push_back(*p);
                                    }
                                    SDL_free(clip);
                                }
                            }
                        } else if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_AC_BACK) {
                            if (loginFocus >= 0) {
                                loginFocus = -1;
                            } else {
                                running = false;
                            }
                        }
                    }
                }
            } else if (screen == ClientScreen::CHARACTER_SELECT) {
                if (ev.type == SDL_EVENT_TEXT_INPUT && creatingChar && nameFocused) {
                    appendCharName(ev.text.text ? ev.text.text : "");
                } else if (ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                    tickHandleCharSelectGamepad(tf, ev.gbutton.button);
                } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                    tickHandleCharSelectTap(tf, ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY);
                } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    touchSeen = true;
                    tickHandleCharSelectTap(tf, ev.tfinger.x * static_cast<float>(sw), ev.tfinger.y * static_cast<float>(sh));
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    if (ev.key.key == SDLK_ESCAPE) {
                        // Esc leaves the name box first, then the form, then (with nothing open) quits.
                        if (creatingChar && nameFocused) {
                            blurNameBox();
                        } else if (creatingChar && !charList.characters.empty()) {
                            stopCreating();
                        } else {
                            running = false;
                        }
                    } else if (creatingChar) {
                        if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            sendCreateCharacter();
                        } else if (nameFocused) {
                            // Typing a name: letters arrive as text input, so no letter shortcuts here.
                            if (ev.key.key == SDLK_BACKSPACE && !newCharName.empty()) {
                                i18n::utf8::popBack(newCharName);
                            } else if (ev.key.key == SDLK_TAB) {
                                blurNameBox();
                            } else if (ev.key.key == SDLK_V && (ev.key.mod & SDL_KMOD_CTRL)) {
                                if (char* clip = SDL_GetClipboardText()) {
                                    appendCharName(clip);
                                    SDL_free(clip);
                                }
                            }
                        } else if ((ev.key.key == SDLK_TAB || ev.key.key == SDLK_RIGHT) && !charList.classes.empty()) {
                            cycleCreateRow(0, +1);
                        } else if (ev.key.key == SDLK_LEFT && !charList.classes.empty()) {
                            cycleCreateRow(0, -1);
                        } else if (ev.key.key == SDLK_H) {
                            cycleCreateRow(2, +1);
                        } else if (ev.key.key == SDLK_C) {
                            randomizeAppearance();
                        } else if (ev.key.key == SDLK_N) {
                            focusNameBox(nameBoxRect);
                        }
                    } else {
                        if (ev.key.key == SDLK_UP && !charList.characters.empty()) {
                            confirmDeleteCharId.clear();
                            selectedCharIdx = (selectedCharIdx + static_cast<int>(charList.characters.size()) - 1) %
                                static_cast<int>(charList.characters.size());
                        } else if (ev.key.key == SDLK_DOWN && !charList.characters.empty()) {
                            confirmDeleteCharId.clear();
                            selectedCharIdx = (selectedCharIdx + 1) % static_cast<int>(charList.characters.size());
                        } else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) {
                            sendChooseSelected();
                        } else if (ev.key.key == SDLK_DELETE && !charList.characters.empty()) {
                            const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                            const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
                            if (confirmDeleteCharId == slot.id) sendDeleteSelected();
                            else {
                                confirmDeleteCharId = slot.id;
                                statusBanner = trf("Press Delete again to delete {slot} permanently.", {{"slot", slot.name}});
                            }
                        } else if (ev.key.key == SDLK_N &&
                                   static_cast<int>(charList.characters.size()) < charList.maxCharacters) {
                            confirmDeleteCharId.clear();
                            startCreating();
                            focusNameBox(nameBoxRect);
                        }
                    }
                }
            } else if (screen == ClientScreen::CONNECTING || screen == ClientScreen::AUTH_FAILED) {
                auto returnToLogin = [&]() {
                    ws.disconnect();
                    online = false;
                    if (screen == ClientScreen::CONNECTING) statusBanner.clear();
                    screen = ClientScreen::LOGIN;
                    loginFocus = 2;
                };
                if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                    if (pointInRect(ev.button.x * mouseToLogicalX, ev.button.y * mouseToLogicalY, statusBackBtnRect)) {
                        returnToLogin();
                    }
                } else if (ev.type == SDL_EVENT_FINGER_DOWN) {
                    touchSeen = true;
                    if (pointInRect(ev.tfinger.x * static_cast<float>(sw), ev.tfinger.y * static_cast<float>(sh), statusBackBtnRect)) {
                        returnToLogin();
                    }
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    if (ev.key.key == SDLK_ESCAPE || ev.key.key == SDLK_AC_BACK ||
                        (screen == ClientScreen::AUTH_FAILED && (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER))) {
#ifdef __EMSCRIPTEN__
                        running = false;
#else
                        returnToLogin();
#endif
                    }
                }
            } else if (ev.type == SDL_EVENT_TEXT_INPUT && (chatOpen || worldState.activeTextInput.has_value() ||
                       (worldState.activePluginWindow.has_value() && !worldState.activePluginWindow->inputs.empty()))) {
                const std::string added = ev.text.text ? ev.text.text : "";
                if (worldState.activeTextInput.has_value()) {
                    const auto& ti = *worldState.activeTextInput;
                    const std::size_t maxLen = static_cast<std::size_t>(std::max(1, ti.maxLength));
                    for (char ch : added) {
                        if (worldState.textInputDraft.size() >= maxLen) break;
                        if (!ti.isNumeric) break;
                        if ((ch >= '0' && ch <= '9') || (ch == '-' && worldState.textInputDraft.empty())) {
                            worldState.textInputDraft.push_back(ch);
                        }
                    }
                    if (!ti.isNumeric) appendTyped(worldState.textInputDraft, added, maxLen);
                } else if (worldState.activePluginWindow.has_value() && !worldState.activePluginWindow->inputs.empty()) {
                    const auto& pw = *worldState.activePluginWindow;
                    const int idx = std::clamp(activePluginInputIdx, 0, static_cast<int>(pw.inputs.size()) - 1);
                    const auto& inp = pw.inputs[static_cast<std::size_t>(idx)];
                    std::string& val = worldState.pluginInputValues[inp.id];
                    const std::size_t maxLen = static_cast<std::size_t>(std::max(1, inp.maxLength));
                    appendTyped(val, added, maxLen);
                } else if (chatOpen) {
                    appendTyped(chatDraft, added, 120);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && ev.motion.which != SDL_TOUCH_MOUSEID) {
                const float lx = ev.motion.x * mouseToLogicalX;
                const float ly = ev.motion.y * mouseToLogicalY;
                hasMousePos = true;
                lastMouseX = lx;
                lastMouseY = ly;
                if (handlePluginCanvasPointer(tf, 1, lx, ly)) {
                    // Dragging a retained canvas node consumes pointer motion.
                } else if (!editorMode && cameraTilt != 0 && !game.cameraLock) {
                    if (actionCamEnabled && !modalOpen) {
                        cameraYawTargetRad += ev.motion.xrel * 0.0045f;
                        if (std::abs(ev.motion.xrel) > 2.0f) lockOnCamEnabled = false;
                    }
                    if (rmbCamDown) {
                        if (!rmbCamDragging && std::hypot(lx - rmbCamDownX, ly - rmbCamDownY) >= 6.0f) {
                            rmbCamDragging = true;
                            lockOnCamEnabled = false;
                            beginCameraTiltDrag();
                        }
                        if (rmbCamDragging) {
                            cameraYawCustomized = true;
                            cameraYawTargetRad += (lx - rmbCamLastX) * 0.0065f;
                            cameraTiltDragTarget = std::clamp(cameraTiltDragTarget + (ly - rmbCamLastY) * 0.0030f, 0.35f, 1.0f);
                        }
                        rmbCamLastX = lx;
                        rmbCamLastY = ly;
                    }
                    if (mmbCamDown) {
                        if (!mmbCamDragging && std::hypot(lx - mmbCamDownX, ly - mmbCamDownY) >= 6.0f) {
                            mmbCamDragging = true;
                            lockOnCamEnabled = false;
                            beginCameraTiltDrag();
                        }
                        if (mmbCamDragging) {
                            cameraYawCustomized = true;
                            cameraYawTargetRad += (lx - mmbCamLastX) * 0.0065f;
                            cameraTiltDragTarget = std::clamp(cameraTiltDragTarget + (ly - mmbCamLastY) * 0.0030f, 0.35f, 1.0f);
                        }
                        mmbCamLastX = lx;
                        mmbCamLastY = ly;
                    }
                }
                if (editorMode) {
                    const float density = SDL_GetWindowDisplayScale(window);
                    const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
                    const float ts = static_cast<float>(std::max(1, map.tileSize));
                    const float vw = static_cast<float>(sw) / scale;
                    const float vh = static_cast<float>(sh) / scale;
                    const float padX = vw * 0.30f, padY = vh * 0.30f;
                    const float minCx = -padX, maxCx = map.width * ts - vw + padX;
                    const float minCy = -padY, maxCy = map.height * ts - vh + padY;
                    const float cx = (minCx >= maxCx) ? (map.width * ts - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
                    const float cy = (minCy >= maxCy) ? (map.height * ts - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
                    editorHoverTileX = static_cast<int>(std::floor((lx / scale + cx) / ts));
                    editorHoverTileY = static_cast<int>(std::floor((ly / scale + cy) / ts));
                    if (editorStrokeActive && !editorUi.wantCaptureMouse() &&
                        mapEditor.tool != editor::MapEditorTool::RECTANGLE &&
                        mapEditor.apply(editorHoverTileX, editorHoverTileY, editorStrokeSecondary)) {
                        map = mapEditor.draft();
                        clearMinimap();
                    }
                }
                hoveredInvSlot = -1;
                if (inventoryOpen && pointInRect(lx, ly, invRect)) {
                    const float gridX = invRect.x + 16.0f;
                    const float gridY = invRect.y + 40.0f;
                    for (int i = 0; i < 20; ++i) {
                        const int col = i % 5;
                        const int row = i / 5;
                        const SDL_FRect sr{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                        if (pointInRect(lx, ly, sr)) {
                            hoveredInvSlot = invPage * 20 + i;
                            break;
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.which != SDL_TOUCH_MOUSEID && editorMode) {
                if (!editorUi.wantCaptureMouse() &&
                    (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT)) {
                    const float lx = ev.button.x * mouseToLogicalX;
                    const float ly = ev.button.y * mouseToLogicalY;
                    const float density = SDL_GetWindowDisplayScale(window);
                    const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
                    const float ts = static_cast<float>(std::max(1, map.tileSize));
                    const float vw = static_cast<float>(sw) / scale;
                    const float vh = static_cast<float>(sh) / scale;
                    const float padX = vw * 0.30f, padY = vh * 0.30f;
                    const float minCx = -padX, maxCx = map.width * ts - vw + padX;
                    const float minCy = -padY, maxCy = map.height * ts - vh + padY;
                    const float cx = (minCx >= maxCx) ? (map.width * ts - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
                    const float cy = (minCy >= maxCy) ? (map.height * ts - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
                    const int tx = static_cast<int>(std::floor((lx / scale + cx) / ts));
                    const int ty = static_cast<int>(std::floor((ly / scale + cy) / ts));
                    editorHoverTileX = tx;
                    editorHoverTileY = ty;
                    const bool sec = (ev.button.button == SDL_BUTTON_RIGHT);
                    if (mapEditor.tool == editor::MapEditorTool::EVENT) {
                        if (!sec) openOrCreateEventAtTile(map.id, tx, ty);
                    } else if (mapEditor.tool == editor::MapEditorTool::RECTANGLE) {
                        mapEditor.beginRect(tx, ty, sec);
                    } else {
                        editorStrokeActive = true;
                        editorStrokeSecondary = sec;
                        mapEditor.beginStroke();
                        if (mapEditor.apply(tx, ty, sec)) {
                            map = mapEditor.draft();
                            clearMinimap();
                        }
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.which != SDL_TOUCH_MOUSEID && editorMode) {
                if (mapEditor.hasRectAnchor()) {
                    if (mapEditor.finishRect(editorHoverTileX, editorHoverTileY)) {
                        map = mapEditor.draft();
                        clearMinimap();
                    }
                }
                if (editorStrokeActive) {
                    mapEditor.endStroke();
                    editorStrokeActive = false;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID && !editorMode) {
                lmbAttackHeld = false;
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && worldState.activePluginWindow.has_value()) {
                if (isGateUi) {
                    gateWordScroll = std::clamp(gateWordScroll - ev.wheel.y * 42.0f, 0.0f, gateLayout.maxScroll);
                } else if (isForgeUi) {
                    forgeGearScroll = std::clamp(forgeGearScroll - ev.wheel.y * 42.0f, 0.0f, forgeLayout.maxScroll);
                } else {
                    pluginScroll = std::clamp(pluginScroll - ev.wheel.y * ui::kPwScrollStep, 0.0f, plugLayout.maxScroll);
                }
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && chatExpanded) {
                const int maxLines = touchControlsVisible ? 8 : 12;
                const int maxOff = std::max(0, static_cast<int>(worldState.chatLog.size()) - maxLines);
                chatScrollOffset = std::clamp(chatScrollOffset + (ev.wheel.y > 0.0f ? 2 : -2), 0, maxOff);
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && !modalOpen && !editorMode) {
                const int delta = (ev.wheel.y > 0.0f) ? 1 : (ev.wheel.y < 0.0f ? -1 : 0);
                if (delta != 0) {
                    const int current = core::WorldZoom::resolve(zoomSetting, sw, sh, SDL_GetWindowDisplayScale(window));
                    zoomSetting = core::WorldZoom::step(current, delta);
                    savePersistedSettings();
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                const float lx = ev.button.x * mouseToLogicalX;
                const float ly = ev.button.y * mouseToLogicalY;
                if (handlePluginCanvasPointer(tf, 0, lx, ly)) {
                    // Retained canvas node captured pointer down.
                } else {
                    tickHandleWorldTap(tf, lx, ly, true);
                    if (touchControlsVisible) {
                        touchHoldActive = true;
                        touchHoldStartMs = nowMs;
                        touchHoldX = lx;
                        touchHoldY = ly;
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT && ev.button.which != SDL_TOUCH_MOUSEID) {
                const float lx = ev.button.x * mouseToLogicalX;
                const float ly = ev.button.y * mouseToLogicalY;
                handlePluginCanvasPointer(tf, 2, lx, ly);
                touchHoldActive = false;
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_RIGHT && ev.button.which != SDL_TOUCH_MOUSEID) {
                const float lx = ev.button.x * mouseToLogicalX;
                const float ly = ev.button.y * mouseToLogicalY;
                if (!modalOpen && !editorMode && cameraTilt != 0 && !game.cameraLock) {
                    rmbCamDown = true;
                    rmbCamDragging = false;
                    rmbCamDownX = rmbCamLastX = lx;
                    rmbCamDownY = rmbCamLastY = ly;
                } else if (game.actionCombat && !modalOpen && !editorMode) {
                    float wx = 0.0f, wy = 0.0f;
                    if (screenToWorldPx(lx, ly, sw, sh, wx, wy)) {
                        triggerActionToken("RMB", nowMs, 0, &wx, &wy);
                    } else {
                        triggerActionToken("RMB", nowMs);
                    }
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_RIGHT && ev.button.which != SDL_TOUCH_MOUSEID) {
                if (rmbCamDown) {
                    if (!rmbCamDragging && game.actionCombat && !modalOpen && !editorMode) {
                        const float lx = ev.button.x * mouseToLogicalX;
                        const float ly = ev.button.y * mouseToLogicalY;
                        float wx = 0.0f, wy = 0.0f;
                        if (screenToWorldPx(lx, ly, sw, sh, wx, wy)) {
                            triggerActionToken("RMB", nowMs, 0, &wx, &wy);
                        } else {
                            triggerActionToken("RMB", nowMs);
                        }
                    }
                    if (rmbCamDragging) {
                        endCameraTiltDrag();
                    }
                    rmbCamDown = false;
                    rmbCamDragging = false;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_MIDDLE && ev.button.which != SDL_TOUCH_MOUSEID) {
                if (!modalOpen && !editorMode && cameraTilt != 0 && !game.cameraLock) {
                    const float lx = ev.button.x * mouseToLogicalX;
                    const float ly = ev.button.y * mouseToLogicalY;
                    mmbCamDown = true;
                    mmbCamDragging = false;
                    mmbCamDownX = mmbCamLastX = lx;
                    mmbCamDownY = mmbCamLastY = ly;
                }
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_MIDDLE && ev.button.which != SDL_TOUCH_MOUSEID) {
                if (mmbCamDown) {
                    if (mmbCamDragging) {
                        endCameraTiltDrag();
                    } else if (!modalOpen && !editorMode && cameraTilt != 0) {
                        if (selectedTargetId.empty()) cycleHostileTarget();
                        else lockOnCamEnabled = !lockOnCamEnabled;
                        if (!selectedTargetId.empty() && lockOnCamEnabled == false && !mmbCamDragging) {
                            // Keep toggled state when target already existed; enable when newly cycled.
                        }
                    }
                }
                mmbCamDown = false;
                mmbCamDragging = false;
            } else {
                tickHandleEventRest(tf, ev);
            }
    }
}
