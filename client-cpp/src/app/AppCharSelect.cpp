#include "app/AppContext.hpp"



bool AppContext::isCharNameChar(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
        ch == ' ' || ch == '\'' || ch == '-' || ch == '_';
}

void AppContext::setCharName(const std::string& text) {
    newCharName.clear();
    for (char ch : text) {
        if (newCharName.size() >= kCharNameMax) break;
        if (isCharNameChar(ch)) newCharName.push_back(ch);
    }
}

void AppContext::appendCharName(const std::string& text) { setCharName(newCharName + text); }

void AppContext::focusNameBox(const SDL_FRect& box) {
    nameFocused = true;
#ifdef __EMSCRIPTEN__
    EM_ASM({ window.__morganaEditName?.(UTF8ToString($0), $1, $2, $3, $4, $5); },
        newCharName.c_str(), static_cast<int>(kCharNameMax), box.x, box.y, box.w, box.h);
#else
    (void)box;
#endif
}

void AppContext::blurNameBox() {
    if (!nameFocused) return;
    nameFocused = false;
#ifdef __EMSCRIPTEN__
    EM_ASM({ window.__morganaEndEditName?.(); });
#endif
}

void AppContext::startCreating() {
    creatingChar = true;
    statusBanner.clear();
    if (appearanceCatalog.has_value()) {
        choice = appearanceCatalog->normalize(choice);
        localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
        clearPreview();
    }
}

void AppContext::stopCreating() {
    blurNameBox();
    creatingChar = false;
}

void AppContext::cycleCreateRow(int row, int delta) {
    if (row == 0) {
        const int n = static_cast<int>(charList.classes.size());
        if (n > 0) selectedClassIdx = ((selectedClassIdx + delta) % n + n) % n;
        return;
    }
    if (!appearanceCatalog.has_value()) return;
    auto& cat = *appearanceCatalog;
    switch (row) {
        case 1: cycleChoice(choice.skinColorId, cat.skinTones, delta); break;
        case 2: cycleChoice(choice.hairStyleId, cat.hairStyles, delta); break;
        case 3: cycleChoice(choice.hairColorId, cat.hairColors, delta); break;
        case 4: cycleChoice(choice.shirtStyleId, cat.shirtStyles, delta); break;
        case 5: cycleChoice(choice.shirtColorId, cat.shirtColors, delta); break;
        case 6: cycleChoice(choice.pantsStyleId, cat.pantsStyles, delta); break;
        case 7: cycleChoice(choice.pantsColorId, cat.pantsColors, delta); break;
        case 8: cycleChoice(choice.eyeColorId, cat.eyeColors, delta); break;
        default: break;
    }
}

std::pair<std::string, std::string> AppContext::createRowText(int row) const {
    auto nameOf = [](const auto& options, const std::string& id) -> std::string {
        for (const auto& o : options) if (o.id == id) return o.name.empty() ? o.id : o.name;
        return options.empty() ? std::string() : (options.front().name.empty() ? options.front().id : options.front().name);
    };
    if (row == 0) {
        if (charList.classes.empty()) return {tr("Class"), tr("Melee")};
        const int ci = std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1);
        return {tr("Class"), charList.classes[static_cast<std::size_t>(ci)].name};
    }
    if (!appearanceCatalog.has_value()) return {"", ""};
    const auto& cat = *appearanceCatalog;
    switch (row) {
        case 1: return cat.skinTones.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Skin")), nameOf(cat.skinTones, choice.skinColorId)};
        case 2: return cat.hairStyles.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Hair")), nameOf(cat.hairStyles, choice.hairStyleId)};
        case 3: return cat.hairColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Hair Color")), nameOf(cat.hairColors, choice.hairColorId)};
        case 4: return cat.shirtStyles.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Shirt")), nameOf(cat.shirtStyles, choice.shirtStyleId)};
        case 5: return cat.shirtColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Shirt Color")), nameOf(cat.shirtColors, choice.shirtColorId)};
        case 6: return cat.pantsStyles.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Pants")), nameOf(cat.pantsStyles, choice.pantsStyleId)};
        case 7: return cat.pantsColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Pants Color")), nameOf(cat.pantsColors, choice.pantsColorId)};
        case 8: return cat.eyeColors.empty() ? std::pair<std::string, std::string>{} : std::pair{std::string(tr("Eyes")), nameOf(cat.eyeColors, choice.eyeColorId)};
        default: return {"", ""};
    }
}

