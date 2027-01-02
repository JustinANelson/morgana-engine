#include "morgana/server/GameWiki.hpp"
#include "morgana/domain/explore/WorldMapTerrain.hpp"
#include "morgana/server/WikiHtml.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <miniz.h>

namespace morgana::server::wiki {

namespace {

using namespace morgana::domain;

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string lowerWords(std::string_view s) {
    std::string out = toLower(s);
    for (char& c : out) if (c == '_') c = ' ';
    return out;
}

template <typename E>
std::string enumToWords(E v) {
    for (const auto& e : schema::EnumTraits<E>::entries()) {
        if (e.value == v) return lowerWords(e.name);
    }
    return "";
}

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string hexColor(RgbColor c) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", c.r, c.g, c.b);
    return buf;
}

void setPixel(std::vector<uint8_t>& rgb, int w, int h, int x, int y, RgbColor c) {
    if (x < 0 || y < 0 || x >= w || y >= h) return;
    const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 3;
    rgb[idx] = c.r;
    rgb[idx + 1] = c.g;
    rgb[idx + 2] = c.b;
}

void fillRect(std::vector<uint8_t>& rgb, int w, int h, int rx, int ry, int rw, int rh, RgbColor c) {
    for (int y = ry; y < ry + rh; ++y) {
        for (int x = rx; x < rx + rw; ++x) setPixel(rgb, w, h, x, y, c);
    }
}

void fillCircle(std::vector<uint8_t>& rgb, int w, int h, int cx, int cy, int r, RgbColor c) {
    const int r2 = r * r;
    for (int dy = -r; dy <= r; ++dy) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dy * dy <= r2) setPixel(rgb, w, h, cx + dx, cy + dy, c);
        }
    }
}

const std::array<RgbColor, 8> kMarkerColours = {{
    {0xFF, 0x4D, 0x4D}, {0xFF, 0xB0, 0x2E}, {0xFF, 0xF0, 0x5A}, {0xC8, 0x6B, 0xFF},
    {0xFF, 0x6B, 0xC8}, {0x5A, 0xE6, 0xE6}, {0xFF, 0xFF, 0xFF}, {0xB8, 0xFF, 0x5A}
}};

} // namespace

void GameWiki::spellsIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, s] : catalog_.spells) {
        const double cd = static_cast<double>(s.cooldownTicks) / tps_;
        const double perSec = (cd > 0.0) ? (static_cast<double>(s.basePower) * std::max(1, s.hitCount) / cd) : 0.0;
        std::string costs;
        bool first = true;
        for (const auto& [k, v] : s.costs) {
            if (!first) costs += ", ";
            first = false;
            costs += std::to_string(v) + " " + vitalName(k);
        }
        std::string cls = "any";
        if (!s.classReqIds.empty()) {
            cls.clear();
            bool firstCls = true;
            for (int cid : s.classReqIds) {
                if (!firstCls) cls += ", ";
                firstCls = false;
                auto cit = catalog_.classes.find(cid);
                cls += (cit != catalog_.classes.end()) ? cit->second.name : ("#" + std::to_string(cid));
            }
        }
        rows.push_back({
            WikiHtml::numInt(s.id),
            WikiHtml::rawCell(WikiHtml::link("spell-" + std::to_string(s.id) + ".html", s.name)),
            WikiHtml::cell(enumToWords(s.targetType)),
            WikiHtml::numInt(s.levelReq),
            WikiHtml::cell(costs),
            WikiHtml::numInt(s.basePower),
            WikiHtml::numDouble(round1(cd)),
            WikiHtml::numDouble(round1(perSec)),
            WikiHtml::cell(cls)
        });
    }
    put("spells.html", "Spells", "spells.html",
        "<p class=\"muted\"><b>Power/s</b> is base power times hits divided by the cooldown in seconds.</p>" +
        WikiHtml::table({"ID", "Name", "Target", "Level", "Cost", "Power", "Cooldown s", "Power/s", "Classes"}, rows, "t-spells"));
}

