#include "morgana/server/GameWiki.hpp"
#include "morgana/server/WikiHtml.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace morgana::server::wiki {

namespace {

using namespace morgana::domain;

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string lowerWords(std::string_view enumName) {
    std::string out = toLower(enumName);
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

std::string itemTypeName(item::ItemType t) {
    return enumToWords(t);
}

std::string npcBehaviorName(content::NpcBehavior b) {
    return enumToWords(b);
}

std::string stationTypeName(content::CraftingStationType t) {
    return enumToWords(t);
}

std::string resourceCategoryName(content::ResourceCategory c) {
    return enumToWords(c);
}

std::string addCommas(int64_t v) {
    const bool neg = v < 0;
    uint64_t n = neg ? (static_cast<uint64_t>(-(v + 1)) + 1ULL) : static_cast<uint64_t>(v);
    std::string s = std::to_string(n);
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i > 0 && (s.size() - i) % 3 == 0) out.push_back(',');
        out.push_back(s[i]);
    }
    return neg ? ("-" + out) : out;
}

} // namespace

double GameWiki::round1(double v) noexcept {
    return std::floor(v * 10.0 + 0.5) / 10.0;
}

double GameWiki::round2(double v) noexcept {
    return std::floor(v * 100.0 + 0.5) / 100.0;
}

double GameWiki::median(const std::vector<double>& values) {
    if (values.empty()) return 0.0;
    std::vector<double> s = values;
    std::sort(s.begin(), s.end());
    const size_t n = s.size();
    return (n % 2 == 1) ? s[n / 2] : (s[n / 2 - 1] + s[n / 2]) / 2.0;
}

bool GameWiki::isMonster(const content::NpcDefinition& n) noexcept {
    return (n.behavior == content::NpcBehavior::PASSIVE || n.behavior == content::NpcBehavior::ATTACK_ON_SIGHT) &&
           n.xpReward > 0;
}

GameWiki::GameWiki(const game::CompiledGame& game, const validation::ContentCatalog& catalog)
    : game_(game), catalog_(catalog), gameName_(game.definition().name), lifeVital_(game.lifeVitalId()) {
    std::optional<int> bestCurId;
    for (const auto& [id, it] : catalog_.items) {
        if (it.type == item::ItemType::CURRENCY) {
            if (!bestCurId.has_value() || id < *bestCurId) {
                bestCurId = id;
                currencyName_ = it.name;
            }
        }
    }
    if (currencyName_.empty()) currencyName_ = "gold";

    for (const auto& [_, n] : catalog_.npcs) {
        for (const auto& d : n.drops) {
            droppedBy_[d.itemId].push_back(DropSource{&n, d.minAmount, d.maxAmount, d.chancePpm()});
        }
    }
    for (const auto& [_, s] : catalog_.shops) {
        for (const auto& e : s.entries) {
            int base = e.priceOverride;
            if (base <= 0) {
                auto iit = catalog_.items.find(e.itemId);
                base = (iit != catalog_.items.end()) ? iit->second.price : 0;
            }
            const int64_t price = (e.priceOverride > 0)
                ? static_cast<int64_t>(e.priceOverride)
                : (static_cast<int64_t>(base) * s.buyRatePercent / 100);
            auto cit = catalog_.items.find(e.currencyItemId);
            soldBy_[e.itemId].push_back(ShopSource{&s, price, cit != catalog_.items.end() ? cit->second.name : currencyName_});
        }
    }
    for (const auto& [_, r] : catalog_.recipes) {
        craftedBy_[r.outputItemId].push_back(&r);
        for (const auto& ing : r.ingredients) usedIn_[ing.itemId].push_back(&r);
    }
    for (const auto& [_, r] : catalog_.resources) {
        gatheredFrom_[r.rewardItemId].push_back(&r);
        for (const auto& b : r.bonusDrops) gatheredFrom_[b.itemId].push_back(&r);
    }
    for (const auto& [_, q] : catalog_.quests) {
        for (const auto& rew : q.reward.items) questRewards_[rew.itemId].push_back(&q);
        for (const auto& obj : q.objectives) {
            if (obj.type == event::QuestObjectiveType::KILL_NPC || obj.type == event::QuestObjectiveType::TALK_TO_NPC) {
                questsForNpc_[obj.targetId].push_back(&q);
            } else if (obj.type == event::QuestObjectiveType::COLLECT_ITEM) {
                questObjectiveItems_.insert(obj.targetId);
            }
        }
    }
    for (const auto& [_, c] : catalog_.classes) {
        for (const auto& st : c.startingItems) startingItemOf_[st.itemId].push_back(&c);
    }
    for (const auto& [mapId, m] : catalog_.maps) {
        for (const auto& sp : m.npcSpawns) spawnsByNpc_[sp.npcId][mapId] += 1;
        if (m.generator.has_value()) {
            std::set<int> seen;
            for (const auto& gm : m.generator->monsters) {
                if (seen.insert(gm.npcId).second) generatedOn_[gm.npcId].push_back(&m);
            }
            if (m.generator->bossNpcId != 0 && seen.insert(m.generator->bossNpcId).second) {
                generatedOn_[m.generator->bossNpcId].push_back(&m);
            }
        }
    }

    for (const auto& [_, n] : catalog_.npcs) {
        if (isMonster(n)) monsters_.push_back(&n);
    }
    std::sort(monsters_.begin(), monsters_.end(), [](const auto* a, const auto* b) {
        if (a->level != b->level) return a->level < b->level;
        return a->id < b->id;
    });
    for (const auto* n : monsters_) stats_[n->id] = monsterStats(*n);
}

