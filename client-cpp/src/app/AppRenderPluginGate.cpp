#include "app/TickFrame.hpp"

void AppContext::tickRenderPluginGate(TickFrame& tf) {
    auto& gateLayout = tf.gateLayout; (void)gateLayout;
    auto& forgeLayout = tf.forgeLayout; (void)forgeLayout;
    auto& pw = tf.pw; (void)pw;
    auto& plugLayout = tf.plugLayout; (void)plugLayout;
    auto& isGateUi = tf.isGateUi; (void)isGateUi;
    auto& isForgeUi = tf.isForgeUi; (void)isForgeUi;
    auto& plugRect = tf.plugRect; (void)plugRect;
            // 3-Part Gate Selector (pw.id == "gate") or generic Plugin UI Window
            if (worldState.activePluginWindow.has_value() && isGateUi) {
                const auto& pw = *worldState.activePluginWindow;
                const auto& G = gateLayout;
                drawPanel(renderer, G.win, 6, 18, 36, 242);
                SDL_SetRenderDrawColor(renderer, 56, 214, 248, 255);
                drawScaledDebugText(renderer, G.win.x + 16.0f, G.win.y + 14.0f, 1.05f, trf("CHAOS GATE // {pw}", {{"pw", pw.title}}));
                drawPanel(renderer, G.close, 56, 28, 38, 240);
                SDL_SetRenderDrawColor(renderer, 255, 215, 215, 255);
                drawScaledDebugText(renderer, G.close.x + 16.0f, G.close.y + 11.0f, 1.0f, tr("Close"));

                // Top 3 Part A / Part B / Part C keyword slot tabs
                const std::string partTitles[3] = {tr("Part A"), tr("Part B"), tr("Part C")};
                for (int p = 0; p < 3; ++p) {
                    const bool active = (gateActivePart == p);
                    const SDL_FRect& tab = G.partTabs[p];
                    drawPanel(renderer, tab, active ? 16 : 8, active ? 56 : 24, active ? 94 : 44, 240);
                    if (active) {
                        SDL_SetRenderDrawColor(renderer, 34, 211, 238, 60);
                        const SDL_FRect innerGlow{tab.x + 2.0f, tab.y + 2.0f, tab.w - 4.0f, tab.h - 4.0f};
                        SDL_RenderFillRect(renderer, &innerGlow);
                        SDL_SetRenderDrawColor(renderer, 165, 243, 252, 255);
                        SDL_RenderRect(renderer, &innerGlow);
                    }
                    SDL_SetRenderDrawColor(renderer, active ? 103 : 72, active ? 232 : 165, active ? 249 : 210, 255);
                    SDL_RenderRect(renderer, &tab);
                    drawScaledDebugText(renderer, tab.x + 8.0f, tab.y + 5.0f, 0.85f, partTitles[p]);
                    std::string w = G.partWords[p].empty() ? "---" : G.partWords[p];
                    if (!G.partWords[p].empty() && w[0] >= 'a' && w[0] <= 'z') {
                        w[0] = static_cast<char>(w[0] - 'a' + 'A');
                    }
                    SDL_SetRenderDrawColor(renderer, G.partWords[p].empty() ? 130 : 240, G.partWords[p].empty() ? 155 : 250, G.partWords[p].empty() ? 185 : 255, 255);
                    drawScaledDebugText(renderer, tab.x + 8.0f, tab.y + 23.0f, 1.0f, (active ? "> " : "  ") + w);
                }

                // Left Panel: WORD list
                int gateFocusIdx = 0;
                drawPanel(renderer, G.wordPanel, 8, 20, 38, 232);
                drawPanel(renderer, SDL_FRect{G.wordPanel.x + 6.0f, G.wordPanel.y + 4.0f, 74.0f, 18.0f}, 18, 72, 108, 245);
                SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                drawScaledDebugText(renderer, G.wordPanel.x + 14.0f, G.wordPanel.y + 7.0f, 0.9f, "WORD");
                const SDL_Rect wordClipI{static_cast<int>(G.wordClip.x), static_cast<int>(G.wordClip.y), static_cast<int>(G.wordClip.w), static_cast<int>(G.wordClip.h)};
                SDL_SetRenderClipRect(renderer, &wordClipI);
                for (std::size_t wi = 0; wi < G.wordRects.size(); ++wi) {
                    const auto& rr = G.wordRects[wi];
                    const int rowIdx = G.wordIndices[wi];
                    const auto& row = pw.rows[static_cast<std::size_t>(rowIdx)];
                    const bool picked = (row.label.rfind("> ", 0) == 0);
                    const bool gpFocused = gamepadActive && (gateFocusIdx == focusedPluginButton);
                    ++gateFocusIdx;
                    drawPanel(renderer, rr, picked ? 22 : (gpFocused ? 18 : 12), picked ? 86 : (gpFocused ? 52 : 30), picked ? 128 : (gpFocused ? 78 : 54), 238);
                    if (gpFocused) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &rr);
                    } else if (picked) {
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        SDL_RenderRect(renderer, &rr);
                    }
                    std::string txt = (picked ? "> " : "") + row.value;
                    while (txt.size() > 3 && measureUiText(txt) > rr.w - 14.0f) i18n::utf8::popBack(txt);
                    SDL_SetRenderDrawColor(renderer, picked ? 255 : 215, picked ? 255 : 235, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 13.0f, 1.0f, txt);
                }
                SDL_SetRenderClipRect(renderer, nullptr);
                if (G.scrollable) {
                    const bool canUp = gateWordScroll > 0.5f;
                    const bool canDn = gateWordScroll < G.maxScroll - 0.5f;
                    drawPanel(renderer, G.wordScrollUp, canUp ? 24 : 14, canUp ? 78 : 26, canUp ? 112 : 42, 240);
                    drawPanel(renderer, G.wordScrollDn, canDn ? 24 : 14, canDn ? 78 : 26, canDn ? 112 : 42, 240);
                    SDL_SetRenderDrawColor(renderer, 225, 248, 255, 255);
                    drawScaledDebugText(renderer, G.wordScrollUp.x + 11.0f, G.wordScrollUp.y + 13.0f, 1.0f, tr("Up"));
                    drawScaledDebugText(renderer, G.wordScrollDn.x + 11.0f, G.wordScrollDn.y + 13.0f, 1.0f, tr("Dn"));
                    const float trackTop = G.wordScrollUp.y + G.wordScrollUp.h + 4.0f;
                    const float trackH = std::max(8.0f, G.wordScrollDn.y - 4.0f - trackTop);
                    const float thumbH = std::max(14.0f, trackH * 0.35f);
                    const float thumbY = trackTop + (trackH - thumbH) * (G.maxScroll > 0.0f ? gateWordScroll / G.maxScroll : 0.0f);
                    drawPanel(renderer, SDL_FRect{G.wordScrollUp.x + 15.0f, trackTop, 8.0f, trackH}, 14, 24, 40, 220);
                    drawPanel(renderer, SDL_FRect{G.wordScrollUp.x + 15.0f, thumbY, 8.0f, thumbH}, 56, 214, 248, 240);
                }

                // Right Panel: STATUS
                drawPanel(renderer, G.statusPanel, 8, 20, 38, 232);
                drawPanel(renderer, SDL_FRect{G.statusPanel.x + 6.0f, G.statusPanel.y + 4.0f, 82.0f, 18.0f}, 18, 72, 108, 245);
                SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                drawScaledDebugText(renderer, G.statusPanel.x + 14.0f, G.statusPanel.y + 7.0f, 0.9f, "STATUS");
                if (G.text.cleared) {
                    drawPanel(renderer, SDL_FRect{G.statusPanel.x + 94.0f, G.statusPanel.y + 4.0f, 76.0f, 18.0f}, 20, 88, 56, 245);
                    SDL_SetRenderDrawColor(renderer, 134, 239, 172, 255);
                    drawScaledDebugText(renderer, G.statusPanel.x + 100.0f, G.statusPanel.y + 7.0f, 0.85f, "CLEARED");
                }
                if (!G.text.element.empty()) {
                    const bool narrowPill = G.statusPanel.w < 330.0f;
                    const float colReserve = (narrowPill ? 18.0f : 30.0f) * 3.0f + 16.0f;
                    const float pillX = G.statusPanel.x + (G.text.cleared ? 176.0f : 94.0f);
                    const float maxPillW = G.statusPanel.x + G.statusPanel.w - colReserve - pillX - 6.0f;
                    const float pillW = std::min(maxPillW, measureUiText(G.text.element) * 0.85f + 14.0f);
                    if (pillW >= 36.0f) {
                        std::string low;
                        for (unsigned char ch : G.text.element) {
                            low.push_back((ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : static_cast<char>(ch));
                        }
                        Uint8 er = 203, eg = 213, eb = 225;
                        if (low.rfind("ember", 0) == 0 || low.rfind("fire", 0) == 0) { er = 249; eg = 115; eb = 22; }
                        else if (low.rfind("tide", 0) == 0 || low.rfind("water", 0) == 0) { er = 56; eg = 189; eb = 248; }
                        else if (low.rfind("void", 0) == 0 || low.rfind("dark", 0) == 0) { er = 168; eg = 85; eb = 247; }
                        else if (low.rfind("solar", 0) == 0 || low.rfind("light", 0) == 0) { er = 250; eg = 204; eb = 21; }
                        else if (low.rfind("volt", 0) == 0 || low.rfind("thunder", 0) == 0 || low.rfind("lightning", 0) == 0) { er = 34; eg = 211; eb = 238; }
                        else if (low.rfind("gale", 0) == 0 || low.rfind("wind", 0) == 0 || low.rfind("earth", 0) == 0) { er = 74; eg = 222; eb = 128; }
                        else if (low.rfind("frost", 0) == 0 || low.rfind("ice", 0) == 0) { er = 147; eg = 197; eb = 253; }
                        const SDL_FRect epill{pillX, G.statusPanel.y + 4.0f, pillW, 18.0f};
                        drawPanel(renderer, epill, er / 5, eg / 5, eb / 5, 242);
                        SDL_SetRenderDrawColor(renderer, er, eg, eb, 235);
                        SDL_RenderRect(renderer, &epill);
                        std::string etxt = G.text.element;
                        while (etxt.size() > 2 && measureUiText(etxt) * 0.85f > pillW - 10.0f) i18n::utf8::popBack(etxt);
                        SDL_SetRenderDrawColor(renderer, er, eg, eb, 255);
                        drawScaledDebugText(renderer, epill.x + 6.0f, epill.y + 3.0f, 0.85f, etxt);
                    }
                }

                // The A|B|C matrix: one row per area property, its value as the script describes it, and a dot in the
                // column of each part (A theme, B shape, C danger) that feeds it once that part is picked. On a narrow
                // (phone) panel the dot columns shrink and the labels shorten so the values keep room.
                {
                    constexpr float kScale = 0.86f;
                    const float matX = G.statusPanel.x + 10.0f;
                    const float matY = G.statusPanel.y + 28.0f;
                    const bool narrow = G.statusPanel.w < 330.0f;
                    const float colW = narrow ? 18.0f : 30.0f;
                    const float colGap = 4.0f;
                    const float colAreaW = 3.0f * colW + 2.0f * colGap;
                    const float colX0 = G.statusPanel.x + G.statusPanel.w - colAreaW - 8.0f;
                    constexpr float kRowH = 18.0f;
                    const auto rows = ui::gateMatrixRows(G.text, G.partWords);
                    const float colH = static_cast<float>(rows.size()) * kRowH + 4.0f;
                    static const char* kColLetters[3] = {"A", "B", "C"};
                    for (int c = 0; c < 3; ++c) {
                        const float railX = colX0 + static_cast<float>(c) * (colW + colGap);
                        const float hdrW = measureUiText(kColLetters[c]) * 0.85f;
                        if (c == gateActivePart) SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                        else SDL_SetRenderDrawColor(renderer, 110, 165, 195, 210);
                        drawScaledDebugText(renderer, railX + (colW - hdrW) * 0.5f, G.statusPanel.y + 7.0f, 0.85f, kColLetters[c]);

                        const SDL_FRect rail{railX, matY, colW, colH};
                        drawPanel(renderer, rail, c == gateActivePart ? 18 : 10, c == gateActivePart ? 58 : 28, c == gateActivePart ? 92 : 48, 220);
                        SDL_SetRenderDrawColor(renderer, 56, 214, 248, c == gateActivePart ? 235 : 140);
                        SDL_RenderRect(renderer, &rail);
                    }
                    float labelW = 0.0f;
                    for (const auto& r : rows) labelW = std::max(labelW, measureUiText(narrow ? r.shortLabel : r.label) * kScale);
                    const float valueX = matX + labelW + 8.0f;
                    const float valueW = std::max(0.0f, colX0 - 6.0f - valueX);
                    for (std::size_t si = 0; si < rows.size(); ++si) {
                        const auto& r = rows[si];
                        const float sy = matY + 4.0f + static_cast<float>(si) * kRowH;
                        SDL_SetRenderDrawColor(renderer, 150, 190, 215, 255);
                        drawScaledDebugText(renderer, matX, sy, kScale, narrow ? r.shortLabel : r.label);
                        std::string v = r.value.empty() ? "---" : r.value;
                        if (measureUiText(v) * kScale > valueW) {
                            while (v.size() > 1 && measureUiText(v + "..") * kScale > valueW) i18n::utf8::popBack(v);
                            v += "..";
                        }
                        SDL_SetRenderDrawColor(renderer, r.value.empty() ? 110 : 235, r.value.empty() ? 130 : 248, r.value.empty() ? 155 : 255, 255);
                        drawScaledDebugText(renderer, valueX, sy, kScale, v);
                        for (int c = 0; c < 3; ++c) {
                            const ui::GatePipTone tone = r.tones[c];
                            if (tone == ui::GatePipTone::None || G.partWords[c].empty()) continue;
                            const float cx = colX0 + static_cast<float>(c) * (colW + colGap) + colW * 0.5f;
                            const float cy = sy + 5.0f;
                            Uint8 gr = 56, gg = 214, gb = 248, ga = 70;
                            Uint8 br = 56, bg = 214, bb = 248;
                            Uint8 hr = 215, hg = 250, hb = 255;
                            if (tone == ui::GatePipTone::Positive) {
                                gr = 74; gg = 222; gb = 128; ga = 75;
                                br = 74; bg = 222; bb = 128;
                                hr = 220; hg = 255; hb = 232;
                            } else if (tone == ui::GatePipTone::Hazard) {
                                gr = 244; gg = 114; gb = 182; ga = 75;
                                br = 255; bg = 105; bb = 160;
                                hr = 255; hg = 224; hb = 238;
                            }
                            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                            SDL_SetRenderDrawColor(renderer, gr, gg, gb, ga);
                            const SDL_FRect glow{cx - 6.0f, cy - 6.0f, 12.0f, 12.0f};
                            SDL_RenderFillRect(renderer, &glow);
                            SDL_SetRenderDrawColor(renderer, br, bg, bb, 255);
                            const SDL_FRect pip{cx - 4.0f, cy - 4.0f, 8.0f, 8.0f};
                            SDL_RenderFillRect(renderer, &pip);
                            SDL_SetRenderDrawColor(renderer, hr, hg, hb, 255);
                            const SDL_FRect core{cx - 2.0f, cy - 2.0f, 4.0f, 4.0f};
                            SDL_RenderFillRect(renderer, &core);
                        }
                    }
                    // The party line under the matrix, when the quick rows leave room for it.
                    float limitY = G.statusPanel.y + G.statusPanel.h - 6.0f;
                    for (const SDL_FRect* q : {&G.questRow, &G.bookmarkRow, &G.eventRow, &G.recentRow}) {
                        if (q->h > 0.0f) limitY = std::min(limitY, q->y - 4.0f);
                    }
                    const float partyY = matY + colH + 6.0f;
                    if (!G.text.party.empty() && partyY + 14.0f <= limitY) {
                        std::string party = G.text.party;
                        const float maxPartyW = G.statusPanel.w - 20.0f;
                        if (measureUiText(party) * 0.85f > maxPartyW) {
                            while (party.size() > 3 && measureUiText(party + "..") * 0.85f > maxPartyW) i18n::utf8::popBack(party);
                            party += "..";
                        }
                        SDL_SetRenderDrawColor(renderer, 160, 220, 245, 255);
                        drawScaledDebugText(renderer, matX, partyY, 0.85f, party);
                    }
                }

                if (G.questRowIdx >= 0) {
                    const auto& qr = pw.rows[static_cast<std::size_t>(G.questRowIdx)];
                    drawPanel(renderer, G.questRow, 74, 34, 96, 242);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.questRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                    std::string qt = trf("Quest: {qr}", {{"qr", qr.value}});
                    while (qt.size() > 3 && measureUiText(qt) > G.questRow.w - 14.0f) i18n::utf8::popBack(qt);
                    drawScaledDebugText(renderer, G.questRow.x + 8.0f, G.questRow.y + 6.0f, 0.88f, qt);
                }
                if (G.bookmarkRowIdx >= 0) {
                    const auto& br = pw.rows[static_cast<std::size_t>(G.bookmarkRowIdx)];
                    drawPanel(renderer, G.bookmarkRow, 56, 46, 16, 238);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.bookmarkRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 253, 224, 71, 255);
                    std::string bt = "* " + br.value;
                    while (bt.size() > 3 && measureUiText(bt) > G.bookmarkRow.w - 14.0f) i18n::utf8::popBack(bt);
                    drawScaledDebugText(renderer, G.bookmarkRow.x + 8.0f, G.bookmarkRow.y + 6.0f, 0.88f, bt);
                }
                if (G.eventRowIdx >= 0) {
                    const auto& er = pw.rows[static_cast<std::size_t>(G.eventRowIdx)];
                    drawPanel(renderer, G.eventRow, 22, 54, 88, 235);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.eventRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 130, 245, 255, 255);
                    std::string et = trf("Event: {er}", {{"er", er.value}});
                    while (et.size() > 3 && measureUiText(et) > G.eventRow.w - 14.0f) i18n::utf8::popBack(et);
                    drawScaledDebugText(renderer, G.eventRow.x + 8.0f, G.eventRow.y + 6.0f, 0.88f, et);
                }
                if (G.recentRowIdx >= 0) {
                    const auto& rr = pw.rows[static_cast<std::size_t>(G.recentRowIdx)];
                    drawPanel(renderer, G.recentRow, 16, 36, 62, 235);
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &G.recentRow);
                    }
                    ++gateFocusIdx;
                    SDL_SetRenderDrawColor(renderer, 210, 230, 250, 255);
                    std::string rt = trf("Recent: {rr}", {{"rr", rr.value}});
                    while (rt.size() > 3 && measureUiText(rt) > G.recentRow.w - 14.0f) i18n::utf8::popBack(rt);
                    drawScaledDebugText(renderer, G.recentRow.x + 8.0f, G.recentRow.y + 6.0f, 0.88f, rt);
                }

                // Bottom helper text & footer action buttons
                const float helpY = G.wordPanel.y + G.wordPanel.h + 8.0f;
                std::string help = G.helperText;
                while (help.size() > 3 && measureUiText(help) > G.win.w - 32.0f) i18n::utf8::popBack(help);
                SDL_SetRenderDrawColor(renderer, 195, 232, 250, 255);
                drawScaledDebugText(renderer, G.win.x + 16.0f, helpY, 0.92f, help);

                for (std::size_t bi = 0; bi < G.footerBtns.size(); ++bi) {
                    const auto& btn = pw.buttons[bi];
                    const SDL_FRect& bR = G.footerBtns[bi];
                    const bool isOpen = (btn.id == "open");
                    drawPanel(renderer, bR, btn.enabled ? (isOpen ? 16 : 26) : 14, btn.enabled ? (isOpen ? 102 : 58) : 20, btn.enabled ? (isOpen ? 138 : 88) : 34, 242);
                    if (btn.enabled && isOpen) {
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                        SDL_RenderRect(renderer, &bR);
                    }
                    std::string label = isOpen ? tr("Gate In") : btn.label;
                    if (gamepadActive && gateFocusIdx == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &bR);
                    }
                    ++gateFocusIdx;
                    const float lw = measureUiText(label);
                    SDL_SetRenderDrawColor(renderer, btn.enabled ? 245 : 130, btn.enabled ? 250 : 145, 255, 255);
                    drawScaledDebugText(renderer, bR.x + std::max(6.0f, (bR.w - lw) * 0.5f), bR.y + 12.0f, 1.0f, label);
                }
            } else if (worldState.activePluginWindow.has_value() && isForgeUi) {
                const auto& pw = *worldState.activePluginWindow;
                const auto& F = forgeLayout;
                drawPanel(renderer, F.win, 6, 18, 36, 242);
                SDL_SetRenderDrawColor(renderer, 56, 214, 248, 255);
                drawScaledDebugText(renderer, F.win.x + 16.0f, F.win.y + 14.0f, 1.05f, trf("FORGE // {pw}", {{"pw", pw.title}}));
                drawPanel(renderer, F.close, 56, 28, 38, 240);
                SDL_SetRenderDrawColor(renderer, 255, 215, 215, 255);
                drawScaledDebugText(renderer, F.close.x + 16.0f, F.close.y + 11.0f, 1.0f, tr("Close"));

                const SDL_FRect banner{F.win.x + 14.0f, F.win.y + 46.0f, F.win.w - 28.0f, 42.0f};
                drawPanel(renderer, banner, 10, 28, 52, 236);
                if (!pw.lines.empty()) {
                    SDL_SetRenderDrawColor(renderer, 224, 244, 255, 255);
                    drawScaledDebugText(renderer, banner.x + 10.0f, banner.y + 6.0f, 0.95f, pw.lines[0]);
                }
                if (pw.lines.size() >= 2) {
                    SDL_SetRenderDrawColor(renderer, 125, 211, 252, 255);
                    drawScaledDebugText(renderer, banner.x + 10.0f, banner.y + 24.0f, 0.9f, pw.lines[1]);
                }

                // Panel 1: HELD EQUIPMENT
                int forgeGearNavIdx = 0;
                drawPanel(renderer, F.gearPanel, 8, 20, 38, 232);
                if (gamepadActive && forgeStep == 0) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &F.gearPanel);
                }
                drawPanel(renderer, SDL_FRect{F.gearPanel.x + 6.0f, F.gearPanel.y + 4.0f, 134.0f, 18.0f},
                          (gamepadActive && forgeStep == 0) ? 102 : 18, (gamepadActive && forgeStep == 0) ? 78 : 72, (gamepadActive && forgeStep == 0) ? 24 : 108, 245);
                SDL_SetRenderDrawColor(renderer, (gamepadActive && forgeStep == 0) ? 254 : 165, (gamepadActive && forgeStep == 0) ? 240 : 245, (gamepadActive && forgeStep == 0) ? 138 : 255, 255);
                drawScaledDebugText(renderer, F.gearPanel.x + 12.0f, F.gearPanel.y + 7.0f, 0.85f, tr("1. EQUIPMENT"));
                const SDL_Rect gearClipI{static_cast<int>(F.gearClip.x), static_cast<int>(F.gearClip.y), static_cast<int>(F.gearClip.w), static_cast<int>(F.gearClip.h)};
                SDL_SetRenderClipRect(renderer, &gearClipI);
                for (std::size_t gi = 0; gi < F.gearRects.size(); ++gi) {
                    const auto& rr = F.gearRects[gi];
                    const auto& row = pw.rows[static_cast<std::size_t>(F.gearIndices[gi])];
                    const bool picked = (row.label.rfind("> ", 0) == 0);
                    const bool isNav = (!row.action.empty() && row.action != "g:NONE");
                    const bool gpFocused = isNav && gamepadActive && (forgeStep == 0) && (forgeGearNavIdx == forgeGearIdx);
                    if (isNav) ++forgeGearNavIdx;
                    drawPanel(renderer, rr, picked ? 22 : (gpFocused ? 18 : 12), picked ? 86 : (gpFocused ? 52 : 30), picked ? 128 : (gpFocused ? 78 : 54), 238);
                    SDL_SetRenderDrawColor(renderer, gpFocused ? 250 : (picked ? 103 : 42), gpFocused ? 212 : (picked ? 232 : 84), gpFocused ? 102 : (picked ? 249 : 132), 255);
                    SDL_RenderRect(renderer, &rr);
                    SDL_SetRenderDrawColor(renderer, picked ? 255 : 210, picked ? 255 : 230, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 5.0f, 0.85f, row.label);
                    SDL_SetRenderDrawColor(renderer, 148, 210, 245, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 20.0f, 0.9f, row.value);
                }
                SDL_SetRenderClipRect(renderer, nullptr);
                if (F.scrollable) {
                    drawPanel(renderer, F.gearScrollUp, 18, 46, 78, 235);
                    drawScaledDebugText(renderer, F.gearScrollUp.x + 12.0f, F.gearScrollUp.y + 11.0f, 1.0f, "^");
                    drawPanel(renderer, F.gearScrollDn, 18, 46, 78, 235);
                    drawScaledDebugText(renderer, F.gearScrollDn.x + 12.0f, F.gearScrollDn.y + 11.0f, 1.0f, "v");
                }

                // Panel 2: UPGRADE TYPE
                drawPanel(renderer, F.typePanel, 8, 20, 38, 232);
                if (gamepadActive && forgeStep == 1) {
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                    SDL_RenderRect(renderer, &F.typePanel);
                }
                drawPanel(renderer, SDL_FRect{F.typePanel.x + 6.0f, F.typePanel.y + 4.0f, 134.0f, 18.0f},
                          (gamepadActive && forgeStep == 1) ? 102 : 18, (gamepadActive && forgeStep == 1) ? 78 : 72, (gamepadActive && forgeStep == 1) ? 24 : 108, 245);
                SDL_SetRenderDrawColor(renderer, (gamepadActive && forgeStep == 1) ? 254 : 165, (gamepadActive && forgeStep == 1) ? 240 : 245, (gamepadActive && forgeStep == 1) ? 138 : 255, 255);
                drawScaledDebugText(renderer, F.typePanel.x + 12.0f, F.typePanel.y + 7.0f, 0.85f, tr("2. UPGRADE TYPE"));
                for (std::size_t ti = 0; ti < F.typeRects.size(); ++ti) {
                    const auto& rr = F.typeRects[ti];
                    const auto& row = pw.rows[static_cast<std::size_t>(F.typeIndices[ti])];
                    const bool picked = (row.label.rfind("> ", 0) == 0);
                    const bool gpFocused = gamepadActive && (forgeStep == 1) && (static_cast<int>(ti) == forgeTypeIdx);
                    drawPanel(renderer, rr, picked ? 22 : (gpFocused ? 18 : 12), picked ? 86 : (gpFocused ? 52 : 30), picked ? 128 : (gpFocused ? 78 : 54), 238);
                    SDL_SetRenderDrawColor(renderer, gpFocused ? 250 : (picked ? 103 : 42), gpFocused ? 212 : (picked ? 232 : 84), gpFocused ? 102 : (picked ? 249 : 132), 255);
                    SDL_RenderRect(renderer, &rr);
                    SDL_SetRenderDrawColor(renderer, picked ? 255 : 215, picked ? 255 : 235, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 5.0f, 0.88f, row.label);
                    SDL_SetRenderDrawColor(renderer, 148, 210, 245, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 20.0f, 0.85f, row.value);
                }

                // Panel 3: MATERIALS (Required vs Available)
                drawPanel(renderer, F.matPanel, 8, 20, 38, 232);
                drawPanel(renderer, SDL_FRect{F.matPanel.x + 6.0f, F.matPanel.y + 4.0f, 108.0f, 18.0f}, 18, 72, 108, 245);
                SDL_SetRenderDrawColor(renderer, 165, 245, 255, 255);
                drawScaledDebugText(renderer, F.matPanel.x + 12.0f, F.matPanel.y + 7.0f, 0.85f, tr("3. MATERIALS"));
                for (std::size_t mi = 0; mi < F.matRects.size(); ++mi) {
                    const auto& rr = F.matRects[mi];
                    const auto& row = pw.rows[static_cast<std::size_t>(F.matIndices[mi])];
                    const bool isOk = (row.action == "m:ok");
                    const bool isShort = (row.action == "m:short");
                    drawPanel(renderer, rr, isShort ? 56 : (isOk ? 14 : 12), isOk ? 56 : 26, isOk ? 34 : 48, 236);
                    SDL_SetRenderDrawColor(renderer, isShort ? 248 : (isOk ? 74 : 72), isShort ? 113 : (isOk ? 222 : 165), isShort ? 113 : (isOk ? 128 : 210), 255);
                    SDL_RenderRect(renderer, &rr);
                    SDL_SetRenderDrawColor(renderer, 232, 244, 255, 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 5.0f, 0.88f, row.label);
                    SDL_SetRenderDrawColor(renderer, isShort ? 252 : (isOk ? 134 : 165), isShort ? 165 : (isOk ? 239 : 215), isShort ? 165 : (isOk ? 172 : 245), 255);
                    drawScaledDebugText(renderer, rr.x + 8.0f, rr.y + 20.0f, 0.9f, row.value);
                }

                // Footer buttons
                for (std::size_t bi = 0; bi < F.footerBtns.size(); ++bi) {
                    const auto& btn = pw.buttons[bi];
                    const auto& br = F.footerBtns[bi];
                    const bool primary = (bi == 0);
                    if (btn.enabled) {
                        drawPanel(renderer, br, primary ? 18 : 20, primary ? 96 : 44, primary ? 138 : 76, 242);
                        SDL_SetRenderDrawColor(renderer, 103, 232, 249, 255);
                    } else {
                        drawPanel(renderer, br, 16, 22, 34, 210);
                        SDL_SetRenderDrawColor(renderer, 75, 90, 115, 200);
                    }
                    SDL_RenderRect(renderer, &br);
                    if (gamepadActive && forgeStep == 2 && static_cast<int>(bi) == forgeBtnIdx) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &br);
                    }
                    SDL_SetRenderDrawColor(renderer, btn.enabled ? 240 : 120, btn.enabled ? 252 : 135, btn.enabled ? 255 : 155, 255);
                    const float tw = measureUiText(btn.label);
                    drawScaledDebugText(renderer, br.x + (br.w - tw) * 0.5f, br.y + 13.0f, 1.0f, btn.label);
                }
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    std::string stepHint;
                    if (forgeStep == 0) {
                        stepHint = trf("Step 1/3  {south}: Select Gear  {east}: Close", {{"south", gl.south}, {"east", gl.east}});
                    } else if (forgeStep == 1) {
                        stepHint = trf("Step 2/3  {south}: Select Upgrade  {east}: Back to Gear", {{"south", gl.south}, {"east", gl.east}});
                    } else {
                        stepHint = trf("Step 3/3  {south}: Enhance  {east}: Back to Upgrade", {{"south", gl.south}, {"east", gl.east}});
                    }
                    SDL_SetRenderDrawColor(renderer, 250, 212, 102, 240);
                    drawScaledDebugText(renderer, F.win.x + 16.0f, F.win.y + F.win.h - 12.0f, 0.78f, stepHint);
                }
            } else if (worldState.activePluginWindow.has_value()) {
                const auto& pw = *worldState.activePluginWindow;
                const auto& L = plugLayout;
                const bool isTerm = (render::ui::skinMode() == render::ui::SkinMode::Terminal);
                auto fr = [](const ui::PwRect& r) { return SDL_FRect{r.x, r.y, r.w, r.h}; };
                if (isTerm) {
                    drawWindowPanel(renderer, plugRect, 246);
                    drawModalHeader(renderer, plugRect, pw.title, fr(L.close));

                    const std::string rank = ui::extractRankBadge(pw.title);
                    if (!rank.empty()) {
                        Uint8 br = 148, bg = 163, bb = 184;
                        if (rank == "S") { br = 253; bg = 224; bb = 71; }
                        else if (rank == "A") { br = 56; bg = 214; bb = 248; }
                        else if (rank == "B") { br = 74; bg = 222; bb = 128; }
                        const SDL_FRect badge{L.close.x - 84.0f, L.close.y + 2.0f, 76.0f, 26.0f};
                        drawPanel(renderer, badge, br / 5, bg / 5, bb / 5, 242);
                        SDL_SetRenderDrawColor(renderer, br, bg, bb, 255);
                        SDL_RenderRect(renderer, &badge);
                        const std::string btxt = trf("RANK {rank}", {{"rank", rank}});
                        const float bw = measureUiText(btxt) * 0.9f;
                        drawScaledDebugText(renderer, badge.x + (badge.w - bw) * 0.5f, badge.y + 6.0f, 0.9f, btxt);
                    }
                } else {
                    drawPanel(renderer, plugRect, 14, 18, 30, 246);
                    drawModalHeader(renderer, plugRect, pw.title, fr(L.close));
                }

                for (std::size_t ti = 0; ti < L.tapRows.size(); ++ti) {
                    const auto& tr = L.tapRows[ti];
                    const SDL_FRect trR = fr(tr.rect);
                    const bool gpFocused = gamepadActive && (static_cast<int>(ti) == focusedPluginButton);
                    if (isTerm) {
                        drawPanel(renderer, trR, gpFocused ? 22 : 14, gpFocused ? 54 : 34, gpFocused ? 86 : 60, 238);
                        SDL_SetRenderDrawColor(renderer, gpFocused ? 250 : 56, gpFocused ? 212 : 214, gpFocused ? 102 : 248, 255);
                        const SDL_FRect stripe{trR.x, trR.y, 4.0f, trR.h};
                        SDL_RenderFillRect(renderer, &stripe);
                    } else {
                        drawPanel(renderer, trR, gpFocused ? 38 : 26, gpFocused ? 54 : 38, gpFocused ? 88 : 64, 238);
                    }
                    if (gpFocused) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &trR);
                    }
                }
                for (const auto& t : L.texts) {
                    if (isTerm) {
                        switch (t.kind) {
                            case ui::PwTextKind::LINE:
                                if (!t.text.empty() && t.text[0] == '[') SDL_SetRenderDrawColor(renderer, 140, 232, 255, 255);
                                else SDL_SetRenderDrawColor(renderer, 225, 238, 252, 255);
                                break;
                            case ui::PwTextKind::ROW_LABEL: SDL_SetRenderDrawColor(renderer, 145, 205, 235, 255); break;
                            case ui::PwTextKind::ROW_VALUE: SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255); break;
                            case ui::PwTextKind::ACTION_LABEL: SDL_SetRenderDrawColor(renderer, 235, 248, 255, 255); break;
                            case ui::PwTextKind::ACTION_VALUE: SDL_SetRenderDrawColor(renderer, 135, 195, 225, 255); break;
                        }
                    } else {
                        switch (t.kind) {
                            case ui::PwTextKind::LINE: SDL_SetRenderDrawColor(renderer, 225, 236, 252, 255); break;
                            case ui::PwTextKind::ROW_LABEL: SDL_SetRenderDrawColor(renderer, 175, 200, 232, 255); break;
                            case ui::PwTextKind::ROW_VALUE: SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255); break;
                            case ui::PwTextKind::ACTION_LABEL: SDL_SetRenderDrawColor(renderer, 245, 250, 255, 255); break;
                            case ui::PwTextKind::ACTION_VALUE: SDL_SetRenderDrawColor(renderer, 150, 170, 205, 255); break;
                        }
                    }
                    drawScaledDebugText(renderer, t.x, t.y, 1.0f, t.text);
                }
                if (L.scrollable) {
                    const bool canUp = L.scroll > 0.5f;
                    const bool canDown = L.scroll < L.maxScroll - 0.5f;
                    if (isTerm) {
                        drawPanel(renderer, fr(L.scrollUp), canUp ? 20 : 12, canUp ? 74 : 24, canUp ? 108 : 40, 240);
                        drawPanel(renderer, fr(L.scrollDown), canDown ? 20 : 12, canDown ? 74 : 24, canDown ? 108 : 40, 240);
                    } else {
                        drawPanel(renderer, fr(L.scrollUp), canUp ? 40 : 24, canUp ? 92 : 30, canUp ? 132 : 42, 240);
                        drawPanel(renderer, fr(L.scrollDown), canDown ? 40 : 24, canDown ? 92 : 30, canDown ? 132 : 42, 240);
                    }
                    SDL_SetRenderDrawColor(renderer, 240, 248, 255, 255);
                    drawScaledDebugText(renderer, L.scrollUp.x + 7.0f, L.scrollUp.y + 7.0f, 1.0f, tr("Up"));
                    drawScaledDebugText(renderer, L.scrollDown.x + 3.0f, L.scrollDown.y + 7.0f, 1.0f, tr("Dn"));
                    // The scroll bar between the arrows.
                    const float trackTop = L.scrollUp.y + L.scrollUp.h + 4.0f;
                    const float trackH = std::max(8.0f, L.scrollDown.y - 4.0f - trackTop);
                    const float thumbH = std::max(12.0f, trackH * L.content.h / std::max(L.content.h, L.contentHeight));
                    const float thumbY = trackTop + (trackH - thumbH) * (L.maxScroll > 0.0f ? L.scroll / L.maxScroll : 0.0f);
                    drawPanel(renderer, SDL_FRect{L.scrollUp.x + 10.0f, trackTop, 8.0f, trackH}, isTerm ? 14 : 22, isTerm ? 24 : 28, isTerm ? 40 : 44, 220);
                    drawPanel(renderer, SDL_FRect{L.scrollUp.x + 10.0f, thumbY, 8.0f, thumbH}, isTerm ? 56 : 90, isTerm ? 214 : 120, isTerm ? 248 : 170, 240);
                }
                for (std::size_t i = 0; i < L.inputs.size(); ++i) {
                    const auto& inp = pw.inputs[i];
                    const SDL_FRect inpR = fr(L.inputs[i]);
                    const bool focused = (activePluginInputIdx == static_cast<int>(i));
                    drawPanel(renderer, inpR, focused ? 28 : 18, focused ? 42 : 24, focused ? 68 : 38, 240);
                    if (isTerm) {
                        SDL_SetRenderDrawColor(renderer, 56, 214, 248, focused ? 240 : 120);
                        SDL_RenderRect(renderer, &inpR);
                    }
                    auto vit = worldState.pluginInputValues.find(inp.id);
                    const std::string& val = (vit != worldState.pluginInputValues.end()) ? vit->second : inp.initial;
                    std::string showTxt = (inp.label.empty() ? "" : (inp.label + ": ")) + (val.empty() ? inp.hint : val) + (focused ? "_" : "");
                    // Show the end of a long entry, which is where the typing happens.
                    while (showTxt.size() > 1 && measureUiText(showTxt) > inpR.w - 16.0f) showTxt.erase(0, 1);
                    SDL_SetRenderDrawColor(renderer, val.empty() ? 130 : 240, val.empty() ? 145 : 248, val.empty() ? 170 : 255, 255);
                    drawScaledDebugText(renderer, inpR.x + 8.0f, inpR.y + 7.0f, 1.0f, showTxt);
                }
                for (std::size_t i = 0; i < L.buttons.size(); ++i) {
                    const auto& btn = pw.buttons[i];
                    const SDL_FRect bR = fr(L.buttons[i]);
                    if (isTerm) {
                        drawPanel(renderer, bR, btn.enabled ? 18 : 14, btn.enabled ? 74 : 24, btn.enabled ? 108 : 40, btn.enabled ? 242 : 220);
                        if (btn.enabled) {
                            SDL_SetRenderDrawColor(renderer, 86, 218, 248, 220);
                            SDL_RenderRect(renderer, &bR);
                        }
                    } else {
                        drawPanel(renderer, bR, btn.enabled ? 40 : 26, btn.enabled ? 92 : 30, btn.enabled ? 132 : 42, 240);
                    }
                    if (gamepadActive && static_cast<int>(L.tapRows.size() + i) == focusedPluginButton) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 255);
                        SDL_RenderRect(renderer, &bR);
                    }
                    std::string label = btn.label;
                    while (label.size() > 1 && measureUiText(label) > bR.w - 12.0f) i18n::utf8::popBack(label);
                    const float lw = measureUiText(label);
                    SDL_SetRenderDrawColor(renderer, btn.enabled ? 245 : 140, btn.enabled ? 250 : 150, 255, 255);
                    drawScaledDebugText(renderer, bR.x + std::max(6.0f, (bR.w - lw) * 0.5f), bR.y + 9.0f, 1.0f, label);
                }
            }

            // Skill Assignment Window [U]

}