void GameWiki::spellPage(const content::SpellDefinition& s) {
    std::string body;
    if (!trim(s.description).empty()) body += "<p>" + WikiHtml::esc(s.description) + "</p>";
    std::vector<std::pair<std::string, std::string>> f;
    f.emplace_back("Target", WikiHtml::esc(enumToWords(s.targetType)));
    f.emplace_back("Level required", std::to_string(s.levelReq));
    if (s.classReqIds.empty()) {
        f.emplace_back("Classes", "any");
    } else {
        std::string cls;
        bool firstCls = true;
        for (int cid : s.classReqIds) { if (!firstCls) cls += ", "; firstCls = false; cls += classLink(cid); }
        f.emplace_back("Classes", std::move(cls));
    }
    if (!s.costs.empty()) {
        std::string costs; bool first = true;
        for (const auto& [k, v] : s.costs) { if (!first) costs += ", "; first = false; costs += std::to_string(v) + " " + vitalName(k); }
        f.emplace_back("Cost", WikiHtml::esc(costs));
    }
    f.emplace_back(s.isHealing ? "Healing" : "Power",
        std::to_string(s.basePower) + (s.hitCount > 1 ? (" x " + std::to_string(s.hitCount) + " hits") : ""));
    f.emplace_back("Cast / cooldown", seconds(s.castTimeTicks) + " / " + seconds(s.cooldownTicks));
    f.emplace_back("Range", std::to_string(s.rangeTiles) + " tiles" +
        (s.aoeRadiusTiles > 0 ? (", radius " + std::to_string(s.aoeRadiusTiles)) : ""));
    if (s.statusEffectType.has_value()) {
        f.emplace_back("Effect", WikiHtml::esc(enumToWords(*s.statusEffectType) +
            " " + std::to_string(s.statusMagnitude) + " for " + seconds(s.statusDurationTicks)));
    }
    f.emplace_back("Spell levels", "up to " + std::to_string(s.maxSpellLevel) + " (" + std::to_string(s.castsPerLevel) + " casts each)");
    body += WikiHtml::facts(f);

    std::string books;
    for (const auto& [_, it] : catalog_.items) {
        if (it.teachSpellId == s.id) { if (!books.empty()) books += ", "; books += itemLink(it.id); }
    }
    if (!books.empty()) body += "<h2>Taught by</h2><p>" + books + "</p>";

    std::string users;
    for (const auto& [_, n] : catalog_.npcs) {
        if (std::find(n.spellIds.begin(), n.spellIds.end(), s.id) != n.spellIds.end()) {
            if (!users.empty()) users += ", ";
            users += npcLink(n.id);
        }
    }
    if (!users.empty()) body += "<h2>Used by</h2><p>" + users + "</p>";
    put("spell-" + std::to_string(s.id) + ".html", s.name, "spells.html", body);
}

std::string GameWiki::objectiveText(const event::QuestObjective& o) const {
    std::string target;
    std::string verb;
    switch (o.type) {
        case event::QuestObjectiveType::KILL_NPC: target = npcLink(o.targetId); verb = "Defeat"; break;
        case event::QuestObjectiveType::COLLECT_ITEM: target = itemLink(o.targetId); verb = "Collect"; break;
        case event::QuestObjectiveType::TALK_TO_NPC: target = npcLink(o.targetId); verb = "Talk to"; break;
        case event::QuestObjectiveType::HARVEST_RESOURCE: {
            auto it = catalog_.resources.find(o.targetId);
            target = (it != catalog_.resources.end()) ? WikiHtml::esc(it->second.name) : ("resource #" + std::to_string(o.targetId));
            verb = "Gather from";
            break;
        }
        case event::QuestObjectiveType::CRAFT_RECIPE: {
            auto it = catalog_.recipes.find(o.targetId);
            target = (it != catalog_.recipes.end()) ? WikiHtml::esc(it->second.name) : ("recipe #" + std::to_string(o.targetId));
            verb = "Craft";
            break;
        }
        case event::QuestObjectiveType::VISIT_MAP: target = mapLink(o.targetId); verb = "Visit"; break;
    }
    return verb + " " + (o.requiredCount > 1 ? (std::to_string(o.requiredCount) + "x ") : "") + target;
}

void GameWiki::questsIndex() {
    std::vector<const event::QuestDefinition*> sorted;
    for (const auto& [_, q] : catalog_.quests) sorted.push_back(&q);
    std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) {
        if (a->levelReq != b->levelReq) return a->levelReq < b->levelReq;
        return a->id < b->id;
    });
    std::vector<std::vector<WikiCell>> rows;
    for (const auto* q : sorted) {
        const auto need = game_.xpToNext(std::max(1, q->levelReq));
        WikiCell pctCell = WikiHtml::cell("-");
        if (need.has_value() && *need > 0) {
            const double p = round1(static_cast<double>(q->reward.xp) * 100.0 / static_cast<double>(*need));
            pctCell = WikiHtml::cell(trimDouble(p) + "%", p);
        }
        rows.push_back({
            WikiHtml::numInt(q->id), WikiHtml::rawCell(WikiHtml::link("quest-" + std::to_string(q->id) + ".html", q->name)),
            WikiHtml::numInt(q->levelReq), WikiHtml::numInt(static_cast<int64_t>(q->objectives.size())),
            WikiHtml::numInt(q->reward.xp), pctCell,
            WikiHtml::numInt(q->reward.currencyAmount), WikiHtml::cell(q->repeatable ? "yes" : "")
        });
    }
    std::string curTitle = currencyName_;
    if (!curTitle.empty()) curTitle[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(curTitle[0])));
    put("quests.html", "Quests", "quests.html",
        "<p class=\"muted\"><b>% of level</b> is the quest's experience against what a character at its level requirement needs to level up.</p>" +
        WikiHtml::table({"ID", "Name", "Level", "Objectives", "XP", "% of level", curTitle, "Repeatable"}, rows, "t-quests"));
}

