#include "app/TickFrame.hpp"

void AppContext::tickRenderTouchUi(TickFrame& tf) {
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& pw = tf.pw; (void)pw;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& panelW = tf.panelW; (void)panelW;
    auto& panelH = tf.panelH; (void)panelH;
    auto& panelX = tf.panelX; (void)panelX;
    auto& panelY = tf.panelY; (void)panelY;
    auto& dlgChoiceCount = tf.dlgChoiceCount; (void)dlgChoiceCount;
    auto& dlgRect = tf.dlgRect; (void)dlgRect;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto dlgChoiceRect = [&](int i) -> SDL_FRect { return tf_dlgChoiceRect(tf, i); };

            // Bottom-center NPC Dialogue Window
            if (worldState.activeDialogue.has_value()) {
                const auto& dlg = *worldState.activeDialogue;
                drawPanel(renderer, dlgRect, 14, 18, 30, 242);
                SDL_SetRenderDrawColor(renderer, 250, 210, 105, 255);
                drawScaledDebugText(renderer, dlgRect.x + 16.0f, dlgRect.y + 14.0f, 1.0f, dlg.speakerName.empty() ? "NPC" : dlg.speakerName);

                // Simple word-wrap up to 3 lines
                const int maxChars = std::max(28, static_cast<int>((dlgRect.w - 32.0f) / 8.0f));
                std::size_t pos = 0;
                for (int lineIdx = 0; lineIdx < 3 && pos < dlg.dialogueText.size(); ++lineIdx) {
                    std::size_t end = std::min(dlg.dialogueText.size(), pos + static_cast<std::size_t>(maxChars));
                    if (end < dlg.dialogueText.size()) {
                        const std::size_t sp = dlg.dialogueText.rfind(' ', end);
                        if (sp != std::string::npos && sp > pos) end = sp;
                    }
                    SDL_SetRenderDrawColor(renderer, 236, 242, 255, 255);
                    drawScaledDebugText(
                        renderer,
                        dlgRect.x + 16.0f,
                        dlgRect.y + 36.0f + static_cast<float>(lineIdx) * 16.0f,
                        1.0f,
                        dlg.dialogueText.substr(pos, end - pos)
                    );
                    pos = (end < dlg.dialogueText.size() && dlg.dialogueText[end] == ' ') ? (end + 1) : end;
                }

                if (dlg.choiceLabels.empty()) {
                    const SDL_FRect contRect{dlgRect.x + dlgRect.w - 172.0f, dlgRect.y + dlgRect.h - 50.0f, 156.0f, 42.0f};
                    drawPanel(renderer, contRect, 42, 82, 138, 245);
                    SDL_SetRenderDrawColor(renderer, 245, 250, 255, 255);
                    drawScaledDebugText(renderer, contRect.x + 14.0f, contRect.y + 17.0f, 1.0f, tr("Continue (Enter)"));
                } else {
                    for (int i = 0; i < dlgChoiceCount; ++i) {
                        const SDL_FRect chRect = dlgChoiceRect(i);
                        const bool focused = (gamepadActive && focusedDialogueChoice == i);
                        drawPanel(renderer, chRect, focused ? 48 : 26, focused ? 66 : 36, focused ? 102 : 56, 235);
                        if (focused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &chRect);
                        }
                        SDL_SetRenderDrawColor(renderer, 220, 238, 255, 255);
                        std::string chLabel = std::to_string(i + 1) + ". " + dlg.choiceLabels[static_cast<std::size_t>(i)];
                        const std::size_t chMax = static_cast<std::size_t>(std::max(8.0f, (chRect.w - 20.0f) / 8.0f));
                        if (chLabel.size() > chMax) chLabel = chLabel.substr(0, chMax - 2) + "..";
                        drawScaledDebugText(renderer, chRect.x + 10.0f, chRect.y + (chRect.h - 10.0f) * 0.5f, 1.0f, chLabel);
                    }
                }
            }

            // Console Action Prompt strip when gamepad is active (Standard Action RPG layout)
            // Hidden by default to keep the HUD clean; appears while holding the skill modifier trigger
            // or when the player toggles Control Hints on (Back/View or Start -> Control Hints).
            if (gamepadActive && !modalOpen && !controllerMenuOpen) {
                const bool rtHeld = isCoreButtonHeld(gamepad, gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), gamepadMapping.triggerThreshold);
                if (rtHeld || gamepadCheatSheetOpen) {
                    const auto fam = effectiveGlyphFamily();
                    const auto gl = core::glyphLabelsFor(fam);
                    const char* atkLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::ATTACK), fam);
                    const char* useLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::INTERACT), fam);
                    const char* dgLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::DODGE_OR_SKILL5), fam);
                    const char* potLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::HOTBAR_1), fam);
                    const char* tgtLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::CYCLE_TARGET), fam);
                    const char* bagLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::INVENTORY), fam);
                    const char* skModLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::SKILL_MOD), fam);
                    const char* startLbl = core::GamepadMapping::buttonLabel(core::GamepadButton::START, fam);
                    const char* backLbl = core::GamepadMapping::buttonLabel(core::GamepadButton::BACK, fam);
                    const char* zmLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::ZOOM), fam);
                    std::string promptStr;
                    bool hasReadyDpadAction = false;
                    if (rtHeld) {
                        const auto* wset = activeWeaponSet();
                        auto skName = [&](int slotIdx) -> std::string {
                            if (wset && slotIdx >= 0 && slotIdx < 5) {
                                const int entryIdx = assignedSkillSlots[static_cast<std::size_t>(slotIdx)];
                                if (entryIdx >= 0 && entryIdx < static_cast<int>(wset->entries.size())) {
                                    const int sid = wset->entries[static_cast<std::size_t>(entryIdx)].skillId;
                                    if (auto sit = actionSkillCatalog.find(sid); sit != actionSkillCatalog.end()) {
                                        return sit->second.name;
                                    }
                                }
                            }
                            return trf("Skill {slotIdx}", {{"slotIdx", std::to_string(slotIdx + 1)}});
                        };
                        promptStr = std::string("[") + skModLbl + "]  " +
                            gl.west + ": " + skName(0) + "   " +
                            gl.north + ": " + skName(1) + "   " +
                            gl.east + ": " + skName(2) + "   " +
                            gl.south + ": " + skName(3);
                    } else {
                        const auto hudBtns = visibleKeyboundHudButtons();
                        if (!hudBtns.empty()) {
                            const auto stNow = customHudState();
                            static constexpr const char* kDpadNames[4] = {"D-Up", "D-Rt", "D-Dn", "D-Lt"};
                            std::string readyPrefix;
                            for (std::size_t hi = 0; hi < hudBtns.size() && hi < 4; ++hi) {
                                const auto& hb = game.hud.buttons[static_cast<std::size_t>(hudBtns[hi])];
                                if (!hb.enableWhen.empty() && ui::conditionHolds(hb.enableWhen, stNow)) {
                                    readyPrefix += std::string("[") + kDpadNames[hi] + ": " + hb.label + "!]  ";
                                    hasReadyDpadAction = true;
                                }
                            }
                            if (hasReadyDpadAction) {
                                promptStr = readyPrefix;
                            }
                        }
                        promptStr += trf("{atkLbl}: Atk   {useLbl}: Use   {dgLbl}: Dodge   {potLbl}: Pot   {skModLbl}: Skills   {tgtLbl}: Target   {startLbl}: Menu   {backLbl}: Hide", {{"atkLbl", std::string(atkLbl)}, {"useLbl", useLbl}, {"dgLbl", dgLbl}, {"potLbl", potLbl}, {"skModLbl", skModLbl}, {"tgtLbl", tgtLbl}, {"startLbl", startLbl}, {"backLbl", backLbl}});
                    }
                    const float pw = std::min(static_cast<float>(sw) - 32.0f,
                        (gUiFont && gUiFont->isLoaded() ? gUiFont->measureWidth(promptStr, 1.0f) : measureUiText(promptStr)) + 28.0f);
                    const float px = (static_cast<float>(sw) - pw) * 0.5f;
                    const float py = static_cast<float>(sh) - (tvSafeArea ? 56.0f : 38.0f);
                    render::ui::drawFantasyPanel(renderer, SDL_FRect{px, py, pw, 24.0f}, hasReadyDpadAction ? 42 : 12, hasReadyDpadAction ? 34 : 16, hasReadyDpadAction ? 14 : 26, 228, false);
                    SDL_SetRenderDrawColor(renderer, (rtHeld || hasReadyDpadAction) ? 255 : 220, (rtHeld || hasReadyDpadAction) ? 225 : 235, (rtHeld || hasReadyDpadAction) ? 135 : 250, 255);
                    drawScaledDebugText(renderer, px + 14.0f, py + 7.0f, 1.0f, promptStr);

                    // Simplified Standard Action RPG Controls Guide (toggle with Back / View or Start -> Control Hints)
                    if (gamepadCheatSheetOpen && !worldState.activePluginWindow.has_value()) {
                        const auto hudBtns = visibleKeyboundHudButtons();
                        std::vector<std::pair<std::string, std::string>> rows = {
                            {tr("L-Stick"), tr("Move / Menus")},
                            {trf("R-Stick / {zmLbl}", {{"zmLbl", std::string(zmLbl)}}), tr("Camera / Lock-On")},
                            {std::string(atkLbl) + " / " + useLbl + " / " + dgLbl + " / " + potLbl, tr("Atk / Use / Dodge / Pot")},
                            {trf("{skModLbl} + Face", {{"skModLbl", std::string(skModLbl)}}), tr("Skills 1-4")},
                            {std::string(tgtLbl) + " / " + bagLbl, tr("Target / Bag")}
                        };
                        if (!hudBtns.empty()) {
                            std::string dpadHudSummary;
                            for (std::size_t hi = 0; hi < hudBtns.size(); ++hi) {
                                if (hi > 0) dpadHudSummary += "/";
                                dpadHudSummary += game.hud.buttons[static_cast<std::size_t>(hudBtns[hi])].label;
                            }
                            rows.push_back({tr("D-Pad"), dpadHudSummary});
                        }
                        rows.push_back({std::string(startLbl) + " / " + backLbl, tr("Game Menu / Guide")});
                        const float csW = 316.0f;
                        const float csH = 32.0f + static_cast<float>(rows.size()) * 19.0f;
                        const float csX = tvSafeArea ? 28.0f : 12.0f;
                        const float csY = py - csH - 8.0f;
                        const SDL_FRect csRect{csX, csY, csW, csH};
                        drawWindowPanel(renderer, csRect, 224);
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        drawScaledDebugText(renderer, csRect.x + 12.0f, csRect.y + 8.0f, 0.92f,
                                            trf("Controls  [{backLbl}: Hide]", {{"backLbl", backLbl}}));
                        for (std::size_t ri = 0; ri < rows.size(); ++ri) {
                            const float ry = csRect.y + 28.0f + static_cast<float>(ri) * 19.0f;
                            SDL_SetRenderDrawColor(renderer, 125, 211, 252, 255);
                            drawScaledDebugText(renderer, csRect.x + 12.0f, ry, 0.84f, rows[ri].first);
                            std::string desc = rows[ri].second;
                            while (desc.size() > 3 && measureUiText(desc) * 0.84f > csW - 148.0f) i18n::utf8::popBack(desc);
                            SDL_SetRenderDrawColor(renderer, 232, 244, 255, 255);
                            drawScaledDebugText(renderer, csRect.x + 136.0f, ry, 0.84f, desc);
                        }
                    }
                }
            }

            // Unified Controller Mobile Menu Drawer (Start)
            if (controllerMenuOpen) {
                const auto rows = buildControllerMenuRows();
                const int totalRows = static_cast<int>(rows.size());
                float rowH = 26.0f;
                float gap = 4.0f;
                const float availH = std::max(120.0f, static_cast<float>(sh) - 96.0f);
                const bool twoCols = (totalRows * (rowH + gap) > availH && totalRows > 6);
                const int half = twoCols ? (totalRows + 1) / 2 : totalRows;
                while (half > 0 && static_cast<float>(half) * (rowH + gap) > availH && rowH > 18.0f) {
                    rowH -= 2.0f;
                    if (gap > 2.0f) gap -= 1.0f;
                }
                const float colW = 196.0f;
                const int cols = twoCols ? 2 : 1;
                const float panelW = static_cast<float>(cols) * colW + static_cast<float>(cols - 1) * 10.0f + 24.0f;
                const float panelH = std::min(static_cast<float>(sh) - 24.0f, 34.0f + static_cast<float>(half) * (rowH + gap) + 26.0f);
                const float panelX = std::max(12.0f, static_cast<float>(sw) - panelW - 14.0f);
                const float panelY = std::max(12.0f, (static_cast<float>(sh) - panelH) * 0.5f);
                const SDL_FRect dp{panelX, panelY, panelW, panelH};
                drawWindowPanel(renderer, dp, 244);
                SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                drawScaledDebugText(renderer, dp.x + 12.0f, dp.y + 10.0f, 1.0f, tr("GAME MENU"));
                for (int i = 0; i < totalRows; ++i) {
                    const auto& row = rows[static_cast<std::size_t>(i)];
                    const int col = twoCols ? (i / half) : 0;
                    const int rInCol = twoCols ? (i % half) : i;
                    const float rx = dp.x + 12.0f + static_cast<float>(col) * (colW + 10.0f);
                    const float ry = dp.y + 32.0f + static_cast<float>(rInCol) * (rowH + gap);
                    if (row.isHeader) {
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 210);
                        drawScaledDebugText(renderer, rx + 4.0f, ry + (rowH - 10.0f) * 0.5f, 0.85f, row.label);
                    } else {
                        const SDL_FRect rRect{rx, ry, colW, rowH};
                        const bool focused = (i == focusedMenuRow);
                        if (row.isDanger) {
                            render::ui::drawFantasyPanel(renderer, rRect, focused ? 145 : 110, focused ? 38 : 26, focused ? 48 : 36, 236, false);
                        } else {
                            render::ui::drawFantasyPanel(renderer, rRect, focused ? 36 : 12, focused ? 62 : 26, focused ? 102 : 46, row.enabled ? 232 : 135, false);
                        }
                        if (focused) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 248);
                            SDL_RenderRect(renderer, &rRect);
                        }
                        SDL_SetRenderDrawColor(renderer, row.enabled ? 235 : 125, row.enabled ? 248 : 140, row.enabled ? 255 : 165, 255);
                        drawScaledDebugText(renderer, rx + 10.0f, ry + (rowH - 10.0f) * 0.5f, 0.90f, row.label);
                    }
                }
                const auto fam = effectiveGlyphFamily();
                const auto gl = core::glyphLabelsFor(fam);
                SDL_SetRenderDrawColor(renderer, 175, 200, 230, 240);
                drawScaledDebugText(renderer, dp.x + 12.0f, dp.y + dp.h - 18.0f, 0.82f,
                                    trf("{south}: Select   {east}: Close", {{"south", std::string(gl.south)}, {"east", gl.east}}));
            }

            // Party Commands & Quick-Chat Panel (L3 or V)
            if (quickChatOpen) {
                const float qcW = 264.0f;
                const float qcH = 248.0f;
                const SDL_FRect qcRect{(static_cast<float>(sw) - qcW) * 0.5f, (static_cast<float>(sh) - qcH) * 0.5f, qcW, qcH};
                drawPanel(renderer, qcRect, 14, 18, 30, 244);
                const bool hasCommands = game.ui.menuShows("commands");
                const std::string tab0 = !hasCommands ? "" : (quickChatTab == 0) ? tr("[Commands]") : tr(" Commands ");
                const std::string tab1 = (quickChatTab == 1) ? tr("[Quick Chat]") : tr(" Quick Chat ");
                SDL_SetRenderDrawColor(renderer, quickChatTab == 0 ? 250 : 160, quickChatTab == 0 ? 218 : 180, quickChatTab == 0 ? 120 : 210, 255);
                drawScaledDebugText(renderer, qcRect.x + 14.0f, qcRect.y + 12.0f, 0.92f, tab0);
                SDL_SetRenderDrawColor(renderer, quickChatTab == 1 ? 250 : 160, quickChatTab == 1 ? 218 : 180, quickChatTab == 1 ? 120 : 210, 255);
                drawScaledDebugText(renderer, qcRect.x + 132.0f, qcRect.y + 12.0f, 0.92f, tab1);
                const auto& wheelCmds = game.ui.commandWheel.commands;
                const int qcRows = quickChatTab == 0 ? static_cast<int>(wheelCmds.size()) : 6;
                for (int qi = 0; qi < qcRows; ++qi) {
                    const SDL_FRect rowR{qcRect.x + 12.0f, qcRect.y + 38.0f + static_cast<float>(qi) * 28.0f, qcW - 24.0f, 24.0f};
                    const bool sel = (qi == quickChatIdx);
                    drawPanel(renderer, rowR, sel ? 46 : 24, sel ? 68 : 34, sel ? 108 : 52, 235);
                    if (sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &rowR);
                    }
                    SDL_SetRenderDrawColor(renderer, 236, 244, 255, 255);
                    const std::string lbl = quickChatTab == 0 ? wheelCmds[static_cast<std::size_t>(qi)].label : tr(kQuickChatPresets[qi]);
                    drawScaledDebugText(renderer, rowR.x + 10.0f, rowR.y + 6.0f, 1.0f,
                                        std::to_string(qi + 1) + ". " + lbl);
                }
                {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    SDL_SetRenderDrawColor(renderer, 165, 195, 225, 235);
                    drawScaledDebugText(renderer, qcRect.x + 14.0f, qcRect.y + qcH - 22.0f, 0.8f, trf("{lb}/{rb} or L/R: Switch Tab", {{"lb", std::string(gl.lb)}, {"rb", gl.rb}}));
                }
            }

            // Controller Disconnected notice banner
            if (nowMs < gamepadDisconnectUntilMs && !gamepad) {
                const std::string discMsg = tr("Controller Disconnected - Reconnect or press any key");
                const float dw = std::min(static_cast<float>(sw) - 32.0f, 430.0f);
                const float dx = (static_cast<float>(sw) - dw) * 0.5f;
                const float dy = static_cast<float>(sh) * 0.25f;
                render::ui::drawToastPill(renderer, SDL_FRect{dx, dy, dw, 28.0f}, 245, 110, 95, 1.0f);
                SDL_SetRenderDrawColor(renderer, 255, 220, 215, 255);
                drawScaledDebugText(renderer, dx + 16.0f, dy + 9.0f, 1.0f, discMsg);
            }

    tickRenderOverlays(tf);
}
