#include "app/TickFrame.hpp"

void AppContext::tickHandleWorldGamepadRest(TickFrame& tf, Uint8 btn) {
    const bool rtHeld = gamepad && isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
    (void)rtHeld;
    auto& gateLayout = tf.gateLayout; (void)gateLayout;
    auto& forgeLayout = tf.forgeLayout; (void)forgeLayout;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& pw = tf.pw; (void)pw;
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& bankOpen = tf.bankOpen; (void)bankOpen;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
    auto& shopPageSize = tf.shopPageSize; (void)shopPageSize;
    auto& craftOpen = tf.craftOpen; (void)craftOpen;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& plugLayout = tf.plugLayout; (void)plugLayout;
    auto& isGateUi = tf.isGateUi; (void)isGateUi;
    auto& isForgeUi = tf.isForgeUi; (void)isForgeUi;
    auto buildSellableEntries = [&](int shopCurrencyId, int sellRatePercent) -> std::vector<ShopSellEntry> { return tf_buildSellableEntries(tf, shopCurrencyId, sellRatePercent); };
    auto filteredRecipes = [&]() -> std::vector<const world::RecipeSummary*> { return tf_filteredRecipes(tf); };
            if (shopOpen) {
                const auto sit = shopCatalog.find(worldState.activeShopId);
                const bool hasBuyback = (worldState.buybackShopId == worldState.activeShopId && !worldState.shopBuybacks.empty());
                const int tabCount = hasBuyback ? 3 : 2;
                if (shopTab >= tabCount) shopTab = 0;
                const int shopCurrencyId = (sit != shopCatalog.end() && sit->second.currencyItemId > 0)
                    ? sit->second.currencyItemId : currencyItemId;
                const int sellRatePct = (sit != shopCatalog.end()) ? sit->second.sellRatePercent : 50;
                const auto sellables = (shopTab == 1) ? buildSellableEntries(shopCurrencyId, sellRatePct) : std::vector<ShopSellEntry>{};
                int total = 0;
                if (shopTab == 1) total = static_cast<int>(sellables.size());
                else if (shopTab == 2 && hasBuyback) total = static_cast<int>(worldState.shopBuybacks.size());
                else if (sit != shopCatalog.end()) total = static_cast<int>(sit->second.entries.size());
                if (total > 0) focusedShopRow = std::clamp(focusedShopRow, 0, total - 1);
                else focusedShopRow = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && total > 0) {
                    focusedShopRow = (focusedShopRow + total - 1) % total;
                    shopScrollOffset = (focusedShopRow / shopPageSize) * shopPageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && total > 0) {
                    focusedShopRow = (focusedShopRow + 1) % total;
                    shopScrollOffset = (focusedShopRow / shopPageSize) * shopPageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
                    shopTab = (shopTab + tabCount - 1) % tabCount;
                    shopScrollOffset = 0;
                    focusedShopRow = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    shopTab = (shopTab + 1) % tabCount;
                    shopScrollOffset = 0;
                    focusedShopRow = 0;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0 && online && ws.isConnected()) {
                    if (shopTab == 1) {
                        const auto& se = sellables[static_cast<std::size_t>(focusedShopRow)];
                        if (!se.bound) {
                            ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, se.slotIdx, 1}));
                        }
                    } else if (shopTab == 2 && hasBuyback) {
                        ws.sendText(protocol::encodeClientJson(protocol::ShopBuybackPacket{worldState.activeShopId, focusedShopRow}));
                    } else {
                        ws.sendText(protocol::encodeClientJson(protocol::ShopBuyPacket{worldState.activeShopId, focusedShopRow, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    if (shopTab == 0) {
                        shopTab = 1;
                        shopScrollOffset = 0;
                        focusedShopRow = 0;
                    } else if (shopTab == 1 && total > 0 && online && ws.isConnected()) {
                        const auto& se = sellables[static_cast<std::size_t>(focusedShopRow)];
                        if (!se.bound) {
                            ws.sendText(protocol::encodeClientJson(protocol::ShopSellPacket{worldState.activeShopId, se.slotIdx, std::max(1, se.slot.amount)}));
                        }
                    } else {
                        toggleInventory();
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeShopId = 0;
                    shopScrollOffset = 0;
                    shopTab = 0;
                }
            } else if (bankOpen) {
                if (selectedBankSlot < 0) selectedBankSlot = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, -1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, +1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, 0, -1);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) selectedBankSlot = core::moveGridFocus(selectedBankSlot, 5, 20, 0, +1);
                else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (selectedBankSlot >= 0 && selectedBankSlot < static_cast<int>(worldState.bankSlots.size()) &&
                        worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)].has_value()) {
                        ws.sendText(protocol::encodeClientJson(protocol::BankWithdrawPacket{selectedBankSlot, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    toggleInventory();
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.bankOpen = false;
                    selectedBankSlot = -1;
                }
            } else if (guildBankOpen) {
                if (selectedGuildBankSlot < 0) selectedGuildBankSlot = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, -1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, +1, 0);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, 0, -1);
                else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) selectedGuildBankSlot = core::moveGridFocus(selectedGuildBankSlot, 5, 20, 0, +1);
                else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                    if (worldState.guild.has_value() && selectedGuildBankSlot >= 0 &&
                        selectedGuildBankSlot < static_cast<int>(worldState.guild->bankSlots.size()) &&
                        worldState.guild->bankSlots[static_cast<std::size_t>(selectedGuildBankSlot)].has_value()) {
                        ws.sendText(protocol::encodeClientJson(protocol::GuildBankWithdrawPacket{selectedGuildBankSlot, 1}));
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    toggleInventory();
                } else if (btn == SDL_GAMEPAD_BUTTON_NORTH && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::GuildBankUpgradePacket{}));
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.guildBankOpen = false;
                    selectedGuildBankSlot = -1;
                }
            } else if (craftOpen) {
                const auto recipes = filteredRecipes();
                const int total = static_cast<int>(recipes.size());
                const int pageSize = tf.craftPageSize;
                if (total > 0) focusedCraftRow = std::clamp(focusedCraftRow, 0, total - 1);
                else focusedCraftRow = 0;
                if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && total > 0) {
                    focusedCraftRow = (focusedCraftRow + total - 1) % total;
                    craftScrollOffset = (focusedCraftRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && total > 0) {
                    focusedCraftRow = (focusedCraftRow + 1) % total;
                    craftScrollOffset = (focusedCraftRow / pageSize) * pageSize;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0 && online && ws.isConnected()) {
                    ws.sendText(protocol::encodeClientJson(protocol::CraftRecipePacket{recipes[static_cast<std::size_t>(focusedCraftRow)]->id}));
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    worldState.activeCraftingStation.clear();
                    craftScrollOffset = 0;
                }
            } else if (questsOpen) {
                const int total = static_cast<int>(worldState.quests.size());
                if (total > 0) {
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) focusedQuestIdx = (focusedQuestIdx + total - 1) % total;
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focusedQuestIdx = (focusedQuestIdx + 1) % total;
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    questsOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    questsOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) characterOpen = true;
                    else skillsOpen = true;
                }
            } else if (skillsOpen) {
                const int nUlts = std::min(6, static_cast<int>(worldState.learnedUltimateSkillIds.size()));
                if (nUlts > 0) {
                    focusedSkillIdx = std::clamp(focusedSkillIdx, 0, nUlts - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, -1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, +1, 0);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, 0, -1);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focusedSkillIdx = core::moveGridFocus(focusedSkillIdx, 2, nUlts, 0, +1);
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        const int sid = worldState.learnedUltimateSkillIds[static_cast<std::size_t>(focusedSkillIdx)];
                        const int nextSid = (worldState.equippedUltimateSkillId == sid) ? 0 : sid;
                        ws.sendText(protocol::encodeClientJson(protocol::EquipUltimatePacket{nextSid}));
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    skillsOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    skillsOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) questsOpen = true;
                    else settingsOpen = true;
                }
            } else if (characterOpen) {
                std::vector<int> allocAttrs;
                if (worldState.unspentStatPoints > 0) {
                    const int attrCount = std::min(6, static_cast<int>(game.attributes.size()));
                    for (int i = 0; i < attrCount; ++i) {
                        if (game.attributes[static_cast<std::size_t>(i)].allocatable) allocAttrs.push_back(i);
                    }
                }
                const auto eqSlots = activeEquipSlots();
                const int eqCount = std::min(12, static_cast<int>(eqSlots.size()));
                const bool showAfk = (worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining);
                const int nAlloc = static_cast<int>(allocAttrs.size());
                const int total = nAlloc + eqCount + (showAfk ? 1 : 0);
                if (total > 0) {
                    focusedCharIdx = std::clamp(focusedCharIdx, 0, total - 1);
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                        focusedCharIdx = (focusedCharIdx + total - 1) % total;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                        focusedCharIdx = (focusedCharIdx + 1) % total;
                    }
                    if (focusedCharIdx >= nAlloc && focusedCharIdx < nAlloc + eqCount) {
                        selectedEquipSlot = eqSlots[static_cast<std::size_t>(focusedCharIdx - nAlloc)].id;
                    }
                    if (btn == SDL_GAMEPAD_BUTTON_SOUTH && online && ws.isConnected()) {
                        if (focusedCharIdx < nAlloc) {
                            const int aIdx = allocAttrs[static_cast<std::size_t>(focusedCharIdx)];
                            ws.sendText(protocol::encodeClientJson(protocol::AllocateStatPointPacket{game.attributes[static_cast<std::size_t>(aIdx)].id}));
                        } else if (showAfk && focusedCharIdx == nAlloc + eqCount) {
                            worldState.localAfkTraining = !worldState.localAfkTraining;
                            ws.sendText(protocol::encodeClientJson(protocol::ToggleAfkTrainingPacket{worldState.localAfkTraining}));
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_WEST && !selectedEquipSlot.empty() &&
                               worldState.equipped.contains(selectedEquipSlot) && online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::UnequipSlotPacket{selectedEquipSlot}));
                    }
                }
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    characterOpen = false;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    characterOpen = false;
                    if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) { inventoryOpen = true; if (selectedInvSlot < 0) selectFirstInventorySlotOnPage(); }
                    else questsOpen = true;
                }
            } else if (quickChatOpen) {
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
                    btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
                    quickChatTab = game.ui.menuShows("commands") ? 1 - quickChatTab : 1;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP) {
                    quickChatIdx = (quickChatIdx + 5) % 6;
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
                    quickChatIdx = (quickChatIdx + 1) % 6;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                    sendQuickChatRow(quickChatIdx);
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
                    quickChatOpen = false;
                }
            } else if (worldState.activePluginWindow.has_value() && isGateUi) {
                const auto& pw = *worldState.activePluginWindow;
                enum class GateFocusKind { WORD, QUICK, FOOTER };
                struct GateFocusItem { GateFocusKind kind; int index; };
                std::vector<GateFocusItem> items;
                items.reserve(gateLayout.wordIndices.size() + 4 + gateLayout.footerBtns.size());
                for (std::size_t wi = 0; wi < gateLayout.wordIndices.size(); ++wi) {
                    items.push_back({GateFocusKind::WORD, static_cast<int>(wi)});
                }
                for (int qrIdx : {gateLayout.questRowIdx, gateLayout.bookmarkRowIdx, gateLayout.eventRowIdx, gateLayout.recentRowIdx}) {
                    if (qrIdx >= 0) items.push_back({GateFocusKind::QUICK, qrIdx});
                }
                for (std::size_t bi = 0; bi < gateLayout.footerBtns.size(); ++bi) {
                    items.push_back({GateFocusKind::FOOTER, static_cast<int>(bi)});
                }
                const int total = static_cast<int>(items.size());
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    const int dir = (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : 2;
                    gateActivePart = (gateActivePart + dir) % 3;
                    gateWordScroll = 0.0f;
                    focusedPluginButton = 0;
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + total - 1) % total;
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + 1) % total;
                } else if (btn == SDL_GAMEPAD_BUTTON_WEST) {
                    for (std::size_t bi = 0; bi < gateLayout.footerBtns.size(); ++bi) {
                        const auto& b = pw.buttons[bi];
                        if (b.id == "open" && b.enabled) {
                            sendPluginAction(pw.id, b.id);
                            break;
                        }
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0) {
                    const auto& it = items[static_cast<std::size_t>(std::clamp(focusedPluginButton, 0, total - 1))];
                    if (it.kind == GateFocusKind::WORD) {
                        const int rowIdx = gateLayout.wordIndices[static_cast<std::size_t>(it.index)];
                        const auto& row = pw.rows[static_cast<std::size_t>(rowIdx)];
                        if (!row.action.empty()) {
                            sendPluginAction(pw.id, row.action);
                            for (int step = 1; step <= 2; ++step) {
                                const int nextP = (gateActivePart + step) % 3;
                                if (gateLayout.partWords[nextP].empty()) {
                                    gateActivePart = nextP;
                                    gateWordScroll = 0.0f;
                                    focusedPluginButton = 0;
                                    break;
                                }
                            }
                        }
                    } else if (it.kind == GateFocusKind::QUICK) {
                        const auto& row = pw.rows[static_cast<std::size_t>(it.index)];
                        if (!row.action.empty()) sendPluginAction(pw.id, row.action);
                    } else {
                        const auto& b = pw.buttons[static_cast<std::size_t>(it.index)];
                        if (b.enabled) sendPluginAction(pw.id, b.id);
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    focusedPluginButton = 0;
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                }
                if (total > 0 && gateLayout.scrollable) {
                    const auto& it = items[static_cast<std::size_t>(std::clamp(focusedPluginButton, 0, total - 1))];
                    if (it.kind == GateFocusKind::WORD) {
                        const auto& wr = gateLayout.wordRects[static_cast<std::size_t>(it.index)];
                        if (wr.y < gateLayout.wordClip.y) {
                            gateWordScroll = std::max(0.0f, gateWordScroll - (gateLayout.wordClip.y - wr.y) - 6.0f);
                        } else if (wr.y + wr.h > gateLayout.wordClip.y + gateLayout.wordClip.h) {
                            gateWordScroll = std::min(gateLayout.maxScroll, gateWordScroll + (wr.y + wr.h - (gateLayout.wordClip.y + gateLayout.wordClip.h)) + 6.0f);
                        }
                    }
                }
            } else if (worldState.activePluginWindow.has_value() && isForgeUi) {
                const auto& pw = *worldState.activePluginWindow;
                std::vector<int> navGearIndices;
                for (std::size_t gi = 0; gi < forgeLayout.gearIndices.size(); ++gi) {
                    const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.gearIndices[gi])];
                    if (!row.action.empty() && row.action != "g:NONE") navGearIndices.push_back(static_cast<int>(gi));
                }
                const int gearCount = static_cast<int>(navGearIndices.size());
                const int typeCount = static_cast<int>(forgeLayout.typeIndices.size());
                const int btnCount = static_cast<int>(forgeLayout.footerBtns.size());
                forgeStep = std::clamp(forgeStep, 0, 2);
                if (gearCount > 0) forgeGearIdx = std::clamp(forgeGearIdx, 0, gearCount - 1); else forgeGearIdx = 0;
                if (typeCount > 0) forgeTypeIdx = std::clamp(forgeTypeIdx, 0, typeCount - 1); else forgeTypeIdx = 0;
                if (btnCount > 0) forgeBtnIdx = std::clamp(forgeBtnIdx, 0, btnCount - 1); else forgeBtnIdx = 0;

                auto syncForgeGearScroll = [&]() {
                    if (!forgeLayout.scrollable || gearCount <= 0) return;
                    const int gi = navGearIndices[static_cast<std::size_t>(forgeGearIdx)];
                    const auto& gr = forgeLayout.gearRects[static_cast<std::size_t>(gi)];
                    if (gr.y < forgeLayout.gearClip.y) {
                        forgeGearScroll = std::max(0.0f, forgeGearScroll - (forgeLayout.gearClip.y - gr.y) - 6.0f);
                    } else if (gr.y + gr.h > forgeLayout.gearClip.y + forgeLayout.gearClip.h) {
                        forgeGearScroll = std::min(forgeLayout.maxScroll, forgeGearScroll + (gr.y + gr.h - (forgeLayout.gearClip.y + forgeLayout.gearClip.h)) + 6.0f);
                    }
                };
                auto syncTypeToPicked = [&]() {
                    for (int ti = 0; ti < typeCount; ++ti) {
                        const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.typeIndices[static_cast<std::size_t>(ti)])];
                        if (row.label.rfind("> ", 0) == 0) { forgeTypeIdx = ti; return; }
                    }
                    forgeTypeIdx = 0;
                };
                auto closeForge = [&]() {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    focusedPluginButton = 0;
                    forgeStep = 0;
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                };

                if (btn == SDL_GAMEPAD_BUTTON_START) {
                    closeForge();
                } else if (forgeStep == 0) {
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && gearCount > 0) {
                        forgeGearIdx = (forgeGearIdx + gearCount - 1) % gearCount;
                        syncForgeGearScroll();
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && gearCount > 0) {
                        forgeGearIdx = (forgeGearIdx + 1) % gearCount;
                        syncForgeGearScroll();
                    } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && typeCount > 0) {
                        forgeStep = 1;
                        syncTypeToPicked();
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && gearCount > 0) {
                        if (pw.lines.size() >= 4) {
                            worldState.pluginInputValues["gear_key"] = pw.lines[2];
                            worldState.pluginInputValues["utype"] = pw.lines[3];
                        }
                        const int gi = navGearIndices[static_cast<std::size_t>(forgeGearIdx)];
                        const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.gearIndices[static_cast<std::size_t>(gi)])];
                        if (!row.action.empty() && row.action != "g:NONE") sendPluginAction(pw.id, row.action);
                        if (typeCount > 0) {
                            forgeStep = 1;
                            syncTypeToPicked();
                        }
                    } else if (btn == SDL_GAMEPAD_BUTTON_EAST) {
                        closeForge();
                    }
                } else if (forgeStep == 1) {
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && typeCount > 0) {
                        forgeTypeIdx = (forgeTypeIdx + typeCount - 1) % typeCount;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && typeCount > 0) {
                        forgeTypeIdx = (forgeTypeIdx + 1) % typeCount;
                    } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_EAST) {
                        forgeStep = 0;
                    } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) && btnCount > 0) {
                        forgeStep = 2;
                        forgeBtnIdx = 0;
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && typeCount > 0) {
                        if (pw.lines.size() >= 4) {
                            worldState.pluginInputValues["gear_key"] = pw.lines[2];
                            worldState.pluginInputValues["utype"] = pw.lines[3];
                        }
                        const auto& row = pw.rows[static_cast<std::size_t>(forgeLayout.typeIndices[static_cast<std::size_t>(forgeTypeIdx)])];
                        if (!row.action.empty()) sendPluginAction(pw.id, row.action);
                        if (btnCount > 0) {
                            forgeStep = 2;
                            forgeBtnIdx = 0;
                        }
                    }
                } else {
                    if ((btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_UP) && btnCount > 0) {
                        forgeBtnIdx = (forgeBtnIdx + btnCount - 1) % btnCount;
                    } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) && btnCount > 0) {
                        forgeBtnIdx = (forgeBtnIdx + 1) % btnCount;
                    } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_EAST) {
                        forgeStep = (typeCount > 0) ? 1 : 0;
                    } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && btnCount > 0) {
                        if (pw.lines.size() >= 4) {
                            worldState.pluginInputValues["gear_key"] = pw.lines[2];
                            worldState.pluginInputValues["utype"] = pw.lines[3];
                        }
                        const auto& b = pw.buttons[static_cast<std::size_t>(forgeBtnIdx)];
                        if (b.enabled) sendPluginAction(pw.id, b.id);
                    }
                }
            } else if (worldState.activePluginWindow.has_value()) {
                const auto& pw = *worldState.activePluginWindow;
                const int tabCount = static_cast<int>(plugLayout.tabs.size());
                const int cardCount = static_cast<int>(plugLayout.cards.size());
                const int rowCount = static_cast<int>(plugLayout.tapRows.size());
                const int btnCount = static_cast<int>(plugLayout.buttons.size());
                const int total = tabCount + cardCount + rowCount + btnCount;
                if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && plugLayout.scrollable) {
                    pluginScroll = std::max(0.0f, pluginScroll - plugLayout.content.h * 0.75f);
                } else if (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER && plugLayout.scrollable) {
                    pluginScroll = std::min(plugLayout.maxScroll, pluginScroll + plugLayout.content.h * 0.75f);
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT || btn == SDL_GAMEPAD_BUTTON_DPAD_UP) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + total - 1) % total;
                } else if ((btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN) && total > 0) {
                    focusedPluginButton = (focusedPluginButton + 1) % total;
                } else if (btn == SDL_GAMEPAD_BUTTON_SOUTH && total > 0) {
                    const int idx = std::clamp(focusedPluginButton, 0, total - 1);
                    if (idx < tabCount) {
                        sendPluginAction(pw.id, plugLayout.tabs[static_cast<std::size_t>(idx)].id);
                    } else if (idx < tabCount + cardCount) {
                        const auto& c = plugLayout.cards[static_cast<std::size_t>(idx - tabCount)];
                        if (c.enabled && !c.action.empty()) sendPluginAction(pw.id, c.action);
                    } else if (idx < tabCount + cardCount + rowCount) {
                        const auto& tr = plugLayout.tapRows[static_cast<std::size_t>(idx - tabCount - cardCount)];
                        if (!tr.action.empty()) sendPluginAction(pw.id, tr.action);
                    } else {
                        const auto& b = pw.buttons[static_cast<std::size_t>(idx - tabCount - cardCount - rowCount)];
                        if (b.enabled) sendPluginAction(pw.id, b.id);
                    }
                } else if ((btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) && pw.closable) {
                    const std::string wid = pw.id;
                    worldState.activePluginWindow.reset();
                    worldState.pluginInputValues.clear();
                    focusedPluginButton = 0;
                    if (online && ws.isConnected()) {
                        ws.sendText(protocol::encodeClientJson(protocol::PluginWindowClosedPacket{wid}));
                    }
                }
                if (total > 0 && plugLayout.scrollable) {
                    const int idx = std::clamp(focusedPluginButton, 0, total - 1);
                    const ui::PwRect* scrollTarget = nullptr;
                    if (idx >= tabCount && idx < tabCount + cardCount) {
                        scrollTarget = &plugLayout.cards[static_cast<std::size_t>(idx - tabCount)].rect;
                    } else if (idx >= tabCount + cardCount && idx < tabCount + cardCount + rowCount) {
                        scrollTarget = &plugLayout.tapRows[static_cast<std::size_t>(idx - tabCount - cardCount)].rect;
                    }
                    if (scrollTarget) {
                        if (scrollTarget->y < plugLayout.content.y) {
                            pluginScroll = std::max(0.0f, pluginScroll - (plugLayout.content.y - scrollTarget->y) - 6.0f);
                        } else if (scrollTarget->y + scrollTarget->h > plugLayout.content.y + plugLayout.content.h) {
                            pluginScroll = std::min(plugLayout.maxScroll, pluginScroll + (scrollTarget->y + scrollTarget->h - (plugLayout.content.y + plugLayout.content.h)) + 6.0f);
                        }
                    }
                }
            } else if (modalOpen) {
                if (btn == SDL_GAMEPAD_BUTTON_EAST || btn == SDL_GAMEPAD_BUTTON_START) {
                    closeActiveModal();
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) {
                    const int dir = (btn == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) ? 1 : -1;
                    int cur = 0;
                    if (characterOpen) cur = 1;
                    else if (questsOpen) cur = 2;
                    else if (skillsOpen) cur = 3;
                    else if (settingsOpen) cur = 4;
                    closeActiveModal();
                    const int next = (cur + dir + 5) % 5;
                    if (next == 0) { inventoryOpen = true; if (selectedInvSlot < 0) selectFirstInventorySlotOnPage(); }
                    else if (next == 1) characterOpen = true;
                    else if (next == 2) questsOpen = true;
                    else if (next == 3) skillsOpen = true;
                    else if (next == 4) settingsOpen = true;
                }
            } else if (online && worldState.localIsGhost && btn == SDL_GAMEPAD_BUTTON_SOUTH) {
                if (const auto* escBtn = findEscapeHudButton()) runHudAction(escBtn->action, nowMs);
                else toggleInventory();
            } else {
                if (rtHeld) {
                    if (btn == SDL_GAMEPAD_BUTTON_WEST) triggerActionSkillIndex(1, nowMs);
                    else if (btn == SDL_GAMEPAD_BUTTON_NORTH) triggerActionSkillIndex(2, nowMs);
                    else if (btn == SDL_GAMEPAD_BUTTON_EAST) triggerActionSkillIndex(3, nowMs);
                    else if (btn == SDL_GAMEPAD_BUTTON_SOUTH) triggerActionSkillIndex(4, nowMs);
                } else if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP || btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ||
                           btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN || btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT) {
                    const auto hudBtns = visibleKeyboundHudButtons();
                    if (btn == SDL_GAMEPAD_BUTTON_DPAD_UP && hudBtns.size() > 0) runHudButton(hudBtns[0]);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_RIGHT && hudBtns.size() > 1) runHudButton(hudBtns[1]);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_DOWN && hudBtns.size() > 2) runHudButton(hudBtns[2]);
                    else if (btn == SDL_GAMEPAD_BUTTON_DPAD_LEFT && hudBtns.size() > 3) runHudButton(hudBtns[3]);
                } else if (btn == SDL_GAMEPAD_BUTTON_START) {
#ifdef __EMSCRIPTEN__
                    EM_ASM({ window.__morganaCloseMenuDrawer?.(); });
#endif
                    controllerMenuOpen = true;
                    const auto mrows = buildControllerMenuRows();
                    focusedMenuRow = 0;
                    for (std::size_t ri = 0; ri < mrows.size(); ++ri) {
                        if (!mrows[ri].isHeader && mrows[ri].enabled) { focusedMenuRow = static_cast<int>(ri); break; }
                    }
                } else if (btn == SDL_GAMEPAD_BUTTON_BACK) {
                    gamepadCheatSheetOpen = !gamepadCheatSheetOpen;
                } else if (btn == SDL_GAMEPAD_BUTTON_LEFT_STICK) {
                    // No-op in world to prevent accidental popups while pushing the stick; Party Cmds & Quick Chat live in the Start menu.
                } else {
                    const auto mappedAction = gamepadMapping.actionFor(sdlButtonToCore(btn), false);
                    if (mappedAction.has_value()) {
                        switch (*mappedAction) {
                            case core::GamepadAction::ATTACK: triggerAttack(nowMs); break;
                            case core::GamepadAction::INTERACT: triggerInteract(); break;
                            case core::GamepadAction::DODGE_OR_SKILL5: triggerActionSkillIndex(5, nowMs); break;
                            case core::GamepadAction::HOTBAR_1: activateHotbarSlot(0, nowMs); break;
                            case core::GamepadAction::CYCLE_TARGET:
                                cycleHostileTarget();
                                if (cameraTilt != 0) lockOnCamEnabled = !selectedTargetId.empty();
                                break;
                            case core::GamepadAction::INVENTORY: toggleInventory(); break;
                            case core::GamepadAction::ZOOM:
                                if (cameraTilt != 0) {
                                    if (lockOnCamEnabled) {
                                        lockOnCamEnabled = false;
                                        selectedTargetId.clear();
                                    } else {
                                        if (selectedTargetId.empty()) cycleHostileTarget();
                                        if (!selectedTargetId.empty()) lockOnCamEnabled = true;
                                        else cameraYawTargetRad = 0.0f;
                                    }
                                } else {
                                    zoomSetting = core::WorldZoom::nextSetting(zoomSetting);
                                    savePersistedSettings();
                                }
                                break;
                            case core::GamepadAction::CHARACTER:
                            case core::GamepadAction::SETTINGS:
                            case core::GamepadAction::QUICK_CHAT:
                            case core::GamepadAction::SKILL_MOD:
                            case core::GamepadAction::ITEM_MOD:
                            case core::GamepadAction::COUNT:
                                break;
                        }
                    }
                }
}
}