void GameWiki::questPage(const event::QuestDefinition& q) {
    std::string body;
    if (!trim(q.summary).empty()) body += "<p>" + WikiHtml::esc(q.summary) + "</p>";
    std::vector<std::pair<std::string, std::string>> f;
    f.emplace_back("Level required", std::to_string(q.levelReq));
    if (!q.prerequisiteQuestIds.empty()) {
        std::string pre;
        bool first = true;
        for (int pid : q.prerequisiteQuestIds) {
            if (!first) pre += ", ";
            first = false;
            auto it = catalog_.quests.find(pid);
            pre += (it != catalog_.quests.end()) ? questLink(it->second) : ("quest #" + std::to_string(pid));
        }
        f.emplace_back("After", std::move(pre));
    }
    if (q.repeatable) f.emplace_back("Repeatable", "yes");
    std::string rew = money(q.reward.xp) + " XP, " + money(q.reward.currencyAmount) + " " + WikiHtml::esc(currencyName_);
    for (const auto& it : q.reward.items) rew += ", " + std::to_string(it.amount) + "x " + itemLink(it.itemId);
    if (q.reward.teachSpellId != 0) rew += ", teaches " + spellLink(q.reward.teachSpellId);
    f.emplace_back("Reward", std::move(rew));
    body += WikiHtml::facts(f);
    body += "<h2>Objectives</h2><ul>";
    for (const auto& o : q.objectives) body += "<li>" + objectiveText(o) + "</li>";
    body += "</ul>";
    if (!trim(q.startText).empty()) body += "<h2>Offer text</h2><p>" + WikiHtml::esc(q.startText) + "</p>";
    if (!trim(q.inProgressText).empty()) body += "<h2>In progress text</h2><p>" + WikiHtml::esc(q.inProgressText) + "</p>";
    if (!trim(q.completionText).empty()) body += "<h2>Complete text</h2><p>" + WikiHtml::esc(q.completionText) + "</p>";
    std::string next;
    for (const auto& [_, other] : catalog_.quests) {
        if (std::find(other.prerequisiteQuestIds.begin(), other.prerequisiteQuestIds.end(), q.id) != other.prerequisiteQuestIds.end()) {
            if (!next.empty()) next += ", ";
            next += questLink(other);
        }
    }
    if (!next.empty()) body += "<h2>Unlocks</h2><p>" + next + "</p>";
    put("quest-" + std::to_string(q.id) + ".html", q.name, "quests.html", body);
}

void GameWiki::recipesIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, r] : catalog_.recipes) {
        int64_t cost = 0;
        std::string ings;
        for (size_t i = 0; i < r.ingredients.size(); ++i) {
            if (i > 0) ings += ", ";
            const auto& ing = r.ingredients[i];
            auto iit = catalog_.items.find(ing.itemId);
            cost += static_cast<int64_t>(iit != catalog_.items.end() ? iit->second.price : 0) * ing.amount;
            ings += std::to_string(ing.amount) + "x " + itemLink(ing.itemId);
        }
        auto oit = catalog_.items.find(r.outputItemId);
        const int64_t value = static_cast<int64_t>(oit != catalog_.items.end() ? oit->second.price : 0) * r.outputAmount;
        rows.push_back({
            WikiHtml::numInt(r.id), WikiHtml::cell(r.name),
            WikiHtml::cell(enumToWords(r.stationType)),
            WikiHtml::numInt(r.levelReq), WikiHtml::rawCell(ings),
            WikiHtml::rawCell(std::to_string(r.outputAmount) + "x " + itemLink(r.outputItemId)),
            WikiHtml::numInt(cost), WikiHtml::numInt(value), WikiHtml::numInt(value - cost), WikiHtml::numInt(r.xpReward)
        });
    }
    put("recipes.html", "Recipes", "recipes.html",
        "<p class=\"muted\"><b>Margin</b> is the output's base price minus the ingredients' base prices.</p>" +
        WikiHtml::table({"ID", "Recipe", "Station", "Level", "Ingredients", "Makes", "Cost", "Value", "Margin", "XP"}, rows, "t-recipes"));
}