MonsterStats GameWiki::monsterStats(const content::NpcDefinition& n) const {
    MonsterStats m;
    m.npc = &n;
    if (auto vit = n.vitals.find(lifeVital_); vit != n.vitals.end()) m.hp = vit->second;
    const int spd = std::max(1, n.attackSpeedTicks);
    m.dps = static_cast<double>(n.attackDamage) / (static_cast<double>(spd) / tps_);
    m.xpPerHp = (m.hp > 0) ? (static_cast<double>(n.xpReward) / static_cast<double>(m.hp)) : 0.0;
    double loot = 0.0;
    for (const auto& d : n.drops) {
        auto iit = catalog_.items.find(d.itemId);
        const int price = (iit != catalog_.items.end()) ? iit->second.price : 0;
        loot += (static_cast<double>(d.chancePpm()) / 1'000'000.0) *
                (static_cast<double>(d.minAmount + d.maxAmount) / 2.0) *
                static_cast<double>(price);
    }
    m.lootValue = loot;
    const auto need = game_.xpToNext(std::max(1, n.level));
    if (need.has_value() && n.xpReward > 0) {
        m.killsPerLevel = static_cast<double>(*need) / static_cast<double>(n.xpReward);
    }
    if (auto sit = spawnsByNpc_.find(n.id); sit != spawnsByNpc_.end()) {
        for (const auto& [_, cnt] : sit->second) m.spawns += cnt;
    }
    return m;
}

std::vector<std::string> GameWiki::flagsFor(const MonsterStats& m) const {
    std::vector<std::string> out;
    if (m.hp <= 0) out.push_back("no HP");
    if (m.npc->drops.empty()) out.push_back("no drops");
    if (!isPlaced(m.npc->id)) out.push_back("never spawns");

    std::vector<const MonsterStats*> peers;
    for (const auto& [id, st] : stats_) {
        if (id != m.npc->id && std::abs(st.npc->level - m.npc->level) <= 5) peers.push_back(&st);
    }
    if (peers.size() >= 3) {
        auto check = [&](const std::string& label, double mine, const std::vector<double>& theirs) {
            const double med = median(theirs);
            if (med <= 0.0) return;
            if (mine < med * 0.5) out.push_back(label + " low");
            else if (mine > med * 2.0) out.push_back(label + " high");
        };
        std::vector<double> xpHps, dpses, hps, loots;
        for (const auto* p : peers) {
            xpHps.push_back(p->xpPerHp);
            dpses.push_back(p->dps);
            hps.push_back(static_cast<double>(p->hp));
            if (!p->npc->drops.empty()) loots.push_back(p->lootValue);
        }
        check("XP per HP", m.xpPerHp, xpHps);
        check("DPS", m.dps, dpses);
        check("HP", static_cast<double>(m.hp), hps);
        if (!m.npc->drops.empty()) check("loot", m.lootValue, loots);
    }
    return out;
}

