#include "app/AppContext.hpp"



int AppContext::localVitalCur(const std::string& id) const {
    if (auto vit = worldState.vitals.find(id); vit != worldState.vitals.end()) return vit->second.cur;
    if (id == "hp") return worldState.localHp;
    if (id == "mp") return worldState.localMp;
    if (id == "stamina") return worldState.localStamina;
    return 0;
}

render::NameKind AppContext::npcNameKind(const state::NpcEntity& ne) const {
    if (!ne.ownerId.empty() && ne.ownerId == worldState.localCharacterId) return render::NameKind::PARTY;
    return isHostileKind(ne) ? render::NameKind::HOSTILE : render::NameKind::FRIENDLY;
}

int AppContext::npcLevel(const state::NpcEntity& ne) const {
    int base = 1;
    if (auto it = npcCatalog.find(ne.npcId); it != npcCatalog.end()) base = std::max(1, it->second.level);
    return base + std::max(0, ne.levelBonus);
}

bool AppContext::isHostileNpc(const state::NpcEntity& ne) const {
    return ne.alive && isHostileKind(ne);
}

bool AppContext::isHostileKind(const state::NpcEntity& ne) const {
    if (ne.maxHp <= 0) return false;
    if (auto it = npcCatalog.find(ne.npcId); it != npcCatalog.end() && !it->second.behavior.empty()) {
        std::string beh = it->second.behavior;
        for (char& ch : beh) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        // Only the fighting behaviours (NpcBehavior PASSIVE, ATTACK_ON_SIGHT) are monsters; shopkeepers, bankers,
        // quest givers, guards and roaming townsfolk are not.
        if (beh != "PASSIVE" && beh != "ATTACK_ON_SIGHT") return false;
    }
    return true;
}

bool AppContext::onCombatMap() const {
    return !map.moral.empty() && map.moral != "SAFE_ZONE";
}

std::pair<int, int> AppContext::facingStep(protocol::Direction dir) {
    switch (dir) {
        case protocol::Direction::UP: return {0, -1};
        case protocol::Direction::DOWN: return {0, 1};
        case protocol::Direction::LEFT: return {-1, 0};
        case protocol::Direction::RIGHT: return {1, 0};
        case protocol::Direction::UP_LEFT: return {-1, -1};
        case protocol::Direction::UP_RIGHT: return {1, -1};
        case protocol::Direction::DOWN_LEFT: return {-1, 1};
        case protocol::Direction::DOWN_RIGHT: return {1, 1};
    }
    return {0, 1};
}

std::string AppContext::touchContextAction() const {
    const int ptx = static_cast<int>(std::round(localTileX));
    const int pty = static_cast<int>(std::round(localTileY));
    for (const auto& gi : worldState.groundItems) {
        if (std::max(std::abs(gi.tileX - ptx), std::abs(gi.tileY - pty)) <= 1) return "loot";
    }
    for (const auto& [_, rn] : worldState.resources) {
        if (!rn.depleted && (rn.mapId == 0 || rn.mapId == worldState.activeMapId) &&
            std::max(std::abs(rn.tileX - ptx), std::abs(rn.tileY - pty)) <= 1) return "use";
    }
    // The tile in front: a world object there (a bin, farm soil) is used; so is bare ground the game lets you till
    // while you carry a till tool. Interact is what both take on the server.
    const auto [fdx, fdy] = facingStep(localDir);
    const int fx = ptx + fdx, fy = pty + fdy;
    for (const auto& [_, wo] : worldState.worldObjects) {
        if (wo.mapId == worldState.activeMapId && wo.tileX == fx && wo.tileY == fy) return "use";
    }
    if (game.hasFarming && !onCombatMap() &&
        (game.tillableMapIds.empty() ||
         std::find(game.tillableMapIds.begin(), game.tillableMapIds.end(), worldState.activeMapId) != game.tillableMapIds.end())) {
        for (const int tool : game.tillToolItemIds) {
            if (worldState.countItem(tool) > 0) return "use";
        }
    }
    bool monsterNear = false;
    const bool combat = fightingAllowed();
    for (const auto& [_, ne] : worldState.npcs) {
        if (!ne.alive) continue;
        const float d = std::hypot(ne.visX - localTileX, ne.visY - localTileY);
        if (!isHostileKind(ne)) {
            if (d <= 2.6f) {
                if (auto nit = npcCatalog.find(ne.npcId); nit != npcCatalog.end()) {
                    if (nit->second.behavior == "SHOP" || nit->second.behavior == "SHOPKEEPER" || nit->second.behavior == "VENDOR") return "shop";
                    std::string lname = nit->second.name;
                    for (char& ch : lname) {
                        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
                    }
                    auto has = [&](const char* kw) { return lname.find(kw) != std::string::npos; };
                    if (has("chest") || has("cache") || has("monument") || has("crate") || has("barrel") || has("box") || has("vault")) {
                        return "open";
                    }
                    if (has("shrine") || has("altar") || has("portal") || has("terminal") || has("gate") || has("console") || has("pillar") || has("obelisk")) {
                        return "use";
                    }
                }
                return "talk";
            }
        } else if (combat && d <= 8.0f) {
            monsterNear = true;
        }
    }
    return monsterNear ? "tgt" : "idle";
}

