#include "app/TickFrame.hpp"

GateUiLayout AppContext::tf_layoutGateUi(TickFrame& tf, const protocol::PluginWindowDto& pw) const {
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& btnY = tf.btnY; (void)btnY;

            GateUiLayout g;
            const float winW = std::min(740.0f, static_cast<float>(sw) - 20.0f);
            const float winH = std::min(440.0f, static_cast<float>(sh) - 20.0f);
            g.win = SDL_FRect{(static_cast<float>(sw) - winW) * 0.5f, (static_cast<float>(sh) - winH) * 0.5f, winW, winH};
            g.close = SDL_FRect{g.win.x + winW - 84.0f, g.win.y + 8.0f, 74.0f, 34.0f};

            // Top 3 Part A / B / C slot tabs
            const float slotsY = g.win.y + 46.0f;
            const float slotsH = 48.0f;
            const float slotGap = 8.0f;
            const float slotW = (winW - 28.0f - 2.0f * slotGap) / 3.0f;
            for (int p = 0; p < 3; ++p) {
                g.partTabs[p] = SDL_FRect{g.win.x + 14.0f + static_cast<float>(p) * (slotW + slotGap), slotsY, slotW, slotsH};
            }

            // Middle: left WORD panel (~42%) + right STATUS panel (~55%)
            const float midY = slotsY + slotsH + 10.0f;
            const float botH = 86.0f;
            const float midH = std::max(140.0f, g.win.y + winH - botH - midY - 6.0f);
            const float leftW = std::floor((winW - 36.0f) * 0.43f);
            const float rightW = (winW - 36.0f) - leftW;
            g.wordPanel = SDL_FRect{g.win.x + 14.0f, midY, leftW, midH};
            g.statusPanel = SDL_FRect{g.wordPanel.x + leftW + 8.0f, midY, rightW, midH};

            // Parse rows by prefix ("t:", "s:", "d:", "e", "r:")
            std::vector<int> partBuckets[3];
            for (int i = 0; i < static_cast<int>(pw.rows.size()); ++i) {
                const auto& r = pw.rows[static_cast<std::size_t>(i)];
                auto extractWord = [](const std::string& val) {
                    const auto pos = val.find(" - ");
                    return pos == std::string::npos ? val : val.substr(0, pos);
                };
                if (r.action.rfind("t:", 0) == 0 || r.label.find("Theme") != std::string::npos) {
                    partBuckets[0].push_back(i);
                    if (r.label.rfind("> ", 0) == 0) { g.partPickedRow[0] = i; g.partWords[0] = extractWord(r.value); }
                } else if (r.action.rfind("s:", 0) == 0 || r.label.find("Shape") != std::string::npos) {
                    partBuckets[1].push_back(i);
                    if (r.label.rfind("> ", 0) == 0) { g.partPickedRow[1] = i; g.partWords[1] = extractWord(r.value); }
                } else if (r.action.rfind("d:", 0) == 0 || r.label.find("Danger") != std::string::npos) {
                    partBuckets[2].push_back(i);
                    if (r.label.rfind("> ", 0) == 0) { g.partPickedRow[2] = i; g.partWords[2] = extractWord(r.value); }
                } else if (r.action.rfind("q:", 0) == 0 && g.questRowIdx < 0) {
                    g.questRowIdx = i;
                } else if (r.action == "e") {
                    g.eventRowIdx = i;
                } else if (r.action.rfind("b:", 0) == 0 && g.bookmarkRowIdx < 0) {
                    g.bookmarkRowIdx = i;
                } else if (r.action.rfind("r:", 0) == 0 && g.recentRowIdx < 0) {
                    g.recentRowIdx = i;
                }
            }
            g.text = ui::parseGateWindowLines(pw.lines);
            bool filled[3] = {!g.partWords[0].empty(), !g.partWords[1].empty(), !g.partWords[2].empty()};
            g.helperText = ui::gateHelperText(g.text, gateActivePart, filled);

            const int activePart = std::clamp(gateActivePart, 0, 2);
            const auto& activeRows = partBuckets[activePart];
            const float listTop = g.wordPanel.y + 26.0f;
            const float listH = std::max(40.0f, g.wordPanel.h - 32.0f);
            constexpr float rowH = 38.0f;
            constexpr float rowGap = 4.0f;
            const float totalH = static_cast<float>(activeRows.size()) * (rowH + rowGap);
            g.scrollable = totalH > listH + 1.0f;
            g.maxScroll = g.scrollable ? std::max(0.0f, totalH - listH) : 0.0f;
            const float scrollClamped = std::clamp(gateWordScroll, 0.0f, g.maxScroll);
            const float scrollColW = g.scrollable ? 44.0f : 0.0f;
            g.wordClip = SDL_FRect{g.wordPanel.x + 6.0f, listTop, g.wordPanel.w - 12.0f - scrollColW, listH};
            if (g.scrollable) {
                g.wordScrollUp = SDL_FRect{g.wordPanel.x + g.wordPanel.w - 44.0f, listTop, 38.0f, 38.0f};
                g.wordScrollDn = SDL_FRect{g.wordPanel.x + g.wordPanel.w - 44.0f, listTop + listH - 38.0f, 38.0f, 38.0f};
            }
            for (std::size_t idx = 0; idx < activeRows.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap) - scrollClamped;
                const SDL_FRect rr{g.wordClip.x, ry, g.wordClip.w, rowH};
                if (rr.y + rr.h >= g.wordClip.y && rr.y <= g.wordClip.y + g.wordClip.h) {
                    g.wordRects.push_back(rr);
                    g.wordIndices.push_back(activeRows[idx]);
                }
            }

            // Bookmark, Event Gate & Recent quick rows at bottom of STATUS panel
            float quickY = g.statusPanel.y + g.statusPanel.h - 6.0f;
            if (g.recentRowIdx >= 0) {
                quickY -= 26.0f;
                g.recentRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
                quickY -= 3.0f;
            }
            if (g.eventRowIdx >= 0) {
                quickY -= 26.0f;
                g.eventRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
                quickY -= 3.0f;
            }
            if (g.bookmarkRowIdx >= 0) {
                quickY -= 26.0f;
                g.bookmarkRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
                quickY -= 3.0f;
            }
            if (g.questRowIdx >= 0) {
                quickY -= 26.0f;
                g.questRow = SDL_FRect{g.statusPanel.x + 8.0f, quickY, g.statusPanel.w - 16.0f, 24.0f};
            }

            // Footer buttons (up to 6: Gate In, Save/Unsave, Random, Share, Clear, Close)
            const int nBtns = std::min(6, static_cast<int>(pw.buttons.size()));
            if (nBtns > 0) {
                const float btnY = g.win.y + winH - 46.0f;
                const float btnGap = 6.0f;
                const float btnW = (winW - 28.0f - static_cast<float>(nBtns - 1) * btnGap) / static_cast<float>(nBtns);
                for (int bi = 0; bi < nBtns; ++bi) {
                    g.footerBtns.push_back(SDL_FRect{g.win.x + 14.0f + static_cast<float>(bi) * (btnW + btnGap), btnY, btnW, 38.0f});
                }
            }
            return g;
        
}