void GameWiki::shopsIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, s] : catalog_.shops) {
        std::string keepers;
        for (const auto& [__, n] : catalog_.npcs) {
            if (n.shopId == s.id) { if (!keepers.empty()) keepers += ", "; keepers += npcLink(n.id); }
        }
        rows.push_back({
            WikiHtml::numInt(s.id), WikiHtml::rawCell(WikiHtml::link("shop-" + std::to_string(s.id) + ".html", s.name)),
            WikiHtml::numInt(static_cast<int64_t>(s.entries.size())),
            WikiHtml::cellInt(std::to_string(s.buyRatePercent) + "%", s.buyRatePercent),
            WikiHtml::cellInt(std::to_string(s.sellRatePercent) + "%", s.sellRatePercent),
            WikiHtml::rawCell(keepers)
        });
    }
    put("shops.html", "Shops", "shops.html",
        "<p class=\"muted\"><b>Buy</b> is the price players pay as a percent of an item's base price; <b>Sell</b> is what the shop pays them.</p>" +
        WikiHtml::table({"ID", "Shop", "Items", "Buy", "Sell", "Shopkeepers"}, rows, "t-shops"));
}

void GameWiki::shopPage(const content::ShopDefinition& s) {
    std::string keepers;
    for (const auto& [_, n] : catalog_.npcs) {
        if (n.shopId == s.id) { if (!keepers.empty()) keepers += ", "; keepers += npcLink(n.id); }
    }
    if (keepers.empty()) keepers = "none";
    std::string body = WikiHtml::facts({
        {"Players pay", std::to_string(s.buyRatePercent) + "% of base price"},
        {"Shop pays", std::to_string(s.sellRatePercent) + "% of base price"},
        {"Shopkeepers", keepers}
    });
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& e : s.entries) {
        auto iit = catalog_.items.find(e.itemId);
        const int base = (iit != catalog_.items.end()) ? iit->second.price : 0;
        const int64_t price = (e.priceOverride > 0) ? e.priceOverride : (static_cast<int64_t>(base) * s.buyRatePercent / 100);
        auto cit = catalog_.items.find(e.currencyItemId);
        rows.push_back({
            WikiHtml::rawCell(itemLink(e.itemId)), WikiHtml::numInt(iit != catalog_.items.end() ? iit->second.levelReq : 0),
            WikiHtml::numInt(price), WikiHtml::cell(cit != catalog_.items.end() ? cit->second.name : currencyName_)
        });
    }
    body += "<h2>For sale</h2>" + WikiHtml::table({"Item", "Level", "Price", "Currency"}, rows, "t-shopitems", false);
    put("shop-" + std::to_string(s.id) + ".html", s.name, "shops.html", body);
}

void GameWiki::resourcesIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, r] : catalog_.resources) {
        rows.push_back({
            WikiHtml::numInt(r.id), WikiHtml::cell(r.name),
            WikiHtml::cell(enumToWords(r.category)),
            WikiHtml::cell(enumToWords(r.requiredTool)),
            WikiHtml::rawCell(itemLink(r.rewardItemId)),
            WikiHtml::cell(std::to_string(r.minYield) + "-" + std::to_string(r.maxYield)),
            WikiHtml::numInt(r.maxHealth), WikiHtml::cellInt(seconds(r.respawnTicks), r.respawnTicks), WikiHtml::numInt(r.xpReward)
        });
    }
    put("resources.html", "Resources", "resources.html",
        WikiHtml::table({"ID", "Name", "Kind", "Tool", "Gives", "Yield", "Swings", "Respawn", "XP"}, rows, "t-resources"));
}

std::vector<int> GameWiki::monsterLevels(const map::MapDefinition& m) const {
    std::vector<int> lv;
    for (const auto& sp : m.npcSpawns) {
        auto nit = catalog_.npcs.find(sp.npcId);
        if (nit != catalog_.npcs.end() && isMonster(nit->second)) lv.push_back(nit->second.level);
    }
    return lv;
}

void GameWiki::mapsIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, m] : catalog_.maps) {
        const auto lv = monsterLevels(m);
        std::string lvText = "-";
        int64_t lvSort = 0;
        if (!lv.empty()) {
            const auto [mn, mx] = std::minmax_element(lv.begin(), lv.end());
            lvSort = *mn;
            lvText = (*mn == *mx) ? std::to_string(*mn) : (std::to_string(*mn) + "-" + std::to_string(*mx));
        }
        rows.push_back({
            WikiHtml::numInt(m.id), WikiHtml::rawCell(WikiHtml::link("map-" + std::to_string(m.id) + ".html", m.name)),
            WikiHtml::cellInt(std::to_string(m.width) + " x " + std::to_string(m.height), static_cast<int64_t>(m.width) * m.height),
            WikiHtml::cell(enumToWords(m.moral)),
            WikiHtml::cellInt(lvText, lvSort),
            WikiHtml::numInt(static_cast<int64_t>(lv.size())),
            WikiHtml::numInt(static_cast<int64_t>(m.npcSpawns.size() - lv.size()))
        });
    }
    put("maps.html", "Maps", "maps.html",
        WikiHtml::table({"ID", "Map", "Size", "Rules", "Monster levels", "Monsters", "Other NPCs"}, rows, "t-maps"));
}