bool GameWiki::isPlaced(int npcId) const {
    if (auto it = spawnsByNpc_.find(npcId); it != spawnsByNpc_.end() && !it->second.empty()) return true;
    return generatedOn_.contains(npcId);
}

void GameWiki::put(const std::string& name, std::string_view title, std::string_view current, std::string_view body) {
    const std::string html = WikiHtml::page(title, gameName_, current, body);
    out_[name] = std::vector<uint8_t>(html.begin(), html.end());
}

void GameWiki::search(std::string_view kind, std::string_view name, std::string_view href) {
    searchEntries_.emplace_back(std::string(kind), std::string(name), std::string(href));
}

std::string GameWiki::jsString(std::string_view s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '<': out += "\\u003c"; break;
            case '>': out += "\\u003e"; break;
            default: out.push_back(c); break;
        }
    }
    out.push_back('"');
    return out;
}

std::string GameWiki::searchIndexJs() const {
    auto sorted = searchEntries_;
    std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        return toLower(std::get<1>(a)) < toLower(std::get<1>(b));
    });
    std::string out = "window.WIKI_INDEX=[";
    for (size_t i = 0; i < sorted.size(); ++i) {
        if (i > 0) out.push_back(',');
        out += "[" + jsString(std::get<0>(sorted[i])) + "," + jsString(std::get<1>(sorted[i])) + "," +
               jsString(std::get<2>(sorted[i])) + "]";
    }
    out += "];";
    return out;
}

const std::map<std::string, std::vector<uint8_t>>& GameWiki::pages() {
    if (!out_.empty()) return out_;
    for (const auto& [_, it] : catalog_.items) { itemPage(it); search("Item", it.name, "item-" + std::to_string(it.id) + ".html"); }
    for (const auto& [_, n] : catalog_.npcs) { npcPage(n); search(isMonster(n) ? "Monster" : "NPC", n.name, "npc-" + std::to_string(n.id) + ".html"); }
    for (const auto& [_, s] : catalog_.spells) { spellPage(s); search("Spell", s.name, "spell-" + std::to_string(s.id) + ".html"); }
    for (const auto& [_, q] : catalog_.quests) { questPage(q); search("Quest", q.name, "quest-" + std::to_string(q.id) + ".html"); }
    for (const auto& [_, s] : catalog_.shops) { shopPage(s); search("Shop", s.name, "shop-" + std::to_string(s.id) + ".html"); }
    for (const auto& [_, m] : catalog_.maps) { mapPage(m); search("Map", m.name, "map-" + std::to_string(m.id) + ".html"); }
    for (const auto& [_, c] : catalog_.classes) { classPage(c); search("Class", c.name, "class-" + std::to_string(c.id) + ".html"); }
    for (const auto& [_, r] : catalog_.recipes) search("Recipe", r.name, "recipes.html");
    for (const auto& [_, r] : catalog_.resources) search("Resource", r.name, "resources.html");
    itemsIndex(); monstersIndex(); npcsIndex(); spellsIndex(); questsIndex();
    recipesIndex(); shopsIndex(); resourcesIndex(); mapsIndex(); classesIndex();
    balancePage(); homePage();
    const std::string css = WikiHtml::css();
    const std::string js = WikiHtml::js();
    const std::string idx = searchIndexJs();
    out_["wiki.css"] = std::vector<uint8_t>(css.begin(), css.end());
    out_["wiki.js"] = std::vector<uint8_t>(js.begin(), js.end());
    out_["search-index.js"] = std::vector<uint8_t>(idx.begin(), idx.end());
    return out_;
}

std::string GameWiki::itemLink(int id) const {
    auto it = catalog_.items.find(id);
    return (it != catalog_.items.end()) ? WikiHtml::link("item-" + std::to_string(id) + ".html", it->second.name)
                                        : ("<span class=\"bad\">item #" + std::to_string(id) + " (missing)</span>");
}

std::string GameWiki::npcLink(int id) const {
    auto it = catalog_.npcs.find(id);
    return (it != catalog_.npcs.end()) ? WikiHtml::link("npc-" + std::to_string(id) + ".html", it->second.name)
                                       : ("<span class=\"bad\">npc #" + std::to_string(id) + " (missing)</span>");
}