ForgeUiLayout AppContext::tf_layoutForgeUi(TickFrame& tf, const protocol::PluginWindowDto& pw) const {
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& btnY = tf.btnY; (void)btnY;

            ForgeUiLayout f;
            const float winW = std::min(760.0f, static_cast<float>(sw) - 20.0f);
            const float winH = std::min(440.0f, static_cast<float>(sh) - 20.0f);
            f.win = SDL_FRect{(static_cast<float>(sw) - winW) * 0.5f, (static_cast<float>(sh) - winH) * 0.5f, winW, winH};
            f.close = SDL_FRect{f.win.x + winW - 84.0f, f.win.y + 8.0f, 74.0f, 34.0f};

            const float bannerY = f.win.y + 46.0f;
            const float bannerH = 42.0f;
            const float midY = bannerY + bannerH + 8.0f;
            const float botH = 52.0f;
            const float midH = std::max(140.0f, f.win.y + winH - botH - midY - 6.0f);
            const float innerW = winW - 44.0f;
            const float w1 = std::floor(innerW * 0.35f);
            const float w2 = std::floor(innerW * 0.31f);
            const float w3 = innerW - w1 - w2;
            f.gearPanel = SDL_FRect{f.win.x + 14.0f, midY, w1, midH};
            f.typePanel = SDL_FRect{f.gearPanel.x + w1 + 8.0f, midY, w2, midH};
            f.matPanel = SDL_FRect{f.typePanel.x + w2 + 8.0f, midY, w3, midH};

            std::vector<int> gearRows;
            for (int i = 0; i < static_cast<int>(pw.rows.size()); ++i) {
                const auto& r = pw.rows[static_cast<std::size_t>(i)];
                if (r.action.rfind("g:", 0) == 0) gearRows.push_back(i);
                else if (r.action.rfind("t:", 0) == 0) f.typeIndices.push_back(i);
                else if (r.action.rfind("m:", 0) == 0) f.matIndices.push_back(i);
            }

            const float listTop = f.gearPanel.y + 26.0f;
            const float listH = std::max(40.0f, f.gearPanel.h - 32.0f);
            constexpr float rowH = 38.0f;
            constexpr float rowGap = 4.0f;
            const float totalH = static_cast<float>(gearRows.size()) * (rowH + rowGap);
            f.scrollable = totalH > listH + 1.0f;
            f.maxScroll = f.scrollable ? std::max(0.0f, totalH - listH) : 0.0f;
            const float sc = std::clamp(forgeGearScroll, 0.0f, f.maxScroll);
            const float scrollColW = f.scrollable ? 40.0f : 0.0f;
            f.gearClip = SDL_FRect{f.gearPanel.x + 6.0f, listTop, f.gearPanel.w - 12.0f - scrollColW, listH};
            if (f.scrollable) {
                f.gearScrollUp = SDL_FRect{f.gearPanel.x + f.gearPanel.w - 40.0f, listTop, 34.0f, 34.0f};
                f.gearScrollDn = SDL_FRect{f.gearPanel.x + f.gearPanel.w - 40.0f, listTop + listH - 34.0f, 34.0f, 34.0f};
            }
            for (std::size_t idx = 0; idx < gearRows.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap) - sc;
                const SDL_FRect rr{f.gearClip.x, ry, f.gearClip.w, rowH};
                if (rr.y + rr.h >= f.gearClip.y && rr.y <= f.gearClip.y + f.gearClip.h) {
                    f.gearRects.push_back(rr);
                    f.gearIndices.push_back(gearRows[idx]);
                }
            }
            for (std::size_t idx = 0; idx < f.typeIndices.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap);
                f.typeRects.push_back(SDL_FRect{f.typePanel.x + 6.0f, ry, f.typePanel.w - 12.0f, rowH});
            }
            for (std::size_t idx = 0; idx < f.matIndices.size(); ++idx) {
                const float ry = listTop + static_cast<float>(idx) * (rowH + rowGap);
                f.matRects.push_back(SDL_FRect{f.matPanel.x + 6.0f, ry, f.matPanel.w - 12.0f, rowH});
            }

            const int nBtns = std::min(4, static_cast<int>(pw.buttons.size()));
            if (nBtns > 0) {
                const float btnY = f.win.y + winH - 46.0f;
                const float btnGap = 8.0f;
                const float btnW = (winW - 28.0f - static_cast<float>(nBtns - 1) * btnGap) / static_cast<float>(nBtns);
                for (int bi = 0; bi < nBtns; ++bi) {
                    f.footerBtns.push_back(SDL_FRect{f.win.x + 14.0f + static_cast<float>(bi) * (btnW + btnGap), btnY, btnW, 38.0f});
                }
            }
            return f;
        
}

