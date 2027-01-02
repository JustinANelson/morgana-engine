#pragma once

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::server::wiki {

// Exact port of server-app/.../tools/wiki/GameWiki.kt & GameWikiPages.kt.
struct RgbColor {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

struct MonsterStats {
    const domain::content::NpcDefinition* npc = nullptr;
    int hp = 0;
    double dps = 0.0;
    double xpPerHp = 0.0;
    double lootValue = 0.0;
    std::optional<double> killsPerLevel = std::nullopt;
    int spawns = 0;
};

struct DropSource {
    const domain::content::NpcDefinition* npc = nullptr;
    int minAmount = 1;
    int maxAmount = 1;
    int64_t chancePpm = 0;
};

struct ShopSource {
    const domain::content::ShopDefinition* shop = nullptr;
    int64_t price = 0;
    std::string currency;
};

class GameWiki {
public:
    GameWiki(const domain::game::CompiledGame& game, const domain::validation::ContentCatalog& catalog);

    MonsterStats monsterStats(const domain::content::NpcDefinition& npc) const;
    std::vector<std::string> flagsFor(const MonsterStats& m) const;
    const std::map<std::string, std::vector<uint8_t>>& pages();

    static double round1(double v) noexcept;
    static double round2(double v) noexcept;
    static double median(const std::vector<double>& values);
    static bool isMonster(const domain::content::NpcDefinition& n) noexcept;

private:
    void put(const std::string& name, std::string_view title, std::string_view current, std::string_view body);
    void search(std::string_view kind, std::string_view name, std::string_view href);
    std::string searchIndexJs() const;
    static std::string jsString(std::string_view s);

    std::string itemLink(int id) const;
    std::string npcLink(int id) const;
    std::string spellLink(int id) const;
    std::string mapLink(int id) const;
    std::string questLink(const domain::event::QuestDefinition& q) const;
    std::string classLink(int id) const;
    std::string attrName(std::string_view id) const;
    std::string vitalName(std::string_view id) const;
    std::string pct(int64_t ppm) const;
    static std::string trimDouble(double v);
    static std::string money(int64_t v);
    std::string seconds(int ticks) const;
    static std::string amountRange(int minAmt, int maxAmt);
    bool isPlaced(int npcId) const;

    // GameWiki.cpp pages
    void homePage();
    std::string itemStats(const domain::item::ItemDefinition& item) const;
    void itemsIndex();
    void itemPage(const domain::item::ItemDefinition& item);
    void monstersIndex();
    void npcsIndex();
    void npcPage(const domain::content::NpcDefinition& npc);

    // GameWikiPages.cpp pages
    void spellsIndex();
    void spellPage(const domain::content::SpellDefinition& spell);
    std::string objectiveText(const domain::event::QuestObjective& o) const;
    void questsIndex();
    void questPage(const domain::event::QuestDefinition& quest);
    void recipesIndex();
    void shopsIndex();
    void shopPage(const domain::content::ShopDefinition& shop);
    void resourcesIndex();
    std::vector<int> monsterLevels(const domain::map::MapDefinition& map) const;
    void mapsIndex();
    static std::vector<uint8_t> mapImage(
        const domain::map::MapDefinition& map,
        const std::map<int, RgbColor>& colourOf
    );
    void mapPage(const domain::map::MapDefinition& map);
    void classesIndex();
    void classPage(const domain::content::ClassDefinition& cls);
    void balancePage();

    const domain::game::CompiledGame& game_;
    const domain::validation::ContentCatalog& catalog_;
    std::string gameName_;
    std::string lifeVital_;
    double tps_ = 20.0;
    std::string currencyName_;

    std::map<int, std::vector<DropSource>> droppedBy_;
    std::map<int, std::vector<ShopSource>> soldBy_;
    std::map<int, std::vector<const domain::content::RecipeDefinition*>> craftedBy_;
    std::map<int, std::vector<const domain::content::RecipeDefinition*>> usedIn_;
    std::map<int, std::vector<const domain::content::ResourceDefinition*>> gatheredFrom_;
    std::map<int, std::vector<const domain::event::QuestDefinition*>> questRewards_;
    std::map<int, std::vector<const domain::content::ClassDefinition*>> startingItemOf_;
    std::map<int, std::map<int, int>> spawnsByNpc_;
    std::map<int, std::vector<const domain::map::MapDefinition*>> generatedOn_;
    std::map<int, std::vector<const domain::event::QuestDefinition*>> questsForNpc_;
    std::set<int> questObjectiveItems_;

    std::vector<const domain::content::NpcDefinition*> monsters_;
    std::map<int, MonsterStats> stats_;

    std::map<std::string, std::vector<uint8_t>> out_;
    std::vector<std::tuple<std::string, std::string, std::string>> searchEntries_;
};

} // namespace morgana::server::wiki
