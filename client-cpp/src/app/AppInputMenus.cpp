#include "app/TickFrame.hpp"

void AppContext::tickHandleLoginTap(TickFrame& tf, float mx, float my) {
    auto& serverBoxRect = tf.serverBoxRect; (void)serverBoxRect;
    auto& tlsBtnRect = tf.tlsBtnRect; (void)tlsBtnRect;
    auto& userBoxRect = tf.userBoxRect; (void)userBoxRect;
    auto& passBoxRect = tf.passBoxRect; (void)passBoxRect;
    auto& connectBtnRect = tf.connectBtnRect; (void)connectBtnRect;
            if (tf.loginTabConnectRect.w > 0.0f) {
                if (pointInRect(mx, my, tf.loginTabConnectRect)) {
                    localHostUi.loginTab = 0;
                    localHostUi.nameFocused = false;
                    return;
                }
                if (pointInRect(mx, my, tf.loginTabLocalRect)) {
                    localHostUi.loginTab = 1;
                    loginFocus = -1;
                    refreshLocalWorlds();
                    return;
                }
                if (localHostUi.loginTab == 1) {
                    handleLocalWorldsTap(tf, mx, my);
                    return;
                }
            }
            if (pointInRect(mx, my, serverBoxRect)) {
                loginFocus = 0;
            } else if (pointInRect(mx, my, userBoxRect)) {
                loginFocus = 1;
            } else if (pointInRect(mx, my, passBoxRect)) {
                loginFocus = 2;
            } else if (pointInRect(mx, my, tlsBtnRect)) {
                loginTls = !loginTls;
            } else if (pointInRect(mx, my, connectBtnRect)) {
                loginFocus = -1;
                submitLogin();
            } else {
                loginFocus = -1;
            }
}

void AppContext::tickHandleCharSelectTap(TickFrame& tf, float mx, float my) {
    auto& leftRect = tf.leftRect; (void)leftRect;
    auto& playBtnRect = tf.playBtnRect; (void)playBtnRect;
    auto& newBtnRect = tf.newBtnRect; (void)newBtnRect;
    auto& deleteBtnRect = tf.deleteBtnRect; (void)deleteBtnRect;
    auto& createBtnRect = tf.createBtnRect; (void)createBtnRect;
    auto& nameBoxRect = tf.nameBoxRect; (void)nameBoxRect;
    auto& randomizeBtnRect = tf.randomizeBtnRect; (void)randomizeBtnRect;
    auto createPrevRect = [&](int row) -> SDL_FRect { return tf_createPrevRect(tf, row); };
    auto createNextRect = [&](int row) -> SDL_FRect { return tf_createNextRect(tf, row); };
            if (pointInRect(mx, my, tf.charSelectBackBtnRect)) {
                blurNameBox();
                ws.disconnect();
                online = false;
                statusBanner.clear();
                screen = ClientScreen::LOGIN;
                loginFocus = 2;
#ifdef __EMSCRIPTEN__
                EM_ASM({ window.__morganaOnLogout?.(); });
#endif
                return;
            }
            if (creatingChar) {
                if (pointInRect(mx, my, nameBoxRect)) {
                    focusNameBox(nameBoxRect);
                    return;
                }
                blurNameBox();
                for (int row = 0; row < kCreateRows; ++row) {
                    if (createRowText(row).first.empty()) continue;
                    if (pointInRect(mx, my, createPrevRect(row))) { cycleCreateRow(row, -1); return; }
                    if (pointInRect(mx, my, createNextRect(row))) { cycleCreateRow(row, +1); return; }
                }
                if (pointInRect(mx, my, createBtnRect)) { sendCreateCharacter(); return; }
                if (appearanceCatalog.has_value() && pointInRect(mx, my, randomizeBtnRect)) {
                    randomizeAppearance();
                    return;
                }
            }
            if (!charList.characters.empty()) {
                for (int i = 0; i < static_cast<int>(charList.characters.size()); ++i) {
                    SDL_FRect rowRect{leftRect.x + 8.0f, leftRect.y + 8.0f + i * 52.0f, leftRect.w - 16.0f, 44.0f};
                    if (pointInRect(mx, my, rowRect)) {
                        if (selectedCharIdx != i) confirmDeleteCharId.clear();
                        selectedCharIdx = i;
                        stopCreating();
                    }
                }
                if (!creatingChar && pointInRect(mx, my, playBtnRect)) {
                    sendChooseSelected();
                    return;
                }
                if (!creatingChar && pointInRect(mx, my, deleteBtnRect)) {
                    const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                    const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
                    if (confirmDeleteCharId == slot.id) {
                        sendDeleteSelected();
                    } else {
                        confirmDeleteCharId = slot.id;
                        statusBanner = trf("Tap Confirm Del? again to delete {slot} permanently.", {{"slot", slot.name}});
                    }
                    return;
                }
            }
            const bool canCreate = static_cast<int>(charList.characters.size()) < charList.maxCharacters;
            if (pointInRect(mx, my, newBtnRect)) {
                confirmDeleteCharId.clear();
                if (creatingChar) {
                    if (!charList.characters.empty()) stopCreating();
                } else if (canCreate) {
                    startCreating();
                    focusNameBox(nameBoxRect);
                } else {
                    statusBanner = tr("This account already has the most characters allowed.");
                }
            }
}

