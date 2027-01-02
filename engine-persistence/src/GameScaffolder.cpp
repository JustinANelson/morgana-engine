#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;

std::string slugify(std::string_view name) {
    std::string out;
    bool prevUnderscore = false;
    for (char c : name) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc)) {
            out.push_back(static_cast<char>(std::tolower(uc)));
            prevUnderscore = false;
        } else if (!out.empty() && !prevUnderscore) {
            out.push_back('_');
            prevUnderscore = true;
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out.empty() ? "custom_game" : out;
}

void seedContent(WorldContentRepository& world, std::string_view name) {
    const std::string nameStr(name);

    // Class 1: Adventurer
    content::ClassDefinition cls;
    cls.id = 1;
    cls.name = "Adventurer";
    cls.description = "A versatile wanderer equipped to explore the realm of " + nameStr + ".";
    cls.spriteIds = {1};
    cls.baseAttributes = {{"str", 10}, {"agi", 10}, {"int", 10}, {"vit", 10}};
    cls.statPointsPerLevel = 3;
    cls.startMapId = 1;
    cls.startX = 5;
    cls.startY = 5;
    item::ItemStack starter;
    starter.itemId = 1;
    starter.amount = 1;
    cls.startingItems = {starter};
    world.classes.save(1, cls);

    // Item 1: Bronze Sword
    item::ItemDefinition sword;
    sword.id = 1;
    sword.name = "Bronze Sword";
    sword.description = "A well-balanced bronze blade standard issue for new adventurers.";
    sword.type = item::ItemType::WEAPON;
    sword.weaponStyle = item::WeaponStyle::MELEE;
    sword.attackDamage = 5;
    sword.attackSpeedTicks = 10;
    sword.rangeTiles = 1;
    sword.iconId = 1;
    sword.price = 10;
    world.items.save(1, sword);

    // NPC 1: Town Guide
    content::NpcDefinition npc;
    npc.id = 1;
    npc.name = "Town Guide";
    npc.title = "Elder of " + nameStr;
    npc.behavior = content::NpcBehavior::FRIENDLY_ROAM;
    npc.spriteId = 2;
    npc.level = 1;
    npc.chatGreeting = "Welcome to " + nameStr + ", adventurer! The realm awaits.";
    npc.vitals = {{"hp", 100}, {"mp", 50}};
    npc.attributes = {{"str", 10}, {"agi", 10}, {"int", 10}, {"vit", 10}};
    world.npcs.save(1, npc);

    // Map 1: Town Square (20x20)
    const int width = 20;
    const int height = 20;
    map::MapDefinition m;
    m.id = 1;
    m.name = nameStr + " Town Square";
    m.revision = 1;
    m.width = width;
    m.height = height;
    m.moral = map::MapMoral::SAFE_ZONE;
    m.cells.resize(static_cast<size_t>(width * height));
    for (int i = 0; i < width * height; ++i) {
        const int x = i % width;
        const int y = i / width;
        const bool isBorder = x == 0 || x == width - 1 || y == 0 || y == height - 1;
        auto& cell = m.cells[static_cast<size_t>(i)];
        cell.layers[map::MapLayer::GROUND] = map::TilePlacement{};
        if (isBorder) cell.attribute.data = map::tile_attr::Blocked{};
    }
    map::MapNpcSpawnSlot spawn;
    spawn.slotIndex = 0;
    spawn.npcId = 1;
    spawn.spawnX = 10;
    spawn.spawnY = 10;
    spawn.respawnTicks = 60;
    m.npcSpawns = {spawn};
    world.maps.save(1, m);
}

std::string mainLua(std::string_view name) {
    const std::string n(name);
    return "-- " + n + " Main Script\n"
           "-- Morgana ORPG Engine API Version: " + std::to_string(game::EngineApiVersion::kCurrent) + "\n\n"
           "register.command(\"hello\", \"Say hello to the realm\", 0, function(player, args, world)\n"
           "    local name = player and player.name or \"Adventurer\"\n"
           "    world.broadcast(\"[\" .. name .. \"] greets the realm of " + n + "!\", nil, \"#38BDF8\")\n"
           "    return true\n"
           "end)\n\n"
           "register.action(\"scout\", function(char_id, params, world)\n"
           "    local player = world.get_player(char_id)\n"
           "    if player then\n"
           "        world.floating_text(player.map_id, player.x, player.y, \"*scouting*\", \"action\", \"#FACC15\")\n"
           "    end\n"
           "    world.send_message(char_id, \"You scout your surroundings in " + n + ".\", \"#94A3B8\")\n"
           "end)\n";
}

std::string readmeText(const std::filesystem::path& gameDir, std::string_view name) {
    const std::string n(name);
    std::string dirStr = gameDir.string();
    std::replace(dirStr.begin(), dirStr.end(), '\\', '/');
    return "# " + n + "\n\n"
           "Created with the Morgana ORPG Engine (API Version " + std::to_string(game::EngineApiVersion::kCurrent) + ").\n\n"
           "## Project Structure\n\n"
           "- `game.json` - Defines engine API compatibility, attributes, vitals, leveling progression, and combat formulas.\n"
           "- `data/` - World content (classes, items, maps, npcs, spells, shops, resources, recipes, quests, events).\n"
           "- `scripts/` - Lua gameplay scripts, custom slash commands, custom actions, and combat routines.\n\n"
           "Game directory: `" + dirStr + "`\n";
}

} // namespace

std::filesystem::path GameScaffolder::scaffold(
    const std::filesystem::path& gameDir,
    std::string_view name,
    std::string_view id
) {
    if (std::filesystem::exists(GameDefinitionLoader::fileIn(gameDir))) {
        throw std::invalid_argument("Game already exists at " + gameDir.string() + " (game.json is present)");
    }
    std::filesystem::create_directories(gameDir);

    auto def = game::BlankGame::definition();
    def.id = id.empty() ? slugify(name) : std::string(id);
    def.name = std::string(name);
    def.engineApi = std::to_string(game::EngineApiVersion::kCurrent);
    detail::atomicWriteText(GameDefinitionLoader::fileIn(gameDir), GameDefinitionLoader::encode(def));

    WorldContentRepository world(gameDir / "data");
    seedContent(world, name);

    const auto scriptsDir = gameDir / "scripts";
    std::filesystem::create_directories(scriptsDir);
    detail::atomicWriteText(scriptsDir / "main.lua", mainLua(name));
    detail::atomicWriteText(gameDir / "README.md", readmeText(gameDir, name));

    return gameDir;
}

void GameScaffolder::seedIfEmpty(WorldContentRepository& world, std::string_view name) {
    if (world.isEmpty()) seedContent(world, name);
}

} // namespace morgana::persistence