std::vector<uint8_t> GameWiki::mapImage(const map::MapDefinition& m, const std::map<int, RgbColor>& colourOf) {
    const auto thumb = explore::WorldMapTerrain::thumbnail(m);
    const int px = std::clamp(512 / std::max({1, thumb.cols, thumb.rows}), 2, 8);
    const int w = std::max(1, thumb.cols * px);
    const int h = std::max(1, thumb.rows * px);
    std::vector<uint8_t> rgb(static_cast<size_t>(w) * static_cast<size_t>(h) * 3, 0);
    for (int row = 0; row < thumb.rows; ++row) {
        for (int col = 0; col < thumb.cols; ++col) {
            const char ch = thumb.at(col, row);
            RgbColor c{0x2E, 0x61, 0x38};
            if (ch == explore::WorldMapTerrain::kBlocked) c = {0x59, 0x61, 0x73};
            else if (ch == explore::WorldMapTerrain::kWater) c = {0x26, 0x59, 0xBF};
            else if (ch == explore::WorldMapTerrain::kWarp) c = {0x33, 0xD9, 0xE6};
            fillRect(rgb, w, h, col * px, row * px, px, px, c);
        }
    }
    const double tilePx = static_cast<double>(px) / static_cast<double>(std::max(1, thumb.scale));
    const int r = std::max(3, px / 2 + 2);
    for (const auto& s : m.npcSpawns) {
        auto it = colourOf.find(s.npcId);
        if (it == colourOf.end()) continue;
        const int cx = static_cast<int>((static_cast<double>(s.spawnX) + 0.5) * tilePx);
        const int cy = static_cast<int>((static_cast<double>(s.spawnY) + 0.5) * tilePx);
        fillCircle(rgb, w, h, cx, cy, r + 1, {0, 0, 0});
        fillCircle(rgb, w, h, cx, cy, r, it->second);
    }
    size_t pngLen = 0;
    void* pngPtr = tdefl_write_image_to_png_file_in_memory(rgb.data(), w, h, 3, &pngLen);
    if (!pngPtr || pngLen == 0) return {};
    std::vector<uint8_t> out(static_cast<const uint8_t*>(pngPtr), static_cast<const uint8_t*>(pngPtr) + pngLen);
    mz_free(pngPtr);
    return out;
}