void AppContext::tickHandleLoginGamepad(TickFrame& tf, Uint8 btn) {

            if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                loginFocus = (loginFocus < 0) ? 2 : (loginFocus + 2) % 3;
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                loginFocus = (loginFocus < 0) ? 0 : (loginFocus + 1) % 3;
            } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH || btn == SDL_GAMEPAD_BUTTON_START) {
                loginFocus = -1;
                submitLogin();
            } else if (btn == SDL_GAMEPAD_BUTTON_NORTH) {
                startOffline();
            }
}

void AppContext::tickHandleCharSelectGamepad(TickFrame& tf, Uint8 btn) {
    auto& nowMs = tf.nowMs; (void)nowMs;
            if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                if (!creatingChar && !charList.characters.empty()) {
                    confirmDeleteCharId.clear();
                    deleteCharConfirmUntilMs = 0;
                    selectedCharIdx = (selectedCharIdx + static_cast<int>(charList.characters.size()) - 1) %
                        static_cast<int>(charList.characters.size());
                } else if (creatingChar) {
                    for (int step = 1; step <= kCreateRows; ++step) {
                        const int next = (focusedCreateRow - step + kCreateRows * 2) % kCreateRows;
                        if (!createRowText(next).first.empty()) { focusedCreateRow = next; break; }
                    }
                }
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                if (!creatingChar && !charList.characters.empty()) {
                    confirmDeleteCharId.clear();
                    deleteCharConfirmUntilMs = 0;
                    selectedCharIdx = (selectedCharIdx + 1) % static_cast<int>(charList.characters.size());
                } else if (creatingChar) {
                    for (int step = 1; step <= kCreateRows; ++step) {
                        const int next = (focusedCreateRow + step) % kCreateRows;
                        if (!createRowText(next).first.empty()) { focusedCreateRow = next; break; }
                    }
                }
            } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                if (creatingChar) sendCreateCharacter();
                else sendChooseSelected();
            } else if (btn == SDL_GAMEPAD_BUTTON_NORTH && !creatingChar &&
                       static_cast<int>(charList.characters.size()) < charList.maxCharacters) {
                confirmDeleteCharId.clear();
                deleteCharConfirmUntilMs = 0;
                focusedCreateRow = 0;
                startCreating();
            } else if (btn == SDL_GAMEPAD_BUTTON_WEST && !creatingChar && !charList.characters.empty()) {
                const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
                if (confirmDeleteCharId == slot.id && nowMs < deleteCharConfirmUntilMs) {
                    deleteCharConfirmUntilMs = 0;
                    sendDeleteSelected();
                } else {
                    confirmDeleteCharId = slot.id;
                    deleteCharConfirmUntilMs = nowMs + 3000ULL;
                    statusBanner = trf("Press X again to delete {slot}", {{"slot", slot.name}});
                }
            } else if (btn == SDL_GAMEPAD_BUTTON_EAST && creatingChar && !charList.characters.empty()) {
                stopCreating();
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT && creatingChar) {
                cycleCreateRow(focusedCreateRow, -1);
            } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT && creatingChar) {
                cycleCreateRow(focusedCreateRow, +1);
            }
}
