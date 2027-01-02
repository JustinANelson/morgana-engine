#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/explore/Exploration.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/item/PaperdollComposition.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"
#include "morgana/protocol/PluginWindowDto.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::protocol {

enum class ChatChannel { MAP, GLOBAL, PARTY, GUILD, WHISPER, EMOTE, BROADCAST, SYSTEM };
std::string_view chatChannelPrefix(ChatChannel c) noexcept;
std::string_view chatChannelColorHex(ChatChannel c) noexcept;

enum class NoticeKind { INFO, GOOD, WARNING, LEVEL };

enum class FloatingTextCategory { DAMAGE, CRIT_DAMAGE, HEAL, MISS_DODGE, STATUS, XP_GAIN, LEVEL_UP, RESOURCE };
std::string_view floatingTextColorHex(FloatingTextCategory c) noexcept;

enum class TipsAction { OFF, ON, RESET };
enum class PartyActionType { INVITE, ACCEPT, LEAVE, TOGGLE_XP_SHARE };
enum class GuildActionType { CREATE, INVITE, LEAVE, SET_MOTD, ACCEPT, KICK, PROMOTE, DEMOTE, REFRESH };
enum class IgnoreActionType { REFRESH, ADD, REMOVE };
enum class MarketActionType { BROWSE, LIST, BUY, CANCEL };
enum class FriendActionType { REFRESH, ADD, REMOVE };
enum class MailActionType { REFRESH, READ, CLAIM, DELETE };
enum class TradeActionType { REQUEST, ADD_ITEM, LOCK, CONFIRM, CANCEL };
enum class ServerUiWindowType { SHOP, BANK, GUILD_BANK, CRAFTING, DIALOGUE, F1_ADMIN_PANEL };

struct ExploredMapInfo {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.ExploredMapInfo"; }
    int mapId = 0;
    std::string name;
    int width = 0;
    int height = 0;
    int north = 0;
    int south = 0;
    int east = 0;
    int west = 0;
    domain::explore::ExploredMap explored;
    bool operator==(const ExploredMapInfo&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &ExploredMapInfo::mapId),
            domain::schema::field("name", &ExploredMapInfo::name),
            domain::schema::field("width", &ExploredMapInfo::width),
            domain::schema::field("height", &ExploredMapInfo::height),
            domain::schema::field("north", &ExploredMapInfo::north),
            domain::schema::field("south", &ExploredMapInfo::south),
            domain::schema::field("east", &ExploredMapInfo::east),
            domain::schema::field("west", &ExploredMapInfo::west),
            domain::schema::field("explored", &ExploredMapInfo::explored)
        );
    }
};

struct WorldMapSpawn {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.WorldMapSpawn"; }
    int npcId = 0;
    int x = 0;
    int y = 0;
    bool operator==(const WorldMapSpawn&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("npcId", &WorldMapSpawn::npcId),
            domain::schema::field("x", &WorldMapSpawn::x),
            domain::schema::field("y", &WorldMapSpawn::y)
        );
    }
};

struct WorldMapDetailEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.WorldMapDetailEntry"; }
    int mapId = 0;
    int scale = 1;
    int cols = 0;
    int rows = 0;
    std::string terrain;
    std::vector<WorldMapSpawn> spawns;
    bool operator==(const WorldMapDetailEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &WorldMapDetailEntry::mapId),
            domain::schema::field("scale", &WorldMapDetailEntry::scale),
            domain::schema::field("cols", &WorldMapDetailEntry::cols),
            domain::schema::field("rows", &WorldMapDetailEntry::rows),
            domain::schema::field("terrain", &WorldMapDetailEntry::terrain),
            domain::schema::field("spawns", &WorldMapDetailEntry::spawns)
        );
    }
};

struct WorldMapOverviewEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.WorldMapOverviewEntry"; }
    int mapId = 0;
    std::string name;
    int gridX = 0;
    int gridY = 0;
    int minLevel = 0;
    int maxLevel = 0;
    std::optional<std::string> hubName = std::nullopt;
    std::vector<std::string> dungeons;
    bool operator==(const WorldMapOverviewEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &WorldMapOverviewEntry::mapId),
            domain::schema::field("name", &WorldMapOverviewEntry::name),
            domain::schema::field("gridX", &WorldMapOverviewEntry::gridX),
            domain::schema::field("gridY", &WorldMapOverviewEntry::gridY),
            domain::schema::field("minLevel", &WorldMapOverviewEntry::minLevel),
            domain::schema::field("maxLevel", &WorldMapOverviewEntry::maxLevel),
            domain::schema::field("hubName", &WorldMapOverviewEntry::hubName),
            domain::schema::field("dungeons", &WorldMapOverviewEntry::dungeons)
        );
    }
};