std::vector<const world::RecipeSummary*> AppContext::tf_filteredRecipes(TickFrame& tf) const {


            std::vector<const world::RecipeSummary*> out;
            const std::string& st = worldState.activeCraftingStation;
            for (const auto& [_, r] : recipeCatalog) {
                if (st.empty() || st == "ANYWHERE" || r.stationType == st || r.stationType == "ANYWHERE") {
                    out.push_back(&r);
                }
            }
            std::sort(out.begin(), out.end(), [](const auto* a, const auto* b) { return a->id < b->id; });
            return out;
        
}

void AppContext::tf_wrapTipLines(TickFrame& tf, const std::string& text, std::vector<HoverTipLine>& out, Uint8 r, Uint8 g, Uint8 b, std::size_t maxChars, int maxLines) const {


                std::size_t pos = 0;
                int count = 0;
                while (pos < text.size() && count < maxLines) {
                    std::size_t end = std::min(text.size(), pos + maxChars);
                    if (end < text.size()) {
                        const std::size_t sp = text.rfind(' ', end);
                        if (sp != std::string::npos && sp > pos) end = sp;
                    }
                    out.push_back({text.substr(pos, end - pos), r, g, b});
                    pos = (end < text.size() && text[end] == ' ') ? (end + 1) : end;
                    ++count;
                }
            
}