void AppContext::sendCreateCharacter() {
    // Trim the ends the way the server does, and say what is wrong instead of doing nothing.
    while (!newCharName.empty() && newCharName.back() == ' ') newCharName.pop_back();
    while (!newCharName.empty() && newCharName.front() == ' ') newCharName.erase(newCharName.begin());
    if (newCharName.size() < 2) {
        statusBanner = tr("Type a name for your character (2 to 20 letters).");
        return;
    }
    if (!online || !ws.isConnected()) {
        statusBanner = tr("Not connected to the server.");
        return;
    }
    blurNameBox();
    int classId = 1;
    int spriteId = 0;
    if (!charList.classes.empty()) {
        const auto& cl = charList.classes[static_cast<std::size_t>(
            std::clamp(selectedClassIdx, 0, static_cast<int>(charList.classes.size()) - 1)
        )];
        classId = cl.id;
        spriteId = cl.spriteId;
    }
    ws.sendText(protocol::encodeClientJson(protocol::CreateCharacterPacket{
        newCharName,
        classId,
        spriteId,
        choice
    }));
    statusBanner = trf("Creating character {newCharName}...", {{"newCharName", newCharName}});
    screen = ClientScreen::CONNECTING;
}

void AppContext::sendChooseSelected() {
    if (!online || !ws.isConnected() || charList.characters.empty()) return;
    const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
    const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
    confirmDeleteCharId.clear();
    ws.sendText(protocol::encodeClientJson(protocol::ChooseCharacterPacket{slot.id}));
    statusBanner = trf("Entering world as {slot}...", {{"slot", slot.name}});
    screen = ClientScreen::CONNECTING;
}

void AppContext::sendDeleteSelected() {
    if (!online || !ws.isConnected() || charList.characters.empty()) return;
    const int idx = std::clamp(selectedCharIdx, 0, static_cast<int>(charList.characters.size()) - 1);
    const auto& slot = charList.characters[static_cast<std::size_t>(idx)];
    confirmDeleteCharId.clear();
    nlohmann::json pkt{
        {"pkt", "c_delete_character"},
        {"characterId", slot.id},
        {"confirmName", slot.name}
    };
    ws.sendText(pkt.dump());
    statusBanner = trf("Deleting {slot}...", {{"slot", slot.name}});
}

void AppContext::randomizeAppearance() {
    if (!appearanceCatalog.has_value()) return;
    auto pick = [&](const auto& vec) -> std::string {
        if (vec.empty()) return "";
        std::uniform_int_distribution<std::size_t> d(0, vec.size() - 1);
        return vec[d(rng)].id;
    };
    choice.skinColorId = pick(appearanceCatalog->skinTones);
    choice.hairStyleId = pick(appearanceCatalog->hairStyles);
    choice.hairColorId = pick(appearanceCatalog->hairColors);
    choice.shirtStyleId = pick(appearanceCatalog->shirtStyles);
    choice.shirtColorId = pick(appearanceCatalog->shirtColors);
    choice.pantsStyleId = pick(appearanceCatalog->pantsStyles);
    choice.pantsColorId = pick(appearanceCatalog->pantsColors);
    choice.eyeColorId = pick(appearanceCatalog->eyeColors);
    localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
    clearPreview();
    mapRenderer->invalidateCharacterCache();
}

void AppContext::applyAppearanceChange() {
    if (!appearanceCatalog.has_value()) return;
    localBaseLayers = appearanceCatalog->resolveBaseLayers(choice);
    clearPreview();
    if (online && ws.isConnected() && screen == ClientScreen::IN_WORLD && !worldState.localCharacterId.empty()) {
        ws.sendText(protocol::encodeClientJson(protocol::UpdateAppearancePacket{choice}));
    }
    mapRenderer->invalidateCharacterCache();
}

