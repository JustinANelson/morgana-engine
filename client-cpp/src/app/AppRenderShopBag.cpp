#include "app/TickFrame.hpp"

void AppContext::tickRenderShopBag(TickFrame& tf) {
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& shopRect = tf.shopRect; (void)shopRect;
    auto& shopCloseRect = tf.shopCloseRect; (void)shopCloseRect;
    auto& shopBagRect = tf.shopBagRect; (void)shopBagRect;
    auto& shopBuyTabRect = tf.shopBuyTabRect; (void)shopBuyTabRect;
    auto& shopSellTabRect = tf.shopSellTabRect; (void)shopSellTabRect;
    auto& shopBuybackTabRect = tf.shopBuybackTabRect; (void)shopBuybackTabRect;
    auto& shopPageSize = tf.shopPageSize; (void)shopPageSize;
    auto& shopPrevRect = tf.shopPrevRect; (void)shopPrevRect;
    auto& shopNextRect = tf.shopNextRect; (void)shopNextRect;
    auto buildSellableEntries = [&](int shopCurrencyId, int sellRatePercent) -> std::vector<ShopSellEntry> { return tf_buildSellableEntries(tf, shopCurrencyId, sellRatePercent); };
            if (shopOpen) {
                drawWindowPanel(renderer, shopRect, 248);
                const auto sit = shopCatalog.find(worldState.activeShopId);
                const std::string shopTitle = (sit != shopCatalog.end() && !sit->second.name.empty())
                    ? sit->second.name
                    : (trf("Shop #{activeShopId}", {{"activeShopId", std::to_string(worldState.activeShopId)}}));
                drawModalHeader(renderer, shopRect, shopTitle, shopCloseRect);
                drawPanel(renderer, shopBagRect, 45, 64, 96, 235);
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, shopBagRect.x + 12.0f, shopBagRect.y + 8.0f, 1.0f, tr("Bag"));

                const bool hasBuyback = (worldState.buybackShopId == worldState.activeShopId && !worldState.shopBuybacks.empty());
                if (!hasBuyback && shopTab == 2) shopTab = 0;

                auto drawShopTab = [&](const SDL_FRect& r, const std::string& lbl, bool active, Uint8 ar, Uint8 ag, Uint8 ab) {
                    drawPanel(renderer, r, active ? ar : 22, active ? ag : 32, active ? ab : 50, 240);
                    if (active) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &r);
                    }
                    SDL_SetRenderDrawColor(renderer, active ? 255 : 190, active ? 250 : 206, active ? 235 : 228, 255);
                    const float tw = measureUiText(lbl) * 0.92f;
                    drawScaledDebugText(renderer, r.x + (r.w - tw) * 0.5f, r.y + 7.0f, 0.92f, lbl);
                };
                drawShopTab(shopBuyTabRect, tr("Buy"), shopTab == 0, 32, 92, 66);
                drawShopTab(shopSellTabRect, tr("Sell"), shopTab == 1, 128, 88, 28);
                if (hasBuyback) drawShopTab(shopBuybackTabRect, tr("Buyback"), shopTab == 2, 54, 82, 128);

                const int shopCurrencyId = (sit != shopCatalog.end() && sit->second.currencyItemId > 0)
                    ? sit->second.currencyItemId
                    : currencyItemId;
                const int sellRatePct = (sit != shopCatalog.end()) ? sit->second.sellRatePercent : 50;
                const auto curIt = itemCatalog.find(shopCurrencyId);
                const std::string shopCurName = (curIt != itemCatalog.end() && !curIt->second.name.empty()) ? curIt->second.name : currencyName;
                const std::string balText = shopCurName + ": " + std::to_string(shopCurrencyId > 0 ? worldState.countItem(shopCurrencyId) : 0);
                SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                drawScaledDebugText(renderer, shopRect.x + shopRect.w - 14.0f - measureUiText(balText) * 0.9f, shopRect.y + 42.0f, 0.9f, balText);

                auto compactStats = [this](const world::ItemSummary* def) -> std::string {
                    return def ? itemtext::shortFact(*this, *def) : "";
                };

                int total = 0;
                std::string summaryLine;
                if (shopTab == 1) {
                    const auto sellables = buildSellableEntries(shopCurrencyId, sellRatePct);
                    total = static_cast<int>(sellables.size());
                    if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                    else focusedShopRow = 0;
                    if (total == 0) {
                        SDL_SetRenderDrawColor(renderer, 165, 185, 212, 235);
                        drawScaledDebugText(renderer, shopRect.x + 20.0f, shopRect.y + 92.0f, 0.95f, tr("No sellable items in your bag."));
                    } else {
                        const auto& fse = sellables[static_cast<std::size_t>(focusedShopRow)];
                        const std::string fname = fse.def ? fse.def->name : (trf("Item #{itemId}", {{"itemId", std::to_string(fse.slot.itemId)}}));
                        summaryLine = fname + (fse.slot.plus > 0 ? (" +" + std::to_string(fse.slot.plus)) : "") +
                            " x" + std::to_string(fse.slot.amount) +
                            (fse.bound ? tr("  [BOUND]") : (trf("  |  Sell: +{unitPayout} {shopCurName}", {{"unitPayout", std::to_string(fse.unitPayout)}, {"shopCurName", shopCurName}})));
                        for (int row = 0; row < shopPageSize; ++row) {
                            const int entryIdx = shopScrollOffset + row;
                            if (entryIdx >= total) break;
                            const auto& se = sellables[static_cast<std::size_t>(entryIdx)];
                            const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                            const SDL_FRect shopRowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                            const bool sFocused = (entryIdx == focusedShopRow);
                            drawPanel(renderer, shopRowR, sFocused ? 46 : 22, sFocused ? 48 : 28, sFocused ? 72 : 44, 235);
                            if (sFocused) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &shopRowR);
                            }
                            if (se.def) {
                                if (SDL_Texture* iconTex = assets->getIcon(se.def->iconId)) {
                                    SDL_FRect dst{shopRect.x + 18.0f, ry + 4.0f, 28.0f, 28.0f};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            Uint8 nr = 236, ng = 242, nb = 255;
                            if (const auto rs = itemtext::rarityStyle(*this, se.slot.rarity); !rs.plain) { nr = rs.r; ng = rs.g; nb = rs.b; }
                            std::string label = (se.def ? se.def->name : (trf("Item #{itemId}", {{"itemId", std::to_string(se.slot.itemId)}})));
                            if (se.slot.plus > 0) label += " +" + std::to_string(se.slot.plus);
                            if (se.slot.amount > 1) label += " (x" + std::to_string(se.slot.amount) + ")";
                            SDL_SetRenderDrawColor(renderer, nr, ng, nb, 255);
                            drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 6.0f, 0.92f, label);

                            if (se.bound) {
                                SDL_SetRenderDrawColor(renderer, 248, 128, 128, 255);
                                drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, tr("Bound - cannot sell"));
                            } else {
                                std::string sub = trf("Sell: +{unitPayout} {shopCurName}", {{"unitPayout", std::to_string(se.unitPayout)}, {"shopCurName", shopCurName}});
                                const std::string st = compactStats(se.def);
                                if (!st.empty()) sub += "  |  " + st;
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                                drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, sub);
                            }

                            const SDL_FRect sellBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                            drawPanel(renderer, sellBtn, se.bound ? 48 : 138, se.bound ? 52 : 98, se.bound ? 62 : 30, 245);
                            SDL_SetRenderDrawColor(renderer, se.bound ? 145 : 255, se.bound ? 155 : 246, se.bound ? 170 : 215, 255);
                            drawScaledDebugText(renderer, sellBtn.x + 14.0f, sellBtn.y + 10.0f, 1.0f, tr("Sell"));
                            if ((!touchControlsVisible || tf.longPressTipReady) && se.def && pointInRect(tf.tipAnchorX, tf.tipAnchorY, shopRowR)) {
                                tf_populateItemTip(tf, *se.def, &se.slot, se.unitPayout, true);
                            }
                        }
                    }
                } else if (shopTab == 2 && hasBuyback) {
                    total = static_cast<int>(worldState.shopBuybacks.size());
                    if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                    else focusedShopRow = 0;
                    if (total > 0) {
                        const auto& fbe = worldState.shopBuybacks[static_cast<std::size_t>(focusedShopRow)];
                        auto fiit = itemCatalog.find(fbe.stack.itemId);
                        const std::string fname = (fiit != itemCatalog.end()) ? fiit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(fbe.stack.itemId)}}));
                        summaryLine = trf("{fname}{fbe}  |  Buy back: {price} {shopCurName}", {{"fname", fname}, {"fbe", (fbe.stack.amount > 1 ? (" x" + std::to_string(fbe.stack.amount)) : "")}, {"price", std::to_string(fbe.price)}, {"shopCurName", shopCurName}});
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const auto& be = worldState.shopBuybacks[static_cast<std::size_t>(entryIdx)];
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect shopRowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                        const bool sFocused = (entryIdx == focusedShopRow);
                        drawPanel(renderer, shopRowR, sFocused ? 38 : 22, sFocused ? 54 : 28, sFocused ? 86 : 44, 235);
                        if (sFocused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &shopRowR);
                        }
                        auto iit = itemCatalog.find(be.stack.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(be.stack.itemId)}}));
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{shopRect.x + 18.0f, ry + 4.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 6.0f, 0.92f, iname + (be.stack.amount > 1 ? (" x" + std::to_string(be.stack.amount)) : ""));
                        SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, trf("Price: {price} {shopCurName}", {{"price", std::to_string(be.price)}, {"shopCurName", shopCurName}}));

                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        drawPanel(renderer, buyBtn, 40, 108, 72, 245);
                        SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                        drawScaledDebugText(renderer, buyBtn.x + 18.0f, buyBtn.y + 10.0f, 1.0f, tr("Buy"));
                        if ((!touchControlsVisible || tf.longPressTipReady) && iit != itemCatalog.end() && pointInRect(tf.tipAnchorX, tf.tipAnchorY, shopRowR)) {
                            tf_populateItemTip(tf, iit->second, &be.stack, be.price, true);
                        }
                    }
                } else if (sit != shopCatalog.end()) {
                    const auto& shop = sit->second;
                    total = static_cast<int>(shop.entries.size());
                    if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                    else focusedShopRow = 0;
                    if (total > 0) {
                        const auto& fe = shop.entries[static_cast<std::size_t>(focusedShopRow)];
                        auto fiit = itemCatalog.find(fe.itemId);
                        const std::string fname = (fiit != itemCatalog.end()) ? fiit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(fe.itemId)}}));
                        const int fBase = (fiit != itemCatalog.end()) ? fiit->second.price : 1;
                        const int fCost = (fe.priceOverride > 0) ? fe.priceOverride : std::max(1, fBase * shop.buyRatePercent / 100);
                        summaryLine = fname + "  |  " + std::to_string(fCost) + " " + shopCurName;
                        const std::string fst = (fiit != itemCatalog.end()) ? compactStats(&fiit->second) : "";
                        if (!fst.empty()) summaryLine += "  (" + fst + ")";
                    }
                    for (int row = 0; row < shopPageSize; ++row) {
                        const int entryIdx = shopScrollOffset + row;
                        if (entryIdx >= total) break;
                        const auto& entry = shop.entries[static_cast<std::size_t>(entryIdx)];
                        const float ry = shopRect.y + 66.0f + static_cast<float>(row) * 40.0f;
                        const SDL_FRect shopRowR{shopRect.x + 12.0f, ry, shopRect.w - 24.0f, 36.0f};
                        const bool sFocused = (entryIdx == focusedShopRow);
                        drawPanel(renderer, shopRowR, sFocused ? 38 : 22, sFocused ? 54 : 28, sFocused ? 86 : 44, 235);
                        if (sFocused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &shopRowR);
                        }
                        auto iit = itemCatalog.find(entry.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(entry.itemId)}}));
                        const int basePrice = (iit != itemCatalog.end()) ? iit->second.price : 1;
                        const int cost = (entry.priceOverride > 0) ? entry.priceOverride : std::max(1, basePrice * shop.buyRatePercent / 100);
                        if (iit != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                SDL_FRect dst{shopRect.x + 18.0f, ry + 4.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 6.0f, 0.92f, iname);
                        std::string priceStr = std::to_string(cost) + " " + shopCurName;
                        bool isUpgrade = false;
                        if (iit != itemCatalog.end()) {
                            std::string cmpSlot = iit->second.equipSlot;
                            if (cmpSlot.empty() && iit->second.type == "WEAPON") cmpSlot = "WEAPON";
                            if (!cmpSlot.empty()) {
                                int vScore = iit->second.attackDamage + iit->second.armorDefense;
                                for (const auto& fa : iit->second.fixedAffixes) {
                                    if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") vScore += fa.value;
                                }
                                auto eqIt = worldState.equipped.find(cmpSlot);
                                if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") eqIt = worldState.equipped.find("WEAPON");
                                if (eqIt == worldState.equipped.end() || eqIt->second.itemId <= 0) {
                                    isUpgrade = true;
                                } else if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                                    int eqScore = eqDefIt->second.attackDamage + eqDefIt->second.armorDefense;
                                    for (const auto& fa : eqDefIt->second.fixedAffixes) {
                                        if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") eqScore += fa.value;
                                    }
                                    for (const auto& ra : eqIt->second.affixes) {
                                        if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") eqScore += ra.value;
                                    }
                                    if (vScore > eqScore) isUpgrade = true;
                                }
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, 240, 200, 82, 255);
                        drawScaledDebugText(renderer, shopRect.x + 52.0f, ry + 21.0f, 0.84f, priceStr);
                        const float priceEnd = shopRect.x + 52.0f + measureUiText(priceStr) * 0.84f + 8.0f;
                        if (iit != itemCatalog.end()) {
                            const bool locked = isEquippableItem(iit->second) && !canLocalEquip(iit->second);
                            std::string fact = itemtext::shortFact(*this, iit->second);
                            if (locked) {
                                fact = !classReqSatisfied(iit->second) ? tr("Not for your class")
                                    : trf("Req Lv.{levelReq}", {{"levelReq", std::to_string(iit->second.levelReq)}});
                                isUpgrade = false;
                            }
                            SDL_SetRenderDrawColor(renderer, locked ? 255 : 165, locked ? 130 : 190, locked ? 130 : 225, 255);
                            drawScaledDebugText(renderer, priceEnd + (isUpgrade ? 30.0f : 0.0f), ry + 21.0f, 0.84f, fact);
                        }
                        if (isUpgrade) {
                            SDL_SetRenderDrawColor(renderer, 120, 245, 145, 255);
                            drawScaledDebugText(renderer, priceEnd, ry + 21.0f, 0.84f, tr("[UP]"));
                        }

                        const SDL_FRect buyBtn{shopRect.x + shopRect.w - 76.0f, ry + 4.0f, 60.0f, 28.0f};
                        drawPanel(renderer, buyBtn, 40, 108, 72, 245);
                        SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                        drawScaledDebugText(renderer, buyBtn.x + 18.0f, buyBtn.y + 10.0f, 1.0f, tr("Buy"));
                        if ((!touchControlsVisible || tf.longPressTipReady) && iit != itemCatalog.end() && pointInRect(tf.tipAnchorX, tf.tipAnchorY, shopRowR)) {
                            tf_populateItemTip(tf, iit->second, nullptr, cost, true);
                        }
                    }
                }

                // Focused item summary bar so players always know exactly what they're buying or selling.
                if (!summaryLine.empty()) {
                    const SDL_FRect sumBar{shopRect.x + 12.0f, shopRect.y + shopRect.h - 72.0f, shopRect.w - 24.0f, 22.0f};
                    drawPanel(renderer, sumBar, 10, 22, 42, 240);
                    SDL_SetRenderDrawColor(renderer, shopTab == 1 ? 253 : 165, shopTab == 1 ? 224 : 235, shopTab == 1 ? 115 : 255, 255);
                    std::string trimmedSum = summaryLine;
                    while (trimmedSum.size() > 6 && measureUiText(trimmedSum) * 0.82f > sumBar.w - 14.0f) i18n::utf8::popBack(trimmedSum);
                    drawScaledDebugText(renderer, sumBar.x + 8.0f, sumBar.y + 6.0f, 0.82f, trimmedSum);
                }

                if (shopScrollOffset > 0) {
                    drawPanel(renderer, shopPrevRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, shopPrevRect.x + 16.0f, shopPrevRect.y + 8.0f, 0.9f, tr("Prev"));
                }
                if (shopScrollOffset + shopPageSize < total) {
                    drawPanel(renderer, shopNextRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, shopNextRect.x + 16.0f, shopNextRect.y + 8.0f, 0.9f, tr("Next"));
                }
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    std::string hint;
                    if (shopTab == 0) {
                        hint = trf("{south}:Buy  {west}:Sell Tab  {lb}/{rb}:Tabs  {east}:Close", {{"south", std::string(gl.south)}, {"west", gl.west}, {"lb", gl.lb}, {"rb", gl.rb}, {"east", gl.east}});
                    } else if (shopTab == 1) {
                        hint = trf("{south}:Sell 1  {west}:Sell All  {lb}/{rb}:Tabs  {east}:Close", {{"south", std::string(gl.south)}, {"west", gl.west}, {"lb", gl.lb}, {"rb", gl.rb}, {"east", gl.east}});
                    } else {
                        hint = trf("{south}:Buy Back  {lb}/{rb}:Tabs  {east}:Close", {{"south", std::string(gl.south)}, {"lb", gl.lb}, {"rb", gl.rb}, {"east", gl.east}});
                    }
                    SDL_SetRenderDrawColor(renderer, 175, 205, 235, 240);
                    drawScaledDebugText(renderer, shopRect.x + 14.0f, shopRect.y + shopRect.h - 15.0f, 0.78f, hint);
                }
            }

}