void GameWiki::mapPage(const map::MapDefinition& m) {
    std::map<int, std::vector<const map::MapNpcSpawnSlot*>> spawnGroups;
    for (const auto& sp : m.npcSpawns) spawnGroups[sp.npcId].push_back(&sp);
    std::vector<int> monsterIds;
    for (const auto& [npcId, _] : spawnGroups) {
        auto nit = catalog_.npcs.find(npcId);
        if (nit != catalog_.npcs.end() && isMonster(nit->second)) monsterIds.push_back(npcId);
    }
    std::sort(monsterIds.begin(), monsterIds.end(), [&](int a, int b) {
        return catalog_.npcs.at(a).level < catalog_.npcs.at(b).level;
    });
    std::map<int, RgbColor> colourOf;
    for (size_t i = 0; i < monsterIds.size(); ++i) colourOf[monsterIds[i]] = kMarkerColours[i % kMarkerColours.size()];
    out_["map-" + std::to_string(m.id) + ".png"] = mapImage(m, colourOf);

    std::map<int, std::vector<std::pair<int, int>>> warps;
    for (size_t idx = 0; idx < m.cells.size(); ++idx) {
        if (const auto* w = m.cells[idx].find<map::tile_attr::Warp>()) {
            warps[w->targetMapId].emplace_back(static_cast<int>(idx % static_cast<size_t>(m.width)), static_cast<int>(idx / static_cast<size_t>(m.width)));
        }
    }

    std::vector<std::pair<std::string, std::string>> f;
    f.emplace_back("Size", std::to_string(m.width) + " x " + std::to_string(m.height) + " tiles");
    f.emplace_back("Rules", WikiHtml::esc(enumToWords(m.moral)));
    if (m.isIndoors) f.emplace_back("Setting", "indoors");
    if (m.instanced) f.emplace_back("Instanced", "one copy per " + WikiHtml::esc(enumToWords(m.instanceOwner)));
    if (m.generator.has_value()) f.emplace_back("Generated floors", m.generator->bossNpcId != 0 ? ("boss: " + npcLink(m.generator->bossNpcId)) : "yes");
    std::vector<std::pair<std::string, int>> borders = {
        {"North", m.neighbors.northMapId}, {"South", m.neighbors.southMapId},
        {"East", m.neighbors.eastMapId}, {"West", m.neighbors.westMapId}
    };
    std::string bText;
    for (const auto& [label, bid] : borders) {
        if (bid == 0) continue;
        if (!bText.empty()) bText += ", ";
        bText += label + ": " + mapLink(bid);
    }
    if (!bText.empty()) f.emplace_back("Borders", std::move(bText));

    std::string body = WikiHtml::facts(f);
    body += "<h2>Map</h2><p class=\"muted\">Terrain from the map's tiles: water blue, walls grey, warps cyan. Dots mark monster spawns, coloured as in the table below.</p>";
    body += "<img class=\"map\" src=\"map-" + std::to_string(m.id) + ".png\" alt=\"Map of " + WikiHtml::esc(m.name) + "\">";
    if (!monsterIds.empty()) {
        std::vector<std::vector<WikiCell>> rows;
        for (int id : monsterIds) {
            const auto& n = catalog_.npcs.at(id);
            const auto& slots = spawnGroups.at(id);
            std::string pos;
            const size_t lim = std::min<size_t>(8, slots.size());
            for (size_t i = 0; i < lim; ++i) {
                if (i > 0) pos.push_back(' ');
                pos += "(" + std::to_string(slots[i]->spawnX) + "," + std::to_string(slots[i]->spawnY) + ")";
            }
            if (slots.size() > 8) pos += " ...";
            auto sit = stats_.find(id);
            rows.push_back({
                WikiHtml::rawCell("<span style=\"color:" + hexColor(colourOf.at(id)) + "\">&#9679;</span>"),
                WikiHtml::rawCell(npcLink(id)), WikiHtml::numInt(n.level),
                WikiHtml::numInt(sit != stats_.end() ? sit->second.hp : 0),
                WikiHtml::numInt(n.xpReward), WikiHtml::numInt(static_cast<int64_t>(slots.size())), WikiHtml::cell(pos)
            });
        }
        body += "<h2>Monsters</h2>" + WikiHtml::table({"", "Monster", "Level", "HP", "XP", "Spawns", "Positions"}, rows, "t-mapmonsters", false);
    }
    std::string others;
    for (const auto& [id, _] : spawnGroups) {
        if (std::find(monsterIds.begin(), monsterIds.end(), id) != monsterIds.end()) continue;
        std::string extra;
        if (auto nit = catalog_.npcs.find(id); nit != catalog_.npcs.end() && !trim(nit->second.title).empty()) {
            extra = " <span class=\"muted\">(" + WikiHtml::esc(nit->second.title) + ")</span>";
        }
        others += "<li>" + npcLink(id) + extra + "</li>";
    }
    if (!others.empty()) body += "<h2>Other NPCs</h2><ul>" + others + "</ul>";
    if (!warps.empty()) {
        body += "<h2>Warps</h2><ul>";
        for (const auto& [target, list] : warps) {
            body += "<li>To " + mapLink(target) + ": " + std::to_string(list.size()) + " tile" + (list.size() == 1 ? "" : "s") +
                    ", e.g. (" + std::to_string(list.front().first) + ", " + std::to_string(list.front().second) + ")</li>";
        }
        body += "</ul>";
    }
    put("map-" + std::to_string(m.id) + ".html", m.name, "maps.html", body);
}

void GameWiki::classesIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, c] : catalog_.classes) {
        std::string base, growth;
        bool fb = true, fg = true;
        for (const auto& [k, v] : c.baseAttributes) { if (!fb) base += ", "; fb = false; base += attrName(k) + " " + std::to_string(v); }
        for (const auto& [k, v] : c.autoStatGrowthPerLevel) { if (!fg) growth += ", "; fg = false; growth += "+" + std::to_string(v) + " " + attrName(k); }
        rows.push_back({
            WikiHtml::numInt(c.id), WikiHtml::rawCell(WikiHtml::link("class-" + std::to_string(c.id) + ".html", c.name)),
            WikiHtml::cell(base), WikiHtml::cell(growth), WikiHtml::numInt(c.statPointsPerLevel)
        });
    }
    put("classes.html", "Classes", "classes.html",
        WikiHtml::table({"ID", "Class", "Base attributes", "Growth per level", "Points per level"}, rows, "t-classes", false));
}

