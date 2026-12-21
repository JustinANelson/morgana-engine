#include "app/TickFrame.hpp"

void AppContext::tickRenderTradeStall(TickFrame& tf) {
    auto& pw = tf.pw; (void)pw;
    auto& ph = tf.ph; (void)ph;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& btnY = tf.btnY; (void)btnY;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
    auto& tradeRect = tf.tradeRect; (void)tradeRect;
    auto& marketRect = tf.marketRect; (void)marketRect;
    auto& marketCloseRect = tf.marketCloseRect; (void)marketCloseRect;
    auto& marketRefreshRect = tf.marketRefreshRect; (void)marketRefreshRect;
    auto& marketPrevRect = tf.marketPrevRect; (void)marketPrevRect;
    auto& marketNextRect = tf.marketNextRect; (void)marketNextRect;
    auto& stallRect = tf.stallRect; (void)stallRect;
    auto& stallCloseRect = tf.stallCloseRect; (void)stallCloseRect;
    auto& trainRepRect = tf.trainRepRect; (void)trainRepRect;
    auto& bankRect = tf.bankRect; (void)bankRect;
    auto& bankCloseRect = tf.bankCloseRect; (void)bankCloseRect;
    auto& bankBagRect = tf.bankBagRect; (void)bankBagRect;
    auto& bankWithdrawRect = tf.bankWithdrawRect; (void)bankWithdrawRect;
            if (worldState.tradeSession.has_value()) {
                const auto& ts = *worldState.tradeSession;
                const bool amInitiator = (ts.initiatorId == worldState.localCharacterId);
                const auto& myOffer = amInitiator ? ts.initiatorOffer : ts.partnerOffer;
                const auto& theirOffer = amInitiator ? ts.partnerOffer : ts.initiatorOffer;
                const bool myLocked = amInitiator ? ts.initiatorLocked : ts.partnerLocked;
                const bool theirLocked = amInitiator ? ts.partnerLocked : ts.initiatorLocked;
                const bool myConf = amInitiator ? ts.initiatorConfirmed : ts.partnerConfirmed;
                const bool theirConf = amInitiator ? ts.partnerConfirmed : ts.initiatorConfirmed;

                drawPanel(renderer, tradeRect, 14, 18, 30, 245);
                SDL_SetRenderDrawColor(renderer, 240, 225, 140, 255);
                drawScaledDebugText(renderer, tradeRect.x + 16.0f, tradeRect.y + 14.0f, 1.0f, tr("Player Trade"));

                const float halfW = (tradeRect.w - 44.0f) * 0.5f;
                const SDL_FRect myBox{tradeRect.x + 16.0f, tradeRect.y + 42.0f, halfW, 214.0f};
                const SDL_FRect thBox{tradeRect.x + 28.0f + halfW, tradeRect.y + 42.0f, halfW, 214.0f};
                drawPanel(renderer, myBox, 20, 26, 42, 235);
                drawPanel(renderer, thBox, 20, 26, 42, 235);
                SDL_SetRenderDrawColor(renderer, 165, 235, 185, 255);
                drawScaledDebugText(renderer, myBox.x + 8.0f, myBox.y + 8.0f, 1.0f, std::string(tr("Your Offer")) + (myConf ? tr(" [OK]") : (myLocked ? tr(" [Lock]") : "")));
                SDL_SetRenderDrawColor(renderer, 175, 215, 250, 255);
                drawScaledDebugText(renderer, thBox.x + 8.0f, thBox.y + 8.0f, 1.0f, std::string(tr("Partner")) + (theirConf ? tr(" [OK]") : (theirLocked ? tr(" [Lock]") : "")));

                auto drawOfferList = [&](const SDL_FRect& box, const std::vector<protocol::InventorySlot>& items) {
                    const int cnt = std::min(6, static_cast<int>(items.size()));
                    for (int i = 0; i < cnt; ++i) {
                        const auto& st = items[static_cast<std::size_t>(i)];
                        auto iit = itemCatalog.find(st.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(st.itemId)}}));
                        SDL_SetRenderDrawColor(renderer, 232, 240, 255, 255);
                        drawScaledDebugText(renderer, box.x + 10.0f, box.y + 32.0f + static_cast<float>(i) * 28.0f, 1.0f,
                                            clipChars(iname, 16) + " x" + std::to_string(st.amount));
                    }
                };
                drawOfferList(myBox, myOffer);
                drawOfferList(thBox, theirOffer);

                const float btnY = tradeRect.y + tradeRect.h - 40.0f;
                const SDL_FRect addBtn{tradeRect.x + 16.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect lockBtn{tradeRect.x + 122.0f, btnY, 94.0f, 28.0f};
                const SDL_FRect confBtn{tradeRect.x + 222.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect cancBtn{tradeRect.x + tradeRect.w - 102.0f, btnY, 86.0f, 28.0f};
                drawPanel(renderer, addBtn, 38, 76, 122, 240);
                drawPanel(renderer, lockBtn, myLocked ? 86 : 42, myLocked ? 98 : 68, 48, 240);
                drawPanel(renderer, confBtn, 40, 108, 72, 240);
                drawPanel(renderer, cancBtn, 118, 46, 52, 240);
                if (gamepadActive) {
                    const SDL_FRect* tBtns[4] = {&addBtn, &lockBtn, &confBtn, &cancBtn};
                    const int tf = std::clamp(focusedTradeBtn, 0, 3);
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, tBtns[tf]);
                }
                SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                drawScaledDebugText(renderer, addBtn.x + 14.0f, addBtn.y + 8.0f, 1.0f, tr("Add Slot"));
                drawScaledDebugText(renderer, lockBtn.x + 24.0f, lockBtn.y + 8.0f, 1.0f, tr("Lock"));
                drawScaledDebugText(renderer, confBtn.x + 18.0f, confBtn.y + 8.0f, 1.0f, tr("Confirm"));
                drawScaledDebugText(renderer, cancBtn.x + 14.0f, cancBtn.y + 8.0f, 1.0f, tr("Cancel"));
            }

            // Player Stall Window
            if (worldState.activeStall.has_value()) {
                const auto& st = *worldState.activeStall;
                drawWindowPanel(renderer, stallRect, 248);
                drawModalHeader(renderer, stallRect, (st.title.empty() ? (trf("{ownerName}'s Stall", {{"ownerName", st.ownerName}})) : st.title) + (st.open ? "" : tr(" (Closed)")), stallCloseRect);

                const int gCount = std::min(6, static_cast<int>(st.goods.size()));
                if (gCount == 0) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, stallRect.x + 16.0f, stallRect.y + 56.0f, 1.0f, tr("No goods listed."));
                } else {
                    for (int i = 0; i < gCount; ++i) {
                        const auto& g = st.goods[static_cast<std::size_t>(i)];
                        const float ry = stallRect.y + 48.0f + static_cast<float>(i) * 36.0f;
                        auto iit = itemCatalog.find(g.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(g.itemId)}}));
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{stallRect.x + 16.0f, ry + 2.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                        drawScaledDebugText(renderer, stallRect.x + 50.0f, ry + 4.0f, 1.0f, iname + " x" + std::to_string(g.amount));
                        SDL_SetRenderDrawColor(renderer, 245, 210, 100, 255);
                        drawScaledDebugText(renderer, stallRect.x + 50.0f, ry + 19.0f, 1.0f, std::to_string(g.unitPrice) + " " + currencyName);

                        const SDL_FRect actBtn{stallRect.x + stallRect.w - 76.0f, ry + 4.0f, 60.0f, 26.0f};
                        drawPanel(renderer, actBtn, st.own ? 112 : 40, st.own ? 46 : 108, st.own ? 52 : 72, 245);
                        if (gamepadActive && focusedStallItem == i) {
                            const SDL_FRect sr{stallRect.x + 12.0f, ry, stallRect.w - 24.0f, 34.0f};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &sr);
                        }
                        SDL_SetRenderDrawColor(renderer, 245, 255, 245, 255);
                        drawScaledDebugText(renderer, actBtn.x + 16.0f, actBtn.y + 8.0f, 1.0f, st.own ? tr("Rem") : tr("Buy"));
                    }
                }
                if (st.own) {
                    const SDL_FRect toggleBtn{stallRect.x + 16.0f, stallRect.y + stallRect.h - 40.0f, 130.0f, 28.0f};
                    drawPanel(renderer, toggleBtn, 38, 76, 122, 240);
                    if (gamepadActive && focusedStallItem == gCount) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &toggleBtn);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                    drawScaledDebugText(renderer, toggleBtn.x + 14.0f, toggleBtn.y + 8.0f, 1.0f, st.open ? tr("Close Stall") : tr("Open Stall"));
                }
            }

            // Player Market Window [B]
            if (marketOpen) {
                drawWindowPanel(renderer, marketRect, 248);
                drawModalHeader(renderer, marketRect, tr("Player Market [B]"), marketCloseRect);
                drawPanel(renderer, marketRefreshRect, 36, 56, 86, 235);
                if (gamepadActive && focusedMarketRow < 0) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &marketRefreshRect);
                }
                SDL_SetRenderDrawColor(renderer, 225, 240, 255, 255);
                drawScaledDebugText(renderer, marketRefreshRect.x + 10.0f, marketRefreshRect.y + 8.0f, 1.0f, tr("Refresh"));

                const int total = static_cast<int>(worldState.marketListings.size());
                const int pageSize = 6;
                if (total == 0) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, marketRect.x + 16.0f, marketRect.y + 56.0f, 1.0f, tr("No active market listings."));
                } else {
                    for (int row = 0; row < pageSize; ++row) {
                        const int idx = marketScrollOffset + row;
                        if (idx >= total) break;
                        const auto& ml = worldState.marketListings[static_cast<std::size_t>(idx)];
                        const float ry = marketRect.y + 46.0f + static_cast<float>(row) * 42.0f;
                        if (gamepadActive && focusedMarketRow == idx) {
                            const SDL_FRect mr{marketRect.x + 12.0f, ry, marketRect.w - 24.0f, 38.0f};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &mr);
                        }
                        auto iit = itemCatalog.find(ml.item.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(ml.item.itemId)}}));
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{marketRect.x + 16.0f, ry + 4.0f, 30.0f, 30.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                        drawScaledDebugText(renderer, marketRect.x + 54.0f, ry + 5.0f, 1.0f,
                                            iname + " x" + std::to_string(ml.item.amount) + " (" + ml.sellerName + ")");
                        SDL_SetRenderDrawColor(renderer, 245, 210, 100, 255);
                        drawScaledDebugText(renderer, marketRect.x + 54.0f, ry + 22.0f, 1.0f,
                                            std::to_string(ml.priceCurrencyAmount) + " " + currencyName);

                        const bool isMine = (ml.sellerCharacterId == worldState.localCharacterId);
                        const SDL_FRect actBtn{marketRect.x + marketRect.w - 82.0f, ry + 6.0f, 66.0f, 28.0f};
                        drawPanel(renderer, actBtn, isMine ? 112 : 40, isMine ? 46 : 108, isMine ? 52 : 72, 245);
                        SDL_SetRenderDrawColor(renderer, 245, 255, 245, 255);
                        drawScaledDebugText(renderer, actBtn.x + 14.0f, actBtn.y + 8.0f, 1.0f, isMine ? tr("Cancel") : tr("Buy"));
                    }
                    if (marketScrollOffset > 0) {
                        drawPanel(renderer, marketPrevRect, 34, 48, 74, 235);
                        SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                        drawScaledDebugText(renderer, marketPrevRect.x + 18.0f, marketPrevRect.y + 9.0f, 1.0f, tr("Prev"));
                    }
                    if (marketScrollOffset + pageSize < total) {
                        drawPanel(renderer, marketNextRect, 34, 48, 74, 235);
                        SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                        drawScaledDebugText(renderer, marketNextRect.x + 18.0f, marketNextRect.y + 9.0f, 1.0f, tr("Next"));
                    }
                }
            }

            // Guild Bank Vault Window
            if (guildBankOpen) {
                drawWindowPanel(renderer, bankRect, 248);
                drawModalHeader(renderer, bankRect, tr("Guild Vault"), bankCloseRect);
                drawPanel(renderer, bankBagRect, 36, 56, 86, 235);
                SDL_SetRenderDrawColor(renderer, 225, 240, 255, 255);
                drawScaledDebugText(renderer, bankBagRect.x + 12.0f, bankBagRect.y + 8.0f, 1.0f, tr("Bag"));

                const float gridX = bankRect.x + 16.0f;
                const float gridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    const bool sel = (selectedGuildBankSlot == i);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    if (worldState.guild.has_value() && i < static_cast<int>(worldState.guild->bankSlots.size()) &&
                        worldState.guild->bankSlots[static_cast<std::size_t>(i)].has_value()) {
                        const auto& slot = *worldState.guild->bankSlots[static_cast<std::size_t>(i)];
                        if (auto it = itemCatalog.find(slot.itemId); it != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(it->second.iconId)) {
                                SDL_FRect dst{slotRect.x + 5.0f, slotRect.y + 5.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        if (slot.amount > 1) {
                            SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 34.0f, 1.0f, "x" + std::to_string(slot.amount));
                        }
                    }
                }
                if (worldState.guild.has_value() && selectedGuildBankSlot >= 0 &&
                    selectedGuildBankSlot < static_cast<int>(worldState.guild->bankSlots.size()) &&
                    worldState.guild->bankSlots[static_cast<std::size_t>(selectedGuildBankSlot)].has_value()) {
                    drawPanel(renderer, bankWithdrawRect, 40, 108, 72, 245);
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, bankWithdrawRect.x + 24.0f, bankWithdrawRect.y + 12.0f, 1.0f, tr("Withdraw"));
                }
                const SDL_FRect upgBtn{bankRect.x + bankRect.w - 118.0f, bankRect.y + bankRect.h - 42.0f, 104.0f, 32.0f};
                drawPanel(renderer, upgBtn, 48, 66, 112, 245);
                SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                drawScaledDebugText(renderer, upgBtn.x + 18.0f, upgBtn.y + 12.0f, 1.0f, tr("Upgrade"));
            }

            // Picture Overlay (s_show_picture)
            if (worldState.activePicture.has_value()) {
                const auto& ap = *worldState.activePicture;
                if (SDL_Texture* picTex = assets->getPicture(ap.pictureId)) {
                    float pw = 0.0f, ph = 0.0f;
                    SDL_GetTextureSize(picTex, &pw, &ph);
                    if (pw > 0.0f && ph > 0.0f) {
                        const float maxW = static_cast<float>(sw) * 0.72f;
                        const float maxH = static_cast<float>(sh) * 0.68f;
                        const float s = std::min(1.0f, std::min(maxW / pw, maxH / ph));
                        const float dw = pw * s;
                        const float dh = ph * s;
                        const SDL_FRect picBox{(static_cast<float>(sw) - dw) * 0.5f - 8.0f, (static_cast<float>(sh) - dh) * 0.5f - 28.0f, dw + 16.0f, dh + 36.0f};
                        drawPanel(renderer, picBox, 10, 14, 22, 235);
                        if (!ap.title.empty()) {
                            SDL_SetRenderDrawColor(renderer, 250, 225, 140, 255);
                            drawScaledDebugText(renderer, picBox.x + 12.0f, picBox.y + 8.0f, 1.0f, ap.title);
                        }
                        const SDL_FRect dst{picBox.x + 8.0f, picBox.y + 28.0f, dw, dh};
                        SDL_RenderTexture(renderer, picTex, nullptr, &dst);
                    }
                } else {
                    const SDL_FRect picBox{(static_cast<float>(sw) - 280.0f) * 0.5f, 80.0f, 280.0f, 52.0f};
                    drawPanel(renderer, picBox, 12, 16, 26, 220);
                    SDL_SetRenderDrawColor(renderer, 240, 235, 200, 255);
                    drawScaledDebugText(renderer, picBox.x + 14.0f, picBox.y + 18.0f, 1.0f, ap.title.empty() ? ap.pictureId : ap.title);
                }
            }

            // Offline Training Report Modal
            if (worldState.offlineTrainingReport.has_value()) {
                const auto& rep = *worldState.offlineTrainingReport;
                drawPanel(renderer, trainRepRect, 14, 18, 30, 245);
                SDL_SetRenderDrawColor(renderer, 150, 235, 175, 255);
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 16.0f, 1.0f, tr("Offline Training Report"));
                SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 48.0f, 1.0f,
                                    rep.focusName + " (" + rep.focusKind + ")");
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 72.0f, 1.0f,
                                    trf("Level: {startLevel} -> {endLevel}", {{"startLevel", std::to_string(rep.startLevel)}, {"endLevel", std::to_string(rep.endLevel)}}));
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 96.0f, 1.0f,
                                    trf("Trained: {minutesTrained}m | Hits: {hitsAwarded}", {{"minutesTrained", std::to_string(rep.minutesTrained)}, {"hitsAwarded", std::to_string(rep.hitsAwarded)}}));
                drawScaledDebugText(renderer, trainRepRect.x + 16.0f, trainRepRect.y + 120.0f, 1.0f,
                                    trf("Fuel Left: {remainingFuelSeconds}m", {{"remainingFuelSeconds", std::to_string(rep.remainingFuelSeconds / 60)}}));
                const SDL_FRect okBtn{trainRepRect.x + trainRepRect.w - 116.0f, trainRepRect.y + trainRepRect.h - 42.0f, 100.0f, 28.0f};
                drawPanel(renderer, okBtn, 40, 108, 72, 245);
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                drawScaledDebugText(renderer, okBtn.x + 38.0f, okBtn.y + 8.0f, 1.0f, "OK");
            }


}