void AppContext::runHudButton(int index) {
    if (index < 0 || index >= static_cast<int>(game.hud.buttons.size())) return;
    const auto& b = game.hud.buttons[static_cast<std::size_t>(index)];
    const auto st = customHudState();
    if (!ui::conditionHolds(b.showWhen, st) || !ui::conditionHolds(b.enableWhen, st)) return;
    runHudAction(b.action, SDL_GetTicks());
}

std::vector<int> AppContext::visibleKeyboundHudButtons() const {
    std::vector<int> out;
    if (game.hud.buttons.empty()) return out;
    const auto st = customHudState();
    for (std::size_t i = 0; i < game.hud.buttons.size() && out.size() < 4; ++i) {
        const auto& b = game.hud.buttons[i];
        if (!b.menu && !b.key.empty() && ui::conditionHolds(b.showWhen, st)) {
            out.push_back(static_cast<int>(i));
        }
    }
    return out;
}

const ui::HudButtonDef* AppContext::findEscapeHudButton() const {
    if (game.hud.buttons.empty()) return nullptr;
    const auto st = customHudState();
    for (const auto& b : game.hud.buttons) {
        if (b.id == game.ui.ghostReturnButton &&
            ui::conditionHolds(b.showWhen, st) &&
            ui::conditionHolds(b.enableWhen, st)) {
            return &b;
        }
    }
    return nullptr;
}

std::string AppContext::attackSoundForEquippedWeapon() const {
    if (auto eqIt = worldState.equipped.find("WEAPON"); eqIt != worldState.equipped.end()) {
        if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
            std::string wt = itemIt->second.weaponType;
            for (auto& ch : wt) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (wt.find("bow") != std::string::npos) return "bow_attack";
            if (wt.find("gun") != std::string::npos || wt.find("laser") != std::string::npos || wt.find("blaster") != std::string::npos) return "laser_shot";
            if (wt.find("staff") != std::string::npos || wt.find("wand") != std::string::npos) {
                if (audioEngine && audioEngine->hasAsset("sounds/spell_cast.ogg")) return "spell_cast";
                return "spell";
            }
            if (wt.find("hoe") != std::string::npos) return "hoe";
            if (wt.find("sword") != std::string::npos && audioEngine && audioEngine->hasAsset("sounds/sword_swing.ogg")) return "sword_swing";
        }
    }
    return "swing";
}

std::string AppContext::equippedWeaponType() const {
    if (auto eqIt = worldState.equipped.find("WEAPON"); eqIt != worldState.equipped.end()) {
        if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
            return itemIt->second.weaponType;
        }
    }
    return {};
}

int AppContext::weaponProficiencyLevel(const std::string& weaponType) const {
    if (weaponType.empty()) return 1;
    auto it = worldState.weaponProficiencyLevels.find(weaponType);
    if (it != worldState.weaponProficiencyLevels.end()) return std::max(1, it->second);
    for (const auto& [k, v] : worldState.weaponProficiencyLevels) {
        if (k.size() == weaponType.size()) {
            bool eq = true;
            for (std::size_t i = 0; i < k.size(); ++i) {
                if (std::tolower(static_cast<unsigned char>(k[i])) != std::tolower(static_cast<unsigned char>(weaponType[i]))) {
                    eq = false;
                    break;
                }
            }
            if (eq) return std::max(1, v);
        }
    }
    return 1;
}

int AppContext::equipmentProficiencyLevel(const std::string& catId) const {
    auto it = worldState.equipmentProficiencyLevels.find(catId);
    return it != worldState.equipmentProficiencyLevels.end() ? std::max(1, it->second) : 1;
}

