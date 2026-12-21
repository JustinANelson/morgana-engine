#include "app/TickFrame.hpp"

void AppContext::tickRenderShop(TickFrame& tf) {
    auto& sh = tf.sh; (void)sh;
    auto& invRect = tf.invRect; (void)invRect;
    auto& longPressTipReady = tf.longPressTipReady; (void)longPressTipReady;

            if (inventoryOpen) {
                int touchInvHoldSlot = -1;
                if (longPressTipReady) {
                    const float gridX = invRect.x + 16.0f;
                    const float gridY = invRect.y + 40.0f;
                    for (int i = 0; i < 20; ++i) {
                        const int col = i % 5;
                        const int row = i / 5;
                        const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                        if (pointInRect(touchHoldX, touchHoldY, slotRect)) {
                            touchInvHoldSlot = invPage * 20 + i;
                            break;
                        }
                    }
                }
                const int tipSlotIdx = (hoveredInvSlot >= 0) ? hoveredInvSlot : ((touchInvHoldSlot >= 0) ? touchInvHoldSlot : selectedInvSlot);
                if (tipSlotIdx >= 0 && tipSlotIdx < static_cast<int>(worldState.inventorySlots.size()) &&
                    worldState.inventorySlots[static_cast<std::size_t>(tipSlotIdx)].has_value()) {
                    const auto& tipSlot = *worldState.inventorySlots[static_cast<std::size_t>(tipSlotIdx)];
                    const auto tipIt = itemCatalog.find(tipSlot.itemId);
                    if (tipIt != itemCatalog.end()) {
                        const auto& def = tipIt->second;
                        std::string tipTitle = def.name;
                        if (tipSlot.plus > 0) tipTitle += " +" + std::to_string(tipSlot.plus);

                        // Resolve comparison item currently equipped in matching slot
                        int eqAtk = 0, eqDef = 0;
                        bool hasEquippedMatch = false;
                        std::string cmpSlot = def.equipSlot;
                        if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                        if (!cmpSlot.empty()) {
                            auto eqIt = worldState.equipped.find(cmpSlot);
                            if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") {
                                eqIt = worldState.equipped.find("WEAPON");
                            }
                            auto totalAtk = [](const world::ItemSummary& d, const protocol::InventorySlot& sl) {
                                int v = d.attackDamage;
                                for (const auto& fa : d.fixedAffixes) if (fa.stat == "ATTACK_DAMAGE") v += fa.value;
                                for (const auto& ra : sl.affixes) if (ra.stat == "ATTACK_DAMAGE") v += ra.value;
                                return v;
                            };
                            auto totalDef = [](const world::ItemSummary& d, const protocol::InventorySlot& sl) {
                                int v = d.armorDefense;
                                for (const auto& fa : d.fixedAffixes) if (fa.stat == "ARMOR_DEFENSE") v += fa.value;
                                for (const auto& ra : sl.affixes) if (ra.stat == "ARMOR_DEFENSE") v += ra.value;
                                return v;
                            };
                            if (eqIt != worldState.equipped.end() && eqIt->second.itemId > 0) {
                                if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                                    eqAtk = totalAtk(eqDefIt->second, eqIt->second);
                                    eqDef = totalDef(eqDefIt->second, eqIt->second);
                                    hasEquippedMatch = true;
                                }
                            }
                        }

                        struct StatLine { std::string text; Uint8 r; Uint8 g; Uint8 b; };
                        std::vector<StatLine> statLines;
                        if (!tipSlot.rarity.empty() && tipSlot.rarity != "normal" && tipSlot.rarity != "common") {
                            std::string rLabel = tipSlot.rarity;
                            rLabel[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(rLabel[0])));
                            Uint8 rr = 229, rg = 231, rb = 235;
                            if (tipSlot.rarity == "refined" || tipSlot.rarity == "magic") { rr = 96; rg = 165; rb = 250; }
                            else if (tipSlot.rarity == "rare" || tipSlot.rarity == "super" || tipSlot.rarity == "legendary") { rr = 250; rg = 204; rb = 21; }
                            else if (tipSlot.rarity == "relic") { rr = 251; rg = 146; rb = 60; }
                            else if (tipSlot.rarity == "unique" || tipSlot.rarity == "epic") { rr = 192; rg = 132; rb = 252; }
                            else if (tipSlot.rarity == "elite") { rr = 239; rg = 68; rb = 68; }
                            statLines.push_back({trf("Quality: {rLabel}", {{"rLabel", rLabel}}), rr, rg, rb});
                        }
                        if (tipSlot.compositionPoints > 0) {
                            statLines.push_back({trf("Comp: {compositionPoints} pts", {{"compositionPoints", std::to_string(tipSlot.compositionPoints)}}), 140, 235, 255});
                        }
                        if (!tipSlot.sockets.empty()) {
                            int filled = 0;
                            std::string sockNames;
                            for (std::size_t si = 0; si < tipSlot.sockets.size(); ++si) {
                                if (si > 0) sockNames += ", ";
                                const int gid = tipSlot.sockets[si];
                                if (gid > 0) {
                                    ++filled;
                                    auto git = itemCatalog.find(gid);
                                    sockNames += (git != itemCatalog.end()) ? git->second.name : (trf("Gem #{gid}", {{"gid", std::to_string(gid)}}));
                                } else {
                                    sockNames += tr("Empty");
                                }
                            }
                            statLines.push_back({trf("Sockets {filled}/{sockets}: {sockNames}", {{"filled", std::to_string(filled)}, {"sockets", std::to_string(tipSlot.sockets.size())}, {"sockNames", sockNames}}), 250, 215, 130});
                        }
                        if (def.levelReq > 1) {
                            const bool ok = worldState.localLevel >= def.levelReq;
                            statLines.push_back({trf("Req Lv.{levelReq}", {{"levelReq", std::to_string(def.levelReq)}}), ok ? Uint8(165) : Uint8(255), ok ? Uint8(220) : Uint8(115), ok ? Uint8(175) : Uint8(115)});
                        }
                        if (isEquippableItem(def) && !classReqSatisfied(def)) {
                            statLines.push_back({tr("Cannot equip (Class)"), 255, 115, 115});
                        }
                        int itemAtk = def.attackDamage;
                        int itemDef = def.armorDefense;
                        for (const auto& fa : def.fixedAffixes) {
                            if (fa.stat == "ATTACK_DAMAGE") itemAtk += fa.value;
                            else if (fa.stat == "ARMOR_DEFENSE") itemDef += fa.value;
                        }
                        for (const auto& ra : tipSlot.affixes) {
                            if (ra.stat == "ATTACK_DAMAGE") itemAtk += ra.value;
                            else if (ra.stat == "ARMOR_DEFENSE") itemDef += ra.value;
                        }
                        if (itemAtk > 0 || (hasEquippedMatch && eqAtk > 0)) {
                            std::string s = trf("ATK {itemAtk}", {{"itemAtk", std::to_string(itemAtk)}});
                            Uint8 sr = 235, sg = 240, sb = 250;
                            if (hasEquippedMatch && itemAtk != eqAtk) {
                                const int d = itemAtk - eqAtk;
                                s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                                sr = (d > 0) ? (colorblindPalette ? 96 : 120) : (colorblindPalette ? 245 : 255);
                                sg = (d > 0) ? (colorblindPalette ? 205 : 245) : (colorblindPalette ? 140 : 120);
                                sb = (d > 0) ? (colorblindPalette ? 255 : 145) : (colorblindPalette ? 40 : 120);
                            }
                            statLines.push_back({s, sr, sg, sb});
                        }
                        if (itemDef > 0 || (hasEquippedMatch && eqDef > 0)) {
                            std::string s = trf("DEF {itemDef}", {{"itemDef", std::to_string(itemDef)}});
                            Uint8 sr = 235, sg = 240, sb = 250;
                            if (hasEquippedMatch && itemDef != eqDef) {
                                const int d = itemDef - eqDef;
                                s += (d > 0 ? " (+" : " (") + std::to_string(d) + ")";
                                sr = (d > 0) ? (colorblindPalette ? 96 : 120) : (colorblindPalette ? 245 : 255);
                                sg = (d > 0) ? (colorblindPalette ? 205 : 245) : (colorblindPalette ? 140 : 120);
                                sb = (d > 0) ? (colorblindPalette ? 255 : 145) : (colorblindPalette ? 40 : 120);
                            }
                            statLines.push_back({s, sr, sg, sb});
                        }
                        auto upperId = [](std::string s) {
                            for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                            return s;
                        };
                        for (const auto& [ak, av] : def.attributeBonuses) {
                            if (av == 0) continue;
                            statLines.push_back({(av > 0 ? "+" : "") + std::to_string(av) + " " + upperId(ak), 150, 220, 255});
                        }
                        for (const auto& [vk, vv] : def.vitalMaxBonuses) {
                            if (vv == 0) continue;
                            statLines.push_back({trf("{vv}{vv2} Max {vk}", {{"vv", (vv > 0 ? "+" : "")}, {"vv2", std::to_string(vv)}, {"vk", upperId(vk)}}), 150, 240, 195});
                        }
                        if (def.unique) statLines.push_back({tr("Boss Unique (no sockets)"), 251, 146, 60});
                        auto formatAffix = [&](const std::string& stat, const std::string& statId, int value) -> std::string {
                            const std::string sign = value > 0 ? "+" : "";
                            auto pctBp = [](int bp) { const int whole = bp / 100, frac = std::abs(bp % 100) / 10; return std::to_string(whole) + (frac ? "." + std::to_string(frac) : ""); };
                            if (stat == "CRIT_CHANCE_BP") return sign + pctBp(value) + "% Crit";
                            if (stat == "DODGE_CHANCE_BP") return sign + pctBp(value) + "% Dodge";
                            if (stat == "LIFE_LEECH_PERCENT") return sign + std::to_string(value) + "% Life Leech";
                            if (stat == "MAGIC_FIND_PERCENT") return sign + std::to_string(value) + "% Magic Find";
                            if (stat == "ATTRIBUTE") return sign + std::to_string(value) + " " + upperId(statId);
                            if (stat == "VITAL_MAX") return trf("{sign}{value} Max {statId}", {{"sign", sign}, {"value", std::to_string(value)}, {"statId", upperId(statId)}});
                            if (stat == "ATTACK_DAMAGE") return trf("{sign}{value} ATK", {{"sign", sign}, {"value", std::to_string(value)}});
                            if (stat == "ARMOR_DEFENSE") return trf("{sign}{value} DEF", {{"sign", sign}, {"value", std::to_string(value)}});
                            return "";
                        };
                        for (const auto& fa : def.fixedAffixes) {
                            const std::string line = formatAffix(fa.stat, fa.statId, fa.value);
                            if (!line.empty()) statLines.push_back({line, 253, 186, 116});
                        }
                        for (const auto& ra : tipSlot.affixes) {
                            const std::string line = formatAffix(ra.stat, ra.statId, ra.value);
                            if (!line.empty()) statLines.push_back({line, 125, 211, 252});
                        }

                        std::vector<std::string> descLines;
                        if (!def.description.empty()) {
                            std::size_t pos = 0;
                            while (pos < def.description.size() && descLines.size() < 3) {
                                std::size_t end = std::min(def.description.size(), pos + 32);
                                if (end < def.description.size()) {
                                    const std::size_t sp = def.description.rfind(' ', end);
                                    if (sp != std::string::npos && sp > pos) end = sp;
                                }
                                descLines.push_back(def.description.substr(pos, end - pos));
                                pos = (end < def.description.size() && def.description[end] == ' ') ? (end + 1) : end;
                            }
                        }
                        const float tipW = 236.0f;
                        const float tipH = 54.0f + static_cast<float>(statLines.size() + descLines.size()) * 14.0f;
                        const float tipX = std::max(10.0f, invRect.x - tipW - 8.0f);
                        const float tipY = std::clamp(invRect.y + 34.0f, 10.0f, static_cast<float>(sh) - tipH - 10.0f);
                        drawPanel(renderer, SDL_FRect{tipX, tipY, tipW, tipH}, 12, 16, 26, 244);
                        SDL_SetRenderDrawColor(renderer, 250, 218, 120, 255);
                        drawScaledDebugText(renderer, tipX + 10.0f, tipY + 10.0f, 1.0f, tipTitle);
                        SDL_SetRenderDrawColor(renderer, 155, 185, 225, 255);
                        drawScaledDebugText(renderer, tipX + 10.0f, tipY + 26.0f, 1.0f,
                                            (def.type.empty() ? tr("Item") : def.type) + "  |  " + std::to_string(def.price) + " " + currencyName);
                        float dy = tipY + 42.0f;
                        for (const auto& sl : statLines) {
                            SDL_SetRenderDrawColor(renderer, sl.r, sl.g, sl.b, 255);
                            drawScaledDebugText(renderer, tipX + 10.0f, dy, 1.0f, sl.text);
                            dy += 14.0f;
                        }
                        SDL_SetRenderDrawColor(renderer, 214, 224, 240, 255);
                        for (const auto& dl : descLines) {
                            drawScaledDebugText(renderer, tipX + 10.0f, dy, 1.0f, dl);
                            dy += 14.0f;
                        }
                    }
                }
            }

}
