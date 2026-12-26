#include "app/AppItemText.hpp"

#include "app/TickFrame.hpp"

namespace itemtext {

namespace {

std::string upper(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

std::string joined(const std::vector<std::string>& names, std::size_t most) {
    std::string out;
    for (std::size_t i = 0; i < names.size() && i < most; ++i) out += (i ? ", " : "") + names[i];
    return names.size() > most ? out + "..." : out;
}

std::string slotLabel(const AppContext& ctx, const world::ItemSummary& def) {
    const std::string id = def.equipSlot.empty() ? def.type : def.equipSlot;
    for (const auto& es : ctx.game.equipmentSlots) {
        if (es.id == id) return es.label;
    }
    return kindLabel(def);
}

} // namespace

RarityStyle rarityStyle(const AppContext& ctx, const std::string& id) {
    RarityStyle out;
    if (id.empty()) return out;
    for (const auto& r : ctx.game.rarities) {
        if (r.id != id) continue;
        out.label = r.name;
        out.plain = r.plain;
        unsigned char cr = 0, cg = 0, cb = 0, ca = 0;
        if (morgana::ui::parseColor(r.colorHex, cr, cg, cb, ca)) { out.r = cr; out.g = cg; out.b = cb; }
        return out;
    }
    out.plain = id == "normal" || id == "common";
    out.label = id;
    out.label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(out.label[0])));
    auto colour = [&](Uint8 r, Uint8 g, Uint8 b) { out.r = r; out.g = g; out.b = b; };
    if (id == "refined" || id == "magic" || id == "uncommon") colour(96, 165, 250);
    else if (id == "rare" || id == "super") colour(250, 204, 21);
    else if (id == "relic" || id == "legendary") colour(251, 146, 60);
    else if (id == "unique" || id == "epic") colour(192, 132, 252);
    else if (id == "elite") colour(239, 68, 68);
    return out;
}

std::string attributeName(const AppContext& ctx, const std::string& id) {
    for (const auto& a : ctx.game.attributes) if (a.id == id) return a.name.empty() ? a.shortName : a.name;
    return upper(id);
}

std::string vitalName(const AppContext& ctx, const std::string& id) {
    for (const auto& v : ctx.game.vitals) if (v.id == id) return v.shortName.empty() ? v.name : v.shortName;
    return upper(id);
}

std::string kindLabel(const world::ItemSummary& def) {
    static const std::pair<const char*, const char*> kKinds[] = {
        {"WEAPON", N_("Weapon")}, {"SHIELD", N_("Shield")}, {"HELMET", N_("Helmet")}, {"ARMOR", N_("Armor")},
        {"BOOTS", N_("Boots")}, {"RING", N_("Ring")}, {"AMULET", N_("Amulet")}, {"TOOL", N_("Tool")}, {"AMMO", N_("Ammo")},
        {"CONSUMABLE", N_("Consumable")}, {"SPELL_SCROLL", N_("Spell scroll")}, {"KEY", N_("Key")},
        {"CURRENCY", N_("Currency")}, {"MATERIAL", N_("Material")}, {"QUEST", N_("Quest item")},
    };
    for (const auto& [id, word] : kKinds) if (def.type == id) return tr(word);
    return tr("Item");
}

std::vector<std::string> useHints(const AppContext& ctx, const world::ItemSummary& def) {
    std::vector<std::string> out;
    if (AppContext::isEquippableItem(def)) out.push_back(trf("Equip in: {slot}", {{"slot", slotLabel(ctx, def)}}));
    if (!def.classReqIds.empty()) {
        std::vector<std::string> names;
        for (const int cid : def.classReqIds) {
            const auto it = ctx.contentCatalog.classNames.find(cid);
            names.push_back(it != ctx.contentCatalog.classNames.end() ? it->second : "#" + std::to_string(cid));
        }
        out.push_back(trf("For: {classes}", {{"classes", joined(names, 4)}}));
    }
    std::vector<std::string> restores;
    for (const auto& [vital, amount] : def.restores) restores.push_back(std::to_string(amount) + " " + vitalName(ctx, vital));
    if (!restores.empty()) out.push_back(trf("Restores {amounts} when used", {{"amounts", joined(restores, 3)}}));
    if (def.type == "SPELL_SCROLL") out.push_back(tr("Use it to learn a spell"));
    if (def.type == "CURRENCY") out.push_back(tr("Spend it in shops"));
    if (def.type == "QUEST") out.push_back(tr("Keep it for a quest"));

    std::vector<const world::RecipeSummary*> recipes;
    for (const auto& [_, r] : ctx.recipeCatalog) {
        if (std::any_of(r.ingredients.begin(), r.ingredients.end(), [&](const auto& ing) { return ing.itemId == def.id; })) recipes.push_back(&r);
    }
    std::sort(recipes.begin(), recipes.end(), [](const auto* a, const auto* b) { return a->id < b->id; });
    std::vector<std::string> makes;
    for (const auto* r : recipes) {
        const auto it = ctx.itemCatalog.find(r->outputItemId);
        makes.push_back(it != ctx.itemCatalog.end() ? it->second.name : r->name);
    }
    if (!makes.empty()) out.push_back(trf("Crafts: {items}", {{"items", joined(makes, 4)}}));
    return out;
}