bool AppContext::isActionSkillUnlocked(int skillId) const {
    if (!online || skillId <= 0) return true;
    if (auto sit = actionSkillCatalog.find(skillId); sit != actionSkillCatalog.end()) {
        if (worldState.localLevel < sit->second.levelReq) return false;
        if (sit->second.weaponProficiencyLevelReq > 0) {
            const std::string wt = equippedWeaponType();
            if (wt.empty() || weaponProficiencyLevel(wt) < sit->second.weaponProficiencyLevelReq) {
                return false;
            }
        }
    }
    return true;
}

std::vector<world::WeaponSetEntry> AppContext::unlockedActionEntries(const world::WeaponSetSummary* wset) const {
    std::vector<world::WeaponSetEntry> out;
    if (wset) {
        out.reserve(wset->entries.size() + 1);
        for (const auto& e : wset->entries) {
            if (isActionSkillUnlocked(e.skillId)) {
                out.push_back(e);
            }
        }
    }
    if (worldState.equippedUltimateSkillId > 0) {
        bool hasF = false;
        for (const auto& e : out) {
            if (e.input == "F") { hasF = true; break; }
        }
        if (!hasF) {
            out.push_back(world::WeaponSetEntry{"F", worldState.equippedUltimateSkillId});
        }
    }
    return out;
}

bool AppContext::screenToWorldPx(float mx, float my, int sw, int sh, float& outWorldX, float& outWorldY) const {
    if (map.width <= 0 || map.height <= 0) return false;
    if (mapRenderer && mapRenderer->lastFrameProjected()) return mapRenderer->projectedScreenToWorld(mx, my, outWorldX, outWorldY);
    if (mapRenderer && mapRenderer->lastFrameTilted()) return mapRenderer->tiltedScreenToWorld(mx, my, outWorldX, outWorldY);
    const float density = SDL_GetWindowDisplayScale(window);
    const float scale = core::WorldZoom::resolveScale(zoomSetting, sw, sh, density, map.width, map.height, map.tileSize);
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float vw = static_cast<float>(sw) / scale;
    const float vh = static_cast<float>(sh) / scale;
    const float mapW = map.width * ts;
    const float mapH = map.height * ts;
    const float padX = vw * 0.30f;
    const float padY = vh * 0.30f;
    const float minCx = -padX, maxCx = mapW - vw + padX;
    const float minCy = -padY, maxCy = mapH - vh + padY;
    const float cx = (minCx >= maxCx) ? (mapW - vw) * 0.5f : std::clamp((camTileX + 0.5f) * ts - vw * 0.5f, minCx, maxCx);
    const float cy = (minCy >= maxCy) ? (mapH - vh) * 0.5f : std::clamp((camTileY + 0.5f) * ts - vh * 0.5f, minCy, maxCy);
    outWorldX = mx / scale + cx;
    outWorldY = my / scale + cy;
    return true;
}

const world::WeaponSetSummary* AppContext::activeWeaponSet() const {
    if (weaponSetCatalog.empty()) return nullptr;
    std::string equippedWt;
    if (auto eqIt = worldState.equipped.find("WEAPON"); eqIt != worldState.equipped.end()) {
        if (auto itemIt = itemCatalog.find(eqIt->second.itemId); itemIt != itemCatalog.end()) {
            equippedWt = itemIt->second.weaponType;
        }
    }
    auto eqIgnoreCase = [](const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
        }
        return true;
    };
    const world::WeaponSetSummary* bestMatch = nullptr;
    const world::WeaponSetSummary* classMatch = nullptr;
    const world::WeaponSetSummary* genericMatch = nullptr;
    const world::WeaponSetSummary* fallback = nullptr;
    for (const auto& [_, wsDef] : weaponSetCatalog) {
        if (!fallback || wsDef.id < fallback->id) fallback = &wsDef;
        const bool classOk = wsDef.classIds.empty() ||
            std::find(wsDef.classIds.begin(), wsDef.classIds.end(), worldState.localClassId) != wsDef.classIds.end();
        if (!classOk) continue;
        if (!equippedWt.empty()) {
            for (const auto& wt : wsDef.weaponTypes) {
                if (eqIgnoreCase(wt, equippedWt)) {
                    if (!bestMatch || wsDef.id < bestMatch->id) bestMatch = &wsDef;
                    break;
                }
            }
        }
        if (!wsDef.classIds.empty() && (!classMatch || wsDef.id < classMatch->id)) classMatch = &wsDef;
        if (wsDef.weaponTypes.empty() && (!genericMatch || wsDef.id < genericMatch->id)) genericMatch = &wsDef;
    }
    if (bestMatch) return bestMatch;
    if (classMatch) return classMatch;
    if (genericMatch) return genericMatch;
    return fallback;
}