struct GuildMemberEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.GuildMemberEntry"; }
    std::string name;
    std::string rank;
    bool online = false;
    int level = 0;
    bool operator==(const GuildMemberEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &GuildMemberEntry::name),
            domain::schema::field("rank", &GuildMemberEntry::rank),
            domain::schema::field("online", &GuildMemberEntry::online),
            domain::schema::field("level", &GuildMemberEntry::level)
        );
    }
};

struct FriendEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.FriendEntry"; }
    std::string name;
    bool online = false;
    int level = 0;
    int mapId = 0;
    bool operator==(const FriendEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &FriendEntry::name),
            domain::schema::field("online", &FriendEntry::online),
            domain::schema::field("level", &FriendEntry::level),
            domain::schema::field("mapId", &FriendEntry::mapId)
        );
    }
};

struct PublicPlayerSnapshot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PublicPlayerSnapshot"; }
    std::string characterId;
    std::string name;
    int level = 1;
    int spriteId = 1;
    int accessRank = 0;
    std::string nameplateColorHex;
    std::string guildTag;
    bool isRoguePk = false;
    bool isGhost = false;
    bool isAfkTraining = false;
    std::string stallTitle;
    int pkPoints = 0;
    std::map<std::string, domain::stats::VitalState> vitals;
    domain::spatial::WorldPosition position;
    std::vector<int> paperdollSpriteIds;
    std::vector<domain::item::PaperdollLayer> paperdollLayers;
    std::optional<int> castingSpellId = std::nullopt;
    int64_t castFinishTick = 0;
    int castTotalTicks = 0;
    int castRemainingTicks = 0;

    int hp() const noexcept {
        auto it = vitals.find("hp");
        return it == vitals.end() ? 0 : it->second.cur;
    }
    int maxHp() const noexcept {
        auto it = vitals.find("hp");
        return it == vitals.end() ? 0 : it->second.max;
    }

    bool operator==(const PublicPlayerSnapshot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("characterId", &PublicPlayerSnapshot::characterId),
            domain::schema::field("name", &PublicPlayerSnapshot::name),
            domain::schema::field("level", &PublicPlayerSnapshot::level),
            domain::schema::field("spriteId", &PublicPlayerSnapshot::spriteId),
            domain::schema::field("accessRank", &PublicPlayerSnapshot::accessRank),
            domain::schema::field("nameplateColorHex", &PublicPlayerSnapshot::nameplateColorHex),
            domain::schema::field("guildTag", &PublicPlayerSnapshot::guildTag),
            domain::schema::field("isRoguePk", &PublicPlayerSnapshot::isRoguePk),
            domain::schema::field("isGhost", &PublicPlayerSnapshot::isGhost),
            domain::schema::field("isAfkTraining", &PublicPlayerSnapshot::isAfkTraining),
            domain::schema::field("stallTitle", &PublicPlayerSnapshot::stallTitle),
            domain::schema::field("pkPoints", &PublicPlayerSnapshot::pkPoints),
            domain::schema::field("vitals", &PublicPlayerSnapshot::vitals),
            domain::schema::field("position", &PublicPlayerSnapshot::position),
            domain::schema::field("paperdollSpriteIds", &PublicPlayerSnapshot::paperdollSpriteIds),
            domain::schema::field("paperdollLayers", &PublicPlayerSnapshot::paperdollLayers),
            domain::schema::field("castingSpellId", &PublicPlayerSnapshot::castingSpellId),
            domain::schema::field("castFinishTick", &PublicPlayerSnapshot::castFinishTick),
            domain::schema::field("castTotalTicks", &PublicPlayerSnapshot::castTotalTicks),
            domain::schema::field("castRemainingTicks", &PublicPlayerSnapshot::castRemainingTicks)
        );
    }
};

struct NeighborMapEntities {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.NeighborMapEntities"; }
    int mapId = 0;
    std::vector<domain::entity::MapNpcInstance> npcs;
    std::vector<PublicPlayerSnapshot> players;
    std::vector<domain::entity::MapGroundItem> groundItems;
    std::vector<domain::entity::MapResourceState> resources;
    bool operator==(const NeighborMapEntities&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &NeighborMapEntities::mapId),
            domain::schema::field("npcs", &NeighborMapEntities::npcs),
            domain::schema::field("players", &NeighborMapEntities::players),
            domain::schema::field("groundItems", &NeighborMapEntities::groundItems),
            domain::schema::field("resources", &NeighborMapEntities::resources)
        );
    }
};

struct MapSummary {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.MapSummary"; }
    int id = 0;
    std::string name;
    int width = 0;
    int height = 0;
    int revision = 1;
    bool operator==(const MapSummary&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &MapSummary::id),
            domain::schema::field("name", &MapSummary::name),
            domain::schema::field("width", &MapSummary::width),
            domain::schema::field("height", &MapSummary::height),
            domain::schema::field("revision", &MapSummary::revision)
        );
    }
};