std::string GameWiki::spellLink(int id) const {
    auto it = catalog_.spells.find(id);
    return (it != catalog_.spells.end()) ? WikiHtml::link("spell-" + std::to_string(id) + ".html", it->second.name)
                                         : ("<span class=\"bad\">spell #" + std::to_string(id) + " (missing)</span>");
}

std::string GameWiki::mapLink(int id) const {
    auto it = catalog_.maps.find(id);
    return (it != catalog_.maps.end()) ? WikiHtml::link("map-" + std::to_string(id) + ".html", it->second.name)
                                       : ("<span class=\"bad\">map #" + std::to_string(id) + " (missing)</span>");
}

std::string GameWiki::questLink(const event::QuestDefinition& q) const {
    return WikiHtml::link("quest-" + std::to_string(q.id) + ".html", q.name);
}

std::string GameWiki::classLink(int id) const {
    auto it = catalog_.classes.find(id);
    return (it != catalog_.classes.end()) ? WikiHtml::link("class-" + std::to_string(id) + ".html", it->second.name)
                                          : ("class #" + std::to_string(id));
}

std::string GameWiki::attrName(std::string_view id) const {
    for (const auto& a : game_.definition().attributes) if (a.id == id) return a.name;
    return std::string(id);
}

std::string GameWiki::vitalName(std::string_view id) const {
    for (const auto& v : game_.definition().vitals) if (v.id == id) return v.name;
    return std::string(id);
}