std::string AppContext::displayActionKey(const std::string& token, bool compact) const {
    if (token == "LMB") return compact ? "CTL" : tr("LMB / Ctrl");
    if (token == "RMB") return compact ? "1" : tr("1 / RMB");
    if (token == "Q") return "2";
    if (token == "TAB") return "3";
    if (token == "F") return "4";
    if (token == "SPACE") return compact ? "SPC" : tr("Space");
    return compact ? clipChars(token, 3) : token;
}

std::string AppContext::displayTouchActionLabel(const std::string& token) {
    if (token == "LMB") return "ATK";
    if (token == "RMB") return tr("Skill 1");
    if (token == "Q") return tr("Skill 2");
    if (token == "TAB") return tr("Skill 3");
    if (token == "F") return tr("Ult");
    if (token == "SPACE") return tr("Dodge");
    return token;
}

bool AppContext::isEquippableItem(const world::ItemSummary& item) {
    if (!item.equipSlot.empty()) return true;
    return item.type == "WEAPON" || item.type == "SHIELD" || item.type == "HELMET" ||
           item.type == "ARMOR" || item.type == "BOOTS" || item.type == "RING" ||
           item.type == "AMULET" || item.type == "TOOL" || item.type == "AMMO";
}

bool AppContext::classReqSatisfied(const world::ItemSummary& item) const {
    if (item.classReqIds.empty() || worldState.localClassId <= 0) return true;
    return std::find(item.classReqIds.begin(), item.classReqIds.end(), worldState.localClassId) != item.classReqIds.end();
}

bool AppContext::canLocalEquip(const world::ItemSummary& item) const {
    return worldState.localLevel >= item.levelReq && classReqSatisfied(item);
}

std::vector<world::EquipmentSlotDef> AppContext::activeEquipSlots() const {
    std::vector<world::EquipmentSlotDef> out;
    for (const auto& es : game.equipmentSlots) {
        if (worldState.equipped.contains(es.id)) {
            out.push_back(es);
            continue;
        }
        bool used = false;
        for (const auto& [_, item] : itemCatalog) {
            if (item.type == es.id || item.equipSlot == es.id ||
                (es.id == "WEAPON" && item.equipSlot == "MAIN_HAND")) {
                used = true;
                break;
            }
        }
        if (used) out.push_back(es);
    }
    return out;
}

std::vector<int> AppContext::gearSkillIds(const world::WeaponSetSummary* wset) const {
    std::vector<int> out;
    auto add = [&](int sid) {
        if (sid <= 0 || std::find(out.begin(), out.end(), sid) != out.end()) return;
        if (wset) {
            for (const auto& e : wset->entries) if (e.skillId == sid) return;
        }
        if (sid == worldState.equippedUltimateSkillId) return;
        out.push_back(sid);
    };
    std::vector<std::string> slots;
    for (const auto& [slotId, _] : worldState.equipped) slots.push_back(slotId);
    std::sort(slots.begin(), slots.end());
    for (const auto& slotId : slots) {
        const auto& stack = worldState.equipped.at(slotId);
        if (auto it = itemCatalog.find(stack.itemId); it != itemCatalog.end()) {
            for (int sid : it->second.grantedActionSkillIds) add(sid);
        }
    }
    for (int sid : worldState.learnedItemSkillIds) add(sid);
    return out;
}

std::array<AppContext::SkillBarSlot, 5> AppContext::skillBarSlots() const {
    std::array<SkillBarSlot, 5> bar{};
    const auto* wset = activeWeaponSet();
    int slot = 0;
    if (wset) {
        for (const auto& e : wset->entries) {
            if (e.input == "SPACE") bar[4] = {e.skillId, "SPACE", false};
            else if (e.input != "LMB" && e.input != "F" && slot < 3) bar[static_cast<std::size_t>(slot++)] = {e.skillId, e.input, false};
        }
    }
    if (bar[4].skillId == 0) bar[4].token = "SPACE";
    if (worldState.equippedUltimateSkillId > 0) bar[3] = {worldState.equippedUltimateSkillId, "F", false};
    slot = 0;
    for (int sid : gearSkillIds(wset)) {
        while (slot < 3 && bar[static_cast<std::size_t>(slot)].skillId != 0) ++slot;
        if (slot < 3) bar[static_cast<std::size_t>(slot++)] = {sid, "SKILL", true};
        else if (bar[3].skillId == 0) bar[3] = {sid, "SKILL", true};
        else break;
    }
    return bar;
}

