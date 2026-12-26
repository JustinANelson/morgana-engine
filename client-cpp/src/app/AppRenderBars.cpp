#include "app/TickFrame.hpp"

void AppContext::tickRenderBars(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& dockW = tf.dockW; (void)dockW;
    auto& dockH = tf.dockH; (void)dockH;
    auto& dockX = tf.dockX; (void)dockX;
    auto& dockY = tf.dockY; (void)dockY;
    auto& hotbarFirst = tf.hotbarFirst; (void)hotbarFirst;
    auto& hotbarSlotSize = tf.hotbarSlotSize; (void)hotbarSlotSize;
    auto& hotbarW = tf.hotbarW; (void)hotbarW;
    auto& hotbarX = tf.hotbarX; (void)hotbarX;
    auto& hotbarY = tf.hotbarY; (void)hotbarY;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& showHotbar = tf.showHotbar; (void)showHotbar;
    auto& showActionBar = tf.showActionBar; (void)showActionBar;
    auto& textInRect = tf.textInRect; (void)textInRect;
    auto& hasUltimates = tf.hasUltimates; (void)hasUltimates;
    auto& hasPassives = tf.hasPassives; (void)hasPassives;
    auto& skillsRect = tf.skillsRect; (void)skillsRect;
    auto& skillsCloseRect = tf.skillsCloseRect; (void)skillsCloseRect;
    auto& xp = tf.xp; (void)xp;
    auto& hoverTip = tf.hoverTip; (void)hoverTip;
    auto dockSlotRect = [&](int i) -> SDL_FRect { return tf_dockSlotRect(tf, i); };
    auto hotbarSlotRect = [&](int idx) -> SDL_FRect { return tf_hotbarSlotRect(tf, idx); };
    auto dockSkill = [&](int i) -> std::pair<std::string, int> { return tf_dockSkill(tf, i); };
            if (skillsOpen) {
                drawWindowPanel(renderer, skillsRect, 248);
                std::string skTitle = (hasUltimates || hasPassives) ? tr("Skills, Ultimates & Passives") : tr("Skills");
                if (!touchControlsVisible) skTitle += " [U]";
                drawModalHeader(renderer, skillsRect, skTitle, skillsCloseRect);

                const auto* wset = activeWeaponSet();
                const std::string eqWt = equippedWeaponType();
                const int eqProfLv = weaponProficiencyLevel(eqWt);
                std::string kitTitle = wset ? (trf("Weapon Kit: {wset}", {{"wset", wset->name}})) : tr("Weapon Kit: Unarmed");
                if (!eqWt.empty()) kitTitle += trf(" (Prof Lv {eqProfLv})", {{"eqProfLv", std::to_string(eqProfLv)}});
                SDL_SetRenderDrawColor(renderer, 185, 215, 255, 255);
                drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 42.0f, 1.0f, kitTitle);

                if (!wset || wset->entries.empty()) {
                    SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                    drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 66.0f, 1.0f, tr("No weapon skills available."));
                } else {
                    const int nEntries = std::min(6, static_cast<int>(wset->entries.size()));
                    const float bw = (skillsRect.w - 40.0f) * 0.5f;
                    for (int i = 0; i < nEntries; ++i) {
                        const int col = i % 2;
                        const int row = i / 2;
                        const SDL_FRect eR{skillsRect.x + 16.0f + static_cast<float>(col) * (bw + 8.0f), skillsRect.y + 60.0f + static_cast<float>(row) * 44.0f, bw, 38.0f};
                        const auto& entry = wset->entries[static_cast<std::size_t>(i)];
                        const bool unlocked = isActionSkillUnlocked(entry.skillId);
                        drawPanel(renderer, eR, unlocked ? 26 : 18, unlocked ? 36 : 22, unlocked ? 56 : 32, 238);
                        int reqLv = 1;
                        int reqProf = 0;
                        std::string sName = trf("Skill #{skillId}", {{"skillId", std::to_string(entry.skillId)}});
                        if (auto sit = actionSkillCatalog.find(entry.skillId); sit != actionSkillCatalog.end()) {
                            reqLv = sit->second.levelReq;
                            reqProf = sit->second.weaponProficiencyLevelReq;
                            if (!sit->second.name.empty()) sName = sit->second.name;
                            if (SDL_Texture* iconTex = assets->getIcon(sit->second.iconId)) {
                                if (!unlocked) SDL_SetTextureAlphaMod(iconTex, 100);
                                SDL_FRect dst{eR.x + 5.0f, eR.y + 5.0f, 28.0f, 28.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                if (!unlocked) SDL_SetTextureAlphaMod(iconTex, 255);
                            }
                        }
                        SDL_SetRenderDrawColor(renderer, unlocked ? 236 : 145, unlocked ? 244 : 155, unlocked ? 255 : 175, 255);
                        drawScaledDebugText(renderer, eR.x + 38.0f, eR.y + 6.0f, 1.0f, clipChars(sName, 18));
                        if (unlocked) {
                            SDL_SetRenderDrawColor(renderer, 165, 190, 225, 255);
                            const std::string bindTxt = touchControlsVisible
                                ? (trf("Touch: {input}", {{"input", displayTouchActionLabel(entry.input)}}))
                                : (trf("Key: {input}", {{"input", displayActionKey(entry.input, false)}}));
                            drawScaledDebugText(renderer, eR.x + 38.0f, eR.y + 21.0f, 1.0f, bindTxt);
                        } else {
                            SDL_SetRenderDrawColor(renderer, 245, 190, 95, 255);
                            const std::string lockMsg = reqProf > 0
                                ? (trf("Locked (Prof Lv {reqProf})", {{"reqProf", std::to_string(reqProf)}}))
                                : (trf("Locked (Lv {reqLv})", {{"reqLv", std::to_string(reqLv)}}));
                            drawScaledDebugText(renderer, eR.x + 38.0f, eR.y + 21.0f, 1.0f, lockMsg);
                        }
                    }
                }

                // Learned Ultimates (Slot F)
                if (hasUltimates) {
                    SDL_SetRenderDrawColor(renderer, 250, 215, 120, 255);
                    drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 198.0f, 1.0f, touchControlsVisible ? tr("Ultimates (tap to equip 1):") : tr("Ultimates [4] (click to equip 1):"));
                    if (worldState.learnedUltimateSkillIds.empty()) {
                        SDL_SetRenderDrawColor(renderer, 165, 182, 210, 255);
                        drawScaledDebugText(renderer, skillsRect.x + 16.0f, skillsRect.y + 218.0f, 1.0f, tr("None learned yet."));
                    } else {
                        const int nUlts = std::min(6, static_cast<int>(worldState.learnedUltimateSkillIds.size()));
                        const float uw = (skillsRect.w - 40.0f) * 0.5f;
                        for (int i = 0; i < nUlts; ++i) {
                            const int col = i % 2;
                            const int row = i / 2;
                            const SDL_FRect uR{skillsRect.x + 16.0f + static_cast<float>(col) * (uw + 8.0f), skillsRect.y + 216.0f + static_cast<float>(row) * 44.0f, uw, 38.0f};
                            const int sid = worldState.learnedUltimateSkillIds[static_cast<std::size_t>(i)];
                            const bool eq = (worldState.equippedUltimateSkillId == sid);
                            drawPanel(renderer, uR, eq ? 46 : 24, eq ? 76 : 34, eq ? 118 : 52, 242);
                            if (gamepadActive && i == std::clamp(focusedSkillIdx, 0, nUlts - 1)) {
                                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                                SDL_RenderRect(renderer, &uR);
                            }
                            std::string uName = trf("Ultimate #{sid}", {{"sid", std::to_string(sid)}});
                            std::string uStyle;
                            if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                                if (!sit->second.name.empty()) uName = sit->second.name;
                                uStyle = sit->second.ultimateStyle;
                                if (SDL_Texture* iconTex = assets->getIcon(sit->second.iconId)) {
                                    SDL_FRect dst{uR.x + 5.0f, uR.y + 5.0f, 28.0f, 28.0f};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            SDL_SetRenderDrawColor(renderer, eq ? 255 : 230, eq ? 245 : 240, eq ? 170 : 252, 255);
                            drawScaledDebugText(renderer, uR.x + 38.0f, uR.y + 6.0f, 1.0f, clipChars(uName, 18));
                            SDL_SetRenderDrawColor(renderer, eq ? 150 : 165, eq ? 245 : 190, eq ? 175 : 225, 255);
                            std::string sub = eq ? "EQUIPPED" : (uStyle.empty() ? tr("Click to equip") : (trf("{uStyle} - Click to equip", {{"uStyle", uStyle}})));
                            drawScaledDebugText(renderer, uR.x + 38.0f, uR.y + 21.0f, 1.0f, sub);
                        }
                    }
                }

                // Equipment Passives (Helm, Armor, Boots)
                if (hasPassives) {
                    const float passStartY = skillsRect.y + (hasUltimates ? 312.0f : 198.0f);
                    SDL_SetRenderDrawColor(renderer, 160, 235, 200, 255);
                    drawScaledDebugText(renderer, skillsRect.x + 16.0f, passStartY, 1.0f, tr("Equipment Passives (Helm / Armor / Boots):"));
                    const int nPass = std::min(3, static_cast<int>(game.equipmentPassives.size()));
                    for (int i = 0; i < nPass; ++i) {
                        const auto& cat = game.equipmentPassives[static_cast<std::size_t>(i)];
                        const int pLv = equipmentProficiencyLevel(cat.id);
                        const bool unlocked = (pLv >= cat.unlockProficiencyLevel);
                        const float py = passStartY + 20.0f + static_cast<float>(i) * 34.0f;
                        const SDL_FRect pR{skillsRect.x + 16.0f, py, skillsRect.w - 32.0f, 30.0f};
                        drawPanel(renderer, pR, unlocked ? 22 : 18, unlocked ? 44 : 22, unlocked ? 36 : 32, 235);
                        SDL_SetRenderDrawColor(renderer, unlocked ? 175 : 160, unlocked ? 250 : 170, unlocked ? 195 : 185, 255);
                        std::string line = trf("{cat} (Lv {pLv}): {passiveName}", {{"cat", cat.name}, {"pLv", std::to_string(pLv)}, {"passiveName", cat.passiveName}});
                        if (!unlocked) {
                            line += trf(" [Unlocks Lv {unlockProficiencyLevel}]", {{"unlockProficiencyLevel", std::to_string(cat.unlockProficiencyLevel)}});
                        } else if (!cat.passiveDescription.empty()) {
                            line += " - " + cat.passiveDescription;
                        }
                        drawScaledDebugText(renderer, pR.x + 8.0f, pR.y + 9.0f, 1.0f, clipChars(line, 56));
                    }
                }
            }

            if (skillsOpen) tickRenderAbilities(tf);

            // Text Input Prompt Modal (s_text_input)
            if (worldState.activeTextInput.has_value()) {
                const auto& ti = *worldState.activeTextInput;
                drawPanel(renderer, textInRect, 14, 18, 30, 248);
                SDL_SetRenderDrawColor(renderer, 250, 225, 130, 255);
                drawScaledDebugText(renderer, textInRect.x + 16.0f, textInRect.y + 16.0f, 1.0f, clipChars(ti.prompt, 48));
                const SDL_FRect boxR{textInRect.x + 16.0f, textInRect.y + 54.0f, textInRect.w - 32.0f, 34.0f};
                drawPanel(renderer, boxR, 22, 30, 48, 245);
                SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                drawScaledDebugText(renderer, boxR.x + 10.0f, boxR.y + 10.0f, 1.0f, worldState.textInputDraft + "_");
                const SDL_FRect okBtn{textInRect.x + 16.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                const SDL_FRect cancelBtn{textInRect.x + textInRect.w - 136.0f, textInRect.y + textInRect.h - 42.0f, 120.0f, 28.0f};
                drawPanel(renderer, okBtn, 40, 108, 72, 245);
                drawPanel(renderer, cancelBtn, 118, 46, 52, 245);
                SDL_SetRenderDrawColor(renderer, 245, 255, 245, 255);
                drawScaledDebugText(renderer, okBtn.x + 34.0f, okBtn.y + 8.0f, 1.0f, tr("Submit"));
                drawScaledDebugText(renderer, cancelBtn.x + 34.0f, cancelBtn.y + 8.0f, 1.0f, tr("Cancel"));
            }

            // Desktop combat dock: mirrors the touch cluster (see dockSlotRect)
            if (showActionBar) {
                drawPanel(renderer, SDL_FRect{dockX, dockY, dockW, dockH}, 12, 16, 26, 215);
                struct DockStyle { Uint8 r, g, b; const char* name; const char* key; };
                static const DockStyle kDockStyles[9] = {
                    {212, 72, 76, "ATK", "LMB"}, {150, 104, 220, "S1", "1"}, {150, 104, 220, "S2", "2"}, {150, 104, 220, "S3", "3"},
                    {236, 186, 70, "ULT", "4"}, {88, 200, 222, N_("Dash"), "SPC"}, {226, 120, 120, N_("Pot"), "R"},
                    {110, 214, 150, N_("Use"), "E"}, {240, 182, 82, N_("Target"), "Tab"},
                };
                for (int i = 0; i < 9; ++i) {
                    const SDL_FRect sr = dockSlotRect(i);
                    const auto& st = kDockStyles[i];
                    drawPanel(renderer, sr, static_cast<Uint8>(st.r / 7), static_cast<Uint8>(st.g / 7), static_cast<Uint8>(st.b / 7), 245);
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    bool active = false;
                    if (i == 8) active = !selectedTargetId.empty();
                    SDL_SetRenderDrawColor(renderer, st.r, st.g, st.b, active ? 255 : 170);
                    SDL_RenderRect(renderer, &sr);
                    const SDL_FRect inner{sr.x + 1.0f, sr.y + 1.0f, sr.w - 2.0f, sr.h - 2.0f};
                    if (active) SDL_RenderRect(renderer, &inner);

                    int iconId = 0;
                    int skillId = 0;
                    bool locked = false;
                    bool lowCost = false;
                    int reqLv = 0;
                    std::uint64_t cdUntil = 0;
                    std::string cdKey;
                    int count = -1;
                    if (i <= 5) {
                        skillId = dockSkill(i).second;
                        if (auto sit = actionSkillCatalog.find(skillId); skillId > 0 && sit != actionSkillCatalog.end()) {
                            iconId = sit->second.iconId;
                            if (!isActionSkillUnlocked(skillId)) {
                                locked = true;
                                reqLv = sit->second.weaponProficiencyLevelReq > 0 ? sit->second.weaponProficiencyLevelReq : sit->second.levelReq;
                            } else {
                                for (const auto& [vital, amount] : sit->second.costs) {
                                    if (localVitalCur(vital) < amount) lowCost = true;
                                }
                            }
                        }
                        if (auto cdIt = worldState.skillCooldownUntilMs.find(skillId); skillId > 0 && cdIt != worldState.skillCooldownUntilMs.end()) {
                            cdUntil = cdIt->second;
                        }
                    } else if (i == 6 && !worldState.hotbar.empty()) {
                        const auto& hs = worldState.hotbar[0];
                        if (hs.type == "ITEM" && hs.targetId > 0) {
                            if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) iconId = iit->second.iconId;
                            count = worldState.countItem(hs.targetId);
                        } else if (hs.type == "SPELL" && hs.targetId > 0) {
                            if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) iconId = sit->second.iconId;
                            if (auto cdIt = worldState.spellCooldownUntilMs.find(hs.targetId); cdIt != worldState.spellCooldownUntilMs.end()) cdUntil = cdIt->second;
                        }
                    }
                    const float pad = (i == 0) ? 8.0f : 6.0f;
                    if (SDL_Texture* iconTex = iconId > 0 ? assets->getIcon(iconId) : nullptr) {
                        if (locked || lowCost) SDL_SetTextureAlphaMod(iconTex, 110);
                        SDL_FRect dst{sr.x + pad, sr.y + pad, sr.w - 2.0f * pad, sr.h - 2.0f * pad};
                        SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                        if (locked || lowCost) SDL_SetTextureAlphaMod(iconTex, 255);
                    } else if (i >= 7) {
                        // Use / Target: drawn glyphs, as on the touch buttons
                        const float cx = sr.x + sr.w * 0.5f, cy = sr.y + sr.h * 0.5f - 2.0f;
                        SDL_SetRenderDrawColor(renderer, 255, 236, 190, 235);
                        if (i == 8) {
                            const SDL_FRect ring{cx - 7.0f, cy - 7.0f, 14.0f, 14.0f};
                            SDL_RenderRect(renderer, &ring);
                            SDL_RenderLine(renderer, cx - 11.0f, cy, cx + 11.0f, cy);
                            SDL_RenderLine(renderer, cx, cy - 11.0f, cx, cy + 11.0f);
                        } else {
                            const SDL_FRect hand{cx - 6.0f, cy - 6.0f, 12.0f, 12.0f};
                            SDL_RenderFillRect(renderer, &hand);
                            SDL_SetRenderDrawColor(renderer, 20, 40, 28, 255);
                            drawScaledDebugText(renderer, cx - 3.0f, cy - 3.0f, 1.0f, "!");
                        }
                    }
                    if (locked) {
                        SDL_SetRenderDrawColor(renderer, 8, 12, 20, 150);
                        SDL_RenderFillRect(renderer, &inner);
                        SDL_SetRenderDrawColor(renderer, 245, 190, 95, 255);
                        const std::string lv = trf("Lv{reqLv}", {{"reqLv", std::to_string(reqLv)}});
                        drawScaledDebugText(renderer, sr.x + (sr.w - measureUiText(lv)) * 0.5f, sr.y + sr.h * 0.5f - 4.0f, 1.0f, lv);
                    } else if (cdUntil > nowMs) {
                        const std::uint64_t remMs = cdUntil - nowMs;
                        const int cdTrack = (i == 6) ? -1 - worldState.hotbar[0].targetId : skillId;
                        std::uint64_t& totMs = skillCooldownTotalMs[cdTrack];
                        if (remMs > totMs) totMs = remMs;
                        const float frac = (totMs > 0) ? std::clamp(static_cast<float>(remMs) / static_cast<float>(totMs), 0.0f, 1.0f) : 1.0f;
                        const float fillH = inner.h * frac;
                        SDL_SetRenderDrawColor(renderer, 8, 12, 20, 190);
                        SDL_FRect sweepR{inner.x, inner.y + inner.h - fillH, inner.w, fillH};
                        SDL_RenderFillRect(renderer, &sweepR);
                        const std::string sec = std::to_string(static_cast<int>((remMs + 999) / 1000)) + "s";
                        SDL_SetRenderDrawColor(renderer, 255, 215, 130, 255);
                        drawScaledDebugText(renderer, sr.x + (sr.w - measureUiText(sec)) * 0.5f, sr.y + sr.h * 0.5f - 4.0f, 1.0f, sec);
                    } else if (i <= 5 && skillId > 0) {
                        skillCooldownTotalMs.erase(skillId);
                    }
                    // key (top-left) and name (bottom, only without an icon so the art stays clear)
                    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 170);
                    const SDL_FRect keyBg{sr.x + 1.0f, sr.y + 1.0f, static_cast<float>(std::strlen(st.key)) * 8.0f + 4.0f, 10.0f};
                    SDL_RenderFillRect(renderer, &keyBg);
                    SDL_SetRenderDrawColor(renderer, 255, 236, 190, 255);
                    drawScaledDebugText(renderer, sr.x + 3.0f, sr.y + 2.0f, 1.0f, st.key);
                    if (count >= 0) {
                        const std::string c = "x" + std::to_string(count);
                        SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                        drawScaledDebugText(renderer, sr.x + sr.w - measureUiText(c) - 3.0f, sr.y + sr.h - 10.0f, 1.0f, c);
                    } else if (iconId == 0 && !locked) {
                        const std::string nm = (i >= 1 && i <= 5 && skillId == 0) ? std::string("-") : tr(st.name);
                        SDL_SetRenderDrawColor(renderer, st.r, st.g, st.b, 255);
                        drawScaledDebugText(renderer, sr.x + (sr.w - measureUiText(nm)) * 0.5f, sr.y + sr.h - 11.0f, 1.0f, nm);
                    }
                    if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, sr)) {
                        if (i <= 5 && skillId > 0) {
                            if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
                                hoverTip.active = true;
                                hoverTip.title = sit->second.name + " [" + st.key + "]";
                                std::string sub;
                                for (const auto& [vId, amt] : sit->second.costs) {
                                    if (amt > 0) {
                                        if (!sub.empty()) sub += " | ";
                                        sub += std::to_string(amt) + " " + vId;
                                    }
                                }
                                if (locked) sub = trf("Locked (Lv {reqLv})", {{"reqLv", std::to_string(reqLv)}});
                                else if (cdUntil > nowMs) sub = trf("Cooldown {nowMs}s", {{"nowMs", std::to_string((cdUntil - nowMs + 999) / 1000)}});
                                else if (sub.empty()) sub = tr("Ready");
                                hoverTip.subtitle = sub;
                                hoverTip.lines.clear();
                                if (i == 0) hoverTip.lines.push_back({tr("Primary attack chain."), 210, 224, 245});
                                else if (i == 5) hoverTip.lines.push_back({tr("Evade dash with invulnerability frames."), 210, 224, 245});
                                else if (sit->second.groundTarget) hoverTip.lines.push_back({trf("Ground-targeted skill (radius {radiusPixels}px).", {{"radiusPixels", std::to_string(static_cast<int>(sit->second.radiusPixels))}}), 210, 224, 245});
                                else hoverTip.lines.push_back({trf("Action Skill ({st}).", {{"st", tr(st.name)}}), 210, 224, 245});
                            }
                        } else if (i == 6) {
                            if (!worldState.hotbar.empty() && worldState.hotbar[0].type == "ITEM" && worldState.hotbar[0].targetId > 0) {
                                if (auto iit = itemCatalog.find(worldState.hotbar[0].targetId); iit != itemCatalog.end()) {
                                    tf_populateItemTip(tf, iit->second, nullptr);
                                }
                            } else {
                                hoverTip.active = true;
                                hoverTip.title = tr("Quick Consumable [R]");
                                hoverTip.subtitle = tr("Empty");
                                hoverTip.lines.clear();
                                tf_wrapTipLines(tf, tr("Bind a consumable to Hotbar 1 from your Bag [I]."), hoverTip.lines, 200, 215, 238);
                            }
                        } else if (i == 7) {
                            hoverTip.active = true;
                            hoverTip.title = tr("Interact [E]");
                            hoverTip.subtitle = tr("Action");
                            hoverTip.lines.clear();
                            tf_wrapTipLines(tf, tr("Talk to NPCs or activate Data Altars, Portals, and Caches."), hoverTip.lines, 210, 224, 245);
                        } else if (i == 8) {
                            hoverTip.active = true;
                            hoverTip.title = tr("Target Lock [Tab]");
                            hoverTip.subtitle = selectedTargetId.empty() ? tr("No Target") : tr("Locked");
                            hoverTip.lines.clear();
                            tf_wrapTipLines(tf, tr("Cycle target lock onto nearby monsters."), hoverTip.lines, 210, 224, 245);
                        }
                    }
                }
            }

            // Bottom-Center 10-slot Hotbar
            if (showHotbar) {
                drawPanel(renderer, SDL_FRect{hotbarX, hotbarY, hotbarW, hotbarSlotSize + 12.0f}, 12, 16, 26, 210);
                const float hbIcon = hotbarSlotSize - 10.0f;
                for (int i = hotbarFirst; i < 10; ++i) {
                    const SDL_FRect sr = hotbarSlotRect(i);
                    drawPanel(renderer, sr, 22, 28, 44, 240);
                    if (i < static_cast<int>(worldState.hotbar.size())) {
                        const auto& hs = worldState.hotbar[static_cast<std::size_t>(i)];
                        if (hs.type == "ITEM" && hs.targetId > 0) {
                            if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) {
                                if (SDL_Texture* iconTex = assets->getIcon(iit->second.iconId)) {
                                    SDL_FRect dst{sr.x + 5.0f, sr.y + 5.0f, hbIcon, hbIcon};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            const int count = worldState.countItem(hs.targetId);
                            if (count > 0) {
                                SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                                drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + sr.h - 11.0f, 1.0f, "x" + std::to_string(count));
                            }
                        } else if (hs.type == "SPELL" && hs.targetId > 0) {
                            if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) {
                                if (SDL_Texture* iconTex = assets->getIcon(sit->second.iconId)) {
                                    SDL_FRect dst{sr.x + 5.0f, sr.y + 5.0f, hbIcon, hbIcon};
                                    SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                }
                            }
                            if (auto cdIt = worldState.spellCooldownUntilMs.find(hs.targetId);
                                cdIt != worldState.spellCooldownUntilMs.end() && cdIt->second > nowMs) {
                                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                                SDL_SetRenderDrawColor(renderer, 8, 12, 20, 185);
                                SDL_RenderFillRect(renderer, &sr);
                                const int remSec = static_cast<int>((cdIt->second - nowMs + 999) / 1000);
                                SDL_SetRenderDrawColor(renderer, 255, 215, 130, 255);
                                drawScaledDebugText(renderer, sr.x + sr.w * 0.5f - 8.0f, sr.y + sr.h * 0.5f - 4.0f, 1.0f, std::to_string(remSec) + "s");
                            }
                        }
                    }
                    // In action combat keys 1-4 fire skills, so slots 2-4 are click-only.
                    const std::string keyLbl = (showActionBar && i < 4) ? "" : (i == 9) ? "0" : std::to_string(i + 1);
                    SDL_SetRenderDrawColor(renderer, 165, 185, 215, 255);
                    drawScaledDebugText(renderer, sr.x + 4.0f, sr.y + 3.0f, 1.0f, keyLbl);
                    if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, sr) && i < static_cast<int>(worldState.hotbar.size())) {
                        const auto& hs = worldState.hotbar[static_cast<std::size_t>(i)];
                        if (hs.type == "ITEM" && hs.targetId > 0) {
                            if (auto iit = itemCatalog.find(hs.targetId); iit != itemCatalog.end()) {
                                tf_populateItemTip(tf, iit->second, nullptr);
                            }
                        } else if (hs.type == "SPELL" && hs.targetId > 0) {
                            if (auto sit = spellCatalog.find(hs.targetId); sit != spellCatalog.end()) {
                                hoverTip.active = true;
                                hoverTip.title = sit->second.name + (keyLbl.empty() ? "" : (" [" + keyLbl + "]"));
                                hoverTip.subtitle = sit->second.mpCost > 0 ? (trf("{mpCost} MP", {{"mpCost", std::to_string(sit->second.mpCost)}})) : tr("Spell");
                                hoverTip.lines.clear();
                                hoverTip.lines.push_back({tr("Hotbar spell."), 210, 224, 245});
                            }
                        }
                    }
                }
            }

            // Sleek Bottom XP Progress Strip (touch only; desktop shows EXP in the unit frame)
            if (online && !modalOpen && touchControlsVisible) {
                const long long xpNeeded = worldState.localXpToNext;
                const float xpRatio = xpNeeded > 0 ? std::clamp(static_cast<float>(static_cast<double>(xp) / static_cast<double>(xpNeeded)), 0.0f, 1.0f) : 1.0f;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                const float xpW = std::max(20.0f, static_cast<float>(sw) - 16.0f);
                const float xpY = static_cast<float>(sh) - 1.5f;
                SDL_SetRenderDrawColor(renderer, 10, 14, 24, 100);
                SDL_FRect xpBg{8.0f, xpY, xpW, 1.5f};
                SDL_RenderFillRect(renderer, &xpBg);
                // The EXP bar's violet (as in the desktop unit frame), so it is not taken for the stamina bar's yellow.
                SDL_SetRenderDrawColor(renderer, 142, 92, 224, 135);
                SDL_FRect xpFg{8.0f, xpY, xpW * xpRatio, 1.5f};
                SDL_RenderFillRect(renderer, &xpFg);
            }

}
