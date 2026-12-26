#include "app/TickFrame.hpp"

void AppContext::tickRenderInvChar(TickFrame& tf) {
    auto& invRect = tf.invRect; (void)invRect;
    auto& invCloseRect = tf.invCloseRect; (void)invCloseRect;
    auto& invSortRect = tf.invSortRect; (void)invSortRect;
    auto& totalInvPages = tf.totalInvPages; (void)totalInvPages;
    auto& invPrevPageRect = tf.invPrevPageRect; (void)invPrevPageRect;
    auto& invNextPageRect = tf.invNextPageRect; (void)invNextPageRect;
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& bankOpen = tf.bankOpen; (void)bankOpen;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
    auto& invActionSplit = tf.invActionSplit; (void)invActionSplit;
    auto& invUseRect = tf.invUseRect; (void)invUseRect;
    auto& invSellRect = tf.invSellRect; (void)invSellRect;
    auto& invComposeRect = tf.invComposeRect; (void)invComposeRect;
    auto& invDropRect = tf.invDropRect; (void)invDropRect;
    auto& charRect = tf.charRect; (void)charRect;
    auto& charCloseRect = tf.charCloseRect; (void)charCloseRect;
    auto& charUnequipRect = tf.charUnequipRect; (void)charUnequipRect;
    auto& hoverTip = tf.hoverTip; (void)hoverTip;

            // Right-side Inventory Panel
            if (inventoryOpen) {
                drawWindowPanel(renderer, invRect, 248);
                drawModalHeader(renderer, invRect, totalInvPages > 1 ? tr("Bag") : tr("Inventory"), invCloseRect);
                if (totalInvPages > 1) {
                    drawPanel(renderer, invPrevPageRect, 28, 40, 62, 235);
                    SDL_SetRenderDrawColor(renderer, 200, 230, 255, 255);
                    drawScaledDebugText(renderer, invPrevPageRect.x + 6.0f, invPrevPageRect.y + 8.0f, 1.0f, "<");
                    const std::string pgTxt = std::to_string(invPage + 1) + "/" + std::to_string(totalInvPages);
                    SDL_SetRenderDrawColor(renderer, 175, 215, 240, 255);
                    drawScaledDebugText(renderer, (invPrevPageRect.x + invPrevPageRect.w + invNextPageRect.x - measureUiText(pgTxt) * 0.9f) * 0.5f, invRect.y + 15.0f, 0.9f, pgTxt);
                    drawPanel(renderer, invNextPageRect, 28, 40, 62, 235);
                    SDL_SetRenderDrawColor(renderer, 200, 230, 255, 255);
                    drawScaledDebugText(renderer, invNextPageRect.x + 6.0f, invNextPageRect.y + 8.0f, 1.0f, ">");
                }
                drawPanel(renderer, invSortRect, 34, 52, 82, 235);
                SDL_SetRenderDrawColor(renderer, 220, 235, 255, 255);
                if (gamepadActive) {
                    const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                    drawScaledDebugText(renderer, invSortRect.x + 5.0f, invSortRect.y + 8.0f, 0.85f, trf("{north}:Srt", {{"north", std::string(gl.north)}}));
                } else {
                    drawScaledDebugText(renderer, invSortRect.x + (invSortRect.w - measureUiText(tr("Sort"))) * 0.5f, invSortRect.y + 8.0f, 1.0f, tr("Sort"));
                }

                const float gridX = invRect.x + 16.0f;
                const float gridY = invRect.y + 40.0f;
                auto equipScoreDelta = [&](const world::ItemSummary& def, const protocol::InventorySlot& slot, bool& outComparable) -> int {
                    outComparable = false;
                    std::string cmpSlot = def.equipSlot;
                    if (cmpSlot.empty() && def.type == "WEAPON") cmpSlot = "WEAPON";
                    if (cmpSlot.empty()) return 0;
                    outComparable = true;
                    int score = def.attackDamage + def.armorDefense;
                    for (const auto& fa : def.fixedAffixes) {
                        if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") score += fa.value;
                    }
                    for (const auto& ra : slot.affixes) {
                        if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") score += ra.value;
                    }
                    auto eqIt = worldState.equipped.find(cmpSlot);
                    if (eqIt == worldState.equipped.end() && cmpSlot == "MAIN_HAND") eqIt = worldState.equipped.find("WEAPON");
                    if (eqIt == worldState.equipped.end() || eqIt->second.itemId <= 0) return std::max(1, score);
                    if (auto eqDefIt = itemCatalog.find(eqIt->second.itemId); eqDefIt != itemCatalog.end()) {
                        int eqScore = eqDefIt->second.attackDamage + eqDefIt->second.armorDefense;
                        for (const auto& fa : eqDefIt->second.fixedAffixes) {
                            if (fa.stat == "ATTACK_DAMAGE" || fa.stat == "ARMOR_DEFENSE") eqScore += fa.value;
                        }
                        for (const auto& ra : eqIt->second.affixes) {
                            if (ra.stat == "ATTACK_DAMAGE" || ra.stat == "ARMOR_DEFENSE") eqScore += ra.value;
                        }
                        return score - eqScore;
                    }
                    return 0;
                };
                for (int i = 0; i < 20; ++i) {
                    const int slotIdx = invPage * 20 + i;
                    const int col = i % 5;
                    const int row = i / 5;
                    const SDL_FRect slotRect{gridX + col * 52.0f, gridY + row * 52.0f, 46.0f, 46.0f};
                    const bool sel = (slotIdx == selectedInvSlot);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && sel) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    if (slotIdx < static_cast<int>(worldState.inventorySlots.size()) &&
                        worldState.inventorySlots[static_cast<std::size_t>(slotIdx)].has_value()) {
                        const auto& slot = *worldState.inventorySlots[static_cast<std::size_t>(slotIdx)];
                        auto it = itemCatalog.find(slot.itemId);
                        const bool equippable = (it != itemCatalog.end()) && isEquippableItem(it->second);
                        const bool locked = equippable && !canLocalEquip(it->second);
                        if (locked) {
                            SDL_SetRenderDrawColor(renderer, 195, 58, 64, 220);
                            const SDL_FRect rb{slotRect.x + 2.0f, slotRect.y + 2.0f, slotRect.w - 4.0f, slotRect.h - 4.0f};
                            SDL_RenderRect(renderer, &rb);
                        } else if (const auto rs = itemtext::rarityStyle(*this, slot.rarity); !rs.plain) {
                            SDL_SetRenderDrawColor(renderer, rs.r, rs.g, rs.b, 210);
                            const SDL_FRect rRect{slotRect.x + 2.0f, slotRect.y + 2.0f, slotRect.w - 4.0f, slotRect.h - 4.0f};
                            SDL_RenderRect(renderer, &rRect);
                        }
                        if (it != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(it->second.iconId)) {
                                if (locked) {
                                    SDL_SetTextureColorMod(iconTex, 255, 130, 130);
                                    SDL_SetTextureAlphaMod(iconTex, 135);
                                }
                                SDL_FRect dst{slotRect.x + 5.0f, slotRect.y + 5.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                                if (locked) {
                                    SDL_SetTextureColorMod(iconTex, 255, 255, 255);
                                    SDL_SetTextureAlphaMod(iconTex, 255);
                                }
                            }
                        }
                        if (locked) {
                            SDL_SetRenderDrawColor(renderer, 255, 95, 95, 255);
                            drawScaledDebugText(renderer, slotRect.x + slotRect.w - 11.0f, slotRect.y + 3.0f, 0.9f, "X");
                        }
                        if (slot.amount > 1) {
                            SDL_SetRenderDrawColor(renderer, 255, 240, 170, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 34.0f, 1.0f, "x" + std::to_string(slot.amount));
                        }
                        if (slot.plus > 0) {
                            SDL_SetRenderDrawColor(renderer, 140, 235, 255, 255);
                            drawScaledDebugText(renderer, slotRect.x + 4.0f, slotRect.y + 4.0f, 1.0f, "+" + std::to_string(slot.plus));
                        }
                        if (!locked && equippable && it != itemCatalog.end()) {
                            bool cmpOk = false;
                            const int dScore = equipScoreDelta(it->second, slot, cmpOk);
                            if (cmpOk && dScore > 0) {
                                SDL_SetRenderDrawColor(renderer, 120, 245, 145, 255);
                                drawScaledDebugText(renderer, slotRect.x + slotRect.w - 11.0f, slotRect.y + 3.0f, 0.95f, "^");
                            }
                        }
                    }
                }

                if (selectedInvSlot >= 0 && selectedInvSlot < static_cast<int>(worldState.inventorySlots.size()) &&
                    worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)].has_value()) {
                    const auto& slot = *worldState.inventorySlots[static_cast<std::size_t>(selectedInvSlot)];
                    auto it = itemCatalog.find(slot.itemId);
                    const std::string itemName = (it != itemCatalog.end()) ? it->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(slot.itemId)}}));
                    const int price = (it != itemCatalog.end()) ? it->second.price : 0;
                    const bool lockedSel = (it != itemCatalog.end()) && isEquippableItem(it->second) && !canLocalEquip(it->second);
                    if (lockedSel) {
                        SDL_SetRenderDrawColor(renderer, 255, 130, 130, 255);
                        const std::string why = !classReqSatisfied(it->second) ? tr(" [Wrong Class]") : (trf(" [Req Lv {levelReq}]", {{"levelReq", std::to_string(it->second.levelReq)}}));
                        drawScaledDebugText(renderer, invRect.x + 14.0f, invRect.y + invRect.h - 66.0f, 1.0f, clipChars(itemName + why, 32));
                    } else {
                        SDL_SetRenderDrawColor(renderer, 235, 242, 255, 255);
                        drawScaledDebugText(renderer, invRect.x + 14.0f, invRect.y + invRect.h - 66.0f, 1.0f, clipChars(itemName, 26) + (price > 0 ? "  " + std::to_string(price) + " " + currencyName : ""));
                        if (it != itemCatalog.end() && isEquippableItem(it->second)) {
                            bool cmpOk = false;
                            const int dScore = equipScoreDelta(it->second, slot, cmpOk);
                            if (cmpOk) {
                                std::string cmpTag;
                                if (dScore > 0) {
                                    cmpTag = trf("[UPGRADE +{dScore}]", {{"dScore", std::to_string(dScore)}});
                                    SDL_SetRenderDrawColor(renderer, 120, 245, 145, 255);
                                } else if (dScore < 0) {
                                    cmpTag = trf("[DOWN {dScore}]", {{"dScore", std::to_string(dScore)}});
                                    SDL_SetRenderDrawColor(renderer, 255, 120, 120, 255);
                                } else {
                                    cmpTag = tr("[EVEN]");
                                    SDL_SetRenderDrawColor(renderer, 185, 200, 222, 255);
                                }
                                drawScaledDebugText(renderer, invRect.x + invRect.w - 14.0f - measureUiText(cmpTag), invRect.y + invRect.h - 66.0f, 1.0f, cmpTag);
                            }
                        }
                    }
                    const std::string useWord = it != itemCatalog.end() ? itemtext::actionLabel(it->second) : tr("Use");
                    if (!useWord.empty()) {
                        drawPanel(renderer, invUseRect, lockedSel ? 44 : 40, lockedSel ? 50 : 108, lockedSel ? 62 : 72, 245);
                        SDL_SetRenderDrawColor(renderer, lockedSel ? 150 : 240, lockedSel ? 160 : 255, lockedSel ? 175 : 245, 255);
                        const std::string word = gamepadActive ? std::string(core::glyphLabelsFor(effectiveGlyphFamily()).south) + ": " + useWord : useWord;
                        drawScaledDebugText(renderer, invUseRect.x + (invUseRect.w - measureUiText(word)) * 0.5f, invUseRect.y + 12.0f, 1.0f, word);
                    } else {
                        SDL_SetRenderDrawColor(renderer, 175, 192, 218, 255);
                        drawScaledDebugText(renderer, invUseRect.x + 2.0f, invUseRect.y + 14.0f, 0.9f, clipChars(it != itemCatalog.end() ? itemtext::kindLabel(it->second) : "", 12));
                    }
                    if (shopOpen || bankOpen || guildBankOpen) {
                        const bool dep = (bankOpen || guildBankOpen);
                        drawPanel(renderer, invSellRect, dep ? 46 : 138, dep ? 92 : 102, dep ? 148 : 34, 245);
                        SDL_SetRenderDrawColor(renderer, 255, 248, 220, 255);
                        if (gamepadActive) {
                            const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                            drawScaledDebugText(renderer, invSellRect.x + 6.0f, invSellRect.y + 12.0f, 0.86f, std::string(gl.west) + (dep ? tr(":Dep") : tr(":Sell")));
                        } else {
                            drawScaledDebugText(renderer, invSellRect.x + (dep ? 10.0f : 20.0f), invSellRect.y + 12.0f, 1.0f, dep ? tr("Deposit") : tr("Sell"));
                        }
                    } else if (game.gearComposition) {
                        const bool picking = (composeTargetSlot == selectedInvSlot);
                        drawPanel(renderer, invComposeRect, picking ? 148 : 56, picking ? 106 : 78, picking ? 34 : 134, 245);
                        SDL_SetRenderDrawColor(renderer, 255, 248, 220, 255);
                        drawScaledDebugText(renderer, invComposeRect.x + (invComposeRect.w - measureUiText(picking ? tr("Pick +1") : tr("Compose"))) * 0.5f, invComposeRect.y + 12.0f, 1.0f, picking ? tr("Pick +1") : tr("Compose"));
                    }
                    drawPanel(renderer, invDropRect, 118, 46, 52, 245);
                    SDL_SetRenderDrawColor(renderer, 255, 235, 235, 255);
                    if (gamepadActive && !invActionSplit) {
                        const auto gl = core::glyphLabelsFor(effectiveGlyphFamily());
                        drawScaledDebugText(renderer, invDropRect.x + 6.0f, invDropRect.y + 12.0f, 0.86f, trf("{west}:Drop", {{"west", std::string(gl.west)}}));
                    } else {
                        drawScaledDebugText(renderer, invDropRect.x + (invDropRect.w - measureUiText(tr("Drop"))) * 0.5f, invDropRect.y + 12.0f, 1.0f, tr("Drop"));
                    }
                }
                if (gamepadActive) {
                    const auto fam = effectiveGlyphFamily();
                    const auto gl = core::glyphLabelsFor(fam);
                    const char* itModLbl = core::GamepadMapping::buttonLabel(gamepadMapping.buttonFor(core::GamepadAction::ITEM_MOD), fam);
                    const std::string westTag = shopOpen ? tr(":Sell ") : ((bankOpen || guildBankOpen) ? tr(":Dep ") : tr(":Drop "));
                    const std::string hint = trf("{south}:Use {west}{westTag}{north}:Sort {itModLbl}+{lb}/{rb}:Pg", {{"south", std::string(gl.south)}, {"west", gl.west}, {"westTag", westTag}, {"north", gl.north}, {"itModLbl", itModLbl}, {"lb", gl.lb}, {"rb", gl.rb}});
                    SDL_SetRenderDrawColor(renderer, 175, 205, 235, 240);
                    drawScaledDebugText(renderer, invRect.x + 14.0f, invRect.y + invRect.h - 14.0f, 0.78f, hint);
                }
            }

            // Left-side Character & Equipment Sheet
            if (characterOpen) {
                drawWindowPanel(renderer, charRect, 248);
                drawModalHeader(renderer, charRect, tr("Character & Gear"), charCloseRect);

                int charAllocIdx = 0;
                const int attrCount = std::min(6, static_cast<int>(game.attributes.size()));
                for (int i = 0; i < attrCount; ++i) {
                    const auto& ad = game.attributes[static_cast<std::size_t>(i)];
                    const float ry = charRect.y + 44.0f + static_cast<float>(i) * 24.0f;
                    const int val = worldState.attributes.contains(ad.id) ? worldState.attributes.at(ad.id) : ad.base;
                    SDL_SetRenderDrawColor(renderer, 215, 228, 248, 255);
                    drawScaledDebugText(renderer, charRect.x + 14.0f, ry + 4.0f, 1.0f, (measureUiText(ad.name + ": " + std::to_string(val)) <= 106.0f ? ad.name : ad.shortName) + ": " + std::to_string(val));
                    if (selectedAttrId == ad.id) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 160);
                        SDL_RenderLine(renderer, charRect.x + 14.0f, ry + 18.0f, charRect.x + 116.0f, ry + 18.0f);
                    }
                    if (ad.allocatable && worldState.unspentStatPoints > 0) {
                        const SDL_FRect plusBtn{charRect.x + 122.0f, ry - 2.0f, 28.0f, 20.0f};
                        drawPanel(renderer, plusBtn, 40, 108, 72, 245);
                        if (gamepadActive && focusedCharIdx == charAllocIdx) {
                            SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                            SDL_RenderRect(renderer, &plusBtn);
                        }
                        SDL_SetRenderDrawColor(renderer, 240, 255, 240, 255);
                        drawScaledDebugText(renderer, plusBtn.x + 10.0f, plusBtn.y + 6.0f, 1.0f, "+");
                        ++charAllocIdx;
                    }
                    if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, SDL_FRect{charRect.x + 12.0f, ry - 2.0f, 138.0f, 22.0f})) {
                        hoverTip.active = true;
                        hoverTip.title = ad.name + " (" + ad.shortName + ")";
                        hoverTip.subtitle = trf("Current: {val} (Base {base})", {{"val", std::to_string(val)}, {"base", std::to_string(ad.base)}});
                        hoverTip.lines.clear();
                        std::string attrTip = ad.description.empty() ? tr("Character attribute.") : ad.description;
                        if (!ad.description.empty()) {}
                        else if (ad.id == "str") attrTip = tr("Increases melee Attack Power and Max HP.");
                        else if (ad.id == "agi") attrTip = tr("Increases Crit Chance, Dodge Chance, and Max Stamina.");
                        else if (ad.id == "int") attrTip = tr("Increases Spell Power, Max MP, and MP Regen.");
                        else if (ad.id == "vit") attrTip = tr("Increases Defense, Max HP, and HP Regen.");
                        tf_wrapTipLines(tf, attrTip, hoverTip.lines, 210, 224, 245);
                    }
                }
                const float ptsY = charRect.y + 48.0f + static_cast<float>(attrCount) * 24.0f;
                SDL_SetRenderDrawColor(renderer, 150, 225, 175, 255);
                drawScaledDebugText(renderer, charRect.x + 14.0f, ptsY, 1.0f, trf("Points: {unspentStatPoints}", {{"unspentStatPoints", std::to_string(worldState.unspentStatPoints)}}));
                {
                    const long long xpCur = worldState.localXp;
                    const long long xpNext = std::max(1LL, worldState.localXpToNext);
                    const float xpRatio = std::clamp(static_cast<float>(xpCur) / static_cast<float>(xpNext), 0.0f, 1.0f);
                    SDL_SetRenderDrawColor(renderer, 250, 215, 115, 255);
                    drawScaledDebugText(renderer, charRect.x + 14.0f, ptsY + 22.0f, 0.9f, trf("EXP {xpCur}/{xpNext}", {{"xpCur", std::to_string(xpCur)}, {"xpNext", std::to_string(xpNext)}}));
                    render::ui::drawStyledBar(renderer, SDL_FRect{charRect.x + 14.0f, ptsY + 37.0f, 134.0f, 8.0f}, xpRatio, 0.0f, 232, 178, 42, 240);
                }

                const float eqX = charRect.x + 162.0f;
                const float eqY = charRect.y + 42.0f;
                const auto eqSlots = activeEquipSlots();
                const int eqCount = std::min(12, static_cast<int>(eqSlots.size()));
                for (int i = 0; i < eqCount; ++i) {
                    const auto& es = eqSlots[static_cast<std::size_t>(i)];
                    const int col = i % 3;
                    const int row = i / 3;
                    const SDL_FRect slotRect{eqX + static_cast<float>(col) * 48.0f, eqY + static_cast<float>(row) * 48.0f, 44.0f, 44.0f};
                    const bool sel = (selectedEquipSlot == es.id);
                    drawPanel(renderer, slotRect, sel ? 48 : 20, sel ? 68 : 26, sel ? 102 : 42, 240);
                    if (gamepadActive && focusedCharIdx == charAllocIdx + i) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &slotRect);
                    }
                    auto eqIt = worldState.equipped.find(es.id);
                    if (eqIt != worldState.equipped.end()) {
                        if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
                            if (SDL_Texture* iconTex = assets->getIcon(itemIt->second.iconId)) {
                                SDL_FRect dst{slotRect.x + 4.0f, slotRect.y + 4.0f, 36.0f, 36.0f};
                                SDL_RenderTexture(renderer, iconTex, nullptr, &dst);
                            }
                            if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, slotRect)) {
                                tf_populateItemTip(tf, itemIt->second, &eqIt->second);
                            }
                        }
                    } else {
                        SDL_SetRenderDrawColor(renderer, 115, 130, 158, 255);
                        drawScaledDebugText(renderer, slotRect.x + 9.0f, slotRect.y + 18.0f, 1.0f, clipChars(es.label, 3));
                        if (!touchControlsVisible && pointInRect(lastMouseX, lastMouseY, slotRect)) {
                            hoverTip.active = true;
                            hoverTip.title = trf("{es} Slot", {{"es", es.label}});
                            hoverTip.subtitle = tr("Empty");
                            hoverTip.lines.clear();
                            tf_wrapTipLines(tf, tr("Equip gear for this slot from your Bag [I]."), hoverTip.lines, 200, 215, 238);
                        }
                    }
                }

                {
                    // What the selected attribute does, or what the selected worn item gives.
                    std::string info;
                    if (const auto eqIt = worldState.equipped.find(selectedEquipSlot); !selectedEquipSlot.empty() && eqIt != worldState.equipped.end()) {
                        if (const auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
                            const auto& worn = eqIt->second;
                            info = itemtext::shortFact(*this, itemIt->second, &worn);
                            std::map<std::string, int> attrs, vitals;
                            for (const auto& [ak, base] : itemIt->second.attributeBonuses) attrs[ak] += world::gearBonus(game, base, worn);
                            for (const auto& [vk, base] : itemIt->second.vitalMaxBonuses) vitals[vk] += world::gearBonus(game, base, worn);
                            for (const auto& ra : worn.affixes) {
                                if (ra.stat == "ATTRIBUTE") attrs[ra.statId] += ra.value;
                                else if (ra.stat == "VITAL_MAX") vitals[ra.statId] += ra.value;
                            }
                            for (const auto& [ak, av] : attrs) if (av != 0) info += ", " + std::string(av > 0 ? "+" : "") + std::to_string(av) + " " + itemtext::attributeName(*this, ak);
                            for (const auto& [vk, vv] : vitals) if (vv != 0) info += ", " + std::string(vv > 0 ? "+" : "") + std::to_string(vv) + " " + itemtext::vitalName(*this, vk);
                            if (const std::string up = itemtext::plusLine(world::gearTotals(game, itemIt->second, worn), worn.plus); !up.empty()) info += ". " + up;
                            info += ". " + itemIt->second.description;
                        }
                    } else {
                        for (const auto& ad : game.attributes) if (ad.id == selectedAttrId && !ad.description.empty()) info = ad.name + ": " + ad.description;
                        const bool described = std::any_of(game.attributes.begin(), game.attributes.end(), [](const auto& ad) { return !ad.description.empty(); });
                        if (info.empty() && selectedEquipSlot.empty() && described) {
                            info = worldState.unspentStatPoints > 0
                                ? tr("You have points to spend: press + beside an attribute. Select an attribute to see what it does.")
                                : tr("Select an attribute or a worn item to see what it does.");
                        }
                    }
                    const float infoY = std::max(charRect.y + 42.0f + static_cast<float>((eqCount + 2) / 3) * 48.0f, ptsY + 48.0f) + 2.0f;
                    const bool afkShown = worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining;
                    const float room = charRect.y + charRect.h - (afkShown ? 74.0f : 46.0f) - infoY;
                    const auto lines = itemtext::wrap(info, 46, static_cast<std::size_t>(std::max(0.0f, room / 13.0f)));
                    SDL_SetRenderDrawColor(renderer, 200, 215, 238, 255);
                    for (std::size_t li = 0; li < lines.size(); ++li) {
                        drawScaledDebugText(renderer, charRect.x + 14.0f, infoY + static_cast<float>(li) * 13.0f, 0.9f, lines[li]);
                    }
                }

                if (!selectedEquipSlot.empty()) {
                    auto eqIt = worldState.equipped.find(selectedEquipSlot);
                    if (eqIt != worldState.equipped.end()) {
                        auto itemIt = itemCatalog.find(eqIt->second.itemId);
                        const std::string ename = (itemIt != itemCatalog.end()) ? itemIt->second.name : (trf("Item #{itemId}", {{"itemId", std::to_string(eqIt->second.itemId)}}));
                        SDL_SetRenderDrawColor(renderer, 238, 244, 255, 255);
                        drawScaledDebugText(renderer, charRect.x + 14.0f, charRect.y + charRect.h - 32.0f, 1.0f, ename);
                        drawPanel(renderer, charUnequipRect, 118, 52, 56, 245);
                        SDL_SetRenderDrawColor(renderer, 255, 235, 235, 255);
                        drawScaledDebugText(renderer, charUnequipRect.x + 16.0f, charUnequipRect.y + 10.0f, 1.0f, tr("Unequip"));
                    } else {
                        SDL_SetRenderDrawColor(renderer, 150, 168, 196, 255);
                        drawScaledDebugText(renderer, charRect.x + 14.0f, charRect.y + charRect.h - 32.0f, 1.0f, trf("{selectedEquipSlot}: (empty)", {{"selectedEquipSlot", [&] { for (const auto& es : eqSlots) if (es.id == selectedEquipSlot) return es.label; return selectedEquipSlot; }()}}));
                    }
                }
                if (worldState.offlineTrainingReport.has_value() || worldState.localAfkTraining) {
                    const SDL_FRect afkBtn{charRect.x + 14.0f, charRect.y + charRect.h - 72.0f, 128.0f, 26.0f};
                    drawPanel(renderer, afkBtn, worldState.localAfkTraining ? 44 : 32, worldState.localAfkTraining ? 112 : 44, worldState.localAfkTraining ? 74 : 68, 240);
                    if (gamepadActive && focusedCharIdx == charAllocIdx + eqCount) {
                        SDL_SetRenderDrawColor(renderer, 250, 212, 102, 245);
                        SDL_RenderRect(renderer, &afkBtn);
                    }
                    SDL_SetRenderDrawColor(renderer, 235, 245, 255, 255);
                    drawScaledDebugText(renderer, afkBtn.x + 12.0f, afkBtn.y + 7.0f, 1.0f, worldState.localAfkTraining ? tr("AFK Train: ON") : tr("AFK Train: OFF"));
                }
            }

            // NPC Shop Panel
    tickRenderShopBag(tf);
}