void GameWiki::classPage(const content::ClassDefinition& c) {
    std::string body;
    if (!trim(c.description).empty()) body += "<p>" + WikiHtml::esc(c.description) + "</p>";
    std::string base, growth;
    bool fb = true, fg = true;
    for (const auto& [k, v] : c.baseAttributes) { if (!fb) base += ", "; fb = false; base += attrName(k) + " " + std::to_string(v); }
    for (const auto& [k, v] : c.autoStatGrowthPerLevel) { if (!fg) growth += ", "; fg = false; growth += "+" + std::to_string(v) + " " + attrName(k) + " per level"; }
    if (growth.empty()) growth = "none";
    body += WikiHtml::facts({
        {"Base attributes", WikiHtml::esc(base)},
        {"Automatic growth", WikiHtml::esc(growth)},
        {"Free points", std::to_string(c.statPointsPerLevel) + " per level"},
        {"Starts on", mapLink(c.startMapId) + " at (" + std::to_string(c.startX) + ", " + std::to_string(c.startY) + ")"}
    });
    if (!c.startingItems.empty()) {
        body += "<h2>Starting items</h2><ul>";
        for (const auto& it : c.startingItems) body += "<li>" + std::to_string(it.amount) + "x " + itemLink(it.itemId) + "</li>";
        body += "</ul>";
    }
    std::vector<const content::SpellDefinition*> spells;
    for (const auto& [_, s] : catalog_.spells) {
        if (std::find(s.classReqIds.begin(), s.classReqIds.end(), c.id) != s.classReqIds.end() ||
            std::find(c.startingSpellIds.begin(), c.startingSpellIds.end(), s.id) != c.startingSpellIds.end()) {
            spells.push_back(&s);
        }
    }
    std::sort(spells.begin(), spells.end(), [](const auto* a, const auto* b) { return a->levelReq < b->levelReq; });
    if (!spells.empty()) {
        std::vector<std::vector<WikiCell>> rows;
        for (const auto* s : spells) {
            rows.push_back({WikiHtml::rawCell(spellLink(s->id)), WikiHtml::numInt(s->levelReq), WikiHtml::numInt(s->basePower), WikiHtml::numDouble(round1(static_cast<double>(s->cooldownTicks) / tps_))});
        }
        body += "<h2>" + WikiHtml::esc(content::abilityTerminologyLabels(c.abilityTerminology).pluralLabel) + "</h2>" +
                WikiHtml::table({"Name", "Level", "Power", "Cooldown s"}, rows, "t-classspells", false);
    }
    put("class-" + std::to_string(c.id) + ".html", c.name, "classes.html", body);
}

