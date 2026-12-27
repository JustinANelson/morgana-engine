#include "app/TickFrame.hpp"

void AppContext::tickRenderChatCustom(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& craftOpen = tf.craftOpen; (void)craftOpen;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& modalEase = tf.modalEase; (void)modalEase;
    auto& unitFrameH = tf.unitFrameH; (void)unitFrameH;
    auto& hudLeft = tf.hudLeft; (void)hudLeft;
    auto& hudTop = tf.hudTop; (void)hudTop;
    auto& chatAllowed = tf.chatAllowed; (void)chatAllowed;
    auto& visibleChatIdx = tf.visibleChatIdx; (void)visibleChatIdx;
    auto& chatLines = tf.chatLines; (void)chatLines;
    auto& chatBottomInset = tf.chatBottomInset; (void)chatBottomInset;
    auto& chatBoxW = tf.chatBoxW; (void)chatBoxW;
    auto& chatHdrH = tf.chatHdrH; (void)chatHdrH;
    auto& chatBoxH = tf.chatBoxH; (void)chatBoxH;
    auto& chatX = tf.chatX; (void)chatX;
    auto& chatY = tf.chatY; (void)chatY;
    auto& showChatPanel = tf.showChatPanel; (void)showChatPanel;
    auto& longPressTipReady = tf.longPressTipReady; (void)longPressTipReady;
    auto& tipAnchorX = tf.tipAnchorX; (void)tipAnchorX;
    auto& tipAnchorY = tf.tipAnchorY; (void)tipAnchorY;
    auto& centerModal = tf.centerModal; (void)centerModal;
    auto& hoverTip = tf.hoverTip; (void)hoverTip;
            if (showChatPanel) {
                float boxAlphaF = 1.0f;
                if (ephemeralChat && !chatOpen && !chatExpanded && !visibleChatIdx.empty()) {
                    const auto& newest = worldState.chatLog[visibleChatIdx.back()];
                    const std::uint64_t age = (nowMs >= newest.receivedMs) ? (nowMs - newest.receivedMs) : 0ULL;
                    if (age > 6000ULL) boxAlphaF = std::clamp(static_cast<float>(8000ULL - age) / 2000.0f, 0.0f, 1.0f);
                }
                lastChatBoxRect = SDL_FRect{chatX, chatY, chatBoxW, chatBoxH};
                drawPanel(renderer, lastChatBoxRect, 8, 18, 34, static_cast<Uint8>((chatExpanded ? 230.0f : 195.0f) * boxAlphaF));
                if (chatExpanded) {
                    const float btnH = touchControlsVisible ? 34.0f : 24.0f;
                    const float btnW = touchControlsVisible ? 42.0f : 30.0f;
                    const float by = chatY + 4.0f;
                    chatCloseBtnRect = SDL_FRect{chatX + chatBoxW - btnW - 6.0f, by, btnW, btnH};
                    chatDownBtnRect = SDL_FRect{chatCloseBtnRect.x - btnW - 4.0f, by, btnW, btnH};
                    chatUpBtnRect = SDL_FRect{chatDownBtnRect.x - btnW - 4.0f, by, btnW, btnH};
                    const float sayW = touchControlsVisible ? 64.0f : 50.0f;
                    chatSayBtnRect = SDL_FRect{chatUpBtnRect.x - sayW - 6.0f, by, sayW, btnH};
                    SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                    drawScaledDebugText(renderer, chatX + 8.0f, by + (btnH - 8.0f) * 0.5f, 1.0f, tr("Chat"));
                    auto drawChatHdrBtn = [&](const SDL_FRect& r, const std::string& lbl, Uint8 br, Uint8 bg, Uint8 bb) {
                        drawPanel(renderer, r, br, bg, bb, 240);
                        SDL_SetRenderDrawColor(renderer, 238, 248, 255, 255);
                        const float tw = measureUiText(lbl);
                        drawScaledDebugText(renderer, r.x + (r.w - tw) * 0.5f, r.y + (r.h - 8.0f) * 0.5f, 1.0f, lbl);
                    };
                    drawChatHdrBtn(chatSayBtnRect, tr("Say"), 20, 92, 118);
                    drawChatHdrBtn(chatUpBtnRect, "^", 28, 44, 70);
                    drawChatHdrBtn(chatDownBtnRect, "v", 28, 44, 70);
                    drawChatHdrBtn(chatCloseBtnRect, "X", 92, 34, 44);
                } else {
                    const float eBtnW = touchControlsVisible ? 30.0f : 22.0f;
                    const float eBtnH = touchControlsVisible ? 24.0f : 18.0f;
                    chatExpandBtnRect = SDL_FRect{
                        lastChatBoxRect.x + lastChatBoxRect.w - eBtnW - 4.0f,
                        lastChatBoxRect.y + 4.0f,
                        eBtnW,
                        eBtnH
                    };
                    drawPanel(renderer, chatExpandBtnRect, 28, 52, 82, static_cast<Uint8>(225.0f * boxAlphaF));
                    SDL_SetRenderDrawColor(renderer, 224, 244, 255, static_cast<Uint8>(255.0f * boxAlphaF));
                    const float tw = 8.0f;
                    drawScaledDebugText(renderer,
                        chatExpandBtnRect.x + (chatExpandBtnRect.w - tw) * 0.5f,
                        chatExpandBtnRect.y + (chatExpandBtnRect.h - 8.0f) * 0.5f,
                        1.0f, "+");
                }
                int rowIdx = 0;
                const std::size_t maxChars = std::max<std::size_t>(24, static_cast<std::size_t>((chatBoxW - 18.0f) / 7.5f));
                for (const std::size_t idx : visibleChatIdx) {
                    const auto& entry = worldState.chatLog[idx];
                    float lineAlphaF = 1.0f;
                    if (ephemeralChat && !chatOpen && !chatExpanded) {
                        const std::uint64_t age = (nowMs >= entry.receivedMs) ? (nowMs - entry.receivedMs) : 0ULL;
                        if (age > 6000ULL) lineAlphaF = std::clamp(static_cast<float>(8000ULL - age) / 2000.0f, 0.0f, 1.0f);
                    }
                    std::string line = entry.sender.empty() ? entry.message : (entry.sender + ": " + entry.message);
                    if (line.size() > maxChars) line = line.substr(0, maxChars - 3) + "...";
                    Uint8 cr = 225, cg = 235, cb = 250;
                    parseHexColor(entry.colorHex, cr, cg, cb);
                    SDL_SetRenderDrawColor(renderer, cr, cg, cb, static_cast<Uint8>(255.0f * lineAlphaF));
                    drawScaledDebugText(renderer, chatX + 8.0f, chatY + chatHdrH + 8.0f + static_cast<float>(rowIdx) * 16.0f, 1.0f, line);
                    ++rowIdx;
                }
                if (chatOpen) {
                    SDL_SetRenderDrawColor(renderer, 255, 242, 170, 255);
                    drawScaledDebugText(
                        renderer,
                        chatX + 8.0f,
                        chatY + chatHdrH + 8.0f + static_cast<float>(chatLines) * 16.0f,
                        1.0f,
                        "[" + std::string(kChatChannels[chatChannelIdx % 4]) + "] > " + chatDraft + "_"
                    );
                } else if (!touchControlsVisible && !chatExpanded && !gamepadActive) {
                    SDL_SetRenderDrawColor(renderer, 140, 158, 188, static_cast<Uint8>(255.0f * boxAlphaF));
                    drawScaledDebugText(renderer, chatX + 8.0f, chatY + chatHdrH + 6.0f + static_cast<float>(chatLines) * 16.0f, 1.0f, tr("[Enter: Chat | E: Use | I: Bag | Ctrl: Atk]"));
                }
            } else if (chatAllowed && !modalOpen && touchControlsVisible && !characterOpen && !hudShowsAction("open:chat")) {
                if (portraitTouchLayout(sw, sh)) {
                    const SDL_FRect mmBox = minimapBoxRect(sw, sh);
                    const float padR = std::max(kHudMargin, lastSafeRight + 4.0f);
                    lastChatBoxRect = SDL_FRect{static_cast<float>(sw) - padR - 70.0f - 6.0f - 58.0f, mmBox.y + mmBox.h + 6.0f, 58.0f, 28.0f};
                    drawPanel(renderer, lastChatBoxRect, 8, 18, 34, 205);
                    SDL_SetRenderDrawColor(renderer, 103, 232, 249, 235);
                    const float cw = measureUiText(tr("Chat"));
                    drawScaledDebugText(renderer, lastChatBoxRect.x + (lastChatBoxRect.w - cw) * 0.5f, lastChatBoxRect.y + 9.0f, 1.0f, tr("Chat"));
                } else {
                    lastChatBoxRect = SDL_FRect{(static_cast<float>(sw) - 76.0f) * 0.5f, static_cast<float>(sh) - 34.0f - chatBottomInset, 76.0f, 34.0f};
                    drawPanel(renderer, lastChatBoxRect, 8, 18, 34, 205);
                    SDL_SetRenderDrawColor(renderer, 103, 232, 249, 235);
                    drawScaledDebugText(renderer, lastChatBoxRect.x + 22.0f, lastChatBoxRect.y + 12.0f, 1.0f, tr("Chat"));
                }
                chatExpandBtnRect = lastChatBoxRect; // a tap anywhere on it opens the log
            }


            longPressTipReady = touchControlsVisible && touchHoldActive && (nowMs >= touchHoldStartMs + 350ULL);
            tipAnchorX = touchControlsVisible ? touchHoldX : lastMouseX;
            tipAnchorY = touchControlsVisible ? touchHoldY : lastMouseY;
            // The game's own HUD (`hud` in game.json): its panels, readouts and buttons, over the built-in HUD.
            customHudLayout.clear();
            hudUnitFrameExtra = 0.0f;
            if (!game.hud.empty()) {
                const auto hudState = customHudState();
                const auto dpadHudBtns = (gamepadActive && !touchControlsVisible) ? visibleKeyboundHudButtons() : std::vector<int>{};
                // `unit_frame` panels hang under the status frame; the party frames and quest tracker move down for them.
                const ui::HudUnitFrameSpot frameSpot{
                    touchControlsVisible ? hudLeft : 10.0f,
                    (touchControlsVisible ? hudTop : 10.0f) + unitFrameH + (touchControlsVisible ? 3.0f : 4.0f)
                };
                customHudLayout = ui::layoutHud(game.hud, hudState, static_cast<float>(sw), static_cast<float>(sh), touchControlsVisible, frameSpot, hudKeepClear(sw, sh));
                hudUnitFrameExtra = ui::unitFramePanelsHeight(game.hud, customHudLayout, frameSpot);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                for (const auto& pl : customHudLayout) {
                    const auto& panelDef = game.hud.panels[static_cast<std::size_t>(pl.panelIndex)];
                    if (panelDef.background) {
                        drawPanel(renderer, SDL_FRect{pl.x, pl.y, pl.w, pl.h}, 12, 16, 26, 200);
                    }
                    for (const auto& w : pl.widgets) {
                        unsigned char cr = 0, cg = 0, cb = 0, ca = 255;
                        if (w.kind == ui::HudWidgetKind::READOUT) {
                            const auto& r = game.hud.readouts[static_cast<std::size_t>(w.index)];
                            const bool tinted = ui::parseColor(r.color, cr, cg, cb, ca);
                            if (!tinted) { cr = 120; cg = 180; cb = 255; }
                            if (r.style == "text") {
                                SDL_SetRenderDrawColor(renderer, tinted ? cr : 235, tinted ? cg : 240, tinted ? cb : 255, 255);
                                const std::string text = (r.label.empty() ? "" : r.label + " ") + ui::readoutText(r, hudState);
                                drawScaledDebugText(renderer, w.x, w.y + std::max(0.0f, (w.h - 12.0f) * 0.5f), 1.0f, text);
                                if ((!touchControlsVisible || longPressTipReady) && !r.tooltip.empty() && pointInRect(tipAnchorX, tipAnchorY, SDL_FRect{w.x, w.y, w.w, w.h})) {
                                    hoverTip.active = true;
                                    hoverTip.title = r.label.empty() ? r.id : r.label;
                                    hoverTip.subtitle = ui::readoutText(r, hudState);
                                    hoverTip.lines.clear();
                                    tf_wrapTipLines(tf, r.tooltip, hoverTip.lines, 210, 224, 245);
                                }
                                continue;
                            }
                            const long long value = ui::sourceValue(r.source, hudState);
                            const long long maxV = ui::readoutMax(r, hudState);
                            if ((!touchControlsVisible || longPressTipReady) && !r.tooltip.empty() && pointInRect(tipAnchorX, tipAnchorY, SDL_FRect{w.x, w.y, w.w, w.h})) {
                                hoverTip.active = true;
                                hoverTip.title = r.label.empty() ? r.id : r.label;
                                hoverTip.subtitle = std::to_string(value) + (maxV > 0 ? "/" + std::to_string(maxV) : "");
                                hoverTip.lines.clear();
                                tf_wrapTipLines(tf, r.tooltip, hoverTip.lines, 210, 224, 245);
                            }
                            if (r.style == "gauge") {
                                // A slim bar with "Label value/max" written inside it, like the HP and MP bars.
                                const float ratio = maxV > 0 ? std::clamp(static_cast<float>(value) / static_cast<float>(maxV), 0.0f, 1.0f) : 0.0f;
                                const SDL_FRect gr{w.x, w.y, w.w, w.h};
                                render::ui::drawStyledBar(renderer, gr, ratio, 0.0f, cr, cg, cb, 235);
                                if (maxV > 0 && value >= maxV) {
                                    // Full: a bright rim, so a ready gauge catches the eye.
                                    const Uint8 pulseA = static_cast<Uint8>(170.0f + 85.0f * std::sin(static_cast<float>(nowMs) * 0.008f));
                                    SDL_SetRenderDrawColor(renderer, 255, 245, 200, pulseA);
                                    SDL_RenderRect(renderer, &gr);
                                }
                                const std::string caption = (r.label.empty() ? "" : r.label + " ") + std::to_string(value) + (maxV > 0 ? "/" + std::to_string(maxV) : "");
                                const float textScale = w.h < 13.0f ? 0.82f : 1.0f;
                                SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                                drawScaledDebugText(renderer, gr.x + 4.0f, gr.y + std::max(0.0f, (gr.h - 12.0f * textScale) * 0.5f), textScale, caption);
                                continue;
                            }
                            float top = w.y;
                            if (!r.label.empty()) {
                                SDL_SetRenderDrawColor(renderer, 225, 232, 245, 255);
                                const std::string caption = r.label + " " + std::to_string(value) + (maxV > 0 ? "/" + std::to_string(maxV) : "");
                                drawScaledDebugText(renderer, w.x, w.y, 1.0f, caption);
                                top += ui::kHudLabelLine;
                            }
                            const float barH = w.h - (top - w.y);
                            if (r.style == "pips") {
                                const int pips = static_cast<int>(std::clamp<long long>(maxV, 0, 60));
                                if (pips > 0) {
                                    const float gap = 2.0f;
                                    const float pipW = std::max(2.0f, (w.w - gap * static_cast<float>(pips - 1)) / static_cast<float>(pips));
                                    for (int p = 0; p < pips; ++p) {
                                        const SDL_FRect pr{w.x + static_cast<float>(p) * (pipW + gap), top, pipW, barH};
                                        if (p < value) SDL_SetRenderDrawColor(renderer, cr, cg, cb, 240);
                                        else SDL_SetRenderDrawColor(renderer, 30, 36, 50, 220);
                                        SDL_RenderFillRect(renderer, &pr);
                                    }
                                }
                            } else {
                                const float ratio = maxV > 0 ? std::clamp(static_cast<float>(value) / static_cast<float>(maxV), 0.0f, 1.0f) : 0.0f;
                                render::ui::drawStyledBar(renderer, SDL_FRect{w.x, top, w.w, barH}, ratio, 0.0f, cr, cg, cb, 240);
                            }
                        } else {
                            const auto& b = game.hud.buttons[static_cast<std::size_t>(w.index)];
                            if (!ui::parseColor(b.color, cr, cg, cb, ca)) { cr = 46; cg = 58; cb = 92; }
                            const bool iconCard = b.icon > 0 && render::ui::skinMode() == render::ui::SkinMode::Cozy;
                            if (iconCard && b.color.empty()) cr = cg = cb = 40;
                            // A button that casts a spell counts its cooldown down, like the skill buttons.
                            int coolSec = 0;
                            if (b.action.rfind("spell:", 0) == 0) {
                                const auto cd = worldState.spellCooldownUntilMs.find(std::atoi(b.action.c_str() + 6));
                                if (cd != worldState.spellCooldownUntilMs.end() && cd->second > nowMs) coolSec = static_cast<int>((cd->second - nowMs + 999ULL) / 1000ULL);
                            }
                            const float dim = w.enabled && coolSec == 0 ? 1.0f : 0.45f;
                            const SDL_FRect br{w.x, w.y, w.w, w.h};
                            if (b.shape == "round" && !iconCard) {
                                // A disc like the page's touch buttons; one that has just become usable glows.
                                const float rad = std::min(br.w, br.h) * 0.5f;
                                const float cxB = br.x + br.w * 0.5f, cyB = br.y + br.h * 0.5f;
                                render::ui::drawDisc(renderer, cxB, cyB, rad, static_cast<Uint8>(cr * dim), static_cast<Uint8>(cg * dim), static_cast<Uint8>(cb * dim), w.enabled ? 235 : 190);
                                render::ui::drawRing(renderer, cxB, cyB, rad, 2.0f, w.enabled ? 212 : 110, w.enabled ? 170 : 104, w.enabled ? 96 : 92, 240);
                                if (w.enabled && !b.enableWhen.empty()) {
                                    const float pulse = reducedMotion ? 0.85f : (0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.008f));
                                    render::ui::drawRing(renderer, cxB, cyB, rad + 3.0f + pulse * 2.0f, 2.0f, 255, 236, 160, static_cast<Uint8>(120.0f + 120.0f * pulse));
                                }
                                const float lw = (gUiFont && gUiFont->isLoaded()) ? gUiFont->measureWidth(b.label, 0.82f) : static_cast<float>(b.label.size()) * 8.0f * 0.82f;
                                SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(245 * dim), static_cast<Uint8>(248 * dim), static_cast<Uint8>(255 * dim), 255);
                                drawScaledDebugText(renderer, cxB - lw * 0.5f, cyB - 5.0f, 0.82f, b.label);
                                if (coolSec > 0) {
                                    SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                                    drawScaledDebugText(renderer, cxB - measureUiText(std::to_string(coolSec)) * 0.5f, br.y + br.h - 14.0f, 1.0f, std::to_string(coolSec));
                                } else if (!b.badge.empty()) {
                                    const std::string badge = ui::sourceText(b.badge, hudState);
                                    SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                                    drawScaledDebugText(renderer, cxB - static_cast<float>(badge.size()) * 3.0f, br.y + br.h - 12.0f, 0.8f, badge);
                                }
                                continue;
                            }
                            drawPanel(renderer, br, static_cast<Uint8>(cr * dim), static_cast<Uint8>(cg * dim), static_cast<Uint8>(cb * dim), 230);
                            const bool highlightReady = w.enabled && !b.enableWhen.empty();
                            if (highlightReady) {
                                const float pulse = reducedMotion ? 0.85f : (0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.009f));
                                SDL_SetRenderDrawColor(renderer, 250, 214, 108, static_cast<Uint8>(165.0f + 90.0f * pulse));
                                const SDL_FRect hr{br.x - 1.0f, br.y - 1.0f, br.w + 2.0f, br.h + 2.0f};
                                SDL_RenderRect(renderer, &hr);
                            }
                            float labelY = br.y + (br.h - 12.0f) * 0.5f;
                            if (b.icon > 0) {
                                if (SDL_Texture* ico = assets->getIcon(b.icon)) {
                                    const float isz = iconCard ? std::min(br.w - 10.0f, br.h - 20.0f) : std::min(24.0f, br.h - 18.0f);
                                    if (isz >= 12.0f) {
                                        const SDL_FRect icoR{br.x + (br.w - isz) * 0.5f, br.y + (iconCard ? 4.0f : 3.0f), isz, isz};
                                        SDL_RenderTexture(renderer, ico, nullptr, &icoR);
                                        labelY = icoR.y + isz + 1.0f;
                                    }
                                }
                            }
                            const float lw = (gUiFont && gUiFont->isLoaded()) ? gUiFont->measureWidth(b.label) : static_cast<float>(b.label.size()) * 8.0f;
                            const float labelScale = iconCard && lw > br.w - 6.0f ? std::max(0.7f, (br.w - 6.0f) / lw) : 1.0f;
                            SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(245 * dim), static_cast<Uint8>(248 * dim), static_cast<Uint8>(255 * dim), 255);
                            drawScaledDebugText(renderer, br.x + std::max(2.0f, (br.w - lw * labelScale) * 0.5f), labelY, labelScale, b.label);
                            if (coolSec > 0) {
                                const std::string left = std::to_string(coolSec);
                                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                                drawScaledDebugText(renderer, br.x + br.w - 4.0f - measureUiText(left), br.y + 2.0f, 1.0f, left);
                            } else if (!b.badge.empty()) {
                                const std::string badge = ui::sourceText(b.badge, hudState);
                                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                                drawScaledDebugText(renderer, br.x + br.w - 4.0f - static_cast<float>(badge.size()) * 7.0f, br.y + 2.0f, 0.85f, badge);
                            }
                            if (!b.key.empty() && !touchControlsVisible) {
                                std::string keyLbl = b.key;
                                bool isDpadReady = false;
                                if (gamepadActive) {
                                    static constexpr const char* kDpadTags[4] = {"D-U", "D-R", "D-D", "D-L"};
                                    for (std::size_t di = 0; di < dpadHudBtns.size() && di < 4; ++di) {
                                        if (dpadHudBtns[di] == w.index) {
                                            keyLbl = kDpadTags[di];
                                            isDpadReady = w.enabled && !b.enableWhen.empty();
                                            break;
                                        }
                                    }
                                }
                                if (isDpadReady) SDL_SetRenderDrawColor(renderer, 255, 232, 128, 255);
                                else SDL_SetRenderDrawColor(renderer, 170, 185, 210, 255);
                                drawScaledDebugText(renderer, br.x + 3.0f, br.y + 2.0f, 0.75f, keyLbl);
                            }
                            if ((!touchControlsVisible || longPressTipReady) && pointInRect(tipAnchorX, tipAnchorY, br)) {
                                hoverTip.active = true;
                                hoverTip.title = b.label + (b.key.empty() ? "" : (" [" + b.key + "]"));
                                hoverTip.subtitle = coolSec > 0 ? trf("Ready in {seconds}s", {{"seconds", std::to_string(coolSec)}}) : w.enabled ? tr("Ready") : (b.enableWhen.empty() ? tr("Locked") : (trf("Requires {enableWhen}", {{"enableWhen", b.enableWhen}})));
                                hoverTip.lines.clear();
                                tf_wrapTipLines(tf, b.tooltip.empty() ? b.action : b.tooltip, hoverTip.lines, 210, 224, 245);
                            }
                        }
                    }
                }
            }

            // Center modal backdrop dimming
            centerModal = settingsOpen || questsOpen || skillsOpen || worldMapOpen || socialOpen || marketOpen || appearanceOpen || craftOpen;
            if (centerModal && modalEase > 0.01f) {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 4, 6, 12, static_cast<Uint8>(88.0f * modalEase));
                SDL_FRect dimRect{0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
                SDL_RenderFillRect(renderer, &dimRect);
            }

            // Native SDL3 Top-Right Desktop/Console Menu Bar (hidden on touch/narrow viewports where the Menu drawer covers it)
            if (!touchControlsVisible && sw >= 640 && game.ui.sceneMode != "ui_only" && !game.hud.hides("menu_dock")) {
                const float safePadX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
                const float safePadY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
                constexpr float btnW = 54.0f;
                constexpr float btnH = 26.0f;
                constexpr float btnGap = 5.0f;
                int visIndices[8];
                int visCount = 0;
                for (int bi = 0; bi < 8; ++bi) {
                    if (menuEntryShown(kDockEntries[bi])) visIndices[visCount++] = bi;
                }
                if (visCount > 0) {
                    const float barStartX = static_cast<float>(sw) - 12.0f - safePadX - (static_cast<float>(visCount) * btnW + static_cast<float>(visCount - 1) * btnGap);
                    const float barY = 10.0f + safePadY;
                    const std::string labels[8] = {tr("Bag"), tr("Char"), tr("Quests"), tr("Skills"), tr("Craft"), tr("Map"), tr("Social"), tr("Opts")};
                    const bool activeFlags[8] = {inventoryOpen, characterOpen, questsOpen, skillsOpen, craftOpen, worldMapOpen, socialOpen, settingsOpen};
                    for (int slot = 0; slot < visCount; ++slot) {
                        const int bi = visIndices[slot];
                        const SDL_FRect bRect{barStartX + static_cast<float>(slot) * (btnW + btnGap), barY, btnW, btnH};
                        const bool isAct = activeFlags[bi];
                        render::ui::drawFantasyPanel(
                            renderer, bRect,
                            isAct ? 44 : 18, isAct ? 72 : 24, isAct ? 118 : 38,
                            isAct ? 240 : 215, false
                        );
                        SDL_SetRenderDrawColor(renderer, isAct ? 255 : 226, isAct ? 228 : 236, isAct ? 140 : 250, 255);
                        const float lblW = (gUiFont && gUiFont->isLoaded())
                            ? gUiFont->measureWidth(labels[bi], 1.0f)
                            : static_cast<float>(std::string(labels[bi]).size()) * 8.0f;
                        drawScaledDebugText(renderer, bRect.x + (btnW - lblW) * 0.5f, bRect.y + 7.0f, 1.0f, labels[bi]);
                        if (bi == 1 && worldState.unspentStatPoints > 0) {
                            SDL_SetRenderDrawColor(renderer, 110, 245, 145, 255);
                            SDL_FRect pip{bRect.x + btnW - 7.0f, bRect.y + 3.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &pip);
                        }
                        if (!modalOpen && pointInRect(lastMouseX, lastMouseY, bRect)) {
                            static const char* kMenuTitles[8] = {N_("Bag [I]"), N_("Character [P]"), N_("Quests [J]"), N_("Skills [U]"), N_("Crafting [K]"), N_("World Map [M]"), N_("Social [L]"), N_("Settings [O]")};
                            static const char* kMenuTips[8] = {
                                N_("View items, consumables, and equipment."),
                                N_("Inspect attributes, allocate stat points, and view equipped gear."),
                                N_("Track active quests and objectives."),
                                N_("Inspect class skills and weapon arts."),
                                N_("Make gear and supplies from the materials in your bag."),
                                N_("View the world map overview."),
                                N_("View party roster, friends, and guild."),
                                N_("Camera, CRT scanlines, audio, and display options.")
                            };
                            hoverTip.active = true;
                            hoverTip.title = tr(kMenuTitles[bi]);
                            hoverTip.subtitle = isAct ? tr("Open") : tr("Click to open");
                            hoverTip.lines.clear();
                            tf_wrapTipLines(tf, tr(kMenuTips[bi]), hoverTip.lines, 210, 224, 245);
                        }
                    }
                }
            }

}