std::string GameWiki::trimDouble(double v) {
    char buf[64];
    if (std::isfinite(v) && v == std::floor(v)) {
        return addCommas(static_cast<int64_t>(v));
    }
    std::snprintf(buf, sizeof(buf), "%.2f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

std::string GameWiki::pct(int64_t ppm) const { return trimDouble(static_cast<double>(ppm) / 10'000.0) + "%"; }
std::string GameWiki::money(int64_t v) { return addCommas(v); }
std::string GameWiki::seconds(int ticks) const { return trimDouble(static_cast<double>(ticks) / tps_) + " s"; }
std::string GameWiki::amountRange(int minAmt, int maxAmt) {
    return (minAmt == maxAmt) ? std::to_string(minAmt) : (std::to_string(minAmt) + "-" + std::to_string(maxAmt));
}

void GameWiki::homePage() {
    std::string body;
    if (!trim(game_.definition().description).empty()) {
        body += "<p>" + WikiHtml::esc(game_.definition().description) + "</p>";
    }
    body += "<div class=\"cards\">";
    const std::vector<std::tuple<std::string, size_t, std::string>> counts = {
        {"Items", catalog_.items.size(), "items.html"},
        {"Monsters", monsters_.size(), "monsters.html"},
        {"NPCs", catalog_.npcs.size() - monsters_.size(), "npcs.html"},
        {"Spells", catalog_.spells.size(), "spells.html"},
        {"Quests", catalog_.quests.size(), "quests.html"},
        {"Recipes", catalog_.recipes.size(), "recipes.html"},
        {"Shops", catalog_.shops.size(), "shops.html"},
        {"Resources", catalog_.resources.size(), "resources.html"},
        {"Maps", catalog_.maps.size(), "maps.html"},
        {"Classes", catalog_.classes.size(), "classes.html"},
    };
    for (const auto& [label, cnt, href] : counts) {
        body += "<a class=\"card\" href=\"" + href + "\"><b>" + std::to_string(cnt) + "</b>" + WikiHtml::esc(label) + "</a>";
    }
    body += "</div><h2>For designers</h2><p>The <a href=\"balance.html\">Balance</a> page works out experience per hit point, loot value per kill, "
            "crafting margins and the experience curve from the data files, and flags what stands out. Every table sorts (click a heading) and filters.</p>";
    std::string attrs, vitals;
    for (size_t i = 0; i < game_.definition().attributes.size(); ++i) {
        if (i > 0) attrs += ", ";
        attrs += game_.definition().attributes[i].name;
    }
    for (size_t i = 0; i < game_.definition().vitals.size(); ++i) {
        if (i > 0) vitals += ", ";
        vitals += game_.definition().vitals[i].name;
    }
    body += WikiHtml::facts({
        {"Game id", WikiHtml::esc(game_.definition().id)},
        {"Max level", std::to_string(game_.definition().progression.maxLevel)},
        {"Attributes", WikiHtml::esc(attrs)},
        {"Vitals", WikiHtml::esc(vitals)},
        {"Currency", WikiHtml::esc(currencyName_)},
    });
    put("index.html", "Home", "index.html", body);
}

std::string GameWiki::itemStats(const item::ItemDefinition& i) const {
    std::vector<std::string> parts;
    if (i.attackDamage != 0) parts.push_back("Attack " + std::to_string(i.attackDamage));
    if (i.armorDefense != 0) parts.push_back("Defense " + std::to_string(i.armorDefense));
    if (i.type == item::ItemType::WEAPON) parts.push_back("speed " + seconds(i.attackSpeedTicks));
    if (i.rangeTiles > 1) parts.push_back("range " + std::to_string(i.rangeTiles));
    for (const auto& [k, v] : i.attributeBonuses) parts.push_back((v >= 0 ? "+" : "") + std::to_string(v) + " " + attrName(k));
    for (const auto& [k, v] : i.vitalMaxBonuses) parts.push_back((v >= 0 ? "+" : "") + std::to_string(v) + " max " + vitalName(k));
    for (const auto& [k, v] : i.restore) parts.push_back("restores " + std::to_string(v) + " " + vitalName(k));
    std::string out;
    for (size_t idx = 0; idx < parts.size(); ++idx) {
        if (idx > 0) out += ", ";
        out += parts[idx];
    }
    return out;
}

void GameWiki::itemsIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, i] : catalog_.items) {
        int64_t sources = 0;
        if (auto it = droppedBy_.find(i.id); it != droppedBy_.end()) sources += static_cast<int64_t>(it->second.size());
        if (auto it = soldBy_.find(i.id); it != soldBy_.end()) sources += static_cast<int64_t>(it->second.size());
        if (auto it = craftedBy_.find(i.id); it != craftedBy_.end()) sources += static_cast<int64_t>(it->second.size());
        if (auto it = gatheredFrom_.find(i.id); it != gatheredFrom_.end()) sources += static_cast<int64_t>(it->second.size());
        rows.push_back({
            WikiHtml::numInt(i.id),
            WikiHtml::rawCell(WikiHtml::link("item-" + std::to_string(i.id) + ".html", i.name)),
            WikiHtml::cell(itemTypeName(i.type)),
            WikiHtml::numInt(i.levelReq),
            WikiHtml::numInt(i.price),
            WikiHtml::cell(itemStats(i)),
            WikiHtml::numInt(sources)
        });
    }
    put("items.html", "Items", "items.html",
        WikiHtml::table({"ID", "Name", "Type", "Level", "Price", "Stats", "Sources"}, rows, "t-items"));
}

void GameWiki::itemPage(const item::ItemDefinition& i) {
    std::string body;
    if (!trim(i.description).empty()) body += "<p>" + WikiHtml::esc(i.description) + "</p>";
    std::vector<std::pair<std::string, std::string>> facts;
    facts.emplace_back("Type", WikiHtml::esc(itemTypeName(i.type)));
    facts.emplace_back("Level required", std::to_string(i.levelReq));
    facts.emplace_back("Base price", money(i.price) + " " + WikiHtml::esc(currencyName_));
    if (!i.classReqIds.empty()) {
        std::string cls;
        bool first = true;
        for (int cid : i.classReqIds) { if (!first) cls += ", "; first = false; cls += classLink(cid); }
        facts.emplace_back("Classes", std::move(cls));
    }
    if (!i.attributeReq.empty()) {
        std::string req;
        bool first = true;
        for (const auto& [k, v] : i.attributeReq) { if (!first) req += ", "; first = false; req += std::to_string(v) + " " + attrName(k); }
        facts.emplace_back("Requires", WikiHtml::esc(req));
    }
    const std::string st = itemStats(i);
    if (!st.empty()) facts.emplace_back("Stats", WikiHtml::esc(st));
    if (!trim(i.weaponType).empty()) facts.emplace_back("Weapon type", WikiHtml::esc(i.weaponType));
    if (i.teachSpellId != 0) facts.emplace_back("Teaches", spellLink(i.teachSpellId));
    if (i.nextTierItemId != 0) facts.emplace_back("Upgrades to", itemLink(i.nextTierItemId));
    if (i.boundOnPickup) facts.emplace_back("Binding", "bound when picked up");
    if (i.stackable) facts.emplace_back("Stack size", std::to_string(i.maxStack));
    body += WikiHtml::facts(facts);

    if (auto it = droppedBy_.find(i.id); it != droppedBy_.end()) {
        auto list = it->second;
        std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.npc->level < b.npc->level; });
        std::vector<std::vector<WikiCell>> rows;
        for (const auto& d : list) {
            rows.push_back({WikiHtml::rawCell(npcLink(d.npc->id)), WikiHtml::numInt(d.npc->level), WikiHtml::cellInt(pct(d.chancePpm), d.chancePpm), WikiHtml::cell(amountRange(d.minAmount, d.maxAmount))});
        }
        body += "<h2>Dropped by</h2>" + WikiHtml::table({"Monster", "Level", "Chance", "Amount"}, rows, "t-dropped", false);
    }
    if (auto it = soldBy_.find(i.id); it != soldBy_.end()) {
        std::vector<std::vector<WikiCell>> rows;
        for (const auto& s : it->second) {
            rows.push_back({WikiHtml::rawCell(WikiHtml::link("shop-" + std::to_string(s.shop->id) + ".html", s.shop->name)), WikiHtml::cellInt(money(s.price) + " " + s.currency, s.price)});
        }
        body += "<h2>Sold by</h2>" + WikiHtml::table({"Shop", "Price"}, rows, "t-sold", false);
    }
    if (auto it = craftedBy_.find(i.id); it != craftedBy_.end()) {
        body += "<h2>Crafted by</h2><ul>";
        for (const auto* r : it->second) {
            std::string ings;
            for (size_t idx = 0; idx < r->ingredients.size(); ++idx) {
                if (idx > 0) ings += ", ";
                ings += std::to_string(r->ingredients[idx].amount) + "x " + itemLink(r->ingredients[idx].itemId);
            }
            body += "<li>" + WikiHtml::esc(r->name) + ": " + ings + " (" + WikiHtml::esc(stationTypeName(r->stationType)) + ", level " + std::to_string(r->levelReq) + ")</li>";
        }
        body += "</ul>";
    }
    if (auto it = usedIn_.find(i.id); it != usedIn_.end()) {
        body += "<h2>Used in recipes</h2><ul>";
        for (const auto* r : it->second) body += "<li>" + WikiHtml::esc(r->name) + " makes " + std::to_string(r->outputAmount) + "x " + itemLink(r->outputItemId) + "</li>";
        body += "</ul>";
    }
    if (auto it = gatheredFrom_.find(i.id); it != gatheredFrom_.end()) {
        std::set<int> seen;
        body += "<h2>Gathered from</h2><ul>";
        for (const auto* r : it->second) if (seen.insert(r->id).second) body += "<li>" + WikiHtml::esc(r->name) + " (" + WikiHtml::esc(resourceCategoryName(r->category)) + ")</li>";
        body += "</ul>";
    }
    if (auto it = questRewards_.find(i.id); it != questRewards_.end()) {
        body += "<h2>Quest reward</h2><ul>";
        for (const auto* q : it->second) body += "<li>" + questLink(*q) + " (level " + std::to_string(q->levelReq) + ")</li>";
        body += "</ul>";
    }
    if (auto it = startingItemOf_.find(i.id); it != startingItemOf_.end()) {
        body += "<h2>Starting item of</h2><p>";
        for (size_t idx = 0; idx < it->second.size(); ++idx) { if (idx > 0) body += ", "; body += classLink(it->second[idx]->id); }
        body += "</p>";
    }
    if (!droppedBy_.contains(i.id) && !soldBy_.contains(i.id) && !craftedBy_.contains(i.id) &&
        !gatheredFrom_.contains(i.id) && !questRewards_.contains(i.id) && !startingItemOf_.contains(i.id) &&
        i.type != item::ItemType::CURRENCY) {
        body += "<p class=\"note warn\">Nothing in the data gives this item to a player.</p>";
    }
    put("item-" + std::to_string(i.id) + ".html", i.name, "items.html", body);
}

