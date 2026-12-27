#include "app/TickFrame.hpp"

void AppContext::tickRenderMenus(TickFrame& tf) {
    auto& pw = tf.pw; (void)pw;
    auto& ph = tf.ph; (void)ph;
    auto& loginW = tf.loginW; (void)loginW;
    auto& loginH = tf.loginH; (void)loginH;
    auto& loginX = tf.loginX; (void)loginX;
    auto& loginY = tf.loginY; (void)loginY;
    auto& serverBoxRect = tf.serverBoxRect; (void)serverBoxRect;
    auto& tlsBtnRect = tf.tlsBtnRect; (void)tlsBtnRect;
    auto& userBoxRect = tf.userBoxRect; (void)userBoxRect;
    auto& passBoxRect = tf.passBoxRect; (void)passBoxRect;
    auto& connectBtnRect = tf.connectBtnRect; (void)connectBtnRect;
    auto& statusBoxRect = tf.statusBoxRect; (void)statusBoxRect;
    auto& statusBackBtnRect = tf.statusBackBtnRect; (void)statusBackBtnRect;
    auto& panelW = tf.panelW; (void)panelW;
    auto& panelH = tf.panelH; (void)panelH;
    auto& panelX = tf.panelX; (void)panelX;
    auto& panelY = tf.panelY; (void)panelY;
    auto& compactForm = tf.compactForm; (void)compactForm;
    auto& leftRect = tf.leftRect; (void)leftRect;
    auto& rightRect = tf.rightRect; (void)rightRect;
    auto& playBtnRect = tf.playBtnRect; (void)playBtnRect;
    auto& newBtnRect = tf.newBtnRect; (void)newBtnRect;
    auto& deleteBtnRect = tf.deleteBtnRect; (void)deleteBtnRect;
    auto& createBtnRect = tf.createBtnRect; (void)createBtnRect;
    auto& nameBoxRect = tf.nameBoxRect; (void)nameBoxRect;
    auto& createRowH = tf.createRowH; (void)createRowH;
    auto& createBtnH = tf.createBtnH; (void)createBtnH;
    auto& randomizeBtnRect = tf.randomizeBtnRect; (void)randomizeBtnRect;
    auto createColX = [&](int row) -> float { return tf_createColX(tf, row); };
    auto createRowY = [&](int row) -> float { return tf_createRowY(tf, row); };
    auto createPrevRect = [&](int row) -> SDL_FRect { return tf_createPrevRect(tf, row); };
    auto createNextRect = [&](int row) -> SDL_FRect { return tf_createNextRect(tf, row); };
    auto createPreviewRect = [&](float cellW, float cellH) -> SDL_FRect { return tf_createPreviewRect(tf, cellW, cellH); };
    auto centred = [&](const SDL_FRect& r, const std::string& text) {
        drawScaledDebugText(renderer, r.x + (r.w - measureUiText(text)) * 0.5f, r.y + (r.h - 10.0f) * 0.5f, 1.0f, text);
    };
    const bool tactical = render::ui::skinMode() == render::ui::SkinMode::Tactical;
    auto rule = [&]() { // the line under a title
        if (tactical) SDL_SetRenderDrawColor(renderer, 255, 94, 26, 235);
        else SDL_SetRenderDrawColor(renderer, 212, 174, 96, 210);
    };

        if (screen == ClientScreen::LOGIN) {
            drawPanel(renderer, SDL_FRect{loginX, loginY, loginW, loginH}, 22, 27, 39, 245);
            rule();
            SDL_RenderLine(renderer, loginX + 18.0f, loginY + 42.0f, loginX + loginW - 18.0f, loginY + 42.0f);
            SDL_SetRenderDrawColor(renderer, 235, 240, 250, 255);
            drawScaledDebugText(renderer, loginX + 18.0f, loginY + 14.0f, 1.8f, tr("Morgana Realms - Connect"));

            if (tf.loginTabConnectRect.w > 0.0f) {
                const bool onLocal = (localHostUi.loginTab == 1);
                drawPanel(renderer, tf.loginTabConnectRect, !onLocal ? 48 : 26, !onLocal ? 74 : 32, !onLocal ? 112 : 48, 245);
                drawPanel(renderer, tf.loginTabLocalRect, onLocal ? 48 : 26, onLocal ? 74 : 32, onLocal ? 112 : 48, 245);
                SDL_SetRenderDrawColor(renderer, !onLocal ? 255 : 175, !onLocal ? 250 : 192, !onLocal ? 235 : 220, 255);
                const std::string tConn = tr("Connect");
                drawScaledDebugText(renderer, tf.loginTabConnectRect.x + (tf.loginTabConnectRect.w - measureUiText(tConn)) * 0.5f, tf.loginTabConnectRect.y + 6.0f, 1.0f, tConn);
                SDL_SetRenderDrawColor(renderer, onLocal ? 255 : 175, onLocal ? 250 : 192, onLocal ? 235 : 220, 255);
                const std::string tLocal = tr("Local Worlds");
                drawScaledDebugText(renderer, tf.loginTabLocalRect.x + (tf.loginTabLocalRect.w - measureUiText(tLocal)) * 0.5f, tf.loginTabLocalRect.y + 6.0f, 1.0f, tLocal);
                if (onLocal) {
                    renderLocalWorldsTab(tf);
                    return;
                }
            }

            const bool caretOn = ((SDL_GetTicks() / 500) % 2 == 0);
            auto drawLoginField = [&](int idx, const SDL_FRect& r, const std::string& label, const std::string& val, const std::string& placeholder, bool masked) {
                SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
                drawScaledDebugText(renderer, r.x, r.y - 16.0f, 1.0f, label);
                if (loginFocus == idx) {
                    drawPanel(renderer, SDL_FRect{r.x - 2.0f, r.y - 2.0f, r.w + 4.0f, r.h + 4.0f}, 90, 140, 220, 255);
                }
                drawPanel(renderer, r, 12, 15, 24, 255);
                std::string shown = masked ? std::string(val.size(), '*') : val;
                const int maxChars = std::max(8, static_cast<int>((r.w - 18.0f) / 8.0f));
                if (static_cast<int>(shown.size()) > maxChars) {
                    shown = shown.substr(shown.size() - static_cast<std::size_t>(maxChars));
                }
                if (shown.empty() && loginFocus != idx) {
                    SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
                    drawScaledDebugText(renderer, r.x + 8.0f, r.y + 10.0f, 1.0f, placeholder);
                } else {
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 8.0f, r.y + 10.0f, 1.0f, shown + ((loginFocus == idx && caretOn) ? "_" : ""));
                }
            };

            drawLoginField(0, serverBoxRect, tr("Server (host:port)"), loginServer, "127.0.0.1:7002", false);
            drawPanel(renderer, tlsBtnRect, loginTls ? 44 : 34, loginTls ? 105 : 46, loginTls ? 82 : 70, 245);
            SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
            drawScaledDebugText(renderer, tlsBtnRect.x + 12.0f, tlsBtnRect.y + 10.0f, 1.0f, loginTls ? tr("TLS: ON") : tr("TLS: OFF"));

            drawLoginField(1, userBoxRect, tr("Username"), loginUser, tr("Admin"), false);
            drawLoginField(2, passBoxRect, tr("Password"), loginPass, tr("(optional / password)"), true);

            drawPanel(renderer, connectBtnRect, 40, 118, 76, 245);
            SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
            const std::string connectLbl = tr("Connect");
            const float connectLblW = measureUiText(connectLbl);
            drawScaledDebugText(renderer, connectBtnRect.x + (connectBtnRect.w - connectLblW) * 0.5f, connectBtnRect.y + 12.0f, 1.0f, connectLbl);

            if (!statusBanner.empty()) {
                SDL_SetRenderDrawColor(renderer, 255, 150, 120, 255);
                const std::string msg = statusBanner.size() > 54 ? (clipChars(statusBanner, 51) + "...") : statusBanner;
                drawScaledDebugText(renderer, loginX + 18.0f, loginY + loginH - 22.0f, 1.0f, msg);
            }
        } else if (screen == ClientScreen::CONNECTING || screen == ClientScreen::AUTH_FAILED) {
            drawPanel(renderer, statusBoxRect, 24, 30, 44, 240);
            SDL_SetRenderDrawColor(renderer, screen == ClientScreen::AUTH_FAILED ? 255 : 220, screen == ClientScreen::AUTH_FAILED ? 110 : 230, 120, 255);
            drawScaledDebugText(
                renderer,
                statusBoxRect.x + 24.0f,
                statusBoxRect.y + 28.0f,
                2.0f,
                screen == ClientScreen::AUTH_FAILED ? tr("Connection / Auth Failed") : tr("Connecting to Realm...")
            );
            SDL_SetRenderDrawColor(renderer, 225, 232, 244, 255);
            const std::string shownBanner = statusBanner.size() > 68 ? (clipChars(statusBanner, 65) + "...") : statusBanner;
            drawScaledDebugText(renderer, statusBoxRect.x + 24.0f, statusBoxRect.y + 84.0f, 1.0f, shownBanner);
            SDL_SetRenderDrawColor(renderer, 150, 166, 194, 255);
            drawScaledDebugText(renderer, statusBoxRect.x + 24.0f, statusBoxRect.y + statusBoxRect.h - 36.0f, 1.0f,
#ifdef __EMSCRIPTEN__
                tr("Press ESC to exit")
#else
                tr("Esc: Back to Login")
#endif
            );
#ifndef __EMSCRIPTEN__
            drawPanel(renderer, statusBackBtnRect, 45, 64, 96, 245);
            SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
            drawScaledDebugText(renderer, statusBackBtnRect.x + 22.0f, statusBackBtnRect.y + 10.0f, 1.0f,
                screen == ClientScreen::CONNECTING ? tr("Cancel") : tr("Back to Login"));
#endif
        } else if (screen == ClientScreen::CHARACTER_SELECT) {
            drawPanel(renderer, SDL_FRect{panelX, panelY, panelW, panelH}, 22, 27, 39, 245);
            rule();
            SDL_RenderLine(renderer, panelX + 24.0f, panelY + 46.0f, panelX + panelW - 24.0f, panelY + 46.0f);
            SDL_SetRenderDrawColor(renderer, 235, 240, 250, 255);
            {
                std::string csTitle = game.name.empty() ? tr("Character Select") : trf("{game} - Character Select", {{"game", game.name}});
                const float maxTitleW = std::max(80.0f, panelW - 132.0f);
                float tScale = 2.0f;
                const float baseW = measureUiText(csTitle);
                if (baseW * 2.0f > maxTitleW) tScale = (baseW * 1.4f <= maxTitleW) ? 1.4f : 1.0f;
                if (measureUiText(csTitle) * tScale > maxTitleW) {
                    while (csTitle.size() > 6 && measureUiText(csTitle + "...") * tScale > maxTitleW) {
                        i18n::utf8::popBack(csTitle);
                    }
                    csTitle += "...";
                }
                const float titleY = panelY + (46.0f - 10.0f * tScale) * 0.5f;
                drawScaledDebugText(renderer, panelX + 24.0f, titleY, tScale, csTitle);
            }
            drawPanel(renderer, tf.charSelectBackBtnRect, 45, 64, 96, 245);
            SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
            centred(tf.charSelectBackBtnRect, tr("Back"));
            SDL_SetRenderDrawColor(renderer, 155, 175, 205, 255);
            drawScaledDebugText(
                renderer,
                panelX + 24.0f,
                panelY + 52.0f,
                1.0f,
                trf("Account: {username}{statusBanner}", {{"username", username}, {"statusBanner", (statusBanner.empty() ? "" : ("   |   " + statusBanner))}})
            );

            if (!compactForm) drawPanel(renderer, leftRect, 16, 20, 30, 230);
            if (compactForm) {
                // The compact creation form uses the whole width; the character list returns on Cancel.
            } else if (charList.characters.empty()) {
                SDL_SetRenderDrawColor(renderer, 170, 185, 210, 255);
                drawScaledDebugText(renderer, leftRect.x + 18.0f, leftRect.y + 24.0f, 1.0f, tr("No characters yet."));
            } else {
                for (int i = 0; i < static_cast<int>(charList.characters.size()); ++i) {
                    const auto& c = charList.characters[static_cast<std::size_t>(i)];
                    const bool sel = (i == selectedCharIdx && !creatingChar);
                    SDL_FRect rowRect{leftRect.x + 8.0f, leftRect.y + 8.0f + i * 52.0f, leftRect.w - 16.0f, 44.0f};
                    drawPanel(renderer, rowRect, sel ? 48 : 26, sel ? 68 : 32, sel ? 105 : 46, 240);
                    if (sel && tactical) {
                        const SDL_FRect mark{rowRect.x + 1.0f, rowRect.y + 8.0f, 3.0f, rowRect.h - 10.0f};
                        SDL_SetRenderDrawColor(renderer, 255, 94, 26, 255);
                        SDL_RenderFillRect(renderer, &mark);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 245, 255, 255);
                    drawScaledDebugText(renderer, rowRect.x + 12.0f, rowRect.y + 10.0f, 1.0f, c.name);
                    SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
                    drawScaledDebugText(
                        renderer,
                        rowRect.x + 12.0f,
                        rowRect.y + 26.0f,
                        1.0f,
                        trf("Lv.{c} {className}", {{"c", std::to_string(c.level)}, {"className", c.className}})
                    );
                }
            }

            if (!charList.characters.empty() && !creatingChar) {
                drawPanel(renderer, playBtnRect, 40, 110, 72, 245);
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                centred(playBtnRect, touchControlsVisible ? tr("Play") : tr("Play (Enter)"));

                const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                const bool confirmingDel = (confirmDeleteCharId == charList.characters[static_cast<std::size_t>(idx)].id);
                drawPanel(renderer, deleteBtnRect, confirmingDel ? 178 : 96, confirmingDel ? 36 : 34, confirmingDel ? 46 : 42, 245);
                SDL_SetRenderDrawColor(renderer, 255, 228, 228, 255);
                centred(deleteBtnRect, confirmingDel ? tr("Confirm Del?") : tr("Delete"));
            }
            if (!creatingChar || !charList.characters.empty()) {
                drawPanel(renderer, newBtnRect, 45, 64, 96, 245);
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                centred(newBtnRect, creatingChar ? tr("Cancel") : (touchControlsVisible ? tr("+ New") : tr("+ New (N)")));
            }

            drawPanel(renderer, rightRect, 16, 20, 30, 230);

            if (creatingChar) {
                SDL_SetRenderDrawColor(renderer, 235, 240, 255, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 14.0f, 1.0f, tr("Create New Character"));

                // Name box: click to type. Shows a caret while it has the keyboard.
                if (nameFocused) {
                    drawPanel(renderer, SDL_FRect{nameBoxRect.x - 2.0f, nameBoxRect.y - 2.0f, nameBoxRect.w + 4.0f, nameBoxRect.h + 4.0f}, 90, 140, 220, 255);
                }
                drawPanel(renderer, nameBoxRect, 12, 15, 24, 255);
                const bool caretOn = nameFocused && ((SDL_GetTicks() / 500) % 2 == 0);
                if (newCharName.empty()) {
                    SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
                    drawScaledDebugText(renderer, nameBoxRect.x + 8.0f, nameBoxRect.y + 11.0f, 1.0f,
                        (caretOn ? "_" : "") + tr("Character name..."));
                } else {
                    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
                    drawScaledDebugText(renderer, nameBoxRect.x + 8.0f, nameBoxRect.y + 11.0f, 1.0f, newCharName + (caretOn ? "_" : ""));
                }
#ifdef __EMSCRIPTEN__
                // Tell the page where the name box is (the layout changes when the form opens or the window
                // resizes), so a tap on it can open the page's text box inside the tap itself: phones only
                // show their keyboard for a text box focused during the user's own gesture.
                EM_ASM({ window.__morganaNameBoxState?.(1, $0, $1, $2, $3, UTF8ToString($4)); },
                    nameBoxRect.x, nameBoxRect.y, nameBoxRect.w, nameBoxRect.h, newCharName.c_str());
                nameBoxPublished = true;
#endif

                // Class and look: "Label   <  value  >".
                for (int row = 0; row < kCreateRows; ++row) {
                    const auto [label, value] = createRowText(row);
                    if (label.empty()) continue;
                    const float ry = createRowY(row);
                    const bool gpRowFocused = gamepadActive && (focusedCreateRow == row);
                    SDL_SetRenderDrawColor(renderer, gpRowFocused ? 250 : 185, gpRowFocused ? 215 : 205, gpRowFocused ? 110 : 235, 255);
                    const float textY = ry + (createBtnH - 8.0f) * 0.5f;
                    drawScaledDebugText(renderer, createColX(row), textY, 1.0f, label);
                    const SDL_FRect prevR = createPrevRect(row);
                    const SDL_FRect nextR = createNextRect(row);
                    drawPanel(renderer, prevR, gpRowFocused ? 52 : 34, gpRowFocused ? 68 : 48, gpRowFocused ? 104 : 74, 235);
                    drawPanel(renderer, nextR, gpRowFocused ? 52 : 34, gpRowFocused ? 68 : 48, gpRowFocused ? 104 : 74, 235);
                    if (gpRowFocused) {
                        const SDL_FRect rowFocusR{createColX(row) - 4.0f, ry - 1.0f, (nextR.x + nextR.w) - createColX(row) + 8.0f, createBtnH + 2.0f};
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 235);
                        SDL_RenderRect(renderer, &rowFocusR);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, prevR.x + 9.0f, textY, 1.0f, "<");
                    drawScaledDebugText(renderer, nextR.x + 9.0f, textY, 1.0f, ">");
                    const float valueW = nextR.x - (prevR.x + prevR.w);
                    const std::string shown = value.size() > 13 ? clipChars(value, 12) + "." : value;
                    const float tx = prevR.x + prevR.w + (valueW - measureUiText(shown)) * 0.5f;
                    drawScaledDebugText(renderer, tx, textY, 1.0f, shown);
                }
                // What the class is about, in as many lines as fit between the rows and the button (or the panel's end).
                float infoY = 0.0f;
                for (int row = 0; row < kCreateRows; ++row) {
                    if (!createRowText(row).first.empty()) infoY = std::max(infoY, createRowY(row) + createBtnH + 12.0f);
                }
                float infoEnd = rightRect.y + rightRect.h - (compactForm ? 10.0f : 24.0f);
                if (createBtnRect.y > infoY && createBtnRect.x < rightRect.x + rightRect.w) infoEnd = std::min(infoEnd, createBtnRect.y - 4.0f);
                float descWrapW = rightRect.w - 32.0f;
                const SDL_FRect previewDst = createPreviewRect(static_cast<float>(game.sprites.cellWidth), static_cast<float>(game.sprites.cellHeight));
                if (previewDst.y + previewDst.h > infoY && previewDst.x > rightRect.x + 120.0f && previewDst.y < infoEnd) {
                    descWrapW = std::max(120.0f, previewDst.x - rightRect.x - 24.0f);
                }
                if (!charList.classes.empty()) {
                    const int cIdx = std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1);
                    SDL_SetRenderDrawColor(renderer, 185, 206, 235, 255);
                    for (const auto& line : ui::wrapText(i18n::localizer().localizeContent(charList.classes[static_cast<std::size_t>(cIdx)].description),
                                                         descWrapW, [&](const std::string& t) { return measureUiText(t); })) {
                        if (infoY + 14.0f > infoEnd) break;
                        drawScaledDebugText(renderer, rightRect.x + 16.0f, infoY, 1.0f, line);
                        infoY += 16.0f;
                    }
                }
                if (!compactForm) {
                    SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
                    const float hintY = std::min(rightRect.y + rightRect.h - 18.0f, std::max(infoY + 2.0f, rightRect.y + 76.0f + kCreateRows * createRowH + 10.0f));
                    drawScaledDebugText(renderer, rightRect.x + 16.0f, hintY, 1.0f,
                        charList.characters.empty() ? tr("Enter: create") : tr("Enter: create   Esc: back"));
                }

                drawPanel(renderer, createBtnRect, 48, 120, 80, 245);
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                centred(createBtnRect, tr("Create Character"));
                if (appearanceCatalog.has_value()) {
                    drawPanel(renderer, randomizeBtnRect, 45, 64, 96, 245);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    centred(randomizeBtnRect, tr("Randomize"));
                }
            } else if (!touchControlsVisible) {
                SDL_SetRenderDrawColor(renderer, 150, 166, 190, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 16.0f, 1.0f, tr("Up/Down: Select   Enter: Play"));
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + 36.0f, 1.0f, tr("N: Create Character   Esc: Quit"));
            }

            // The selected character stands at the bottom of the info panel, under its class blurb: as large as fits
            // (half steps from 1.5x to 3x so pixels stay even).
            // Where there is no room under the text (a phone held sideways) it stands beside it instead, and the text
            // keeps to the left of it.
            const float textTop = touchControlsVisible ? 16.0f : 68.0f;
            const float previewRoom = rightRect.h - textTop - 104.0f;
            const float spriteH = static_cast<float>(std::max(16, game.sprites.cellHeight));
            const bool previewBeside = previewRoom < spriteH * 1.5f;
            const float besideW = previewBeside ? static_cast<float>(game.sprites.cellWidth) * 1.5f + 12.0f : 0.0f;
            auto selectPreviewRect = [&](float cellW, float cellH) {
                if (previewBeside) {
                    const float scale = std::clamp(std::floor(std::max(1.0f, rightRect.h - 24.0f) / std::max(1.0f, cellH) * 2.0f) * 0.5f, 1.0f, 1.5f);
                    return SDL_FRect{rightRect.x + rightRect.w - cellW * scale - 10.0f, rightRect.y + rightRect.h - cellH * scale - 14.0f, cellW * scale, cellH * scale};
                }
                const float scale = std::clamp(std::floor(previewRoom / cellH * 2.0f) * 0.5f, 1.0f, 3.0f);
                const float w = cellW * scale, h = cellH * scale;
                return SDL_FRect{rightRect.x + (rightRect.w - w) * 0.5f, rightRect.y + rightRect.h - h - 10.0f, w, h};
            };
            auto stage = [&](const SDL_FRect& body) { // the lit pad the character stands on
                if (!tactical || creatingChar) return;
                const float cx = body.x + body.w * 0.5f, cy = body.y + body.h - 5.0f;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                for (int ring = 0; ring < 3; ++ring) {
                    const float rx = body.w * (0.40f + 0.10f * static_cast<float>(ring)), ry = rx * 0.30f;
                    SDL_SetRenderDrawColor(renderer, ring == 1 ? 255 : 120, ring == 1 ? 94 : 134, ring == 1 ? 26 : 154, ring == 1 ? 210 : 90);
                    for (int i = 0; i < 40; ++i) {
                        const float a0 = static_cast<float>(i) * 0.1570796f, a1 = static_cast<float>(i + 1) * 0.1570796f;
                        SDL_RenderLine(renderer, cx + std::cos(a0) * rx, cy + std::sin(a0) * ry, cx + std::cos(a1) * rx, cy + std::sin(a1) * ry);
                    }
                }
            };
            const std::vector<protocol::PaperdollLayer>* previewLayers = &localBaseLayers;
            int previewSpriteFallback = 0;
            int previewBodySprite = 0;
            std::string previewSlotTag = "draft";
            if (!creatingChar && !charList.characters.empty()) {
                const int sIdx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
                const auto& selSlot = charList.characters[static_cast<std::size_t>(sIdx)];
                SDL_SetRenderDrawColor(renderer, 235, 240, 255, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + textTop, 1.0f, selSlot.name);
                SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
                drawScaledDebugText(renderer, rightRect.x + 16.0f, rightRect.y + textTop + 20.0f, 1.0f, trf("Lv.{selSlot} {className}", {{"selSlot", std::to_string(selSlot.level)}, {"className", selSlot.className}}));
                if (auto cit = cachedCharLayers.find(selSlot.id); cit != cachedCharLayers.end() && !cit->second.empty()) {
                    previewLayers = &cit->second;
                    previewBodySprite = selSlot.spriteId;
                    previewSlotTag = "cached:" + selSlot.id + ":" + std::to_string(selSlot.spriteId);
                } else if (selSlot.spriteId > 0 && assets->getSpriteSheet(selSlot.spriteId) != nullptr) {
                    previewSpriteFallback = selSlot.spriteId;
                    previewSlotTag = "sprite:" + selSlot.id + ":" + std::to_string(selSlot.spriteId);
                }
                // The class blurb under the name, wrapped to the panel, so picking a character says what it plays like.
                for (const auto& cs : charList.classes) {
                    if (cs.id != selSlot.classId || cs.description.empty()) continue;
                    SDL_SetRenderDrawColor(renderer, 150, 170, 200, 255);
                    const float wrapW = std::max(90.0f, rightRect.w - 32.0f - besideW);
                    const int maxLines = previewBeside ? std::max(3, static_cast<int>((rightRect.h - textTop - 52.0f) / 16.0f)) : 3;
                    std::istringstream words(cs.description);
                    std::string word, line;
                    float ly = rightRect.y + textTop + 42.0f;
                    int lines = 0;
                    while (lines < maxLines && words >> word) {
                        if (!line.empty() && measureUiText(line + " " + word) > wrapW) {
                            drawScaledDebugText(renderer, rightRect.x + 16.0f, ly, 1.0f, line);
                            ly += 16.0f;
                            ++lines;
                            line.clear();
                        }
                        line += (line.empty() ? "" : " ") + word;
                    }
                    if (!line.empty() && lines < maxLines) drawScaledDebugText(renderer, rightRect.x + 16.0f, ly, 1.0f, line);
                    break;
                }
            } else if (creatingChar && localBaseLayers.empty() && !charList.classes.empty()) {
                // No appearance options (the game gives each class its own body): show the chosen class's sprite.
                const auto& cs = charList.classes[static_cast<std::size_t>(
                    std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1))];
                if (cs.spriteId > 0 && assets->getSpriteSheet(cs.spriteId) != nullptr) {
                    previewSpriteFallback = cs.spriteId;
                    previewSlotTag = "class:" + std::to_string(cs.id) + ":" + std::to_string(cs.spriteId);
                }
            }

            if (previewSpriteFallback > 0) {
                if (!previewTex || previewKey != previewSlotTag) {
                    clearPreview();
                    previewKey = previewSlotTag;
                    if (const auto* sheet = assets->getSpriteSheet(previewSpriteFallback)) {
                        const int cw = std::min(game.sprites.cellWidth, sheet->width);
                        const int ch = std::min(game.sprites.cellHeight, sheet->height);
                        const auto frame = sheet->crop(0, 0, cw, ch);
                        previewTex = assets->createNearestTexture(frame);
                    }
                }
                if (previewTex) {
                    const float pw = static_cast<float>(game.sprites.cellWidth) * 2.0f;
                    const float ph = static_cast<float>(game.sprites.cellHeight) * 2.0f;
                    SDL_FRect dst = creatingChar ? createPreviewRect(pw * 0.5f, ph * 0.5f) : selectPreviewRect(pw * 0.5f, ph * 0.5f);
                    stage(dst);
                    SDL_RenderTexture(renderer, previewTex, nullptr, &dst);
                }
            } else if (!previewLayers->empty()) {
                std::ostringstream keySs;
                keySs << previewSlotTag << '|';
                for (const auto& l : *previewLayers) {
                    keySs << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
                }
                if (!previewTex || previewKey != keySs.str()) {
                    clearPreview();
                    previewKey = keySs.str();
                    const auto composed = render::PaperdollComposer::resolveCharacterLayers(
                        *previewLayers, {}, protocol::Direction::DOWN
                    );
                    const auto frame = render::PaperdollComposer::composeCell(
                        composed, protocol::Direction::DOWN, game.sprites.cellWidth, game.sprites.cellHeight, 0, 0,
                        [this, previewBodySprite](int id) { return assets->getPaperdollSheet(id, previewBodySprite); },
                        previewBodySprite > 0 ? assets->getSpriteSheet(previewBodySprite) : nullptr
                    );
                    previewTex = assets->createNearestTexture(frame);
                }
                if (previewTex) {
                    const float pw = static_cast<float>(game.sprites.cellWidth) * 2.0f;
                    const float ph = static_cast<float>(game.sprites.cellHeight) * 2.0f;
                    SDL_FRect dst = creatingChar ? createPreviewRect(pw * 0.5f, ph * 0.5f) : selectPreviewRect(pw * 0.5f, ph * 0.5f);
                    stage(dst);
                    SDL_RenderTexture(renderer, previewTex, nullptr, &dst);
                }
            }
        }

}