void GameWiki::balancePage() {
    std::string body = "<p class=\"note\">Everything here is computed from the data files. The numbers are for comparing content with other content "
        "(is this monster worth more experience than its neighbours? does this recipe lose money?), not predictions of play.</p><h2>Experience curve</h2>";
    const int maxLevel = game_.definition().progression.maxLevel;
    int64_t cumulative = 0;
    std::vector<std::vector<WikiCell>> levels;
    for (int lv = 1; lv < maxLevel; ++lv) {
        const int64_t need = game_.xpToNext(lv).value_or(0);
        cumulative += need;
        std::vector<double> nearXp;
        for (const auto& [_, st] : stats_) if (std::abs(st.npc->level - lv) <= 2) nearXp.push_back(static_cast<double>(st.npc->xpReward));
        const double avgXp = median(nearXp);
        levels.push_back({
            WikiHtml::numInt(lv), WikiHtml::numInt(need), WikiHtml::numInt(cumulative),
            nearXp.empty() ? WikiHtml::cell("-") : WikiHtml::numDouble(round1(avgXp)),
            (nearXp.empty() || avgXp <= 0.0) ? WikiHtml::cell("-") : WikiHtml::numDouble(round1(static_cast<double>(need) / avgXp)),
            WikiHtml::numInt(static_cast<int64_t>(nearXp.size()))
        });
    }
    body += "<p class=\"muted\"><b>Typical kills</b> is the experience to the next level divided by the median experience of monsters within 2 levels. "
            "A jump in this column marks a level that will feel much slower or faster than its neighbours.</p>";
    body += WikiHtml::table({"Level", "XP to next", "Total XP", "Median monster XP", "Typical kills", "Monsters nearby"}, levels, "t-curve");

    body += "<h2>Monsters that stand out</h2>";
    std::vector<std::vector<WikiCell>> flagged;
    for (const auto* n : monsters_) {
        const auto& m = stats_.at(n->id);
        const auto f = flagsFor(m);
        if (f.empty()) continue;
        std::string fs; for (size_t i = 0; i < f.size(); ++i) { if (i > 0) fs += ", "; fs += f[i]; }
        flagged.push_back({WikiHtml::rawCell(npcLink(n->id)), WikiHtml::numInt(n->level), WikiHtml::cell(fs)});
    }
    body += flagged.empty() ? "<p class=\"good\">Nothing stands out.</p>"
                            : WikiHtml::table({"Monster", "Level", "Flags"}, flagged, "t-flagged");

    std::vector<std::vector<WikiCell>> lootRows;
    for (const auto* n : monsters_) {
        const auto& m = stats_.at(n->id);
        lootRows.push_back({WikiHtml::rawCell(npcLink(n->id)), WikiHtml::numInt(n->level), WikiHtml::numInt(m.hp), WikiHtml::numInt(n->xpReward),
            WikiHtml::numDouble(round1(m.lootValue)), WikiHtml::numDouble(m.hp > 0 ? round2(m.lootValue / m.hp) : 0.0)});
    }
    body += "<h2>Loot per kill by level</h2>" + WikiHtml::table({"Monster", "Level", "HP", "XP", "Loot value", "Value per HP"}, lootRows, "t-loot");

    std::vector<std::vector<WikiCell>> losing;
    for (const auto& [_, r] : catalog_.recipes) {
        int64_t cost = 0;
        for (const auto& ing : r.ingredients) {
            auto iit = catalog_.items.find(ing.itemId);
            cost += static_cast<int64_t>(iit != catalog_.items.end() ? iit->second.price : 0) * ing.amount;
        }
        auto oit = catalog_.items.find(r.outputItemId);
        const int64_t val = static_cast<int64_t>(oit != catalog_.items.end() ? oit->second.price : 0) * r.outputAmount;
        if (val < cost) losing.push_back({WikiHtml::cell(r.name), WikiHtml::numInt(cost), WikiHtml::numInt(val), WikiHtml::numInt(val - cost)});
    }
    body += "<h2>Crafting that loses money</h2>" + (losing.empty()
        ? "<p class=\"good\">Every recipe's output is worth at least its ingredients.</p>"
        : ("<p class=\"muted\">Not necessarily wrong (crafting also gives experience), but worth a look.</p>" +
           WikiHtml::table({"Recipe", "Cost", "Value", "Margin"}, losing, "t-losing", false)));

    std::vector<std::vector<WikiCell>> loops;
    for (const auto& [_, s] : catalog_.shops) {
        for (const auto& e : s.entries) {
            auto iit = catalog_.items.find(e.itemId);
            if (iit == catalog_.items.end()) continue;
            const int64_t buy = (e.priceOverride > 0) ? e.priceOverride : (static_cast<int64_t>(iit->second.price) * s.buyRatePercent / 100);
            const int64_t sell = static_cast<int64_t>(iit->second.price) * s.sellRatePercent / 100;
            if (e.currencyItemId == s.currencyItemId && sell > buy) {
                loops.push_back({WikiHtml::rawCell(WikiHtml::link("shop-" + std::to_string(s.id) + ".html", s.name)),
                    WikiHtml::rawCell(itemLink(iit->second.id)), WikiHtml::numInt(buy), WikiHtml::numInt(sell)});
            }
        }
    }
    body += "<h2>Shop loops</h2>" + (loops.empty()
        ? "<p class=\"good\">No shop pays more for an item than it sells it for.</p>"
        : ("<p class=\"bad\">Buying and reselling these at the same shop makes money without limit.</p>" +
           WikiHtml::table({"Shop", "Item", "Buy", "Sell"}, loops, "t-loops", false)));

    std::string unopt, unsp, unmat;
    size_t unoptN = 0, unspN = 0, unmatN = 0;
    for (const auto& [_, i] : catalog_.items) {
        if (i.type != item::ItemType::CURRENCY && !droppedBy_.contains(i.id) && !soldBy_.contains(i.id) &&
            !craftedBy_.contains(i.id) && !gatheredFrom_.contains(i.id) && !questRewards_.contains(i.id) && !startingItemOf_.contains(i.id)) {
            if (!unopt.empty()) unopt += ", ";
            unopt += itemLink(i.id);
            ++unoptN;
        }
        if (i.type == item::ItemType::MATERIAL && !usedIn_.contains(i.id) && !questObjectiveItems_.contains(i.id)) {
            if (!unmat.empty()) unmat += ", ";
            unmat += itemLink(i.id);
            ++unmatN;
        }
    }
    for (const auto* n : monsters_) {
        if (!isPlaced(n->id)) { if (!unsp.empty()) unsp += ", "; unsp += npcLink(n->id); ++unspN; }
    }
    body += "<h2>Data problems</h2><ul>";
    body += "<li>" + std::to_string(unoptN) + " item(s) nothing in the data gives a player" + (unoptN ? (": " + unopt) : "") + "</li>";
    body += "<li>" + std::to_string(unspN) + " monster(s) that never spawn" + (unspN ? (": " + unsp) : "") + "</li>";
    body += "<li>" + std::to_string(unmatN) + " material(s) no recipe or quest uses" + (unmatN ? (": " + unmat) : "") + "</li></ul>";
    put("balance.html", "Balance", "balance.html", body);
}

} // namespace morgana::server::wiki