void GameWiki::monstersIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto* n : monsters_) {
        const auto& m = stats_.at(n->id);
        const auto flags = flagsFor(m);
        std::string flagStr;
        for (size_t i = 0; i < flags.size(); ++i) { if (i > 0) flagStr += ", "; flagStr += flags[i]; }
        rows.push_back({
            WikiHtml::numInt(n->id), WikiHtml::rawCell(WikiHtml::link("npc-" + std::to_string(n->id) + ".html", n->name)),
            WikiHtml::numInt(n->level), WikiHtml::numInt(m.hp), WikiHtml::numInt(n->attackDamage),
            WikiHtml::numDouble(round1(m.dps)), WikiHtml::numInt(n->xpReward), WikiHtml::numDouble(round2(m.xpPerHp)),
            WikiHtml::numDouble(round1(m.lootValue)),
            m.killsPerLevel.has_value() ? WikiHtml::numDouble(round1(*m.killsPerLevel)) : WikiHtml::cell("-"),
            WikiHtml::numInt(m.spawns),
            WikiHtml::rawCell(flags.empty() ? "" : ("<span class=\"warn\">" + WikiHtml::esc(flagStr) + "</span>"))
        });
    }
    const std::string intro =
        "<p class=\"muted\">Monsters are the creatures fought for experience. <b>DPS</b> is basic attack damage per second; "
        "<b>XP/HP</b> is experience per hit point; <b>Loot</b> is the expected base price of one kill's drops; <b>Kills/level</b> is how many "
        "kills of it a character of its level needs to level up. <b>Flags</b> mark values far from other monsters within 5 levels.</p>";
    put("monsters.html", "Monsters", "monsters.html", intro + WikiHtml::table(
        {"ID", "Name", "Level", "HP", "Damage", "DPS", "XP", "XP/HP", "Loot", "Kills/level", "Spawns", "Flags"}, rows, "t-monsters"));
}

