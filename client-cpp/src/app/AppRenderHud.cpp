#include "app/TickFrame.hpp"

void AppContext::tickRenderHud(TickFrame& tf) {
    auto vitalRatio = [](const VitalView& v) { return v.max > 0 ? std::clamp(static_cast<float>(v.cur) / static_cast<float>(v.max), 0.0f, 1.0f) : 0.0f; };
    auto& lp = tf.lp; (void)lp;
    auto& barW = tf.barW; (void)barW;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& pw = tf.pw; (void)pw;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& heroName = tf.heroName; (void)heroName;
    auto& lvl = tf.lvl; (void)lvl;
    auto& xp = tf.xp; (void)xp;
    auto& compactFrame = tf.compactFrame; (void)compactFrame;
    auto& frameW = tf.frameW; (void)frameW;
    auto& showFooter = tf.showFooter; (void)showFooter;
    auto& phoneStrip = tf.phoneStrip; (void)phoneStrip;
    auto& statusHidden = tf.statusHidden; (void)statusHidden;
    auto& unitFrameH = tf.unitFrameH; (void)unitFrameH;
    auto& barX = tf.barX; (void)barX;
    auto& vitalViews = tf.vitalViews; (void)vitalViews;
    auto& isTermSkin = tf.isTermSkin; (void)isTermSkin;
    auto& hudLeft = tf.hudLeft; (void)hudLeft;
    auto& hudTop = tf.hudTop; (void)hudTop;
    auto& mobileLeftBottomY = tf.mobileLeftBottomY; (void)mobileLeftBottomY;
    auto& chatAllowed = tf.chatAllowed; (void)chatAllowed;
    auto& maxChatLines = tf.maxChatLines; (void)maxChatLines;
    auto& visibleChatIdx = tf.visibleChatIdx; (void)visibleChatIdx;
    auto& chatLines = tf.chatLines; (void)chatLines;
    auto& chatSafeX = tf.chatSafeX; (void)chatSafeX;
    auto& chatSafeY = tf.chatSafeY; (void)chatSafeY;
    auto& chatPadLeft = tf.chatPadLeft; (void)chatPadLeft;
    auto& chatPadBottom = tf.chatPadBottom; (void)chatPadBottom;
    auto& gamepadPromptShown = tf.gamepadPromptShown; (void)gamepadPromptShown;
    auto& chatBottomInset = tf.chatBottomInset; (void)chatBottomInset;
    auto& chatBoxW = tf.chatBoxW; (void)chatBoxW;
    auto& chatHdrH = tf.chatHdrH; (void)chatHdrH;
    auto& chatFooterH = tf.chatFooterH; (void)chatFooterH;
    auto& chatBoxH = tf.chatBoxH; (void)chatBoxH;
    auto& chatX = tf.chatX; (void)chatX;
    auto& chatY = tf.chatY; (void)chatY;
    auto& showChatPanel = tf.showChatPanel; (void)showChatPanel;
            isTermSkin = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
            hudLeft = std::max(kHudMargin, lastSafeLeft + 4.0f);
            hudTop = std::max(kHudMargin, lastSafeTop + 4.0f);
            mobileLeftBottomY = hudTop + unitFrameH + (phoneStrip ? hudUnitFrameExtra : 0.0f);
            if (statusHidden) {
                // No strip and no desktop bars: see `statusHidden` above.
            } else if (game.ui.twinStickAim) {
                renderTwinStickStatusHud(tf);
            } else if (phoneStrip) {
                const SDL_FRect stripR{hudLeft, hudTop, kPhoneStripW, unitFrameH};
                phoneStripHitRect = stripR;
                drawPanel(renderer, stripR, 8, 18, 34, isTermSkin ? 205 : 190);
                if (!isTermSkin) {
                    SDL_SetRenderDrawColor(renderer, 92, 214, 236, 225);
                    SDL_RenderLine(renderer, stripR.x + 6.0f, stripR.y + 1.0f, stripR.x + stripR.w - 6.0f, stripR.y + 1.0f);
                }
                float contentX = stripR.x + 8.0f;
                if (isTermSkin) {
                    const SDL_FRect pPort{stripR.x + 8.0f, stripR.y + 11.0f, 46.0f, 46.0f};
                    render::ui::drawPortraitFrame(renderer, pPort);
                    const auto& portraitLayers = (lp && !lp->paperdollLayers.empty()) ? lp->paperdollLayers : localBaseLayers;
                    if (!portraitLayers.empty()) {
                        std::ostringstream keySs;
                        keySs << "body:" << (lp ? lp->spriteId : 0) << '|';
                        for (const auto& l : portraitLayers) {
                            keySs << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
                        }
                        if (!previewTex || previewKey != keySs.str()) {
                            clearPreview();
                            previewKey = keySs.str();
                            const auto composed = render::PaperdollComposer::resolveCharacterLayers(
                                portraitLayers, {}, protocol::Direction::DOWN
                            );
                            const auto frame = render::PaperdollComposer::composeCell(
                                composed, protocol::Direction::DOWN, game.sprites.cellWidth, game.sprites.cellHeight, 0, 0,
                                [this, lp](int id) { return assets->getPaperdollSheet(id, lp ? lp->spriteId : 0); },
                                lp ? assets->getSpriteSheet(lp->spriteId) : nullptr
                            );
                            previewTex = assets->createNearestTexture(frame);
                        }
                        if (previewTex) {
                            const SDL_FRect src{8.0f, 0.0f, 48.0f, 48.0f};
                            const SDL_FRect dst{pPort.x + 2.0f, pPort.y + 2.0f, pPort.w - 4.0f, pPort.h - 4.0f};
                            SDL_RenderTexture(renderer, previewTex, &src, &dst);
                        }
                    } else if (lp && lp->spriteId > 0 && assets) {
                        const std::string key = "sprite:" + std::to_string(lp->spriteId);
                        if (!previewTex || previewKey != key) {
                            clearPreview();
                            previewKey = key;
                            if (const auto* sheet = assets->getSpriteSheet(lp->spriteId)) {
                                const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
                                const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
                                render::RgbaBuffer cell(cw, ch);
                                for (int y = 0; y < ch; ++y) {
                                    for (int x = 0; x < cw; ++x) {
                                        cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                                            sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                                    }
                                }
                                previewTex = assets->createNearestTexture(cell);
                            }
                        }
                        if (previewTex) {
                            const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
                            const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
                            const SDL_FRect src{cw * 0.16f, ch * 0.04f, cw * 0.68f, ch * 0.56f};
                            const SDL_FRect dst{pPort.x + 2.0f, pPort.y + 2.0f, pPort.w - 4.0f, pPort.h - 4.0f};
                            SDL_RenderTexture(renderer, previewTex, &src, &dst);
                        }
                    }
                    contentX = pPort.x + pPort.w + 8.0f;
                }
                const float barAreaW = stripR.x + stripR.w - 8.0f - contentX;
                std::string head = heroName + (worldState.localIsGhost ? tr(" [GHOST]") : "");
                const std::string lvTxt = trf("Lv {lvl}", {{"lvl", std::to_string(lvl)}});
                const float lvW = measureUiText(lvTxt);
                const float ptsW = worldState.unspentStatPoints > 0 ? measureUiText("+" + std::to_string(worldState.unspentStatPoints)) + 6.0f : 0.0f;
                while (head.size() > 3 && measureUiText(head) > barAreaW - lvW - ptsW - 6.0f) i18n::utf8::popBack(head);
                SDL_SetRenderDrawColor(renderer, worldState.localIsGhost ? 175 : (isTermSkin ? 103 : 236), worldState.localIsGhost ? 200 : (isTermSkin ? 232 : 244), isTermSkin ? 249 : 255, 255);
                drawScaledDebugText(renderer, contentX, stripR.y + 6.0f, 1.0f, head);
                SDL_SetRenderDrawColor(renderer, 255, 226, 140, 255);
                drawScaledDebugText(renderer, stripR.x + stripR.w - lvW - 8.0f, stripR.y + 6.0f, 1.0f, lvTxt);
                if (worldState.unspentStatPoints > 0) {
                    const std::string pts = "+" + std::to_string(worldState.unspentStatPoints);
                    SDL_SetRenderDrawColor(renderer, 120, 245, 150, 255);
                    drawScaledDebugText(renderer, stripR.x + stripR.w - lvW - measureUiText(pts) - 14.0f, stripR.y + 6.0f, 1.0f, pts);
                }
                for (std::size_t i = 0; i < std::min<std::size_t>(2, vitalViews.size()); ++i) {
                    const auto& v = vitalViews[i];
                    const SDL_FRect r{contentX, stripR.y + 21.0f + static_cast<float>(i) * 15.0f, barAreaW, 13.0f};
                    const Uint8 vr = isTermSkin ? (i == 0 ? 64 : 56) : v.r;
                    const Uint8 vg = isTermSkin ? (i == 0 ? 212 : 178) : v.g;
                    const Uint8 vb = isTermSkin ? (i == 0 ? 126 : 248) : v.b;
                    render::ui::drawStyledBar(renderer, r, vitalRatio(v), v.trail, vr, vg, vb, 240);
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 4.0f, r.y + 1.0f, 1.0f, v.shortName + " " + std::to_string(v.cur) + "/" + std::to_string(v.max));
                }
                // Labeled third vital (e.g. STM) at the bottom of the phone strip
                if (vitalViews.size() > 2) {
                    const auto& v = vitalViews[2];
                    const SDL_FRect r{contentX, stripR.y + 51.0f, barAreaW, 11.0f};
                    render::ui::drawStyledBar(renderer, r, vitalRatio(v), v.trail, v.r, v.g, v.b, 235);
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 4.0f, r.y + 1.0f, 0.85f, v.shortName + " " + std::to_string(v.cur) + "/" + std::to_string(v.max));
                }
            } else {
            // HP and MP: full-width bars with "HP 120/120" inside
            for (std::size_t i = 0; i < std::min<std::size_t>(2, vitalViews.size()); ++i) {
                const auto& v = vitalViews[i];
                const float y = 30.0f + static_cast<float>(i) * 16.0f;
                render::ui::drawStyledBar(renderer, SDL_FRect{barX, y, barW, 14.0f}, vitalRatio(v), v.trail, v.r, v.g, v.b, 240);
                SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                drawScaledDebugText(renderer, barX + 5.0f, y + 3.0f, 1.0f, v.shortName + " " + std::to_string(v.cur) + "/" + std::to_string(v.max));
            }
            // Further vitals (stamina, gauges): half-width bars labelled by their full name where it fits
            if (vitalViews.size() > 2) {
                const std::size_t extra = std::min<std::size_t>(2, vitalViews.size() - 2);
                const float halfW = (barW - 4.0f * static_cast<float>(extra - 1)) / static_cast<float>(extra);
                const std::size_t fitChars = static_cast<std::size_t>((halfW - 6.0f) / 8.0f);
                for (std::size_t k = 0; k < extra; ++k) {
                    const auto& v = vitalViews[2 + k];
                    const SDL_FRect r{barX + static_cast<float>(k) * (halfW + 4.0f), 62.0f, halfW, 13.0f};
                    const bool full = v.cur >= v.max;
                    render::ui::drawStyledBar(renderer, r, vitalRatio(v), 0.0f, v.r, v.g, v.b, 235);
                    std::string lbl = v.name + " " + std::to_string(v.cur);
                    if (lbl.size() > fitChars) lbl = (v.name.size() <= fitChars) ? v.name : v.shortName + " " + std::to_string(v.cur);
                    if (full) {
                        SDL_SetRenderDrawColor(renderer, 255, 245, 200, 200);
                        SDL_RenderRect(renderer, &r);
                    }
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    drawScaledDebugText(renderer, r.x + 4.0f, r.y + 2.0f, 1.0f, lbl);
                }
            }
            // EXP bar: progress through the current level (or paragon tier), from the server's xpToNext
            {
                const SDL_FRect xr{16.0f, 79.0f, frameW - 12.0f, 12.0f};
                const long long need = worldState.localXpToNext;
                const float xpRatio = (online && need > 0) ? std::clamp(static_cast<float>(static_cast<double>(xp) / static_cast<double>(need)), 0.0f, 1.0f) : (online ? 1.0f : 0.0f);
                render::ui::drawStyledBar(renderer, xr, xpRatio, 0.0f, 150, 92, 220, 235);
                std::string xpLbl;
                if (!online) xpLbl = tr("EXP --");
                else if (need <= 0) xpLbl = tr("EXP MAX");
                else {
                    const int tenths = static_cast<int>(std::floor(static_cast<double>(xp) * 1000.0 / static_cast<double>(need)));
                    xpLbl = trf("EXP {tenths}.{tenths2}%", {{"tenths", std::to_string(tenths / 10)}, {"tenths2", std::to_string(tenths % 10)}});
                    if (!compactFrame) xpLbl += "  " + std::to_string(xp) + "/" + std::to_string(need);
                }
                SDL_SetRenderDrawColor(renderer, 245, 240, 255, 255);
                drawScaledDebugText(renderer, xr.x + (xr.w - measureUiText(xpLbl)) * 0.5f, xr.y + 2.0f, 1.0f, xpLbl);
            }
            if (showFooter) {
                if (worldState.unspentStatPoints > 0) {
                    SDL_SetRenderDrawColor(renderer, 120, 245, 150, 255);
                    drawScaledDebugText(renderer, 16.0f, 96.0f, 1.0f, trf("+{unspentStatPoints} Stat Pts{compactFrame}", {{"unspentStatPoints", std::to_string(worldState.unspentStatPoints)}, {"compactFrame", (compactFrame ? "" : " [P]")}}));
                } else {
                    SDL_SetRenderDrawColor(renderer, 145, 168, 202, 255);
                    drawScaledDebugText(renderer, 16.0f, 96.0f, 1.0f, tr("[P] Character  [I] Bag"));
                }
            }
            } // phoneStrip else
            if (phoneStrip && online && worldState.party.has_value() && !isTermSkin && render::ui::skinMode() != render::ui::SkinMode::Tactical) {
                // The party rows sit under the strip on phones; what follows (momentum, status pills) goes below them.
                int others = 0;
                for (const auto& cid : worldState.party->memberCharacterIds) {
                    if (cid != worldState.localCharacterId && others < 4) ++others;
                }
                unitFrameH += static_cast<float>(others) * 29.0f;
            }
            if (online && (worldState.momentum > 0 || worldState.empoweredTicks > 0)) {
                const float momX = phoneStrip ? hudLeft : 10.0f;
                const float momW = phoneStrip ? kPhoneStripW : frameW;
                const float momY = phoneStrip ? (mobileLeftBottomY + 6.0f) : (14.0f + unitFrameH);
                drawPanel(renderer, SDL_FRect{momX, momY, momW, 20.0f}, 8, 18, 34, 205);
                const float mRatio = worldState.empoweredTicks > 0 ? 1.0f : std::clamp(static_cast<float>(worldState.momentum) / 100.0f, 0.0f, 1.0f);
                SDL_SetRenderDrawColor(renderer, worldState.empoweredTicks > 0 ? 255 : 235, worldState.empoweredTicks > 0 ? 215 : 145, 40, 235);
                SDL_FRect mFg{momX + 6.0f, momY + 4.0f, (momW - 12.0f) * mRatio, 12.0f};
                SDL_RenderFillRect(renderer, &mFg);
                SDL_SetRenderDrawColor(renderer, 255, 250, 235, 255);
                const std::string mLabel = worldState.empoweredTicks > 0 ? tr("EMPOWERED!") : (trf("MOMENTUM {momentum}%", {{"momentum", std::to_string(worldState.momentum)}}));
                drawScaledDebugText(renderer, momX + 12.0f, momY + 6.0f, 1.0f, mLabel);
                if (phoneStrip) mobileLeftBottomY = momY + 20.0f;
            }

            // Player Status / Buff Pills below Unit Frame
            if (online) {
                struct StatusPill { std::string text; Uint8 r; Uint8 g; Uint8 b; };
                std::vector<StatusPill> pills;
                if (worldState.empoweredTicks > 0) {
                    const int sec = std::max(1, (worldState.empoweredTicks + 19) / 20);
                    pills.push_back({trf("EMP {sec}s", {{"sec", std::to_string(sec)}}), 250, 205, 80});
                }
                if (worldState.localCastingSpellId > 0) {
                    pills.push_back({"CASTING", 165, 130, 255});
                }
                if (worldState.localAfkTraining) {
                    pills.push_back({"AFK", 115, 225, 165});
                }
                if (worldState.localIsGhost) {
                    pills.push_back({"GHOST", 170, 205, 245});
                }
                if (!pills.empty()) {
                    const float pillY = phoneStrip ? (mobileLeftBottomY + 6.0f) : (14.0f + unitFrameH + ((worldState.momentum > 0 || worldState.empoweredTicks > 0) ? 24.0f : 0.0f));
                    float px = phoneStrip ? hudLeft : 10.0f;
                    for (const auto& sp : pills) {
                        const float pw = (gUiFont && gUiFont->isLoaded() ? gUiFont->measureWidth(sp.text, 1.0f) : static_cast<float>(sp.text.size()) * 8.0f) + 14.0f;
                        render::ui::drawToastPill(renderer, SDL_FRect{px, pillY, pw, 18.0f}, sp.r, sp.g, sp.b, 0.92f);
                        SDL_SetRenderDrawColor(renderer, sp.r, sp.g, sp.b, 255);
                        drawScaledDebugText(renderer, px + 8.0f, pillY + 4.0f, 1.0f, sp.text);
                        px += pw + 5.0f;
                    }
                    if (phoneStrip) mobileLeftBottomY = pillY + 18.0f;
                }
            }

            renderBossBar(tf);

            // Octopath-style Fading Zone Entry Banner
            if (nowMs < zoneBannerUntilMs && !zoneBannerName.empty()) {
                const std::uint64_t elapsed = (nowMs >= zoneBannerStartMs) ? (nowMs - zoneBannerStartMs) : 0ULL;
                const std::uint64_t rem = zoneBannerUntilMs - nowMs;
                float bAlpha = 1.0f;
                if (elapsed < 340ULL) bAlpha = static_cast<float>(elapsed) / 340.0f;
                else if (rem < 700ULL) bAlpha = static_cast<float>(rem) / 700.0f;
                bAlpha = std::clamp(bAlpha, 0.0f, 1.0f);
                // Calendar date/time when the game has a clock; otherwise neutral combat/safe zone wording.
                std::string sub;
                if (game.clock.present && serverTickEstimate.known) {
                    const auto when = game.clock.at(serverTickEstimate.at(nowMs));
                    sub = when.seasonName + " " + std::to_string(when.dayOfSeason) + "  " + when.clockText();
                } else if (onCombatMap()) {
                    sub = game.ui.wildsLabel.empty() ? tr("Wilds") : game.ui.wildsLabel;
                } else {
                    sub = game.ui.townLabel.empty() ? tr("Town") : game.ui.townLabel;
                }
                const float textW = (gUiFont && gUiFont->isLoaded())
                    ? gUiFont->measureWidth(zoneBannerName, 1.25f)
                    : (static_cast<float>(zoneBannerName.size()) * 10.0f);
                const float subW = (gUiFont && gUiFont->isLoaded())
                    ? gUiFont->measureWidth(sub, 0.85f)
                    : (static_cast<float>(sub.size()) * 6.8f);
                const float bw = touchControlsVisible
                    ? std::min(280.0f, std::max(200.0f, static_cast<float>(sw) - 24.0f))
                    : std::clamp(std::max(textW, subW) + 96.0f, 240.0f, std::max(260.0f, static_cast<float>(sw) - 240.0f));
                const float bx = touchControlsVisible
                    ? ((static_cast<float>(sw) - bw) * 0.5f)
                    : std::max(286.0f, (static_cast<float>(sw) - bw) * 0.5f);
                const float byRest = touchControlsVisible
                    ? (portraitTouchLayout(sw, sh) ? (hudTop + std::max(unitFrameH, minimapBoxRect(sw, sh).h) + 52.0f) : (hudTop + 4.0f))
                    : 14.0f;
                float by = centreHudBottom > 0.0f ? std::max(byRest, centreHudBottom + 8.0f) : byRest;
                if (game.ui.twinStickAim && touchControlsVisible && portraitTouchLayout(sw, sh) && questCardBottom < static_cast<float>(sh) * 0.5f) {
                    by = std::max(by, questCardBottom + 8.0f);
                }
                const bool tacBanner = render::ui::skinMode() == render::ui::SkinMode::Tactical;
                const float bh = 48.0f;
                if (game.ui.twinStickAim) centreHudBottom = by + bh;
                render::ui::drawFantasyPanel(renderer, SDL_FRect{bx, by, bw, bh}, 10, 15, 26, static_cast<Uint8>(222.0f * bAlpha), true);
                // Flanking gold + cyan rule lines & diamond centerpiece
                const float ruleY = by + 17.0f;
                const float cx = bx + bw * 0.5f;
                const float textHalf = textW * 0.5f + 12.0f;
                if (tacBanner) SDL_SetRenderDrawColor(renderer, 255, 94, 26, static_cast<Uint8>(215.0f * bAlpha));
                else SDL_SetRenderDrawColor(renderer, 212, 174, 96, static_cast<Uint8>(205.0f * bAlpha));
                if (cx - textHalf > bx + 16.0f) {
                    SDL_RenderLine(renderer, bx + 14.0f, ruleY, cx - textHalf, ruleY);
                    SDL_RenderLine(renderer, cx + textHalf, ruleY, bx + bw - 14.0f, ruleY);
                }
                if (tacBanner) SDL_SetRenderDrawColor(renderer, 120, 134, 154, static_cast<Uint8>(150.0f * bAlpha));
                else SDL_SetRenderDrawColor(renderer, 88, 236, 255, static_cast<Uint8>(205.0f * bAlpha));
                SDL_RenderLine(renderer, bx + 28.0f, by + 31.0f, bx + bw - 28.0f, by + 31.0f);
                SDL_FRect pip{cx - 2.0f, by + 29.5f, 4.0f, 4.0f};
                if (tacBanner) SDL_SetRenderDrawColor(renderer, 255, 94, 26, static_cast<Uint8>(240.0f * bAlpha));
                else SDL_SetRenderDrawColor(renderer, 250, 224, 148, static_cast<Uint8>(240.0f * bAlpha));
                SDL_RenderFillRect(renderer, &pip);
                if (tacBanner) SDL_SetRenderDrawColor(renderer, 246, 249, 252, static_cast<Uint8>(255.0f * bAlpha));
                else SDL_SetRenderDrawColor(renderer, 250, 224, 148, static_cast<Uint8>(255.0f * bAlpha));
                drawScaledDebugText(renderer, cx - textW * 0.5f, by + 8.0f, 1.25f, zoneBannerName);
                if (tacBanner) SDL_SetRenderDrawColor(renderer, 255, 160, 110, static_cast<Uint8>(230.0f * bAlpha));
                else SDL_SetRenderDrawColor(renderer, 165, 232, 248, static_cast<Uint8>(225.0f * bAlpha));
                drawScaledDebugText(renderer, cx - subW * 0.5f, by + 34.0f, 0.85f, sub);
            }

            // Target Unit Frame (aligned at top next to Player Unit Frame)
            if (online && !selectedTargetId.empty() && !game.hud.hides("target_frame")) {
                std::string tName;
                int tHp = 0, tMaxHp = 0, tLevel = 0;
                Uint8 tnR = 255, tnG = 225, tnB = 145; // name colour: the same as over the target's head
                if (auto nit = worldState.npcs.find(selectedTargetId); nit != worldState.npcs.end() && nit->second.alive) {
                    tName = resolveNpcName(nit->second.name, nit->second.npcId);
                    tHp = nit->second.hp;
                    tMaxHp = std::max(1, nit->second.maxHp);
                    switch (npcNameKind(nit->second)) {
                        case render::NameKind::HOSTILE:
                            tLevel = npcLevel(nit->second);
                            tnR = 255; tnG = 150; tnB = 138;
                            break;
                        case render::NameKind::PARTY: tnR = 103; tnG = 232; tnB = 249; break;
                        default: tnR = 176; tnG = 240; tnB = 164; break;
                    }
                } else if (auto pit = worldState.players.find(selectedTargetId); pit != worldState.players.end()) {
                    tName = pit->second.name;
                    tHp = pit->second.hp;
                    tMaxHp = std::max(1, pit->second.maxHp);
                    tLevel = pit->second.level;
                    tnR = 246; tnG = 248; tnB = 255;
                } else {
                    selectedTargetId.clear();
                }
                if (!selectedTargetId.empty()) {
                    const float mmLeft = minimapShown() ? minimapBoxRect(sw, sh).x : static_cast<float>(sw);
                    const bool stackTargetBelow = phoneStrip && (portraitTouchLayout(sw, sh) || (hudLeft + kPhoneStripW + 8.0f + 184.0f > mmLeft - 8.0f));
                    const float tfW = stackTargetBelow ? kPhoneStripW : (phoneStrip ? 184.0f : 196.0f);
                    const float tfH = phoneStrip ? 40.0f : 42.0f;
                    const float tfX = phoneStrip ? (stackTargetBelow ? hudLeft : (hudLeft + kPhoneStripW + 8.0f)) : 286.0f;
                    const float tfY = phoneStrip ? (stackTargetBelow ? (mobileLeftBottomY + 6.0f) : hudTop) : 10.0f;
                    if (stackTargetBelow) mobileLeftBottomY = tfY + tfH;
                    const SDL_FRect tfR{tfX, tfY, tfW, tfH};
                    targetFrameRect = tfR;
                    drawPanel(renderer, tfR, 8, 18, 34, isTermSkin ? 205 : 220);
                    const std::string tLv = tLevel > 0 ? (trf("Lv {tLevel}", {{"tLevel", std::to_string(tLevel)}})) : "";
                    const float tLvW = tLv.empty() ? 0.0f : measureUiText(tLv);
                    if (!tLv.empty()) {
                        // Red when it is well above you, as a warning; amber a little above; grey below.
                        const int diff = tLevel - worldState.localLevel;
                        if (diff >= 3) SDL_SetRenderDrawColor(renderer, 255, 110, 100, 255);
                        else if (diff >= 1) SDL_SetRenderDrawColor(renderer, 255, 200, 110, 255);
                        else SDL_SetRenderDrawColor(renderer, 190, 200, 215, 255);
                        drawScaledDebugText(renderer, tfX + tfW - tLvW - 8.0f, tfY + 6.0f, 1.0f, tLv);
                    }
                    std::string tShown = tName;
                    while (tShown.size() > 3 && measureUiText(tShown) > tfW - tLvW - 22.0f) i18n::utf8::popBack(tShown);
                    SDL_SetRenderDrawColor(renderer, tnR, tnG, tnB, 255);
                    drawScaledDebugText(renderer, tfX + 8.0f, tfY + 6.0f, 1.0f, tShown);
                    const float barW = tfW - 16.0f;
                    const float tRatio = std::clamp(static_cast<float>(tHp) / static_cast<float>(tMaxHp), 0.0f, 1.0f);
                    render::ui::drawStyledBar(
                        renderer,
                        SDL_FRect{tfX + 8.0f, tfY + 21.0f, barW, 13.0f},
                        tRatio,
                        targetHpTrail,
                        colorblindPalette ? 235 : 210,
                        colorblindPalette ? 138 : 52,
                        colorblindPalette ? 32 : 60,
                        240
                    );
                    SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
                    const std::string hpLabel = (tMaxHp >= 9000) ? tr("HP INF") : (trf("HP {tHp}/{tMaxHp}", {{"tHp", std::to_string(tHp)}, {"tMaxHp", std::to_string(tMaxHp)}}));
                    drawScaledDebugText(renderer, tfX + 12.0f, tfY + 23.0f, 1.0f, hpLabel);
                }
            }

            // Top-center RPG Toasts & New-Player Tips (with loot toasts anchored below top-left unit frame)
            if (!worldState.toasts.empty() && !game.hud.hides("toasts")) {
                const bool portraitTouch = touchControlsVisible && portraitTouchLayout(sw, sh);
                float ty = !worldState.partyRows().empty() ? std::max(72.0f, 18.0f + unitFrameH + 8.0f) : (touchControlsVisible ? 12.0f : 18.0f);
                if (!touchControlsVisible) {
                    ty = std::max(ty, 44.0f);
                } else if (portraitTouch) {
                    ty = std::max(ty, hudTop + 152.0f);
                }
                const float maxToastW = !touchControlsVisible
                    ? std::clamp(static_cast<float>(sw) - 580.0f, 260.0f, 560.0f)
                    : (portraitTouch
                        ? std::max(140.0f, static_cast<float>(sw) - 24.0f)
                        : std::clamp(static_cast<float>(sw) - 410.0f, 200.0f, 440.0f));
                float lootY = std::max(96.0f, 18.0f + unitFrameH + 8.0f);
                // Only push toasts down below panels that actually overlap the horizontal band where the toast draws.
                for (const auto& pl : customHudLayout) {
                    if (pl.y < 80.0f && pl.y + pl.h < static_cast<float>(sh) * 0.4f) {
                        if (pl.x + pl.w > static_cast<float>(sw) * 0.28f && pl.x < static_cast<float>(sw) * 0.72f) {
                            ty = std::max(ty, pl.y + pl.h + 8.0f);
                        }
                        if (pl.x < 260.0f) {
                            lootY = std::max(lootY, pl.y + pl.h + 8.0f);
                        }
                    }
                }
                if (centreHudBottom > 0.0f) ty = std::max(ty, centreHudBottom + 8.0f);
                const bool tipsHidden = game.hud.hides("tips");
                // Twin-stick games aim across the middle of the screen: tips go to the left column, one at a time, and
                // only the two newest messages stay in the centre.
                const bool clearCentre = game.ui.twinStickAim;
                int centreLeft = 0;
                for (const auto& t : worldState.toasts) centreLeft += (t.kind != "TIP" && t.kind != "loot") ? 1 : 0;
                for (const auto& t : worldState.toasts) {
                    if ((tipsHidden || clearCentre) && t.kind == "TIP") continue;
                    if (clearCentre && t.kind != "loot" && centreLeft-- > 2) continue;
                    const std::string body = t.kind == "TIP" ? ui::fillTipText(t.text, touchControlsVisible) : t.text;
                    const std::string title = t.kind == "TIP" ? ui::fillTipText(t.title, touchControlsVisible) : t.title;
                    const std::string msg = title.empty() ? body : (title + ": " + body);
                    const float textW = (gUiFont && gUiFont->isLoaded())
                        ? gUiFont->measureWidth(msg, 1.0f)
                        : (measureUiText(msg));
                    const float tw = std::clamp(textW + 26.0f, 120.0f, maxToastW);
                    const float remSec = std::max(0.0f, t.durationSec - t.ageSec);
                    const float tAlpha = (remSec < 0.6f) ? std::clamp(remSec / 0.6f, 0.0f, 1.0f) : 1.0f;
                    if (t.kind == "loot") {
                        const float lx = 12.0f;
                        render::ui::drawToastPill(renderer, SDL_FRect{lx, lootY, tw, 22.0f}, 251, 191, 36, tAlpha);
                        SDL_SetRenderDrawColor(renderer, 253, 224, 71, static_cast<Uint8>(255.0f * tAlpha));
                        drawScaledDebugText(renderer, lx + 13.0f, lootY + 6.0f, 1.0f, msg);
                        lootY += 25.0f;
                    } else {
                        const float tx = (static_cast<float>(sw) - tw) * 0.5f;
                        Uint8 ar = 145, ag = 215, ab = 255;
                        if (t.kind == "WARNING") { ar = 255; ag = 115; ab = 115; }
                        else if (t.kind == "GOOD" || t.kind == "LEVEL") { ar = 248; ag = 212; ab = 92; }
                        // A message wider than the screen (a tip on a phone) wraps onto more lines instead of running off it.
                        std::vector<std::string> lines{msg};
                        if (textW + 26.0f > tw) {
                            lines = ui::wrapText(msg, tw - 26.0f, measureUiText);
                            if (lines.size() > 6) lines.resize(6);
                        }
                        const float lineH = 16.0f;
                        const float th = 24.0f + lineH * static_cast<float>(lines.size() - 1);
                        render::ui::drawToastPill(renderer, SDL_FRect{tx, ty, tw, th}, ar, ag, ab, tAlpha);
                        SDL_SetRenderDrawColor(renderer, ar, ag, ab, static_cast<Uint8>(255.0f * tAlpha));
                        for (std::size_t li = 0; li < lines.size(); ++li) {
                            drawScaledDebugText(renderer, tx + 13.0f, ty + 7.0f + lineH * static_cast<float>(li), 1.0f, lines[li]);
                        }
                        ty += th + 3.0f;
                    }
                }
                if (clearCentre && !tipsHidden) renderTwinStickTip(tf, lootY);
            }

            // Bottom-left chat log & input bar
            lastChatBoxRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatSayBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatUpBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatDownBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatCloseBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatExpandBtnRect = {0.0f, 0.0f, 0.0f, 0.0f};
            chatAllowed = chatAllowedHere();
            if (!chatAllowed) {
                chatOpen = false;
                chatExpanded = false;
                chatScrollOffset = 0;
            }
            maxChatLines = chatExpanded ? (touchControlsVisible ? 8 : 12) : (touchControlsVisible ? 3 : 6);
            if (!worldState.chatLog.empty()) {
                const std::size_t n = worldState.chatLog.size();
                if (chatExpanded || chatOpen) {
                    const int maxOff = std::max(0, static_cast<int>(n) - maxChatLines);
                    chatScrollOffset = std::clamp(chatScrollOffset, 0, maxOff);
                    const std::size_t end = n - static_cast<std::size_t>(chatScrollOffset);
                    const std::size_t begin = (end > static_cast<std::size_t>(maxChatLines)) ? (end - static_cast<std::size_t>(maxChatLines)) : 0;
                    for (std::size_t i = begin; i < end; ++i) visibleChatIdx.push_back(i);
                } else {
                    const std::size_t begin = (n > static_cast<std::size_t>(maxChatLines)) ? (n - static_cast<std::size_t>(maxChatLines)) : 0;
                    for (std::size_t i = begin; i < n; ++i) {
                        if (!ephemeralChat || (nowMs >= worldState.chatLog[i].receivedMs && (nowMs - worldState.chatLog[i].receivedMs) < 8000ULL)) {
                            visibleChatIdx.push_back(i);
                        }
                    }
                }
            }
            chatLines = static_cast<int>(visibleChatIdx.size());
            chatSafeX = tvSafeArea ? static_cast<float>(sw) * 0.045f : 0.0f;
            chatSafeY = tvSafeArea ? static_cast<float>(sh) * 0.045f : 0.0f;
            chatPadLeft = std::max(10.0f, lastSafeLeft + 4.0f) + chatSafeX;
            chatPadBottom = std::max(10.0f, lastSafeBottom + 8.0f) + chatSafeY;
            gamepadPromptShown = gamepadActive && !modalOpen && !controllerMenuOpen &&
                (gamepadCheatSheetOpen || isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold));
            chatBottomInset = std::max(chatPadBottom, (touchControlsVisible && gamepadPromptShown) ? (tvSafeArea ? 64.0f : 46.0f) : 0.0f);
            chatBoxW = chatExpanded
                ? (touchControlsVisible ? std::min(380.0f, static_cast<float>(sw) * 0.56f) : std::min(460.0f, std::max(160.0f, static_cast<float>(sw) - chatPadLeft * 2.0f)))
                : (touchControlsVisible ? std::min(300.0f, static_cast<float>(sw) * 0.42f) : std::min(420.0f, std::max(160.0f, static_cast<float>(sw) - chatPadLeft * 2.0f)));
            chatHdrH = chatExpanded ? (touchControlsVisible ? 42.0f : 32.0f) : 0.0f;
            chatFooterH = chatOpen ? 30.0f : ((!touchControlsVisible && !chatExpanded && !gamepadActive) ? 22.0f : 10.0f);
            chatBoxH = std::max(chatExpanded ? 96.0f : (touchControlsVisible ? 40.0f : 26.0f),
                                            chatHdrH + static_cast<float>(chatLines) * 16.0f + chatFooterH);
            chatX = touchControlsVisible ? ((static_cast<float>(sw) - chatBoxW) * 0.5f) : chatPadLeft;
            chatY = std::max(84.0f, static_cast<float>(sh) - chatBoxH - chatBottomInset);
            if (touchControlsVisible) chatY = std::max(84.0f, ui::liftedOverPanels(customHudLayout, chatX, chatY, chatBoxW, chatBoxH, static_cast<float>(sh)));
            showChatPanel = chatAllowed && !modalOpen && (chatLines > 0 || chatOpen || chatExpanded) && !(characterOpen && touchControlsVisible && !chatOpen && !chatExpanded);

}