void AppContext::tf_populateItemTip(TickFrame& tf, const world::ItemSummary& def, const protocol::InventorySlot* inst, int priceOverride, bool compareEquipped) const {
    auto& hoverTip = tf.hoverTip; (void)hoverTip;

                hoverTip.active = true;
                hoverTip.lines.clear();
                hoverTip.title = def.name + (inst && inst->plus > 0 ? (" +" + std::to_string(inst->plus)) : "");
                const int showPrice = (priceOverride > 0) ? priceOverride : def.price;
                hoverTip.subtitle = (def.type.empty() ? tr("Item") : def.type) + "  |  " + std::to_string(showPrice) + " " + currencyName;
                if (inst && !inst->rarity.empty() && inst->rarity != "normal" && inst->rarity != "common") {
                    std::string rLabel = inst->rarity;
                    rLabel[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(rLabel[0])));
                    Uint8 rr = 229, rg = 231, rb = 235;
                    if (inst->rarity == "refined" || inst->rarity == "magic") { rr = 96; rg = 165; rb = 250; }
                    else if (inst->rarity == "rare" || inst->rarity == "super" || inst->rarity == "legendary") { rr = 250; rg = 204; rb = 21; }
                    else if (inst->rarity == "relic") { rr = 251; rg = 146; rb = 60; }
                    hoverTip.lines.push_back({trf("Quality: {rLabel}", {{"rLabel", rLabel}}), rr, rg, rb});
                }
                if (inst && !inst->sockets.empty()) {
                    std::string sNames;
                    for (std::size_t si = 0; si < inst->sockets.size(); ++si) {
                        if (si > 0) sNames += ", ";
                        const int gid = inst->sockets[si];
                        if (gid > 0) {
                            auto git = itemCatalog.find(gid);
                            sNames += (git != itemCatalog.end()) ? git->second.name : (trf("Mod #{gid}", {{"gid", std::to_string(gid)}}));
                        } else {
                            sNames += tr("Empty");
                        }
                    }
                    hoverTip.lines.push_back({trf("Sockets: {sNames}", {{"sNames", sNames}}), 192, 132, 252});
                }
                int atk = def.attackDamage;
                int arm = def.armorDefense;
                for (const auto& fa : def.fixedAffixes) {
                    if (fa.stat == "ATTACK_DAMAGE") atk += fa.value;
                    else if (fa.stat == "ARMOR_DEFENSE") arm += fa.value;
                }
                if (inst) {
                    for (const auto& ra : inst->affixes) {
                        if (ra.stat == "ATTACK_DAMAGE") atk += ra.value;
                        else if (ra.stat == "ARMOR_DEFENSE") arm += ra.value;
                    }
                }
                int eqAtk = 0, eqArm = 0;
                bool hasEqMatch = false;
                bool slotIsEquip = false;
                if (compareEquipped) {
                    std::string cmpSlot = def.equipSlot;
                    if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                    if (!cmpSlot.empty()) {
                        slotIsEquip = true;
                        auto eqIt = worldState.equipped.find(cmpSlot);
                        if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") {
                            eqIt = worldState.equipped.find("WEAPON");
                        }
                        if (eqIt != worldState.equipped.end() && eqIt->second.itemId > 0) {
                            if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                                hasEqMatch = true;
                                eqAtk = eqDefIt->second.attackDamage;
                                eqArm = eqDefIt->second.armorDefense;
                                for (const auto& fa : eqDefIt->second.fixedAffixes) {
                                    if (fa.stat == "ATTACK_DAMAGE") eqAtk += fa.value;
                                    else if (fa.stat == "ARMOR_DEFENSE") eqArm += fa.value;
                                }
                                for (const auto& ra : eqIt->second.affixes) {
                                    if (ra.stat == "ATTACK_DAMAGE") eqAtk += ra.value;
                                    else if (ra.stat == "ARMOR_DEFENSE") eqArm += ra.value;
                                }
                            }
                        }
                    }
                    if (slotIsEquip) {
                        if (!hasEqMatch) {
                            hoverTip.lines.push_back({tr("EMPTY SLOT (Upgrade)"), 103, 232, 249});
                        } else {
                            const int scoreDiff = (atk - eqAtk) + (arm - eqArm);
                            if (scoreDiff > 0) hoverTip.lines.push_back({tr("UPGRADE vs equipped"), 120, 245, 145});
                            else if (scoreDiff < 0) hoverTip.lines.push_back({tr("DOWNGRADE vs equipped"), 255, 120, 120});
                            else hoverTip.lines.push_back({tr("EVEN vs equipped"), 200, 215, 238});
                        }
                    }
                }
                if (atk > 0 || (hasEqMatch && eqAtk > 0)) {
                    std::string s = trf("ATK {atk}", {{"atk", std::to_string(atk)}});
                    Uint8 sr = 235, sg = 240, sb = 250;
                    if (hasEqMatch && atk != eqAtk) {
                        const int d = atk - eqAtk;
                        s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                        sr = (d > 0) ? 120 : 255;
                        sg = (d > 0) ? 245 : 120;
                        sb = (d > 0) ? 145 : 120;
                    }
                    hoverTip.lines.push_back({s, sr, sg, sb});
                }
                if (arm > 0 || (hasEqMatch && eqArm > 0)) {
                    std::string s = trf("DEF {arm}", {{"arm", std::to_string(arm)}});
                    Uint8 sr = 235, sg = 240, sb = 250;
                    if (hasEqMatch && arm != eqArm) {
                        const int d = arm - eqArm;
                        s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                        sr = (d > 0) ? 120 : 255;
                        sg = (d > 0) ? 245 : 120;
                        sb = (d > 0) ? 145 : 120;
                    }
                    hoverTip.lines.push_back({s, sr, sg, sb});
                }
                auto upStr = [](std::string s) {
                    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    return s;
                };
                for (const auto& [ak, av] : def.attributeBonuses) {
                    if (av != 0) hoverTip.lines.push_back({(av > 0 ? "+" : "") + std::to_string(av) + " " + upStr(ak), 150, 220, 255});
                }
                for (const auto& [vk, vv] : def.vitalMaxBonuses) {
                    if (vv != 0) hoverTip.lines.push_back({trf("{vv}{vv2} Max {vk}", {{"vv", (vv > 0 ? "+" : "")}, {"vv2", std::to_string(vv)}, {"vk", upStr(vk)}}), 150, 240, 195});
                }
                auto fmtAffix = [&](const std::string& stat, const std::string& statId, int value) -> std::string {
                    const std::string sign = value > 0 ? "+" : "";
                    auto pctBp = [](int bp) { const int whole = bp / 100, frac = std::abs(bp % 100) / 10; return std::to_string(whole) + (frac ? "." + std::to_string(frac) : ""); };
                    if (stat == "CRIT_CHANCE_BP") return sign + pctBp(value) + "% Crit";
                    if (stat == "DODGE_CHANCE_BP") return sign + pctBp(value) + "% Dodge";
                    if (stat == "LIFE_LEECH_PERCENT") return sign + std::to_string(value) + "% Life Leech";
                    if (stat == "MAGIC_FIND_PERCENT") return sign + std::to_string(value) + "% Magic Find";
                    if (stat == "ATTRIBUTE") return sign + std::to_string(value) + " " + upStr(statId);
                    if (stat == "VITAL_MAX") return trf("{sign}{value} Max {statId}", {{"sign", sign}, {"value", std::to_string(value)}, {"statId", upStr(statId)}});
                    return "";
                };
                for (const auto& fa : def.fixedAffixes) {
                    const std::string ln = fmtAffix(fa.stat, fa.statId, fa.value);
                    if (!ln.empty()) hoverTip.lines.push_back({ln, 253, 186, 116});
                }
                if (inst) {
                    for (const auto& ra : inst->affixes) {
                        const std::string ln = fmtAffix(ra.stat, ra.statId, ra.value);
                        if (!ln.empty()) hoverTip.lines.push_back({ln, 125, 211, 252});
                    }
                }
                if (!def.description.empty()) tf_wrapTipLines(tf, def.description, hoverTip.lines, 200, 215, 238);
            
}
