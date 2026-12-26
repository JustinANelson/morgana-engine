#include "app/TickFrame.hpp"

void AppContext::tickRenderModalsA(TickFrame& tf) {
    auto& pw = tf.pw; (void)pw;
    auto& ph = tf.ph; (void)ph;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& bankOpen = tf.bankOpen; (void)bankOpen;
    auto& craftOpen = tf.craftOpen; (void)craftOpen;
    auto& wMapRect = tf.wMapRect; (void)wMapRect;
    auto& wMapCloseRect = tf.wMapCloseRect; (void)wMapCloseRect;
    auto& setRect = tf.setRect; (void)setRect;
    auto& setCloseRect = tf.setCloseRect; (void)setCloseRect;
    auto& controlsRect = tf.controlsRect; (void)controlsRect;
    auto& controlsCloseRect = tf.controlsCloseRect; (void)controlsCloseRect;
    auto& appRect = tf.appRect; (void)appRect;
    auto& appCloseRect = tf.appCloseRect; (void)appCloseRect;
    auto& bankRect = tf.bankRect; (void)bankRect;
    auto& bankCloseRect = tf.bankCloseRect; (void)bankCloseRect;
    auto& bankBagRect = tf.bankBagRect; (void)bankBagRect;
    auto& bankWithdrawRect = tf.bankWithdrawRect; (void)bankWithdrawRect;
    auto& craftRect = tf.craftRect; (void)craftRect;
    auto& craftCloseRect = tf.craftCloseRect; (void)craftCloseRect;
    auto& craftPrevRect = tf.craftPrevRect; (void)craftPrevRect;
    auto& craftNextRect = tf.craftNextRect; (void)craftNextRect;
    auto& questRect = tf.questRect; (void)questRect;
    auto& questCloseRect = tf.questCloseRect; (void)questCloseRect;
    auto& density = tf.density; (void)density;
    auto filteredRecipes = [&]() -> std::vector<const world::RecipeSummary*> { return tf_filteredRecipes(tf); };

            // Quest Log Panel
            if (questsOpen) {
                drawWindowPanel(renderer, questRect, 248);
                drawModalHeader(renderer, questRect, tr("Quest Log"), questCloseRect);

                if (worldState.quests.empty()) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, questRect.x + 14.0f, questRect.y + 46.0f, 1.0f, tr("No quests yet. Talk to people marked with ! to get one."));
                } else {
                    std::vector<const protocol::PlayerQuestState*> qList;
                    for (const auto& [_, qs] : worldState.quests) qList.push_back(&qs);
                    std::sort(qList.begin(), qList.end(), [](const auto* a, const auto* b) {
                        const bool aDone = (a->status == "COMPLETED");
                        const bool bDone = (b->status == "COMPLETED");
                        if (aDone != bDone) return !aDone;
                        return a->questId < b->questId;
                    });
                    const int qTotal = static_cast<int>(qList.size());
                    const int qFocus = std::clamp(focusedQuestIdx, 0, qTotal - 1);
                    int qStart = 0;
                    if (qTotal > 0) {
                        auto estQuestH = [&](int qi) {
                            const auto* qPtr = qList[static_cast<std::size_t>(qi)];
                            float h = 20.0f;
                            if (qPtr->status != "COMPLETED") {
                                auto qit2 = questCatalog.find(qPtr->questId);
                                if (qit2 != questCatalog.end()) h += static_cast<float>(qit2->second.objectives.size()) * 14.0f;
                            }
                            return h;
                        };
                        const float maxQuestH = std::max(40.0f, questRect.h - 68.0f);
                        float used = 0.0f;
                        qStart = qFocus;
                        while (qStart > 0 && used + estQuestH(qStart - 1) <= maxQuestH) {
                            used += estQuestH(qStart);
                            --qStart;
                        }
                        if (qStart > 0 && used + estQuestH(qStart) > maxQuestH) qStart = qFocus;
                    }
                    float qy = questRect.y + 44.0f;
                    for (int qIdx = qStart; qIdx < qTotal; ++qIdx) {
                        const auto* qs = qList[static_cast<std::size_t>(qIdx)];
                        if (qy > questRect.y + questRect.h - 24.0f) break;
                        const bool qFocused = gamepadActive && (qIdx == qFocus);
                        if (qFocused) {
                            const SDL_FRect qfR{questRect.x + 10.0f, qy - 2.0f, questRect.w - 20.0f, 16.0f};
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 240);
                            SDL_RenderRect(renderer, &qfR);
                        }
                        const auto qit = questCatalog.find(qs->questId);
                        const std::string qname = (qit != questCatalog.end()) ? qit->second.name : (trf("Quest #{questId}", {{"questId", std::to_string(qs->questId)}}));
                        const bool done = (qs->status == "COMPLETED");
                        bool ready = false;
                        if (!done && qit != questCatalog.end() && !qit->second.objectives.empty()) {
                            ready = true;
                            for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                const int c = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                if (c < qit->second.objectives[oi].requiredCount) { ready = false; break; }
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, (done || ready) ? 120 : 250, (done || ready) ? 235 : 215, (done || ready) ? 150 : 105, 255);
                        const std::string tag = done ? tr("[Done] ") : (ready ? tr("[Ready] ") : tr("[Active] "));
                        drawScaledDebugText(renderer, questRect.x + 14.0f, qy, 1.0f, tag + qname);
                        qy += 16.0f;
                        if (!done && qit != questCatalog.end()) {
                            for (std::size_t oi = 0; oi < qit->second.objectives.size(); ++oi) {
                                if (qy > questRect.y + questRect.h - 18.0f) break;
                                const int cur = (oi < qs->objectiveCounts.size()) ? qs->objectiveCounts[oi] : 0;
                                const int req = qit->second.objectives[oi].requiredCount;
                                SDL_SetRenderDrawColor(renderer, 200, 216, 240, 255);
                                drawScaledDebugText(
                                    renderer,
                                    questRect.x + 24.0f,
                                    qy,
                                    1.0f,
                                    "- " + qit->second.objectives[oi].description + " (" + std::to_string(cur) + "/" + std::to_string(req) + ")"
                                );
                                qy += 14.0f;
                            }
                        }
                        qy += 4.0f;
                    }
                }
            }

            // Crafting Panel
            if (craftOpen) {
                drawWindowPanel(renderer, craftRect, 248);
                drawModalHeader(renderer, craftRect, (worldState.activeCraftingStation.empty() || worldState.activeCraftingStation == "ANYWHERE") ? tr("Crafting") : trf("Crafting: {activeCraftingStation}", {{"activeCraftingStation", worldState.activeCraftingStation}}), craftCloseRect);

                const auto recipes = filteredRecipes();
                const int total = static_cast<int>(recipes.size());
                const int pageSize = tf.craftPageSize;
                for (int row = 0; row < pageSize; ++row) {
                    const int idx = craftScrollOffset + row;
                    if (idx >= total) break;
                    const auto* rec = recipes[static_cast<std::size_t>(idx)];
                    const float ry = craftRect.y + 46.0f + static_cast<float>(row) * 48.0f;
                    const SDL_FRect craftRowR{craftRect.x + 12.0f, ry, craftRect.w - 24.0f, 44.0f};
                    const bool cFocused = gamepadActive && (idx == focusedCraftRow);
                    drawPanel(renderer, craftRowR, cFocused ? 38 : 22, cFocused ? 54 : 28, cFocused ? 86 : 44, 235);
                    if (cFocused) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &craftRowR);
                    }
                    if (auto iit = itemCatalog.find(rec->outputItemId); iit != itemCatalog.end()) {
                        if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                            SDL_FRect dst{craftRect.x + 18.0f, ry + 6.0f, 32.0f, 32.0f};
                            SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                        }
                    }
                    SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                    const float nameEnd = craftRect.x + 56.0f + measureUiText(rec->name);
                    drawScaledDebugText(renderer, craftRect.x + 56.0f, ry + 8.0f, 1.0f, rec->name);
                    const bool levelOk = worldState.localLevel >= rec->levelReq;
                    bool canCraft = levelOk;
                    if (rec->levelReq > 1) {
                        SDL_SetRenderDrawColor(renderer, levelOk ? 150 : 255, levelOk ? 215 : 120, levelOk ? 165 : 120, 255);
                        drawScaledDebugText(renderer, nameEnd + 8.0f, ry + 8.0f, 0.9f, trf("Lv {levelReq}", {{"levelReq", std::to_string(rec->levelReq)}}));
                    }
                    if (auto cit = itemCatalog.find(rec->outputItemId); cit != itemCatalog.end() && !classReqSatisfied(cit->second)) {
                        const float lvW = rec->levelReq > 1 ? measureUiText(trf("Lv {levelReq}", {{"levelReq", std::to_string(rec->levelReq)}})) * 0.9f + 8.0f : 0.0f;
                        SDL_SetRenderDrawColor(renderer, 255, 130, 120, 255);
                        drawScaledDebugText(renderer, nameEnd + 8.0f + lvW, ry + 8.0f, 0.9f, tr("Not for your class"));
                    }
                    float ingX = craftRect.x + 56.0f;
                    const float ingEnd = craftRect.x + craftRect.w - 82.0f;
                    for (const auto& ing : rec->ingredients) {
                        const int have = worldState.countItem(ing.itemId);
                        if (have < ing.amount) canCraft = false;
                        const auto iit = itemCatalog.find(ing.itemId);
                        const std::string iname = (iit != itemCatalog.end()) ? iit->second.name : ("#" + std::to_string(ing.itemId));
                        const std::string part = iname + " " + std::to_string(have) + "/" + std::to_string(ing.amount);
                        const float pw = measureUiText(part) * 0.9f;
                        if (ingX > craftRect.x + 56.0f && ingX + pw > ingEnd) {
                            SDL_SetRenderDrawColor(renderer, 175, 196, 226, 255);
                            drawScaledDebugText(renderer, ingX, ry + 25.0f, 0.9f, "...");
                            ingX += 4000.0f;
                        } else if (ingX < ingEnd) {
                            if (have >= ing.amount) SDL_SetRenderDrawColor(renderer, 165, 220, 180, 255);
                            else SDL_SetRenderDrawColor(renderer, 255, 140, 130, 255);
                            drawScaledDebugText(renderer, ingX, ry + 25.0f, 0.9f, part);
                        }
                        ingX += pw + 10.0f;
                    }
                    if (auto oit = itemCatalog.find(rec->outputItemId); oit != itemCatalog.end() && (!touchControlsVisible || tf.longPressTipReady) && pointInRect(tf.tipAnchorX, tf.tipAnchorY, craftRowR)) {
                        tf_populateItemTip(tf, oit->second, nullptr, 0, true);
                    }

                    const SDL_FRect craftBtn{craftRect.x + craftRect.w - 76.0f, ry + 8.0f, 62.0f, 28.0f};
                    drawPanel(renderer, craftBtn, canCraft ? 40 : 44, canCraft ? 108 : 50, canCraft ? 72 : 62, 245);
                    SDL_SetRenderDrawColor(renderer, canCraft ? 240 : 150, canCraft ? 255 : 160, canCraft ? 245 : 175, 255);
                    drawScaledDebugText(renderer, craftBtn.x + (craftBtn.w - measureUiText(tr("Craft"))) * 0.5f, craftBtn.y + 9.0f, 1.0f, tr("Craft"));
                }
                if (craftScrollOffset > 0) {
                    drawPanel(renderer, craftPrevRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, craftPrevRect.x + 18.0f, craftPrevRect.y + 9.0f, 1.0f, tr("Prev"));
                }
                if (craftScrollOffset + pageSize < total) {
                    drawPanel(renderer, craftNextRect, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                    drawScaledDebugText(renderer, craftNextRect.x + 18.0f, craftNextRect.y + 9.0f, 1.0f, tr("Next"));
                }
            }

            // Bank Storage Panel
            if (bankOpen) {
                drawWindowPanel(renderer, bankRect, 248);
                drawModalHeader(renderer, bankRect, tr("Bank Vault"), bankCloseRect);
                drawPanel(renderer, bankBagRect, 45, 64, 96, 235);
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, bankBagRect.x + 12.0f, bankBagRect.y + 8.0f, 1.0f, tr("Bag"));

                const float bGridX = bankRect.x + 16.0f;
                const float bGridY = bankRect.y + 40.0f;
                for (int i = 0; i < 20; ++i) {
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{bGridX + col * 52.0f, bGridY + row * 52.0f, 46.0f, 46.0f};
                    const bool sel = (i == selectedBankSlot);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    if (i < static_cast<int>(worldState.bankSlots.size()) &&
                        worldState.bankSlots[static_cast<std::size_t>(i)].has_value()) {
                        const auto& slot = *worldState.bankSlots[static_cast<std::size_t>(i)];
                        auto it = itemCatalog.find(slot.itemId);
                        if (it != itemCatalog.end()) {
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
                if (selectedBankSlot >= 0 && selectedBankSlot < static_cast<int>(worldState.bankSlots.size()) &&
                    worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)].has_value()) {
                    const auto& slot = *worldState.bankSlots[static_cast<std::size_t>(selectedBankSlot)];
                    auto it = itemCatalog.find(slot.itemId);
                    const std::string itemName = (it != itemCatalog.end()) ? it->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(slot.itemId)}}));
                    SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                    drawScaledDebugText(renderer, bankRect.x + 14.0f, bankRect.y + bankRect.h - 66.0f, 1.0f, itemName);
                    drawPanel(renderer, bankWithdrawRect, 40, 108, 72, 245);
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, bankWithdrawRect.x + 28.0f, bankWithdrawRect.y + 12.0f, 1.0f, tr("Withdraw"));
                }
            }

            // Settings & Volume Panel
            if (settingsOpen) {
                drawWindowPanel(renderer, setRect, 248);
                drawModalHeader(renderer, setRect, std::string(tr("Settings [O]  v")) + MORGANA_CLIENT_VERSION + "-" + MORGANA_BUILD_SHA, setCloseRect);

                const int bgmPct = audioEngine ? static_cast<int>(std::round(audioEngine->bgmVolume() * 100.0f)) : 0;
                const int sfxPct = audioEngine ? static_cast<int>(std::round(audioEngine->sfxVolume() * 100.0f)) : 0;
                const auto& lay = tf.setLayout;
                auto settingRect = [&](int i) { const auto& r = lay.items[static_cast<std::size_t>(i)]; return SDL_FRect{r.x, r.y, r.w, r.h}; };
                for (int v = 0; v < 2; ++v) {
                    const auto n = static_cast<std::size_t>(v);
                    const SDL_FRect row = settingRect(v);
                    const SDL_FRect minusR{lay.minus[n].x, lay.minus[n].y, lay.minus[n].w, lay.minus[n].h};
                    const SDL_FRect plusR{lay.plus[n].x, lay.plus[n].y, lay.plus[n].w, lay.plus[n].h};
                    const float ty = row.y + (row.h - 12.0f) * 0.5f;
                    SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                    drawScaledDebugText(renderer, row.x, ty, 1.0f, v == 0 ? tr("Music Volume") : tr("SFX Volume"));
                    drawPanel(renderer, minusR, 34, 48, 74, 235);
                    drawPanel(renderer, plusR, 34, 48, 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, minusR.x + 13.0f, ty, 1.0f, "-");
                    drawScaledDebugText(renderer, plusR.x + 12.0f, ty, 1.0f, "+");
                    const std::string pct = std::to_string(v == 0 ? bgmPct : sfxPct) + "%";
                    SDL_SetRenderDrawColor(renderer, 240, 215, 115, 255);
                    drawScaledDebugText(renderer, (minusR.x + minusR.w + plusR.x - measureUiText(pct)) * 0.5f, ty, 1.0f, pct);
                    if (gamepadActive && focusedSettingIdx == v) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        const SDL_FRect rowFocus{row.x - 5.0f, row.y - 2.0f, row.w + 10.0f, row.h + 4.0f};
                        SDL_RenderRect(renderer, &rowFocus);
                    }
                }
                auto drawToggleBtn = [&](const SDL_FRect& r, const std::string& txt, int focusIdx) {
                    drawPanel(renderer, r, 34, 48, 74, 235);
                    if (gamepadActive && focusedSettingIdx == focusIdx) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &r);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, r.x + 12.0f, r.y + (r.h - 12.0f) * 0.5f, 1.0f, txt);
                };
                drawToggleBtn(settingRect(2), (audioEngine && audioEngine->isMuted()) ? tr("Audio: Muted") : tr("Audio: On"), 2);
                drawToggleBtn(settingRect(3), minimapVisible ? tr("Minimap: On") : tr("Minimap: Off"), 3);
                drawToggleBtn(settingRect(4), nightMode ? tr("Time: Night") : tr("Time: Day"), 4);
                drawToggleBtn(settingRect(5), trf("Zoom: {core}", {{"core", core::WorldZoom::label(zoomSetting == 0 ? core::WorldZoom::resolve(zoomSetting, sw, sh, density) : zoomSetting)}}), 5);
                drawToggleBtn(settingRect(6), ephemeralChat ? tr("Chat: Fade") : tr("Chat: Always"), 6);
                drawToggleBtn(settingRect(7), autoLootEnabled ? tr("AutoLoot: On") : tr("AutoLoot: Off"), 7);
                drawToggleBtn(settingRect(8), screenShakeEnabled ? tr("Shake: On") : tr("Shake: Off"), 8);
                drawToggleBtn(settingRect(9), rumbleEnabled ? tr("Rumble: On") : tr("Rumble: Off"), 9);
                drawToggleBtn(settingRect(10), tvSafeArea ? tr("TV Border: On") : tr("TV Border: Off"), 10);

                if (appearanceCatalog.has_value()) {
                    const SDL_FRect appBtnR = settingRect(11);
                    drawPanel(renderer, appBtnR, 40, 108, 72, 245);
                    if (gamepadActive && focusedSettingIdx == 11) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &appBtnR);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                    drawScaledDebugText(renderer, appBtnR.x + 12.0f, appBtnR.y + (appBtnR.h - 12.0f) * 0.5f, 1.0f, touchControlsVisible ? tr("Appearance") : tr("Appearance [G]"));
                }
                const std::string autoPotTxt = (autoPotionThresholdPercent > 0)
                    ? (trf("Auto-heal: {autoPotionThresholdPercent}%", {{"autoPotionThresholdPercent", std::to_string(autoPotionThresholdPercent)}}))
                    : tr("Auto-heal: Off");
                drawToggleBtn(settingRect(12), autoPotTxt, 12);
                drawToggleBtn(settingRect(13), colorblindPalette ? tr("Colorblind: On") : tr("Colorblind: Off"), 13);
                drawToggleBtn(settingRect(14), cameraTilt == 0 ? tr("Camera: Flat") : (cameraTilt == 1 ? tr("Camera: Tilted") : tr("Camera: Steep")), 14);
                drawToggleBtn(settingRect(15), crtOverlay ? tr("CRT Lines: On") : tr("CRT Lines: Off"), 15);
                drawToggleBtn(settingRect(16), reducedMotion ? tr("Less Motion: On") : tr("Less Motion: Off"), 16);
                drawToggleBtn(settingRect(17), highContrast ? tr("Contrast: High") : tr("Contrast: Std"), 17);
                drawToggleBtn(settingRect(18), soundCaptions ? tr("Captions: On") : tr("Captions: Off"), 18);
                drawToggleBtn(settingRect(19), tr("Controls..."), 19);
                drawToggleBtn(settingRect(20), trf("Language: {language}", {{"language", currentLanguageName()}}), 20);
                const SDL_FRect logoutBtnR = settingRect(21);
                drawPanel(renderer, logoutBtnR, 128, 38, 46, 245);
                if (gamepadActive && focusedSettingIdx == 21) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &logoutBtnR);
                }
                SDL_SetRenderDrawColor(renderer, 255, 232, 232, 255);
                drawScaledDebugText(renderer, logoutBtnR.x + (logoutBtnR.w - measureUiText(tr("Log Out"))) * 0.5f, logoutBtnR.y + (logoutBtnR.h - 12.0f) * 0.5f, 1.0f, tr("Log Out"));
            }

            // Controller Mapping Panel
            if (controlsOpen) {
                drawWindowPanel(renderer, controlsRect, 248);
                drawModalHeader(renderer, controlsRect, tr("Controller Mapping"), controlsCloseRect);
                const auto fam = effectiveGlyphFamily();
                const char* padName = gamepad ? SDL_GetGamepadName(gamepad) : nullptr;
                const std::string statusLine = padName
                    ? (std::string(tr("Controller: ")) + padName)
                    : tr("No controller connected (bindings still saved)");
                SDL_SetRenderDrawColor(renderer, 175, 200, 230, 255);
                drawScaledDebugText(renderer, controlsRect.x + 16.0f, controlsRect.y + 46.0f, 1.0f, clipChars(statusLine, 62));

                const std::string glyphLabel = gamepadMapping.glyphOverride == 1 ? tr("Glyphs: Xbox")
                    : gamepadMapping.glyphOverride == 2 ? tr("Glyphs: PS")
                    : gamepadMapping.glyphOverride == 3 ? tr("Glyphs: Nintendo") : tr("Glyphs: Auto");
                const SDL_FRect glyphBtnR{controlsRect.x + 16.0f, controlsRect.y + 72.0f, 166.0f, 28.0f};
                drawPanel(renderer, glyphBtnR, 34, 48, 74, 235);
                if (gamepadActive && focusedControlRow == -3) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &glyphBtnR);
                }
                SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                drawScaledDebugText(renderer, glyphBtnR.x + 10.0f, glyphBtnR.y + 8.0f, 1.0f, glyphLabel);

                SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                drawScaledDebugText(renderer, controlsRect.x + 196.0f, controlsRect.y + 80.0f, 1.0f, tr("Deadzone"));
                const SDL_FRect dzMinusR{controlsRect.x + 286.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                const SDL_FRect dzPlusR{controlsRect.x + 368.0f, controlsRect.y + 72.0f, 28.0f, 28.0f};
                drawPanel(renderer, dzMinusR, 34, 48, 74, 235);
                drawPanel(renderer, dzPlusR, 34, 48, 74, 235);
                if (gamepadActive && focusedControlRow == -2) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &dzMinusR);
                    SDL_RenderRect(renderer, &dzPlusR);
                }
                SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                drawScaledDebugText(renderer, dzMinusR.x + 10.0f, dzMinusR.y + 8.0f, 1.0f, "-");
                drawScaledDebugText(renderer, dzPlusR.x + 9.0f, dzPlusR.y + 8.0f, 1.0f, "+");
                const int dzPct = static_cast<int>(std::round(gamepadMapping.stickDeadzone * 100.0f));
                SDL_SetRenderDrawColor(renderer, 240, 215, 115, 255);
                drawScaledDebugText(renderer, controlsRect.x + 324.0f, controlsRect.y + 80.0f, 1.0f, std::to_string(dzPct) + "%");

                const SDL_FRect resetBtnR{controlsRect.x + 410.0f, controlsRect.y + 72.0f, 134.0f, 28.0f};
                drawPanel(renderer, resetBtnR, 88, 42, 48, 235);
                if (gamepadActive && focusedControlRow == -1) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &resetBtnR);
                }
                SDL_SetRenderDrawColor(renderer, 255, 232, 232, 255);
                drawScaledDebugText(renderer, resetBtnR.x + 14.0f, resetBtnR.y + 8.0f, 1.0f, tr("Reset Defaults"));

                const float colW = (controlsRect.w - 44.0f) * 0.5f;
                for (std::size_t i = 0; i < core::GamepadMapping::kActionCount; ++i) {
                    const auto act = static_cast<core::GamepadAction>(i);
                    const int col = static_cast<int>(i / 6);
                    const int row = static_cast<int>(i % 6);
                    const float rx = controlsRect.x + 16.0f + static_cast<float>(col) * (colW + 12.0f);
                    const float ry = controlsRect.y + 114.0f + static_cast<float>(row) * 44.0f;
                    SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                    drawScaledDebugText(renderer, rx, ry + 12.0f, 1.0f, core::GamepadMapping::actionLabel(act));

                    const bool isListening = listeningAction.has_value() && *listeningAction == act;
                    const SDL_FRect bindBtnR{rx + colW - 110.0f, ry + 4.0f, 108.0f, 30.0f};
                    drawPanel(renderer, bindBtnR, isListening ? 110 : 34, isListening ? 88 : 48, isListening ? 30 : 74, 240);
                    if (isListening || (gamepadActive && focusedControlRow == static_cast<int>(i))) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &bindBtnR);
                    }
                    const std::string btnText = isListening
                        ? tr("Press btn...")
                        : core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(act), fam);
                    SDL_SetRenderDrawColor(renderer, isListening ? 255 : 235, isListening ? 235 : 244, isListening ? 140 : 255, 255);
                    drawScaledDebugText(renderer, bindBtnR.x + 10.0f, bindBtnR.y + 9.0f, 1.0f, btnText);
                }

                SDL_SetRenderDrawColor(renderer, 165, 185, 215, 255);
                drawScaledDebugText(
                    renderer,
                    controlsRect.x + 16.0f,
                    controlsRect.y + controlsRect.h - 24.0f,
                    1.0f,
                    listeningAction.has_value() ? tr("Press any controller button/trigger (Esc to cancel)") : tr("Click an action or press South to rebind")
                );
            }

            // Appearance Customizer Panel
            if (appearanceOpen && appearanceCatalog.has_value()) {
                drawWindowPanel(renderer, appRect, 248);
                drawModalHeader(renderer, appRect, tr("Appearance [G]"), appCloseRect);

                static const char* kAppLabels[8] = {N_("Skin"), N_("Hair"), N_("Hair Col"), N_("Shirt"), N_("Shirt Col"), N_("Pants"), N_("Pants Col"), N_("Eyes")};
                for (int row = 0; row < 8; ++row) {
                    const float ry = appRect.y + 46.0f + static_cast<float>(row) * 32.0f;
                    const bool appFoc = gamepadActive && (focusedAppearanceRow == row);
                    SDL_SetRenderDrawColor(renderer, appFoc ? 250 : 215, appFoc ? 215 : 228, appFoc ? 110 : 248, 255);
                    drawScaledDebugText(renderer, appRect.x + 16.0f, ry + 6.0f, 1.0f, tr(kAppLabels[row]));
                    drawPanel(renderer, SDL_FRect{appRect.x + 132.0f, ry, 28.0f, 24.0f}, appFoc ? 52 : 34, appFoc ? 68 : 48, appFoc ? 104 : 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, appRect.x + 142.0f, ry + 6.0f, 1.0f, "<");
                    drawPanel(renderer, SDL_FRect{appRect.x + 168.0f, ry, 28.0f, 24.0f}, appFoc ? 52 : 34, appFoc ? 68 : 48, appFoc ? 104 : 74, 235);
                    SDL_SetRenderDrawColor(renderer, 235, 244, 255, 255);
                    drawScaledDebugText(renderer, appRect.x + 178.0f, ry + 6.0f, 1.0f, ">");
                    if (appFoc) {
                        const SDL_FRect rowR{appRect.x + 12.0f, ry - 2.0f, 188.0f, 28.0f};
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &rowR);
                    }
                }
                if (previewTex) {
                    const float pw = static_cast<float>(game.sprites.cellWidth) * 2.0f;
                    const float ph = static_cast<float>(game.sprites.cellHeight) * 2.0f;
                    SDL_FRect dst{appRect.x + 250.0f, appRect.y + 82.0f, pw, ph};
                    SDL_RenderTexture(renderer, previewTex, nullptr, &dst);
                }
                const SDL_FRect randB{appRect.x + 16.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                const SDL_FRect saveB{appRect.x + appRect.w - 146.0f, appRect.y + appRect.h - 42.0f, 130.0f, 30.0f};
                drawPanel(renderer, randB, 45, 64, 96, 245);
                if (gamepadActive && focusedAppearanceRow == 8) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &randB);
                }
                SDL_SetRenderDrawColor(renderer, 230, 240, 255, 255);
                drawScaledDebugText(renderer, randB.x + 28.0f, randB.y + 9.0f, 1.0f, tr("Randomize"));
                drawPanel(renderer, saveB, 40, 108, 72, 245);
                if (gamepadActive && focusedAppearanceRow == 9) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &saveB);
                }
                SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
                drawScaledDebugText(renderer, saveB.x + 48.0f, saveB.y + 9.0f, 1.0f, tr("Done"));
            }

            // World Map Window
            if (worldMapOpen) {
                drawWindowPanel(renderer, wMapRect, 248);
                drawModalHeader(renderer, wMapRect, tr("World Map [M]"), wMapCloseRect);

                if (worldState.worldMapOverview.empty()) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, wMapRect.x + 16.0f, wMapRect.y + 48.0f, 1.0f, tr("No world map layout available."));
                } else {
                    int minX = worldState.worldMapOverview[0].gridX, maxX = minX;
                    int minY = worldState.worldMapOverview[0].gridY, maxY = minY;
                    for (const auto& oe : worldState.worldMapOverview) {
                        minX = std::min(minX, oe.gridX); maxX = std::max(maxX, oe.gridX);
                        minY = std::min(minY, oe.gridY); maxY = std::max(maxY, oe.gridY);
                    }
                    const int cols = std::max(1, maxX - minX + 1);
                    const int rows = std::max(1, maxY - minY + 1);
                    const float areaW = wMapRect.w - 32.0f;
                    const float areaH = wMapRect.h - 104.0f;
                    const float cellW = std::min(130.0f, areaW / static_cast<float>(cols));
                    const float cellH = std::min(68.0f, areaH / static_cast<float>(rows));
                    const float startX = wMapRect.x + 16.0f + (areaW - cellW * static_cast<float>(cols)) * 0.5f;
                    const float startY = wMapRect.y + 44.0f;

                    for (const auto& oe : worldState.worldMapOverview) {
                        const float cx = startX + static_cast<float>(oe.gridX - minX) * cellW + 3.0f;
                        const float cy = startY + static_cast<float>(oe.gridY - minY) * cellH + 3.0f;
                        const SDL_FRect cellR{cx, cy, cellW - 6.0f, cellH - 6.0f};
                        const bool isCur = (oe.mapId == worldState.activeMapId || oe.mapId == map.id);
                        const bool isExp = isCur || worldState.exploredMapIds.contains(oe.mapId);
                        drawPanel(renderer, cellR, isCur ? 38 : (isExp ? 28 : 18), isCur ? 96 : (isExp ? 62 : 22), isCur ? 132 : (isExp ? 86 : 32), 240);
                        SDL_SetRenderDrawColor(renderer, isCur ? 255 : (isExp ? 220 : 120), isCur ? 245 : (isExp ? 235 : 135), isCur ? 150 : 245, 255);
                        drawScaledDebugText(renderer, cx + 6.0f, cy + 6.0f, 1.0f, clipChars(oe.name, 14));
                        if (oe.minLevel > 0 || oe.maxLevel > 0) {
                            SDL_SetRenderDrawColor(renderer, 175, 200, 230, 255);
                            drawScaledDebugText(renderer, cx + 6.0f, cy + 24.0f, 1.0f, trf("Lv.{minLevel}-{maxLevel}", {{"minLevel", std::to_string(oe.minLevel)}, {"maxLevel", std::to_string(oe.maxLevel)}}));
                        }
                    }
                }
                if (!worldState.questGuides.empty()) {
                    const auto& qg = worldState.questGuides.front();
                    SDL_SetRenderDrawColor(renderer, 250, 220, 110, 255);
                    drawScaledDebugText(renderer, wMapRect.x + 16.0f, wMapRect.y + wMapRect.h - 32.0f, 1.0f,
                                        trf("Quest Guide: {targetMapName}{qg}", {{"targetMapName", qg.targetMapName}, {"qg", (qg.viaMapName.empty() ? "" : (tr(" (via ") + qg.viaMapName + ")"))}}));
                }
            }

            // Party frames (left, under the status frame): the other members, then the companions and pets with you.

}