void AppContext::triggerAttack(
    std::uint64_t nowMs,
    const float* explicitAimX,
    const float* explicitAimY
) {
    if (screen != ClientScreen::IN_WORLD) return;
    int primarySkillId = 0;
    const world::WeaponSetSummary* wset = nullptr;
    if (game.actionCombat) {
        wset = activeWeaponSet();
        if (wset != nullptr && !wset->entries.empty()) primarySkillId = wset->entries[0].skillId;
    }
    if (primarySkillId > 0 && worldState.actionPrediction.predictedCooldownUntil(primarySkillId, nowMs) > nowMs) {
        return;
    }
    int cancelTicks = 0;
    if (primarySkillId > 0) {
        if (auto sit = actionSkillCatalog.find(primarySkillId); sit != actionSkillCatalog.end()) {
            cancelTicks = sit->second.cancelTicks;
        }
    }
    const std::uint64_t fireCadenceMs = core::TwinStickState::fireIntervalMs(cancelTicks, game.tickRateHz, game.ui.twinStickAim);
    const std::uint64_t predWindowMs = std::min<std::uint64_t>(
        state::ActionPredictionState::kDefaultWindowMs,
        fireCadenceMs > std::uint64_t{20} ? fireCadenceMs - std::uint64_t{20} : fireCadenceMs);
    const bool newSwing = (nowMs >= attackUntilMs || nowMs >= attackStartMs + (game.ui.twinStickAim ? fireCadenceMs : std::uint64_t{260}));
    if (newSwing) {
        attackStartMs = nowMs;
        if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
    }
    twinStick.nextPrimaryFireMs = nowMs + fireCadenceMs;
    attackUntilMs = std::max<std::uint64_t>(attackUntilMs, nowMs + (game.ui.twinStickAim ? std::max<std::uint64_t>(fireCadenceMs, std::uint64_t{200}) : std::uint64_t{390}));
    const auto [fdx, fdy] = facingStep(localDir);
    worldState.actionPrediction.recordTrigger(
        primarySkillId,
        wset != nullptr && !wset->entries.empty() ? wset->entries[0].input : "ATK",
        nowMs,
        predWindowMs,
        static_cast<float>(fdx) * 0.08f,
        static_cast<float>(fdy) * 0.08f
    );
    if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
        if (wset != nullptr && !wset->entries.empty()) {
            ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{
                "input", computeAimParams(wset->entries[0].input, primarySkillId, explicitAimX, explicitAimY)
            }));
            return;
        }
        ws.sendText(protocol::encodeClientJson(protocol::AttackPacket{}));
    }
}

void AppContext::triggerActionToken(
    const std::string& token,
    std::uint64_t nowMs,
    int skillId,
    const float* explicitAimX,
    const float* explicitAimY
) {
    if (screen != ClientScreen::IN_WORLD || token.empty()) return;
    int resolvedSkillId = skillId;
    if (resolvedSkillId == 0) {
        if (const auto* wset = activeWeaponSet(); wset != nullptr) {
            for (const auto& entry : wset->entries) {
                if (entry.input == token) {
                    resolvedSkillId = entry.skillId;
                    break;
                }
            }
        }
        if (resolvedSkillId == 0 && (token == "F" || token == "ULT") && worldState.equippedUltimateSkillId > 0) {
            resolvedSkillId = worldState.equippedUltimateSkillId;
        }
    }
    if (resolvedSkillId > 0 && !isActionSkillUnlocked(resolvedSkillId)) {
        return;
    }
    if (resolvedSkillId > 0 && worldState.actionPrediction.predictedCooldownUntil(resolvedSkillId, nowMs) > nowMs) {
        return;
    }
    const bool isDodge = (token == "SPACE");
    if (isDodge && resolvedSkillId == 0) {
        return;
    }
    if (!isDodge) {
        const bool newSwing = (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL);
        if (newSwing) {
            attackStartMs = nowMs;
            if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
        }
        attackUntilMs = std::max(attackUntilMs, nowMs + 390);
    }
    const auto [fdx, fdy] = facingStep(localDir);
    worldState.actionPrediction.recordTrigger(
        resolvedSkillId,
        token,
        nowMs,
        state::ActionPredictionState::kDefaultWindowMs,
        static_cast<float>(fdx) * (isDodge ? 0.14f : 0.08f),
        static_cast<float>(fdy) * (isDodge ? 0.14f : 0.08f)
    );
    if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
        ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{
            "input", computeAimParams(token, resolvedSkillId, explicitAimX, explicitAimY)
        }));
    }
}