struct MapRef {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.MapRef"; }
    int id = 0;
    int revision = 1;
    bool operator==(const MapRef&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &MapRef::id),
            domain::schema::field("revision", &MapRef::revision)
        );
    }
};

struct CharacterSlot {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.CharacterSlot"; }
    std::string id;
    std::string name;
    int classId = 1;
    std::string className;
    int level = 1;
    int spriteId = 1;
    bool operator==(const CharacterSlot&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &CharacterSlot::id),
            domain::schema::field("name", &CharacterSlot::name),
            domain::schema::field("classId", &CharacterSlot::classId),
            domain::schema::field("className", &CharacterSlot::className),
            domain::schema::field("level", &CharacterSlot::level),
            domain::schema::field("spriteId", &CharacterSlot::spriteId)
        );
    }
};

struct WorldContentCatalogDto {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.WorldContentCatalogDto"; }
    std::vector<domain::content::ClassDefinition> classes;
    std::vector<domain::item::ItemDefinition> items;
    std::vector<domain::content::NpcDefinition> npcs;
    std::vector<domain::content::SpellDefinition> spells;
    std::vector<domain::content::ShopDefinition> shops;
    std::vector<domain::content::ResourceDefinition> resources;
    std::vector<domain::content::RecipeDefinition> recipes;
    std::vector<domain::event::QuestDefinition> quests;
    std::vector<domain::event::EventDefinition> events;
    std::vector<domain::event::CommonEventDefinition> commonEvents;
    std::vector<domain::content::AnimationDefinition> animations;
    std::vector<domain::content::ActionSkillDefinition> actionSkills;
    std::vector<domain::content::WeaponSetDefinition> weaponSets;
    std::vector<domain::map::TilesetDefinition> tilesets;
    std::vector<MapSummary> maps;
    bool operator==(const WorldContentCatalogDto&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("classes", &WorldContentCatalogDto::classes),
            domain::schema::field("items", &WorldContentCatalogDto::items),
            domain::schema::field("npcs", &WorldContentCatalogDto::npcs),
            domain::schema::field("spells", &WorldContentCatalogDto::spells),
            domain::schema::field("shops", &WorldContentCatalogDto::shops),
            domain::schema::field("resources", &WorldContentCatalogDto::resources),
            domain::schema::field("recipes", &WorldContentCatalogDto::recipes),
            domain::schema::field("quests", &WorldContentCatalogDto::quests),
            domain::schema::field("events", &WorldContentCatalogDto::events),
            domain::schema::field("commonEvents", &WorldContentCatalogDto::commonEvents),
            domain::schema::field("animations", &WorldContentCatalogDto::animations),
            domain::schema::field("actionSkills", &WorldContentCatalogDto::actionSkills),
            domain::schema::field("weaponSets", &WorldContentCatalogDto::weaponSets),
            domain::schema::field("tilesets", &WorldContentCatalogDto::tilesets),
            domain::schema::field("maps", &WorldContentCatalogDto::maps)
        );
    }
};

} // namespace morgana::protocol

namespace morgana::domain::schema {

template <> struct EnumTraits<morgana::protocol::ChatChannel> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.ChatChannel"; }
    struct Entry { const char* name; morgana::protocol::ChatChannel value; };
    static constexpr std::array<Entry, 8> entries() noexcept {
        using E = morgana::protocol::ChatChannel;
        return {{{"MAP", E::MAP}, {"GLOBAL", E::GLOBAL}, {"PARTY", E::PARTY}, {"GUILD", E::GUILD},
                 {"WHISPER", E::WHISPER}, {"EMOTE", E::EMOTE}, {"BROADCAST", E::BROADCAST}, {"SYSTEM", E::SYSTEM}}};
    }
};

template <> struct EnumTraits<morgana::protocol::NoticeKind> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.NoticeKind"; }
    struct Entry { const char* name; morgana::protocol::NoticeKind value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using E = morgana::protocol::NoticeKind;
        return {{{"INFO", E::INFO}, {"GOOD", E::GOOD}, {"WARNING", E::WARNING}, {"LEVEL", E::LEVEL}}};
    }
};

template <> struct EnumTraits<morgana::protocol::FloatingTextCategory> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.FloatingTextCategory"; }
    struct Entry { const char* name; morgana::protocol::FloatingTextCategory value; };
    static constexpr std::array<Entry, 8> entries() noexcept {
        using E = morgana::protocol::FloatingTextCategory;
        return {{{"DAMAGE", E::DAMAGE}, {"CRIT_DAMAGE", E::CRIT_DAMAGE}, {"HEAL", E::HEAL}, {"MISS_DODGE", E::MISS_DODGE},
                 {"STATUS", E::STATUS}, {"XP_GAIN", E::XP_GAIN}, {"LEVEL_UP", E::LEVEL_UP}, {"RESOURCE", E::RESOURCE}}};
    }
};

