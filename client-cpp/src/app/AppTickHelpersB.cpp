#include "app/TickFrame.hpp"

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
                hoverTip.subtitle = itemtext::kindLabel(def) + "  |  " + std::to_string(showPrice) + " " + currencyName;
                if (inst) {
                    const auto rs = itemtext::rarityStyle(*this, inst->rarity);
                    if (!rs.plain) hoverTip.lines.push_back({trf("Quality: {rLabel}", {{"rLabel", rs.label}}), rs.r, rs.g, rs.b});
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
                const protocol::InventorySlot plain;
                const auto& stack = inst ? *inst : plain;
                const auto totals = world::gearTotals(game, def, stack);
                const int atk = totals.attack, arm = totals.defense;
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
                                const auto worn = world::gearTotals(game, eqDefIt->second, eqIt->second);
                                eqAtk = worn.attack;
                                eqArm = worn.defense;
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
                if (const std::string up = itemtext::plusLine(totals, stack.plus); !up.empty()) hoverTip.lines.push_back({up, 250, 215, 130});
                for (const auto& [ak, base] : def.attributeBonuses) {
                    const int av = world::gearBonus(game, base, stack);
                    if (av != 0) hoverTip.lines.push_back({(av > 0 ? "+" : "") + std::to_string(av) + " " + itemtext::attributeName(*this, ak), 150, 220, 255});
                }
                for (const auto& [vk, base] : def.vitalMaxBonuses) {
                    const int vv = world::gearBonus(game, base, stack);
                    if (vv != 0) hoverTip.lines.push_back({trf("{vv}{vv2} Max {vk}", {{"vv", (vv > 0 ? "+" : "")}, {"vv2", std::to_string(vv)}, {"vk", itemtext::vitalName(*this, vk)}}), 150, 240, 195});
                }
                auto fmtAffix = [&](const std::string& stat, const std::string& statId, int value) -> std::string {
                    const std::string sign = value > 0 ? "+" : "";
                    auto pctBp = [](int bp) { const int whole = bp / 100, frac = std::abs(bp % 100) / 10; return std::to_string(whole) + (frac ? "." + std::to_string(frac) : ""); };
                    if (stat == "CRIT_CHANCE_BP") return sign + pctBp(value) + "% Crit";
                    if (stat == "DODGE_CHANCE_BP") return sign + pctBp(value) + "% Dodge";
                    if (stat == "LIFE_LEECH_PERCENT") return sign + std::to_string(value) + "% Life Leech";
                    if (stat == "MAGIC_FIND_PERCENT") return sign + std::to_string(value) + "% Magic Find";
                    if (stat == "ATTRIBUTE") return sign + std::to_string(value) + " " + itemtext::attributeName(*this, statId);
                    if (stat == "VITAL_MAX") return trf("{sign}{value} Max {statId}", {{"sign", sign}, {"value", std::to_string(value)}, {"statId", itemtext::vitalName(*this, statId)}});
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
                if (def.levelReq > 1) {
                    const bool ok = worldState.localLevel >= def.levelReq;
                    hoverTip.lines.push_back({trf("Req Lv.{levelReq}", {{"levelReq", std::to_string(def.levelReq)}}), ok ? Uint8(165) : Uint8(255), ok ? Uint8(220) : Uint8(115), ok ? Uint8(175) : Uint8(115)});
                }
                for (const auto& hint : itemtext::useHints(*this, def)) tf_wrapTipLines(tf, hint, hoverTip.lines, 250, 222, 150);
                if (!def.description.empty()) tf_wrapTipLines(tf, def.description, hoverTip.lines, 200, 215, 238, 34, 6);
            
}
