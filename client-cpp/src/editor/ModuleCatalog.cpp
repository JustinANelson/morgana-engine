#include "editor/ContentSubEditors.hpp"

#include <algorithm>
#include <sstream>

namespace morgana::editor {

namespace {

bool csvContains(const char* csv, const std::string& token) {
    if (!csv || !*csv || token.empty()) return false;
    std::string_view sv(csv);
    std::size_t start = 0;
    while (start <= sv.size()) {
        const std::size_t comma = sv.find(',', start);
        const std::string_view part = (comma == std::string_view::npos)
            ? sv.substr(start)
            : sv.substr(start, comma - start);
        if (part == token) return true;
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return false;
}

} // namespace

const std::vector<ModuleInfo>& allModuleInfos() {
    static const std::vector<ModuleInfo> kInfos = {
        {"parties",          "Parties",                  "Online RPG",         "Group up with friends, share XP and chat privately.",                                                     "rpg,roguelike",                 ""},
        {"guilds",           "Guilds",                   "Online RPG",         "Player-run communities with ranks, tags and guild chat.",                                                 "rpg",                           ""},
        {"trading",          "Player trading",           "Online RPG",         "Safe two-sided item and gold trades between players.",                                                  "rpg",                           ""},
        {"crafting",         "Crafting",                 "Online RPG",         "Recipes, crafting stations and gathering-to-gear progression.",                                         "rpg,roguelike,farming",         ""},
        {"projectiles",      "Projectiles",              "Action",             "Ranged weapons and spells that fly across the map.",                                                    "rpg,roguelike,action",          ""},
        {"subTileMovement",  "Free pixel movement",      "Action",             "Smooth pixel movement instead of stepping tile by tile.",                                               "roguelike,farming,action",      ""},
        {"softSeams",        "Soft map seams",           "Online RPG",         "Show entities across shared map borders and glide smoothly when crossing them.",                        "rpg,roleplay",                  ""},
        {"instancing",       "Instanced maps",           "Roguelike",          "Maps marked instanced become a private copy per party or solo player, closed once empty.",              "roguelike,farming",             ""},
        {"rolePlayChat",     "Role-play chat",           "Role-play",          "/me actions, OOC talk, shouts, quiet speech and staff narration with optional speech range.",            "roleplay,rpg",                  ""},
        {"friends",          "Friends list",             "Online RPG",         "Keep a list of friends and see when they come online or go offline.",                                   "rpg,roleplay",                  ""},
        {"exploration",      "World map & fog of war",   "Online RPG",         "Characters reveal the minimap as they explore and a world map shows discovered areas.",               "rpg,roguelike",                 ""},
        {"ignore",           "Ignore list",              "Role-play",          "Silence chat, whispers, mail and invitations from chosen players.",                                     "rpg,roleplay",                  ""},
        {"market",           "Player market",            "Online RPG",         "List items for sale for world currency; sellers are paid by mail.",                                   "rpg",                           "mail"},
        {"mail",             "Mail",                     "Online RPG",         "Send letters with an attached item to any character, online or offline.",                               "rpg",                           ""},
        {"rebirth",          "Rebirth",                  "Online RPG",         "Reset a character to a lower level for lasting rewards.",                                               "rpg",                           ""},
        {"promotion",        "Promotion ranks",          "Online RPG",         "Class ranks earned at set levels that unlock spells and gear.",                                         "rpg",                           ""},
        {"arena",            "Arena",                    "Action",             "Queue for rated team fights with no death penalty.",                                                    "rpg,action",                    ""},
        {"guildWar",         "Guild War",                "Online RPG",         "Scheduled wars where guilds fight for an area.",                                                        "rpg",                           "guilds"},
        {"guildBank",        "Guild bank",               "Online RPG",         "A shared vault for each guild.",                                                                        "rpg",                           "guilds"},
        {"guildDonations",   "Guild donations",          "Online RPG",         "Members donate materials to raise their guild's level and perks.",                                      "rpg",                           "guilds"},
        {"pets",             "Pets",                     "Online RPG",         "Followers that fight beside their owner and level up.",                                                 "rpg,farming",                   ""},
        {"companions",       "Companions",               "Roguelike",          "Allies that scripts bring along with a character to follow and fight beside them.",                     "rpg,roguelike",                 ""},
        {"stalls",           "Player stalls",            "Online RPG",         "Players set up a stall and sell from it while standing still.",                                         "rpg",                           ""},
        {"durability",       "Gear wear",                "Online RPG",         "Weapons and armour wear out with use and can be repaired.",                                             "rpg,roguelike",                 ""},
        {"gearUpgrades",     "Gear upgrades",            "Online RPG",         "Sockets, gems, tier and quality upgrades on worn gear.",                                                "rpg",                           ""},
        {"respec",           "Attribute respec",         "Online RPG",         "Take back spent attribute points from an NPC.",                                                         "rpg",                           ""},
        {"threat",           "Threat table",             "Roguelike",          "Monsters follow whoever has done the most damage/threat.",                                              "rpg,roguelike",                 ""},
        {"bossEncounters",   "Boss encounters",          "Roguelike",          "Scripted boss fights with phases, ground attacks and called adds.",                                     "roguelike,rpg",                 ""},
        {"luaPlugins",       "Lua plugins",              "Online RPG",         "Lua plugins in scripts/ that add to or replace engine systems.",                                        "rpg,roguelike,farming,roleplay,action,survival,strategy", ""},
        {"runLifecycle",     "Dungeon runs",             "Roguelike",          "Track dungeon runs with timers, seeds, extraction and optional permadeath.",                            "roguelike",                     "instancing"},
        {"boons",            "Roguelike boons",          "Roguelike",          "Offer and stack roguelike boon upgrades (/boon) that can clear when a run ends.",                       "roguelike",                     ""},
        {"skillTrees",       "Skill trees",              "Roguelike",          "Per-class skill and talent trees (/skills) spending points earned on level-up.",                        "roguelike,rpg",                 ""},
        {"worldState",       "World state",              "Survival",           "Persistent placed objects on maps: walls, chests, signs, base building and claims.",                    "survival,farming,rpg,roleplay", ""},
        {"territory",        "Territory",                "Survival",           "Claim land so only owners and allies can build on it, with timed attack windows.",                      "survival,farming,rpg",          "worldState"},
        {"farming",          "Farming",                  "Farming & Life Sim", "Till ground, sow seeds, water and harvest seasonal crops.",                                             "farming",                       "worldState"},
        {"npcSchedules",     "Villager schedules",       "Farming & Life Sim", "Townsfolk who keep a daily routine on the clock across maps.",                                          "farming,rpg,roleplay",          ""},
        {"worldFlags",       "World flags",              "Farming & Life Sim", "Server-wide flags that open or close parts of maps for everyone at once.",                              "farming,rpg,roleplay,survival", ""},
        {"relationships",    "Relationships",            "Farming & Life Sim", "Friendship with villagers through daily talks and loved/hated gifts.",                                  "farming,rpg,roleplay",          ""},
        {"combatStance",     "Combat stance",            "Survival",           "SAFE / PvE / PvP stance (/stance) with per-map rules and arming timers.",                               "survival,rpg",                  ""},
        {"scheduler",        "Scheduler",                "Survival",           "Real-world-time events: weekly resets, daily bonuses and timed windows.",                               "survival,rpg,roleplay",         ""},
        {"zLevels",          "Z-levels & bridges",       "Online RPG",         "Walkable height layers so characters can cross over and under bridges.",                              "rpg,roguelike,roleplay",        ""},
        {"grapple",          "Grapple & hookshot",       "Action",             "Pulls characters across gaps of blocked tiles to grapple anchor tiles.",                                "rpg,roguelike",                 ""},
        {"bounties",         "Player bounties",          "Survival",           "Place and claim currency bounties on players in PvP (/bounty).",                                        "rpg,survival",                  ""},
        {"housing",          "Housing",                  "Farming & Life Sim", "Per-owner persisted interior instances with access policies, upgrades and furniture.",                    "farming,rpg,roleplay",          "worldState,instancing"},
        {"turnEngine",       "Turn & phase engine",      "Strategy",           "Deterministic turn order, named phases, and action gating per map.",                                    "strategy,rpg,roguelike",        ""},
        {"kinematicPhysics", "2D Kinematic Physics",     "Action",             "Side-view platformer (gravity, coyote time, ladders) and belt-scroller Z-altitude physics.",            "action",                        ""},
        {"swarm",            "Swarm & horde engine",     "Action",             "Lightweight high-density horde enemies with steering, separation and contact damage.",                "action,roguelike",              ""},
        {"masteryTraining",  "Mastery & offline training","Online RPG",        "Weapon proficiency, action-skill mastery, equipment passives and AFK/offline training.",                "rpg,action",                    ""},
        {"lifeskillMastery", "Lifeskill mastery",        "Farming & Life Sim", "Three-tier gathering and crafting specialization with yield and power perks.",                          "rpg,farming,survival",          ""},
    };
    return kInfos;
}

void applyModuleGenrePreset(ContentFormSession& session, const std::string& genreTag) {
    if (session.kind() != ContentKind::MODULES || !session.hasDraft()) return;
    session.pushUndoSnapshot();
    nlohmann::json disabled = nlohmann::json::array();
    if (genreTag != "all") {
        for (const auto& info : allModuleInfos()) {
            if (!csvContains(info.tagsCsv, genreTag)) {
                disabled.push_back(info.key);
            }
        }
    }
    session.draftMut()["disabled"] = std::move(disabled);
}

} // namespace morgana::editor
