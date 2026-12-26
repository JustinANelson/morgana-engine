#include "app/TickFrame.hpp"

void AppContext::tickRenderModalsB(TickFrame& tf) {
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& btnY = tf.btnY; (void)btnY;
    auto& socialRect = tf.socialRect; (void)socialRect;
    auto& socialCloseRect = tf.socialCloseRect; (void)socialCloseRect;
    auto& phoneStrip = tf.phoneStrip; (void)phoneStrip;
    auto& isTermSkin = tf.isTermSkin; (void)isTermSkin;
    auto& hudLeft = tf.hudLeft; (void)hudLeft;
    auto& hudTop = tf.hudTop; (void)hudTop;
    auto& mobileLeftBottomY = tf.mobileLeftBottomY; (void)mobileLeftBottomY;
    auto& partyRowsNow = tf.partyRowsNow; (void)partyRowsNow;
            partyRowsNow = online ? worldState.partyRows(touchControlsVisible ? 4 : 5) : std::vector<state::PartyRow>{};
            // The server leaves a companion's name/sprite out when it matches the NPC definition: resolve from catalog.
            for (auto& row : partyRowsNow) {
                if (row.companion) {
                    row.name = resolveNpcName(row.name, row.npcId);
                    row.spriteId = resolveNpcSprite(row.spriteId, row.npcId);
                }
            }
            if (!partyRowsNow.empty() && !game.hud.hides("party_frames") && !questsOpen && !characterOpen) {
                auto hpColor = [&](float ratio) {
                    if (ratio <= 0.25f) SDL_SetRenderDrawColor(renderer, 230, 70, 70, 245);
                    else if (ratio <= 0.5f) SDL_SetRenderDrawColor(renderer, 236, 186, 70, 245);
                    else SDL_SetRenderDrawColor(renderer, 64, 198, 96, 240);
                };
                auto getPartyPortraitTex = [&](int spriteId) -> SDL_Texture* {
                    if (spriteId <= 0 || !assets) return nullptr;
                    if (auto it = partyPortraitTextures.find(spriteId); it != partyPortraitTextures.end()) {
                        return it->second;
                    }
                    const auto* sheet = assets->getSpriteSheet(spriteId);
                    if (!sheet) return nullptr;
                    const int cw = std::clamp(game.sprites.cellWidth, 16, sheet->width);
                    const int ch = std::clamp(game.sprites.cellHeight, 16, sheet->height);
                    render::RgbaBuffer cell(cw, ch);
                    for (int y = 0; y < ch; ++y) {
                        for (int x = 0; x < cw; ++x) {
                            cell.pixels[static_cast<std::size_t>(y * cw + x)] =
                                sheet->pixels[static_cast<std::size_t>(y * sheet->width + x)];
                        }
                    }
                    SDL_Texture* tex = assets->createNearestTexture(cell);
                    if (tex) partyPortraitTextures[spriteId] = tex;
                    return tex;
                };
                auto drawPartyHeadPortrait = [&](const SDL_FRect& box, int spriteId) {
                    render::ui::drawPortraitFrame(renderer, box);
                    if (SDL_Texture* spTex = getPartyPortraitTex(spriteId)) {
                        const float cw = static_cast<float>(std::max(16, game.sprites.cellWidth));
                        const float ch = static_cast<float>(std::max(16, game.sprites.cellHeight));
                        const SDL_FRect src{cw * 0.16f, ch * 0.08f, cw * 0.68f, ch * 0.44f};
                        const SDL_FRect dst{box.x + 2.0f, box.y + 2.0f, box.w - 4.0f, box.h - 4.0f};
                        SDL_RenderTexture(renderer, spTex, &src, &dst);
                    }
                };
                if (isTermSkin || render::ui::skinMode() == render::ui::SkinMode::Tactical) {
                    const bool isTacParty = (render::ui::skinMode() == render::ui::SkinMode::Tactical);
                    // Terminal skin: horizontal party cards beside the Player unit frame (or stacked left on portrait phones).
                    const bool portraitParty = phoneStrip && portraitTouchLayout(sw, sh);
                    const float cardW = portraitParty ? 168.0f : (phoneStrip ? 148.0f : 164.0f);
                    const float cardH = portraitParty ? 42.0f : (phoneStrip ? 48.0f : 48.0f);
                    const float startX = portraitParty ? hudLeft : (phoneStrip ? (hudLeft + kPhoneStripW + 8.0f) : 286.0f);
                    const float baseY = portraitParty
                        ? (mobileLeftBottomY + 6.0f)
                        : (!selectedTargetId.empty() ? ((phoneStrip ? hudTop : 10.0f) + 46.0f) : (phoneStrip ? hudTop : 10.0f));
                    const float maxRight = minimapShown() ? (minimapBoxRect(sw, sh).x - 8.0f) : (static_cast<float>(sw) - 16.0f);
                    float cx = startX;
                    float cy = baseY;
                    for (const auto& row : partyRowsNow) {
                        if (portraitParty) {
                            // Stack vertically on portrait phones so cards stay cleanly in the left column.
                        } else if (cx + cardW > maxRight && cx > startX) {
                            cx = startX;
                            cy += cardH + 6.0f;
                        }
                        const SDL_FRect cardR{cx, cy, cardW, cardH};
                        partyCardHits.push_back({cardR, row.id});
                        drawPanel(renderer, cardR, 8, 18, 34, 205);
                        const float pSz = cardH - 12.0f;
                        const SDL_FRect pBox{cardR.x + 6.0f, cardR.y + 6.0f, pSz, pSz};
                        drawPartyHeadPortrait(pBox, row.spriteId);
                        const float textX = pBox.x + pBox.w + 6.0f;
                        const float innerW = cardR.x + cardR.w - 8.0f - textX;
                        std::string mName = (row.leader ? "* " : "") + row.name;
                        while (mName.size() > 3 && measureUiText(mName) > innerW) i18n::utf8::popBack(mName);
                        if (!row.here) SDL_SetRenderDrawColor(renderer, 150, 160, 180, 255);
                        else if (isTacParty) SDL_SetRenderDrawColor(renderer, 241, 245, 249, 255);
                        else SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        drawScaledDebugText(renderer, textX, cardR.y + 6.0f, 1.0f, mName);
                        const float ratio = row.maxHp > 0 ? std::clamp(static_cast<float>(row.hp) / static_cast<float>(row.maxHp), 0.0f, 1.0f) : 1.0f;
                        const SDL_FRect barR{textX, cardR.y + (portraitParty ? 21.0f : 22.0f), innerW, 11.0f};
                        render::ui::drawStyledBar(renderer, barR, row.here ? ratio : 0.0f, 0.0f, isTacParty ? 132 : 64, isTacParty ? 204 : 212, isTacParty ? 22 : 126, 235);
                        if (row.maxHp > 0 && row.here) {
                            const std::string hpTxt = std::to_string(row.hp) + "/" + std::to_string(row.maxHp);
                            SDL_SetRenderDrawColor(renderer, 236, 248, 255, 255);
                            drawScaledDebugText(renderer, barR.x + 3.0f, barR.y + 1.0f, 0.82f, hpTxt);
                        }
                        if (portraitParty) {
                            cy += cardH + 6.0f;
                        } else {
                            cx += cardW + 6.0f;
                        }
                    }
                } else if (touchControlsVisible) {
                    // Phones: thin rows under the status strip (and the game's gauges there), portrait + name over an HP bar.
                    float ry = 10.0f + kPhoneStripH + 4.0f + hudUnitFrameExtra;
                    for (const auto& row : partyRowsNow) {
                        const SDL_FRect rowR{10.0f, ry, kPhoneStripW * 0.78f, 28.0f};
                        partyCardHits.push_back({rowR, row.id});
                        drawPanel(renderer, rowR, 10, 16, 26, 170);
                        const SDL_FRect pBox{rowR.x + 4.0f, rowR.y + 3.0f, 22.0f, 22.0f};
                        drawPartyHeadPortrait(pBox, row.spriteId);
                        const float textX = pBox.x + pBox.w + 5.0f;
                        std::string mName = (row.leader ? "* " : "") + row.name;
                        while (mName.size() > 3 && measureUiText(mName) > (rowR.x + rowR.w - 6.0f - textX)) i18n::utf8::popBack(mName);
                        if (!row.here) SDL_SetRenderDrawColor(renderer, 150, 160, 180, 255);
                        else SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255); // the party colour of names over heads
                        drawScaledDebugText(renderer, textX, rowR.y + 3.0f, 1.0f, mName);
                        const float ratio = row.maxHp > 0 ? std::clamp(static_cast<float>(row.hp) / static_cast<float>(row.maxHp), 0.0f, 1.0f) : 1.0f;
                        const SDL_FRect bg{textX, rowR.y + 19.0f, rowR.x + rowR.w - 6.0f - textX, 4.0f};
                        SDL_SetRenderDrawColor(renderer, 30, 36, 50, 230);
                        SDL_RenderFillRect(renderer, &bg);
                        hpColor(ratio);
                        const SDL_FRect fg{bg.x, bg.y, bg.w * (row.here ? ratio : 0.0f), bg.h};
                        SDL_RenderFillRect(renderer, &fg);
                        ry += 31.0f;
                    }
                } else {
                    const int mCount = static_cast<int>(partyRowsNow.size());
                    const float pHudH = 28.0f + static_cast<float>(mCount) * 26.0f;
                    const SDL_FRect pHudR{12.0f, 132.0f + hudUnitFrameExtra, 230.0f, pHudH};
                    drawPanel(renderer, pHudR, 12, 16, 26, 200);
                    SDL_SetRenderDrawColor(renderer, 160, 215, 255, 255);
                    const bool shareXp = worldState.party.has_value() ? worldState.party->shareXp : true;
                    drawScaledDebugText(renderer, pHudR.x + 10.0f, pHudR.y + 7.0f, 1.0f,
                                        std::string(tr("Party ")) + (worldState.party.has_value() ? (shareXp ? tr("(XP Share)") : tr("(Solo XP)")) : ""));
                    for (int i = 0; i < mCount; ++i) {
                        const auto& row = partyRowsNow[static_cast<std::size_t>(i)];
                        const float ry = pHudR.y + 24.0f + static_cast<float>(i) * 26.0f;
                        const SDL_FRect pBox{pHudR.x + 8.0f, ry, 20.0f, 20.0f};
                        drawPartyHeadPortrait(pBox, row.spriteId);
                        std::string mName = clipChars(row.name, 11);
                        if (row.leader) mName = "(L) " + mName;
                        SDL_SetRenderDrawColor(renderer, row.here ? 103 : 150, row.here ? 232 : 160, row.here ? 249 : 180, 255);
                        drawScaledDebugText(renderer, pBox.x + pBox.w + 6.0f, ry + 4.0f, 1.0f, mName);
                        const float ratio = row.maxHp > 0 ? std::clamp(static_cast<float>(row.hp) / static_cast<float>(row.maxHp), 0.0f, 1.0f) : 1.0f;
                        SDL_SetRenderDrawColor(renderer, 34, 42, 60, 230);
                        SDL_FRect barBg{pHudR.x + 148.0f, ry + 6.0f, 70.0f, 8.0f};
                        SDL_RenderFillRect(renderer, &barBg);
                        hpColor(ratio);
                        SDL_FRect barFg{pHudR.x + 148.0f, ry + 6.0f, 70.0f * (row.here ? ratio : 0.0f), 8.0f};
                        SDL_RenderFillRect(renderer, &barFg);
                    }
                }
            }
            // Social & Mail Window [L]
            if (socialOpen) {
                drawWindowPanel(renderer, socialRect, 248);
                const int liveComps = companionsNear();
                const int liveHumans = worldState.party.has_value() ? std::max(1, static_cast<int>(worldState.party->memberCharacterIds.size())) : 1;
                const int totalSlots = std::min(3, liveHumans + liveComps);
                std::string socTitle = tr("Party & Social [L]");
                if (liveHumans > 1 || liveComps > 0) socTitle += trf("  (Slots {totalSlots}/3)", {{"totalSlots", std::to_string(totalSlots)}});
                drawModalHeader(renderer, socialRect, socTitle, socialCloseRect);

                int unreadMail = 0;
                for (const auto& mm : worldState.mailInbox) {
                    if (!mm.read) ++unreadMail;
                }
                const std::string mailTabLabel = unreadMail > 0 ? (trf("Mail ({unreadMail})", {{"unreadMail", std::to_string(unreadMail)}})) : tr("Mail");
                const std::string tabLabels[4] = {tr("Party"), tr("Guild"), tr("Friends"), mailTabLabel};
                const float tabW = (socialRect.w - 32.0f - 18.0f) / 4.0f;
                for (int t = 0; t < 4; ++t) {
                    const SDL_FRect tabR{socialRect.x + 16.0f + static_cast<float>(t) * (tabW + 6.0f), socialRect.y + 40.0f, tabW, 26.0f};
                    const bool active = (socialTab == t);
                    drawPanel(renderer, tabR, active ? 46 : 24, active ? 76 : 32, active ? 124 : 50, 240);
                    SDL_SetRenderDrawColor(renderer, active ? 255 : 190, active ? 255 : 205, 235, 255);
                    drawScaledDebugText(renderer, tabR.x + 12.0f, tabR.y + 7.0f, 1.0f, tabLabels[t]);
                }

                const float btnY = socialRect.y + socialRect.h - 40.0f;
                const std::string targetName = selectedTargetPlayerName();

                if (socialTab == 0) {
                    if (!worldState.party.has_value()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, targetName.empty() ? tr("Not in a party. Select a player near you, then press Invite.") : tr("Not in a party."));
                        if (!targetName.empty()) {
                            SDL_SetRenderDrawColor(renderer, 150, 225, 180, 255);
                            drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 108.0f, 1.0f, trf("Selected target: {targetName}", {{"targetName", targetName}}));
                        }
                    } else {
                        const auto& pty = *worldState.party;
                        SDL_SetRenderDrawColor(renderer, 215, 232, 255, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 80.0f, 1.0f,
                                            trf("Members ({memberCharacterIds}) | XP Share: {pty}", {{"memberCharacterIds", std::to_string(pty.memberCharacterIds.size())}, {"pty", (pty.shareXp ? "ON" : "OFF")}}));
                        const int mCount = std::min(6, static_cast<int>(pty.memberCharacterIds.size()));
                        for (int i = 0; i < mCount; ++i) {
                            const std::string& cid = pty.memberCharacterIds[static_cast<std::size_t>(i)];
                            std::string mLine = cid;
                            if (auto pit = worldState.players.find(cid); pit != worldState.players.end()) {
                                mLine = trf("{second} (Lv.{second2} HP {hp}/{maxHp})", {{"second", pit->second.name}, {"second2", std::to_string(pit->second.level)}, {"hp", std::to_string(pit->second.hp)}, {"maxHp", std::to_string(pit->second.maxHp)}});
                            }
                            if (cid == pty.leaderCharacterId) mLine += tr(" [Leader]");
                            SDL_SetRenderDrawColor(renderer, 228, 240, 255, 255);
                            drawScaledDebugText(renderer, socialRect.x + 20.0f, socialRect.y + 106.0f + static_cast<float>(i) * 24.0f, 1.0f, mLine);
                        }
                    }
                    const SDL_FRect xpBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect invBtn{socialRect.x + 124.0f, btnY, 114.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 244.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    drawPanel(renderer, xpBtn, 36, 56, 86, 240);
                    drawPanel(renderer, invBtn, !targetName.empty() ? 40 : 28, !targetName.empty() ? 92 : 36, !targetName.empty() ? 66 : 48, 240);
                    drawPanel(renderer, accBtn, 38, 86, 128, 240);
                    drawPanel(renderer, lveBtn, 112, 46, 52, 240);
                    if (gamepadActive) {
                        const SDL_FRect* pBtns[4] = {&xpBtn, &invBtn, &accBtn, &lveBtn};
                        const int pf = std::clamp(focusedSocialItem, 0, 3);
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, pBtns[pf]);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, xpBtn.x + 14.0f, xpBtn.y + 8.0f, 1.0f, tr("XP Share"));
                    drawScaledDebugText(renderer, invBtn.x + 12.0f, invBtn.y + 8.0f, 1.0f, tr("Invite"));
                    drawScaledDebugText(renderer, accBtn.x + 20.0f, accBtn.y + 8.0f, 1.0f, tr("Accept"));
                    drawScaledDebugText(renderer, lveBtn.x + 18.0f, lveBtn.y + 8.0f, 1.0f, tr("Leave"));
                } else if (socialTab == 1) {
                    if (!worldState.guild.has_value()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Not in a guild."));
                    } else {
                        const auto& g = *worldState.guild;
                        SDL_SetRenderDrawColor(renderer, 250, 220, 115, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 80.0f, 1.0f,
                                            g.name + (g.tag.empty() ? "" : (" [" + g.tag + "]")));
                        if (!g.motd.empty()) {
                            SDL_SetRenderDrawColor(renderer, 185, 205, 232, 255);
                            drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 102.0f, 1.0f, trf("MOTD: {motd}", {{"motd", clipChars(g.motd, 48)}}));
                        }
                        const int rCount = std::min(6, static_cast<int>(worldState.guildRoster.size()));
                        for (int i = 0; i < rCount; ++i) {
                            const auto& gm = worldState.guildRoster[static_cast<std::size_t>(i)];
                            SDL_SetRenderDrawColor(renderer, gm.online ? 155 : 135, gm.online ? 235 : 145, gm.online ? 175 : 165, 255);
                            drawScaledDebugText(renderer, socialRect.x + 20.0f, socialRect.y + 128.0f + static_cast<float>(i) * 22.0f, 1.0f,
                                                trf("{gm} [{rank}] Lv.{gm2}{gm3}", {{"gm", gm.name}, {"rank", gm.rank}, {"gm2", std::to_string(gm.level)}, {"gm3", (gm.online ? tr(" (On)") : "")}}));
                        }
                    }
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 124.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    drawPanel(renderer, refBtn, 36, 56, 86, 240);
                    drawPanel(renderer, accBtn, 38, 86, 128, 240);
                    drawPanel(renderer, lveBtn, 112, 46, 52, 240);
                    if (gamepadActive) {
                        const SDL_FRect* gBtns[3] = {&refBtn, &accBtn, &lveBtn};
                        const int gf = std::clamp(focusedSocialItem, 0, 2);
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, gBtns[gf]);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, refBtn.x + 20.0f, refBtn.y + 8.0f, 1.0f, tr("Refresh"));
                    drawScaledDebugText(renderer, accBtn.x + 24.0f, accBtn.y + 8.0f, 1.0f, tr("Accept"));
                    drawScaledDebugText(renderer, lveBtn.x + 20.0f, lveBtn.y + 8.0f, 1.0f, tr("Leave"));
                } else if (socialTab == 2) {
                    if (worldState.friends.empty()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Friends list is empty."));
                    } else {
                        const int fCount = std::min(6, static_cast<int>(worldState.friends.size()));
                        for (int i = 0; i < fCount; ++i) {
                            const auto& fe = worldState.friends[static_cast<std::size_t>(i)];
                            const float ry = socialRect.y + 78.0f + static_cast<float>(i) * 26.0f;
                            SDL_SetRenderDrawColor(renderer, fe.online ? 155 : 145, fe.online ? 235 : 155, fe.online ? 175 : 175, 255);
                            drawScaledDebugText(renderer, socialRect.x + 18.0f, ry + 4.0f, 1.0f,
                                                fe.name + (fe.online ? (trf(" Lv.{fe} (Online)", {{"fe", std::to_string(fe.level)}})) : tr(" (Offline)")));
                            const SDL_FRect remBtn{socialRect.x + socialRect.w - 46.0f, ry, 28.0f, 22.0f};
                            drawPanel(renderer, remBtn, 108, 44, 52, 235);
                            if (gamepadActive && focusedSocialItem == i) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &remBtn);
                            }
                            SDL_SetRenderDrawColor(renderer, 255, 225, 225, 255);
                            drawScaledDebugText(renderer, remBtn.x + 9.0f, remBtn.y + 5.0f, 1.0f, "X");
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 145, 165, 198, 255);
                    drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + socialRect.h - 68.0f, 1.0f,
                                        trf("Ignored players: {ignoredNames}", {{"ignoredNames", std::to_string(worldState.ignoredNames.size())}}));
                    const SDL_FRect addBtn{socialRect.x + 16.0f, btnY, 120.0f, 28.0f};
                    const SDL_FRect ignBtn{socialRect.x + 142.0f, btnY, 128.0f, 28.0f};
                    const SDL_FRect refBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    drawPanel(renderer, addBtn, !targetName.empty() ? 40 : 28, !targetName.empty() ? 92 : 36, !targetName.empty() ? 66 : 48, 240);
                    drawPanel(renderer, ignBtn, !targetName.empty() ? 98 : 28, !targetName.empty() ? 62 : 36, !targetName.empty() ? 42 : 48, 240);
                    drawPanel(renderer, refBtn, 36, 56, 86, 240);
                    if (gamepadActive) {
                        const int fCnt = std::min(6, static_cast<int>(worldState.friends.size()));
                        if (focusedSocialItem >= fCnt && focusedSocialItem < fCnt + 3) {
                            const SDL_FRect* fBtns[3] = {&addBtn, &ignBtn, &refBtn};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, fBtns[focusedSocialItem - fCnt]);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, addBtn.x + 14.0f, addBtn.y + 8.0f, 1.0f, tr("Add Target"));
                    drawScaledDebugText(renderer, ignBtn.x + 10.0f, ignBtn.y + 8.0f, 1.0f, tr("Ignore Tgt"));
                    drawScaledDebugText(renderer, refBtn.x + 14.0f, refBtn.y + 8.0f, 1.0f, tr("Refresh"));
                } else if (socialTab == 3) {
                    if (worldState.mailInbox.empty()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 84.0f, 1.0f, tr("Mailbox is empty."));
                    } else {
                        const int mCount = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                        for (int i = 0; i < mCount; ++i) {
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(i)];
                            const SDL_FRect rowR{socialRect.x + 16.0f, socialRect.y + 76.0f + static_cast<float>(i) * 28.0f, socialRect.w - 32.0f, 24.0f};
                            const bool sel = (selectedMailIdx == i);
                            drawPanel(renderer, rowR, sel ? 42 : 22, sel ? 62 : 28, sel ? 96 : 44, 235);
                            if (gamepadActive && focusedSocialItem == i) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &rowR);
                            }
                            SDL_SetRenderDrawColor(renderer, mm.read ? 185 : 255, mm.read ? 200 : 230, mm.read ? 225 : 140, 255);
                            const std::string tag = mm.attachedItem.has_value() && !mm.claimed ? tr(" [Item]") : "";
                            drawScaledDebugText(renderer, rowR.x + 8.0f, rowR.y + 6.0f, 1.0f,
                                                (mm.read ? "" : "* ") + mm.senderName + ": " + clipChars(mm.subject, 24) + tag);
                        }
                        if (selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                            const auto bodyLines = ui::wrapText(mm.body, socialRect.w - 32.0f, measureUiText);
                            SDL_SetRenderDrawColor(renderer, 218, 230, 248, 255);
                            for (int bi = 0; bi < std::min(3, static_cast<int>(bodyLines.size())); ++bi) {
                                drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 222.0f + static_cast<float>(bi) * 14.0f, 1.0f, bodyLines[static_cast<std::size_t>(bi)]);
                            }
                            if (mm.attachedItem.has_value()) {
                                auto iit = itemCatalog.find(mm.attachedItem->itemId);
                                const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(mm.attachedItem->itemId)}}));
                                SDL_SetRenderDrawColor(renderer, 250, 220, 120, 255);
                                drawScaledDebugText(renderer, socialRect.x + 16.0f, socialRect.y + 266.0f, 1.0f,
                                                    trf("Attachment: {iname} x{attachedItem}{mm}", {{"iname", iname}, {"attachedItem", std::to_string(mm.attachedItem->amount)}, {"mm", (mm.claimed ? tr(" (Claimed)") : "")}}));
                            }
                        }
                    }
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect clmBtn{socialRect.x + 120.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect delBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    drawPanel(renderer, refBtn, 36, 56, 86, 240);
                    drawPanel(renderer, clmBtn, 40, 102, 68, 240);
                    drawPanel(renderer, delBtn, 112, 46, 52, 240);
                    if (gamepadActive) {
                        const int mCnt = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                        if (focusedSocialItem >= mCnt && focusedSocialItem < mCnt + 3) {
                            const SDL_FRect* mBtns[3] = {&refBtn, &clmBtn, &delBtn};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, mBtns[focusedSocialItem - mCnt]);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, refBtn.x + 14.0f, refBtn.y + 8.0f, 1.0f, tr("Refresh"));
                    drawScaledDebugText(renderer, clmBtn.x + 28.0f, clmBtn.y + 8.0f, 1.0f, tr("Claim"));
                    drawScaledDebugText(renderer, delBtn.x + 18.0f, delBtn.y + 8.0f, 1.0f, tr("Delete"));
                }
            }

            // Player-to-Player Trade Window [T]
    tickRenderTradeStall(tf);
}