template <> struct EnumTraits<morgana::protocol::TipsAction> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.TipsAction"; }
    struct Entry { const char* name; morgana::protocol::TipsAction value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using E = morgana::protocol::TipsAction;
        return {{{"OFF", E::OFF}, {"ON", E::ON}, {"RESET", E::RESET}}};
    }
};

template <> struct EnumTraits<morgana::protocol::PartyActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.PartyActionType"; }
    struct Entry { const char* name; morgana::protocol::PartyActionType value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using E = morgana::protocol::PartyActionType;
        return {{{"INVITE", E::INVITE}, {"ACCEPT", E::ACCEPT}, {"LEAVE", E::LEAVE}, {"TOGGLE_XP_SHARE", E::TOGGLE_XP_SHARE}}};
    }
};

template <> struct EnumTraits<morgana::protocol::GuildActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.GuildActionType"; }
    struct Entry { const char* name; morgana::protocol::GuildActionType value; };
    static constexpr std::array<Entry, 9> entries() noexcept {
        using E = morgana::protocol::GuildActionType;
        return {{{"CREATE", E::CREATE}, {"INVITE", E::INVITE}, {"LEAVE", E::LEAVE}, {"SET_MOTD", E::SET_MOTD},
                 {"ACCEPT", E::ACCEPT}, {"KICK", E::KICK}, {"PROMOTE", E::PROMOTE}, {"DEMOTE", E::DEMOTE}, {"REFRESH", E::REFRESH}}};
    }
};

template <> struct EnumTraits<morgana::protocol::IgnoreActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.IgnoreActionType"; }
    struct Entry { const char* name; morgana::protocol::IgnoreActionType value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using E = morgana::protocol::IgnoreActionType;
        return {{{"REFRESH", E::REFRESH}, {"ADD", E::ADD}, {"REMOVE", E::REMOVE}}};
    }
};

template <> struct EnumTraits<morgana::protocol::MarketActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.MarketActionType"; }
    struct Entry { const char* name; morgana::protocol::MarketActionType value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using E = morgana::protocol::MarketActionType;
        return {{{"BROWSE", E::BROWSE}, {"LIST", E::LIST}, {"BUY", E::BUY}, {"CANCEL", E::CANCEL}}};
    }
};

template <> struct EnumTraits<morgana::protocol::FriendActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.FriendActionType"; }
    struct Entry { const char* name; morgana::protocol::FriendActionType value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using E = morgana::protocol::FriendActionType;
        return {{{"REFRESH", E::REFRESH}, {"ADD", E::ADD}, {"REMOVE", E::REMOVE}}};
    }
};

template <> struct EnumTraits<morgana::protocol::MailActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.MailActionType"; }
    struct Entry { const char* name; morgana::protocol::MailActionType value; };
    static constexpr std::array<Entry, 4> entries() noexcept {
        using E = morgana::protocol::MailActionType;
        return {{{"REFRESH", E::REFRESH}, {"READ", E::READ}, {"CLAIM", E::CLAIM}, {"DELETE", E::DELETE}}};
    }
};

template <> struct EnumTraits<morgana::protocol::TradeActionType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.TradeActionType"; }
    struct Entry { const char* name; morgana::protocol::TradeActionType value; };
    static constexpr std::array<Entry, 5> entries() noexcept {
        using E = morgana::protocol::TradeActionType;
        return {{{"REQUEST", E::REQUEST}, {"ADD_ITEM", E::ADD_ITEM}, {"LOCK", E::LOCK}, {"CONFIRM", E::CONFIRM}, {"CANCEL", E::CANCEL}}};
    }
};

template <> struct EnumTraits<morgana::protocol::ServerUiWindowType> {
    static constexpr const char* defName() noexcept { return "com.morgana.protocol.ServerUiWindowType"; }
    struct Entry { const char* name; morgana::protocol::ServerUiWindowType value; };
    static constexpr std::array<Entry, 6> entries() noexcept {
        using E = morgana::protocol::ServerUiWindowType;
        return {{{"SHOP", E::SHOP}, {"BANK", E::BANK}, {"GUILD_BANK", E::GUILD_BANK},
                 {"CRAFTING", E::CRAFTING}, {"DIALOGUE", E::DIALOGUE}, {"F1_ADMIN_PANEL", E::F1_ADMIN_PANEL}}};
    }
};

} // namespace morgana::domain::schema