void AppContext::triggerGearSkill(int skillId, std::uint64_t nowMs) {
    if (screen != ClientScreen::IN_WORLD || skillId <= 0 || !isActionSkillUnlocked(skillId)) return;
    if (auto cdIt = worldState.skillCooldownUntilMs.find(skillId); cdIt != worldState.skillCooldownUntilMs.end() && cdIt->second > nowMs) return;
    if (worldState.actionPrediction.predictedCooldownUntil(skillId, nowMs) > nowMs) return;
    if (nowMs >= attackUntilMs || nowMs >= attackStartMs + 260ULL) {
        attackStartMs = nowMs;
        if (audioEngine) audioEngine->playSfx(attackSoundForEquippedWeapon(), 0.08f);
    }
    attackUntilMs = std::max(attackUntilMs, nowMs + 390);
    const auto [fdx, fdy] = facingStep(localDir);
    worldState.actionPrediction.recordTrigger(
        skillId, "SKILL", nowMs, state::ActionPredictionState::kDefaultWindowMs,
        static_cast<float>(fdx) * 0.08f, static_cast<float>(fdy) * 0.08f
    );
    if (online && ws.isConnected() && !worldState.localCharacterId.empty()) {
        auto params = computeAimParams("SKILL", skillId);
        params.erase("token");
        params["skillId"] = std::to_string(skillId);
        ws.sendText(protocol::encodeClientJson(protocol::CustomActionPacket{"skill", params}));
    }
}

void AppContext::triggerActionSkillIndex(int idx, std::uint64_t nowMs) {
    const auto* wset = activeWeaponSet();
    if (idx >= 1 && idx <= 5) {
        const auto bar = skillBarSlots();
        const auto& s = bar[static_cast<std::size_t>(idx - 1)];
        if (s.gear) triggerGearSkill(s.skillId, nowMs);
        else if (idx == 5) triggerActionToken("SPACE", nowMs);
        else if (s.skillId > 0) triggerActionToken(s.token, nowMs, s.skillId);
        return;
    }
    if (!wset || idx < 0 || idx >= static_cast<int>(wset->entries.size())) return;
    const auto& entry = wset->entries[static_cast<std::size_t>(idx)];
    triggerActionToken(entry.input, nowMs, entry.skillId);
}

void AppContext::toggleSkills() {
    if (screen != ClientScreen::IN_WORLD || !game.ui.menuShows("skills")) return;
    skillsOpen = !skillsOpen;
    if (audioEngine) audioEngine->playUiClick();
}

void AppContext::assignSkillSlot(int slotIdx, int entryIdx) {
    if (slotIdx < 0 || slotIdx >= 5) return;
    const auto* wset = activeWeaponSet();
    if (!wset || entryIdx < 0 || entryIdx >= static_cast<int>(wset->entries.size())) return;
    for (int s = 0; s < 5; ++s) {
        if (s != slotIdx && assignedSkillSlots[static_cast<std::size_t>(s)] == entryIdx) {
            assignedSkillSlots[static_cast<std::size_t>(s)] = assignedSkillSlots[static_cast<std::size_t>(slotIdx)];
            break;
        }
    }
    assignedSkillSlots[static_cast<std::size_t>(slotIdx)] = entryIdx;
    lastSkillSyncJson.clear();
}

void AppContext::emitWatchdogAlerts(const std::vector<state::WatchdogAlert>& alerts, std::uint64_t nowMs) {
    for (const auto& a : alerts) {
        worldState.toasts.push_back(state::ToastEntry{a.title, a.text, a.kind, 0.0f, 5.0f});
        while (worldState.toasts.size() > 3) worldState.toasts.pop_front();
        const std::string color = (a.kind == "GOOD") ? "#4ADE80" : "#F87171";
        worldState.addChatLine(tr("Watchdog"), a.text, color, nowMs);
        std::cerr << "[watchdog][" << a.kind << "] " << a.title << ": " << a.text << "\n";
    }
}

void AppContext::sendPluginAction(const std::string& windowId, const std::string& actionId) {
    ws.sendText(protocol::encodeClientJson(protocol::PluginActionPacket{windowId, actionId, worldState.pluginInputValues}));
    watchdog.expectResponse(SDL_GetTicks(), tr("window action"));
}