std::string plusLine(const world::GearTotals& t, int plus) {
    if (plus <= 0) return "";
    std::vector<std::string> gains;
    if (t.plusAttack > 0) gains.push_back(trf("ATK +{attackDamage}", {{"attackDamage", std::to_string(t.plusAttack)}}));
    if (t.plusDefense > 0) gains.push_back(trf("DEF +{armorDefense}", {{"armorDefense", std::to_string(t.plusDefense)}}));
    if (t.plusHp > 0) gains.push_back("+" + std::to_string(t.plusHp) + " HP");
    if (gains.empty()) return "";
    return trf("Upgrade +{plus} gives {gains}", {{"plus", std::to_string(plus)}, {"gains", joined(gains, 3)}});
}

std::string shortFact(const AppContext& ctx, const world::ItemSummary& def, const protocol::InventorySlot* stack) {
    std::string s;
    const protocol::InventorySlot plain;
    const auto totals = world::gearTotals(ctx.game, def, stack ? *stack : plain);
    if (totals.attack > 0) s = trf("ATK +{attackDamage}", {{"attackDamage", std::to_string(totals.attack)}});
    if (totals.defense > 0) s += (s.empty() ? "" : " ") + trf("DEF +{armorDefense}", {{"armorDefense", std::to_string(totals.defense)}});
    if (!s.empty()) return s;
    if (!def.restores.empty()) {
        std::vector<std::string> parts;
        for (const auto& [vital, amount] : def.restores) parts.push_back("+" + std::to_string(amount) + " " + vitalName(ctx, vital));
        return joined(parts, 2);
    }
    return kindLabel(def);
}

std::string actionLabel(const world::ItemSummary& def) {
    if (AppContext::isEquippableItem(def)) return tr("Equip");
    if (def.type == "MATERIAL" || def.type == "CURRENCY") return "";
    return tr("Use");
}

std::string spellCost(const AppContext& ctx, const world::SpellSummary& spell) {
    if (spell.costs.empty()) return spell.mpCost > 0 ? std::to_string(spell.mpCost) + " " + vitalName(ctx, "mp") : "";
    std::vector<std::string> parts;
    for (const auto& [vital, amount] : spell.costs) parts.push_back(std::to_string(amount) + " " + vitalName(ctx, vital));
    return joined(parts, 3);
}

std::vector<std::string> wrap(const std::string& text, std::size_t maxChars, std::size_t maxLines) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos < text.size() && out.size() < maxLines) {
        std::size_t end = std::min(text.size(), pos + maxChars);
        if (end < text.size()) {
            const std::size_t sp = text.rfind(' ', end);
            if (sp != std::string::npos && sp > pos) end = sp;
            else while (end > pos + 1 && (static_cast<unsigned char>(text[end]) & 0xC0U) == 0x80U) --end; // never inside a letter
        }
        out.push_back(text.substr(pos, end - pos));
        pos = end < text.size() && text[end] == ' ' ? end + 1 : end;
    }
    if (pos < text.size() && !out.empty()) out.back() += "...";
    return out;
}

} // namespace itemtext

namespace morgana::app {

void activateSetting(AppContext& ctx, int item) {
    switch (item) {
        case 2: ctx.toggleMute(); return;
        case 3: ctx.minimapVisible = !ctx.minimapVisible; break;
        case 4: ctx.nightMode = !ctx.nightMode; ctx.daylight = ctx.nightMode ? 0.35f : 1.0f; return;
        case 5: ctx.zoomSetting = morgana::core::WorldZoom::nextSetting(ctx.zoomSetting); break;
        case 6: ctx.ephemeralChat = !ctx.ephemeralChat; break;
        case 7: ctx.autoLootEnabled = !ctx.autoLootEnabled; break;
        case 8:
            ctx.screenShakeEnabled = !ctx.screenShakeEnabled;
            if (!ctx.screenShakeEnabled) ctx.shakeIntensity = 0.0f;
            break;
        case 9: ctx.rumbleEnabled = !ctx.rumbleEnabled; ctx.triggerRumble(22000, 22000, 90); break;
        case 10: ctx.tvSafeArea = !ctx.tvSafeArea; break;
        case 11:
            if (ctx.appearanceCatalog.has_value()) ctx.toggleAppearance();
            ctx.focusedAppearanceRow = 0;
            return;
        case 12: ctx.autoPotionThresholdPercent = ctx.autoPotionThresholdPercent == 0 ? 35 : (ctx.autoPotionThresholdPercent == 35 ? 50 : 0); break;
        case 13: ctx.colorblindPalette = !ctx.colorblindPalette; break;
        case 14: ctx.cycleCameraTilt(); return;
        case 15: ctx.crtOverlay = !ctx.crtOverlay; break;
        case 16:
            ctx.reducedMotion = !ctx.reducedMotion;
            if (ctx.reducedMotion) {
                ctx.shakeIntensity = 0.0f;
                ctx.hitStopRemainingSec = 0.0f;
                ctx.screenFlashAlpha = 0.0f;
                ctx.glitchBurstStartMs = 0;
            }
            break;
        case 17:
            ctx.highContrast = !ctx.highContrast;
            morgana::render::ui::setHighContrast(ctx.highContrast);
            break;
        case 18:
            ctx.soundCaptions = !ctx.soundCaptions;
            if (!ctx.soundCaptions) ctx.activeCaptions.clear();
            break;
        case 19:
            ctx.controlsOpen = true;
            ctx.settingsOpen = false;
            ctx.listeningAction.reset();
            ctx.focusedControlRow = 0;
            return;
        case 20: ctx.cycleLanguage(); return;
        case 21: ctx.settingsOpen = false; ctx.logout(); return;
        default: return;
    }
    ctx.savePersistedSettings();
}

} // namespace morgana::app
