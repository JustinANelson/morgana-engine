#include "app/TickFrame.hpp"

bool AppContext::tickHandleWorldTap(TickFrame& tf, float mx, float my, bool fromMouse) {
    auto& pw = tf.pw; (void)pw;
    auto& btnY = tf.btnY; (void)btnY;
    auto& dlgChoiceCount = tf.dlgChoiceCount; (void)dlgChoiceCount;
    auto& dlgRect = tf.dlgRect; (void)dlgRect;
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
    auto& shopRect = tf.shopRect; (void)shopRect;
    auto& shopCloseRect = tf.shopCloseRect; (void)shopCloseRect;
    auto& shopBagRect = tf.shopBagRect; (void)shopBagRect;
    auto& shopBuyTabRect = tf.shopBuyTabRect; (void)shopBuyTabRect;
    auto& shopSellTabRect = tf.shopSellTabRect; (void)shopSellTabRect;
    auto& shopBuybackTabRect = tf.shopBuybackTabRect; (void)shopBuybackTabRect;
    auto& shopPageSize = tf.shopPageSize; (void)shopPageSize;
    auto& shopPrevRect = tf.shopPrevRect; (void)shopPrevRect;
    auto& shopNextRect = tf.shopNextRect; (void)shopNextRect;
    auto& wMapRect = tf.wMapRect; (void)wMapRect;
    auto& wMapCloseRect = tf.wMapCloseRect; (void)wMapCloseRect;
    auto& socialRect = tf.socialRect; (void)socialRect;
    auto& socialCloseRect = tf.socialCloseRect; (void)socialCloseRect;
    auto& tradeRect = tf.tradeRect; (void)tradeRect;
    auto& marketRect = tf.marketRect; (void)marketRect;
    auto& marketCloseRect = tf.marketCloseRect; (void)marketCloseRect;
    auto& marketRefreshRect = tf.marketRefreshRect; (void)marketRefreshRect;
    auto& marketPrevRect = tf.marketPrevRect; (void)marketPrevRect;
    auto& marketNextRect = tf.marketNextRect; (void)marketNextRect;
    auto& stallRect = tf.stallRect; (void)stallRect;
    auto& stallCloseRect = tf.stallCloseRect; (void)stallCloseRect;
    auto& textInRect = tf.textInRect; (void)textInRect;
    auto& plugLayout = tf.plugLayout; (void)plugLayout;
    auto& plugRect = tf.plugRect; (void)plugRect;
    auto& skillsRect = tf.skillsRect; (void)skillsRect;
    auto& skillsCloseRect = tf.skillsCloseRect; (void)skillsCloseRect;
    auto& bankRect = tf.bankRect; (void)bankRect;
    auto& bankCloseRect = tf.bankCloseRect; (void)bankCloseRect;
    auto& bankBagRect = tf.bankBagRect; (void)bankBagRect;
    auto& bankWithdrawRect = tf.bankWithdrawRect; (void)bankWithdrawRect;
    auto dlgChoiceRect = [&](int i) -> SDL_FRect { return tf_dlgChoiceRect(tf, i); };
    auto buildSellableEntries = [&](int shopCurrencyId, int sellRatePercent) -> std::vector<ShopSellEntry> { return tf_buildSellableEntries(tf, shopCurrencyId, sellRatePercent); };
    (void)fromMouse;
            if (tapCustomHud(mx, my)) return true;
            if (worldState.activeTextInput.has_value()) {
                const SDL_FRect okBtn{textInRect.x + 16.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                const SDL_FRect cancelBtn{textInRect.x + textInRect.w - 136.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                if (pointInRect(mx, my, okBtn)) {
                    const int eid = worldState.activeTextInput->eventId;
                    const std::string val = worldState.textInputDraft;
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, val, false}));
                    }
                } else if (pointInRect(mx, my, cancelBtn)) {
                    const int eid = worldState.activeTextInput->eventId;
                    worldState.activeTextInput.reset();
                    worldState.textInputDraft.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::SubmitTextInputPacket{eid, "", true}));
                    }
                }
                return true;
            }
            if (worldState.activePluginWindow.has_value()) {
                const auto& pw = *worldState.activePluginWindow;
                if (pw.closable && plugLayout.close.w > 0.0f && plugLayout.close.contains(mx, my)) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                    return true;
                }
                if (plugLayout.scrollable && plugLayout.scrollUp.contains(mx, my)) {
                    pluginScroll = std::max(0.0f, pluginScroll - plugLayout.content.h * 0.75f);
                    return true;
                }
                if (plugLayout.scrollable && plugLayout.scrollDown.contains(mx, my)) {
                    pluginScroll = std::min(plugLayout.maxScroll, pluginScroll + plugLayout.content.h * 0.75f);
                    return true;
                }
                for (std::size_t i = 0; i < plugLayout.inputs.size(); ++i) {
                    if (plugLayout.inputs[i].contains(mx, my)) {
                        activePluginInputIdx = static_cast<int>(i);
                        return true;
                    }
                }
                if (online && ws.isConnected()) {
                    for (const auto& tab : plugLayout.tabs) {
                        if (tab.rect.contains(mx, my)) {
                            sendPluginAction(pw.id, tab.id);
                            return true;
                        }
                    }
                    for (const auto& card : plugLayout.cards) {
                        if (card.enabled && !card.action.empty() && card.rect.contains(mx, my)) {
                            sendPluginAction(pw.id, card.action);
                            return true;
                        }
                    }
                    for (std::size_t i = 0; i < plugLayout.buttons.size(); ++i) {
                        const auto& btn = pw.buttons[i];
                        if (btn.enabled && plugLayout.buttons[i].contains(mx, my)) {
                            sendPluginAction(pw.id, btn.id);
                            return true;
                        }
                    }
                    for (const auto& tr : plugLayout.tapRows) {
                        if (tr.rect.contains(mx, my)) {
                            sendPluginAction(pw.id, tr.action);
                            return true;
                        }
                    }
                }
                if (pointInRect(mx, my, plugRect)) return true;
            }
            if (worldState.offlineTrainingReport.has_value()) {
                worldState.offlineTrainingReport.reset();
                return true;
            }
            if (worldState.activePicture.has_value()) {
                worldState.activePicture.reset();
                return true;
            }
            if (worldState.activeDialogue.has_value()) {
                const auto& dlg = *worldState.activeDialogue;
                if (dlg.choiceLabels.empty()) {
                    const SDL_FRect contRect{dlgRect.x + dlgRect.w - 172.0f, dlgRect.y + dlgRect.h - 44.0f, 156.0f, 34.0f};
                    if (pointInRect(mx, my, contRect) || pointInRect(mx, my, dlgRect)) {
                        chooseDialogue(-1);
                    }
                } else {
                    for (int i = 0; i < dlgChoiceCount; ++i) {
                        const SDL_FRect chRect = dlgChoiceRect(i);
                        if (pointInRect(mx, my, chRect)) {
                            chooseDialogue(i);
                            break;
                        }
                    }
                }
                return true;
            }
            if (socialOpen) {
                if (pointInRect(mx, my, socialCloseRect)) {
                    socialOpen = false;
                    return true;
                }
                const float tabW = (socialRect.w - 32.0f - 18.0f) / 4.0f;
                for (int t = 0; t < 4; ++t) {
                    const SDL_FRect tabR{socialRect.x + 16.0f + static_cast<float>(t) * (tabW + 6.0f), socialRect.y + 40.0f, tabW, 26.0f};
                    if (pointInRect(mx, my, tabR)) {
                        socialTab = t;
                        return true;
                    }
                }
                const float btnY = socialRect.y + socialRect.h - 40.0f;
                const std::string targetName = selectedTargetPlayerName();
                if (socialTab == 0) {
                    const SDL_FRect xpBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect invBtn{socialRect.x + 124.0f, btnY, 114.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 244.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, xpBtn)) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"TOGGLE_XP_SHARE", ""})); return true; }
                        if (pointInRect(mx, my, invBtn) && !targetName.empty()) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"INVITE", targetName})); return true; }
                        if (pointInRect(mx, my, accBtn)) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"ACCEPT", ""})); return true; }
                        if (pointInRect(mx, my, lveBtn)) { ws.sendText(protocol::encodeClientJson(protocol::PartyActionPacket{"LEAVE", ""})); return true; }
                    }
                } else if (socialTab == 1) {
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 102.0f, 28.0f};
                    const SDL_FRect accBtn{socialRect.x + 124.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect lveBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, refBtn)) { ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"REFRESH", "", ""})); return true; }
                        if (pointInRect(mx, my, accBtn)) { ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"ACCEPT", "", ""})); return true; }
                        if (pointInRect(mx, my, lveBtn)) { ws.sendText(protocol::encodeClientJson(protocol::GuildActionPacket{"LEAVE", "", ""})); return true; }
                    }
                } else if (socialTab == 2) {
                    const int fCount = std::min(6, static_cast<int>(worldState.friends.size()));
                    for (int i = 0; i < fCount; ++i) {
                        const SDL_FRect remBtn{socialRect.x + socialRect.w - 46.0f, socialRect.y + 78.0f + static_cast<float>(i) * 26.0f, 28.0f, 22.0f};
                        if (pointInRect(mx, my, remBtn) && online && ws.isConnected()) {
                            ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REMOVE", worldState.friends[static_cast<std::size_t>(i)].name}));
                            return true;
                        }
                    }
                    const SDL_FRect addBtn{socialRect.x + 16.0f, btnY, 120.0f, 28.0f};
                    const SDL_FRect ignBtn{socialRect.x + 142.0f, btnY, 128.0f, 28.0f};
                    const SDL_FRect refBtn{socialRect.x + socialRect.w - 102.0f, btnY, 86.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, addBtn) && !targetName.empty()) { ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"ADD", targetName})); return true; }
                        if (pointInRect(mx, my, ignBtn) && !targetName.empty()) { ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"ADD", targetName})); return true; }
                        if (pointInRect(mx, my, refBtn)) {
                            ws.sendText(protocol::encodeClientJson(protocol::FriendActionPacket{"REFRESH", ""}));
                            ws.sendText(protocol::encodeClientJson(protocol::IgnoreActionPacket{"REFRESH", ""}));
                            return true;
                        }
                    }
                } else if (socialTab == 3) {
                    const int mCount = std::min(5, static_cast<int>(worldState.mailInbox.size()));
                    for (int i = 0; i < mCount; ++i) {
                        const SDL_FRect rowR{socialRect.x + 16.0f, socialRect.y + 76.0f + static_cast<float>(i) * 28.0f, socialRect.w - 32.0f, 24.0f};
                        if (pointInRect(mx, my, rowR)) {
                            selectedMailIdx = i;
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(i)];
                            if (!mm.read && online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"READ", mm.id}));
                            }
                            return true;
                        }
                    }
                    const SDL_FRect refBtn{socialRect.x + 16.0f, btnY, 96.0f, 28.0f};
                    const SDL_FRect clmBtn{socialRect.x + 120.0f, btnY, 108.0f, 28.0f};
                    const SDL_FRect delBtn{socialRect.x + socialRect.w - 108.0f, btnY, 92.0f, 28.0f};
                    if (online && ws.isConnected()) {
                        if (pointInRect(mx, my, refBtn)) { ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"REFRESH", ""})); return true; }
                        if (selectedMailIdx >= 0 && selectedMailIdx < static_cast<int>(worldState.mailInbox.size())) {
                            const auto& mm = worldState.mailInbox[static_cast<std::size_t>(selectedMailIdx)];
                            if (pointInRect(mx, my, clmBtn) && mm.attachedItem.has_value() && !mm.claimed) {
                                ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"CLAIM", mm.id}));
                                return true;
                            }
                            if (pointInRect(mx, my, delBtn)) {
                                ws.sendText(protocol::encodeClientJson(protocol::MailActionPacket{"DELETE", mm.id}));
                                return true;
                            }
                        }
                    }
                }
                if (pointInRect(mx, my, socialRect)) return true;
            }
            if (worldState.tradeSession.has_value()) {
                const float btnY = tradeRect.y + tradeRect.h - 40.0f;
                const SDL_FRect addBtn{tradeRect.x + 16.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect lockBtn{tradeRect.x + 122.0f, btnY, 94.0f, 28.0f};
                const SDL_FRect confBtn{tradeRect.x + 222.0f, btnY, 100.0f, 28.0f};
                const SDL_FRect cancBtn{tradeRect.x + tradeRect.w - 102.0f, btnY, 86.0f, 28.0f};
                if (online && ws.isConnected()) {
                    if (pointInRect(mx, my, addBtn)) {
                        if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                            worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                            ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"ADD_ITEM", "", selectedInvSlot, 1}));
                        } else if (!inventoryOpen) {
                            toggleInventory();
                        }
                        return true;
                    }
                    if (pointInRect(mx, my, lockBtn)) { ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"LOCK", "", 0, 1})); return true; }
                    if (pointInRect(mx, my, confBtn)) { ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CONFIRM", "", 0, 1})); return true; }
                    if (pointInRect(mx, my, cancBtn)) { ws.sendText(protocol::encodeClientJson(protocol::TradeActionPacket{"CANCEL", "", 0, 1})); return true; }
                }
                if (pointInRect(mx, my, tradeRect)) return true;
            }
            if (worldState.activeStall.has_value()) {
                if (pointInRect(mx, my, stallCloseRect)) {
                    worldState.activeStall.reset();
                    return true;
                }
                const auto& st = *worldState.activeStall;
                const int gCount = std::min(6, static_cast<int>(st.goods.size()));
                for (int i = 0; i < gCount; ++i) {
                    const SDL_FRect actBtn{stallRect.x + stallRect.w - 76.0f, stallRect.y + 48.0f + static_cast<float>(i) * 36.0f + 4.0f, 60.0f, 26.0f};
                    if (pointInRect(mx, my, actBtn) && online && ws.isConnected()) {
                        const auto& g = st.goods[static_cast<std::size_t>(i)];
                        if (st.own) {
                            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall remove " + std::to_string(g.number)}));
                        } else {
                            ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", "/stall buy " + st.ownerName + " " + std::to_string(g.number) + " 1"}));
                        }
                        return true;
                    }
                }
                if (st.own && online && ws.isConnected()) {
                    const SDL_FRect toggleBtn{stallRect.x + 16.0f, stallRect.y + stallRect.h - 40.0f, 130.0f, 28.0f};
                    if (pointInRect(mx, my, toggleBtn)) {
                        ws.sendText(protocol::encodeClientJson(protocol::SendChatPacket{"MAP", st.open ? "/stall close" : "/stall open"}));
                        return true;
                    }
                }
                if (pointInRect(mx, my, stallRect)) return true;
            }
            if (marketOpen) {
                if (pointInRect(mx, my, marketCloseRect)) {
                    marketOpen = false;
                    return true;
                }
                if (pointInRect(mx, my, marketRefreshRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{"BROWSE", "", -1, 1, 0}));
                    return true;
                }
                const int total = static_cast<int>(worldState.marketListings.size());
                const int pageSize = 6;
                if (pointInRect(mx, my, marketPrevRect) && marketScrollOffset > 0) {
                    marketScrollOffset = std::max(0, marketScrollOffset - pageSize);
                    return true;
                }
                if (pointInRect(mx, my, marketNextRect) && marketScrollOffset + pageSize < total) {
                    marketScrollOffset += pageSize;
                    return true;
                }
                for (int row = 0; row < pageSize; ++row) {
                    const int idx = marketScrollOffset + row;
                    if (idx >= total) break;
                    const SDL_FRect actBtn{marketRect.x + marketRect.w - 82.0f, marketRect.y + 46.0f + static_cast<float>(row) * 42.0f + 6.0f, 66.0f, 28.0f};
                    if (pointInRect(mx, my, actBtn) && online && ws.isConnected()) {
                        const auto& ml = worldState.marketListings[static_cast<std::size_t>(idx)];
                        const std::string act = (ml.sellerCharacterId == worldState.localCharacterId) ? "CANCEL" : "BUY";
                        ws.sendText(protocol::encodeClientJson(protocol::MarketActionPacket{act, ml.id, -1, 1, 0}));
                        return true;
                    }
                }
                if (pointInRect(mx, my, marketRect)) return true;
            }
            if (guildBankOpen) {
                if (pointInRect(mx, my, bankCloseRect)) {
                    worldState.guildBankOpen = false;
                    selectedGuildBankSlot = -1;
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
                        selectedGuildBankSlot = i;
                        return true;
                    }
                }
                if (worldState.guild.has_value() && selectedGuildBankSlot >= 0 &&
                    selectedGuildBankSlot < static_cast<int>(worldState.guild->bankSlots.size()) &&
                    worldState.guild->bankSlots[static_cast<std::size_t>(selectedGuildBankSlot)].has_value() &&
                    pointInRect(mx, my, bankWithdrawRect) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::GuildBankWithdrawPacket{selectedGuildBankSlot, 1}));
                    return true;
                }
                const SDL_FRect upgBtn{bankRect.x + bankRect.w - 118.0f, bankRect.y + bankRect.h - 42.0f, 104.0f, 32.0f};
                if (pointInRect(mx, my, upgBtn) && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::GuildBankUpgradePacket{}));
                    return true;
                }
                if (pointInRect(mx, my, bankRect)) return true;
            }
            if (shopOpen) {
                if (pointInRect(mx, my, shopCloseRect)) {
                    worldState.activeShopId = 0;
                    shopScrollOffset = 0;
                    shopTab = 0;
                    return true;
                }
                if (pointInRect(mx, my, shopBagRect)) {
                    toggleInventory();
                    return true;
                }
                const auto sit = shopCatalog.find(worldState.activeShopId);
                const bool hasBuyback = (worldState.buybackShopId == worldState.activeShopId && !worldState.shopBuybacks.empty());
                if (!hasBuyback && shopTab == 2) shopTab = 0;
                if (pointInRect(mx, my, shopBuyTabRect)) {
                    shopTab = 0; shopScrollOffset = 0; focusedShopRow = 0; return true;
                }
                if (pointInRect(mx, my, shopSellTabRect)) {
                    shopTab = 1; shopScrollOffset = 0; focusedShopRow = 0; return true;
                }
                if (hasBuyback && pointInRect(mx, my, shopBuybackTabRect)) {
                    shopTab = 2; shopScrollOffset = 0; focusedShopRow = 0; return true;
                }
                const int shopCurrencyId = (sit != shopCatalog.end() && sit->second.currencyItemId > 0)
                    ? sit->second.currencyItemId : currencyItemId;
                const int sellRatePct = (sit != shopCatalog.end()) ? sit->second.sellRatePercent : 50;
                if (shopTab == 1) {
                    const auto sellables = buildSellableEntries(shopCurrencyId, sellRatePct);
                    const int total = static_cast<int>(sellables.size());
                    if (pointInRect(mx, my, shopPrevRect) && shopScrollOffset > 0) {
                        shopScrollOffset = std::max(0, shopScrollOffset - shopPageSize);
                        return true;
                    }
                    if (pointInRect(mx, my, shopNextRect) && shopScrollOffset + shopPageSize < total) {
                        shopScrollOffset += shopPageSize;
                        return true;
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect rowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                        const SDL_FRect sellBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        const auto& se = sellables[static_cast<std::size_t>(entryIdx)];
                        if (pointInRect(mx, my, sellBtn) && !se.bound && online && ws.isConnected()) {
                            focusedShopRow = entryIdx;
                            ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, se.slotIdx, 1}));
                            return true;
                        }
                        if (pointInRect(mx, my, rowR)) {
                            focusedShopRow = entryIdx;
                            return true;
                        }
                    }
                } else if (shopTab == 2 && hasBuyback) {
                    const int total = static_cast<int>(worldState.shopBuybacks.size());
                    if (pointInRect(mx, my, shopPrevRect) && shopScrollOffset > 0) {
                        shopScrollOffset = std::max(0, shopScrollOffset - shopPageSize);
                        return true;
                    }
                    if (pointInRect(mx, my, shopNextRect) && shopScrollOffset + shopPageSize < total) {
                        shopScrollOffset += shopPageSize;
                        return true;
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        if (pointInRect(mx, my, buyBtn) && online && ws.isConnected()) {
                            focusedShopRow = entryIdx;
                            ws.sendText(protocol::encodeClientJson(protocol::ShopBuybackPacket{worldState.activeShopId, entryIdx}));
                            return true;
                        }
                    }
                } else if (sit != shopCatalog.end()) {
                    const auto& shop = sit->second;
                    const int total = static_cast<int>(shop.entries.size());
                    if (pointInRect(mx, my, shopPrevRect) && shopScrollOffset > 0) {
                        shopScrollOffset = std::max(0, shopScrollOffset - shopPageSize);
                        return true;
                    }
                    if (pointInRect(mx, my, shopNextRect) && shopScrollOffset + shopPageSize < total) {
                        shopScrollOffset += shopPageSize;
                        return true;
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        if (pointInRect(mx, my, buyBtn) && online && ws.isConnected()) {
                            focusedShopRow = entryIdx;
                            ws.sendText(protocol::encodeClientJson(protocol::ShopBuyPacket{shop.id, entryIdx, 1}));
                            return true;
                        }
                    }
                }
                if (pointInRect(mx, my, shopRect)) return true;
            }
            if (worldMapOpen) {
                if (pointInRect(mx, my, wMapCloseRect)) {
                    worldMapOpen = false;
                    return true;
                }
                if (pointInRect(mx, my, wMapRect)) return true;
            }
            if (skillsOpen) {
                if (pointInRect(mx, my, skillsCloseRect)) {
                    skillsOpen = false;
                    return true;
                }
                const int nUlts = std::min(6, static_cast<int>(worldState.learnedUltimateSkillIds.size()));
                if (nUlts > 0) {
                    const float ultStartY = skillsRect.y + 216.0f;
                    const float uw = (skillsRect.w - 40.0f) * 0.5f;
                    for (int i = 0; i < nUlts; ++i) {
                        const int col = i % 2;
                        const int row = i / 2;
                        const SDL_FRect uR{skillsRect.x + 16.0f + static_cast<float>(col) * (uw + 8.0f), ultStartY + static_cast<float>(row) * 44.0f, uw, 38.0f};
                        if (pointInRect(mx, my, uR)) {
                            const int sid = worldState.learnedUltimateSkillIds[static_cast<std::size_t>(i)];
                            const int nextSid = (worldState.equippedUltimateSkillId == sid) ? 0 : sid;
                            if (online && ws.isConnected()) {
                                ws.sendText(protocol::encodeClientJson(protocol::EquipUltimatePacket{nextSid}));
                            }
                            return true;
                        }
                    }
                }
                if (tapSkillRow(tf, mx, my) || pointInRect(mx, my, skillsRect)) return true;
            }
    return tickHandleWorldTapRest(tf, mx, my, fromMouse);
}