void GameWiki::npcsIndex() {
    std::vector<std::vector<WikiCell>> rows;
    for (const auto& [_, n] : catalog_.npcs) {
        if (isMonster(n)) continue;
        std::string shopHtml;
        if (n.shopId != 0) {
            auto sit = catalog_.shops.find(n.shopId);
            shopHtml = WikiHtml::link("shop-" + std::to_string(n.shopId) + ".html",
                sit != catalog_.shops.end() ? sit->second.name : ("shop " + std::to_string(n.shopId)));
        }
        int spawns = 0;
        if (auto it = spawnsByNpc_.find(n.id); it != spawnsByNpc_.end()) for (const auto& [__, c] : it->second) spawns += c;
        rows.push_back({
            WikiHtml::numInt(n.id), WikiHtml::rawCell(WikiHtml::link("npc-" + std::to_string(n.id) + ".html", n.name)),
            WikiHtml::cell(n.title), WikiHtml::cell(npcBehaviorName(n.behavior)),
            WikiHtml::numInt(n.level), WikiHtml::rawCell(shopHtml), WikiHtml::numInt(spawns)
        });
    }
    put("npcs.html", "NPCs", "npcs.html", WikiHtml::table({"ID", "Name", "Title", "Behavior", "Level", "Shop", "Spawns"}, rows, "t-npcs"));
}

void GameWiki::npcPage(const content::NpcDefinition& n) {
    std::string body;
    if (!trim(n.chatGreeting).empty()) body += "<p><i>" + WikiHtml::esc(n.chatGreeting) + "</i></p>";
    std::vector<std::pair<std::string, std::string>> facts;
    if (!trim(n.title).empty()) facts.emplace_back("Title", WikiHtml::esc(n.title));
    facts.emplace_back("Behavior", WikiHtml::esc(npcBehaviorName(n.behavior)));
    facts.emplace_back("Level", std::to_string(n.level));
    if (isMonster(n)) {
        const auto& m = stats_.at(n.id);
        for (const auto& [k, v] : n.vitals) facts.emplace_back(vitalName(k), std::to_string(v));
        if (!n.attributes.empty()) {
            std::string attrs; bool first = true;
            for (const auto& [k, v] : n.attributes) { if (!first) attrs += ", "; first = false; attrs += attrName(k) + " " + std::to_string(v); }
            facts.emplace_back("Attributes", WikiHtml::esc(attrs));
        }
        facts.emplace_back("Attack", std::to_string(n.attackDamage) + " every " + seconds(n.attackSpeedTicks) + " (" + trimDouble(round1(m.dps)) + " DPS)");
        facts.emplace_back("Aggro / leash", std::to_string(n.aggroRangeTiles) + " / " + std::to_string(n.leashRangeTiles) + " tiles");
        facts.emplace_back("Experience", money(n.xpReward) + " (" + trimDouble(round2(m.xpPerHp)) + " per HP)");
        if (m.killsPerLevel.has_value()) facts.emplace_back("Kills to level", trimDouble(round1(*m.killsPerLevel)) + " at level " + std::to_string(n.level));
        facts.emplace_back("Loot value per kill", trimDouble(round1(m.lootValue)) + " " + WikiHtml::esc(currencyName_) + " at base prices");
        const auto flags = flagsFor(m);
        if (!flags.empty()) {
            std::string fs; for (size_t i = 0; i < flags.size(); ++i) { if (i > 0) fs += ", "; fs += flags[i]; }
            facts.emplace_back("Stands out", "<span class=\"warn\">" + WikiHtml::esc(fs) + "</span>");
        }
    }
    if (!n.spellIds.empty()) {
        std::string sp; for (size_t i = 0; i < n.spellIds.size(); ++i) { if (i > 0) sp += ", "; sp += spellLink(n.spellIds[i]); }
        facts.emplace_back("Spells", std::move(sp));
    }
    if (n.shopId != 0) {
        auto sit = catalog_.shops.find(n.shopId);
        facts.emplace_back("Shop", sit != catalog_.shops.end() ? WikiHtml::link("shop-" + std::to_string(n.shopId) + ".html", sit->second.name) : ("shop #" + std::to_string(n.shopId) + " (missing)"));
    }
    body += WikiHtml::facts(facts);
    if (!n.drops.empty()) {
        auto drops = n.drops;
        std::sort(drops.begin(), drops.end(), [](const auto& a, const auto& b) { return a.chancePpm() > b.chancePpm(); });
        std::vector<std::vector<WikiCell>> rows;
        for (const auto& d : drops) {
            auto iit = catalog_.items.find(d.itemId);
            const int price = (iit != catalog_.items.end()) ? iit->second.price : 0;
            const double ev = (static_cast<double>(d.chancePpm()) / 1'000'000.0) * (static_cast<double>(d.minAmount + d.maxAmount) / 2.0) * price;
            rows.push_back({WikiHtml::rawCell(itemLink(d.itemId)), WikiHtml::cellInt(pct(d.chancePpm()), d.chancePpm()), WikiHtml::cell(amountRange(d.minAmount, d.maxAmount)), WikiHtml::numDouble(round2(ev))});
        }
        body += "<h2>Drops</h2>" + WikiHtml::table({"Item", "Chance", "Amount", "Expected value"}, rows, "t-drops", false);
    }
    if (auto it = spawnsByNpc_.find(n.id); it != spawnsByNpc_.end() && !it->second.empty()) {
        body += "<h2>Found on</h2><ul>";
        for (const auto& [mapId, cnt] : it->second) body += "<li>" + mapLink(mapId) + ": " + std::to_string(cnt) + " spawn" + (cnt == 1 ? "" : "s") + "</li>";
        body += "</ul>";
    }
    if (auto it = generatedOn_.find(n.id); it != generatedOn_.end()) {
        body += "<h2>Generated floors</h2><p>Appears on the generated floors of ";
        for (size_t i = 0; i < it->second.size(); ++i) { if (i > 0) body += ", "; body += mapLink(it->second[i]->id); }
        body += ".</p>";
    }
    if (auto it = questsForNpc_.find(n.id); it != questsForNpc_.end()) {
        body += "<h2>Quests</h2><ul>";
        for (const auto* q : it->second) body += "<li>" + questLink(*q) + " (level " + std::to_string(q->levelReq) + ")</li>";
        body += "</ul>";
    }
    put("npc-" + std::to_string(n.id) + ".html", n.name, isMonster(n) ? "monsters.html" : "npcs.html", body);
}

} // namespace morgana::server::wiki
