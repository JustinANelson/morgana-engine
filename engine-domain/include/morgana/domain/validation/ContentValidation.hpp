#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/content/ActionCombatModels.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/EventDefinition.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"

#include <array>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::validation {

enum class ContentCollection {
    MAPS, CLASSES, ITEMS, NPCS, SPELLS, SHOPS, RESOURCES, RECIPES,
    QUESTS, EVENTS, COMMON_EVENTS, ANIMATIONS, ACTION_SKILLS, WEAPON_SETS, TILESETS
};

const char* contentCollectionDirectory(ContentCollection c) noexcept;
const char* contentCollectionPrefix(ContentCollection c) noexcept;
std::string contentCollectionFileStem(ContentCollection c, int id);

enum class IssueSeverity { ERROR, WARNING };

struct ContentIssue {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.validation.ContentIssue"; }

    IssueSeverity severity = IssueSeverity::ERROR;
    ContentCollection collection = ContentCollection::MAPS;
    int id = 0;
    std::string pointer;
    std::string code;
    std::string message;
    std::string file;

    std::string toString() const;
    bool operator==(const ContentIssue&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("severity", &ContentIssue::severity),
            schema::field("collection", &ContentIssue::collection),
            schema::field("id", &ContentIssue::id),
            schema::field("pointer", &ContentIssue::pointer),
            schema::field("code", &ContentIssue::code),
            schema::field("message", &ContentIssue::message),
            schema::field("file", &ContentIssue::file)
        );
    }
};

struct ContentReport {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.validation.ContentReport"; }

    std::vector<ContentIssue> issues;

    std::vector<ContentIssue> errors() const;
    std::vector<ContentIssue> warnings() const;
    bool isValid() const noexcept;
    ContentReport forDocument(ContentCollection collection, int id) const;

    bool operator==(const ContentReport&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(schema::field("issues", &ContentReport::issues));
    }
};

struct ContentCatalog {
    std::map<int, map::MapDefinition> maps;
    std::map<int, content::ClassDefinition> classes;
    std::map<int, item::ItemDefinition> items;
    std::map<int, content::NpcDefinition> npcs;
    std::map<int, content::SpellDefinition> spells;
    std::map<int, content::ShopDefinition> shops;
    std::map<int, content::ResourceDefinition> resources;
    std::map<int, content::RecipeDefinition> recipes;
    std::map<int, event::QuestDefinition> quests;
    std::map<int, event::EventDefinition> events;
    std::map<int, event::CommonEventDefinition> commonEvents;
    std::map<int, content::AnimationDefinition> animations;
    std::map<int, content::ActionSkillDefinition> actionSkills;
    std::map<int, content::WeaponSetDefinition> weaponSets;
    std::map<int, map::TilesetDefinition> tilesets;

    bool operator==(const ContentCatalog&) const = default;
};

inline constexpr int kMaxEventNesting = 8;
inline constexpr int kInstanceFirstId = 1'000'000;

struct ContentValidator {
    static ContentReport validate(const ContentCatalog& catalog, const game::GameDefinition& game);
};

struct RejectedDocument {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.validation.RejectedDocument"; }

    ContentCollection collection = ContentCollection::MAPS;
    int id = 0;
    std::string file;
    bool keptPrevious = false;
    std::vector<ContentIssue> errors;

    bool operator==(const RejectedDocument&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("collection", &RejectedDocument::collection),
            schema::field("id", &RejectedDocument::id),
            schema::field("file", &RejectedDocument::file),
            schema::field("keptPrevious", &RejectedDocument::keptPrevious),
            schema::field("errors", &RejectedDocument::errors)
        );
    }
};

struct SalvageResult {
    ContentCatalog catalog;
    ContentReport report;
    std::vector<RejectedDocument> rejected;
    bool applicable = false;
};

struct ContentSalvage {
    static SalvageResult salvage(const ContentCatalog& incoming,
                                 const std::vector<ContentIssue>& fileIssues,
                                 const ContentCatalog& live,
                                 const game::GameDefinition& game);
};

enum class PlayabilitySeverity { ERROR, WARNING, INFO };

struct PlayabilityIssue {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.validation.PlayabilityIssue"; }

    PlayabilitySeverity severity = PlayabilitySeverity::WARNING;
    std::string code;
    std::string message;
    ContentCollection collection = ContentCollection::MAPS;
    int id = 0;
    int mapId = 0;
    int x = -1;
    int y = -1;

    bool operator==(const PlayabilityIssue&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("severity", &PlayabilityIssue::severity),
            schema::field("code", &PlayabilityIssue::code),
            schema::field("message", &PlayabilityIssue::message),
            schema::field("collection", &PlayabilityIssue::collection),
            schema::field("id", &PlayabilityIssue::id),
            schema::field("mapId", &PlayabilityIssue::mapId),
            schema::field("x", &PlayabilityIssue::x),
            schema::field("y", &PlayabilityIssue::y)
        );
    }
};

struct PlayabilityStats {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.validation.PlayabilityStats"; }

    int maps = 0;
    int reachableMaps = 0;
    int walkableTiles = 0;
    int reachableTiles = 0;
    int obtainableItems = 0;
    int chokePoints = 0;

    bool operator==(const PlayabilityStats&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("maps", &PlayabilityStats::maps),
            schema::field("reachableMaps", &PlayabilityStats::reachableMaps),
            schema::field("walkableTiles", &PlayabilityStats::walkableTiles),
            schema::field("reachableTiles", &PlayabilityStats::reachableTiles),
            schema::field("obtainableItems", &PlayabilityStats::obtainableItems),
            schema::field("chokePoints", &PlayabilityStats::chokePoints)
        );
    }
};

struct PlayabilityReport {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.validation.PlayabilityReport"; }

    bool ok = true;
    PlayabilityStats stats;
    std::vector<PlayabilityIssue> issues;

    std::vector<PlayabilityIssue> errors() const;
    std::vector<PlayabilityIssue> warnings() const;

    bool operator==(const PlayabilityReport&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("ok", &PlayabilityReport::ok),
            schema::field("stats", &PlayabilityReport::stats),
            schema::field("issues", &PlayabilityReport::issues)
        );
    }
};

struct PlayabilityOptions {
    int maxHostilesPer100Tiles = 4;
    int maxLevelJump = 5;
    bool reportChokePoints = true;
    int maxChokePointsPerMap = 5;
};

struct PlayabilityLint {
    static PlayabilityReport lint(const ContentCatalog& catalog, const PlayabilityOptions& options = {});
    static std::set<int> obtainableItems(const ContentCatalog& catalog);
    static void walk(const std::vector<event::EventCommand>& commands,
                     const std::function<void(const event::EventCommand&)>& visit);
};

} // namespace morgana::domain::validation

namespace morgana::domain::schema {

template <>
struct EnumTraits<morgana::domain::validation::ContentCollection> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.validation.ContentCollection"; }
    struct Entry { const char* name; morgana::domain::validation::ContentCollection value; };
    static constexpr std::array<Entry, 15> entries() noexcept {
        using C = morgana::domain::validation::ContentCollection;
        return {{
            {"MAPS", C::MAPS}, {"CLASSES", C::CLASSES}, {"ITEMS", C::ITEMS}, {"NPCS", C::NPCS},
            {"SPELLS", C::SPELLS}, {"SHOPS", C::SHOPS}, {"RESOURCES", C::RESOURCES}, {"RECIPES", C::RECIPES},
            {"QUESTS", C::QUESTS}, {"EVENTS", C::EVENTS}, {"COMMON_EVENTS", C::COMMON_EVENTS},
            {"ANIMATIONS", C::ANIMATIONS}, {"ACTION_SKILLS", C::ACTION_SKILLS},
            {"WEAPON_SETS", C::WEAPON_SETS}, {"TILESETS", C::TILESETS},
        }};
    }
};

template <>
struct EnumTraits<morgana::domain::validation::IssueSeverity> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.validation.IssueSeverity"; }
    struct Entry { const char* name; morgana::domain::validation::IssueSeverity value; };
    static constexpr std::array<Entry, 2> entries() noexcept {
        using S = morgana::domain::validation::IssueSeverity;
        return {{{"ERROR", S::ERROR}, {"WARNING", S::WARNING}}};
    }
};

template <>
struct EnumTraits<morgana::domain::validation::PlayabilitySeverity> {
    static constexpr const char* defName() noexcept { return "com.morgana.domain.validation.PlayabilitySeverity"; }
    struct Entry { const char* name; morgana::domain::validation::PlayabilitySeverity value; };
    static constexpr std::array<Entry, 3> entries() noexcept {
        using S = morgana::domain::validation::PlayabilitySeverity;
        return {{{"ERROR", S::ERROR}, {"WARNING", S::WARNING}, {"INFO", S::INFO}}};
    }
};

} // namespace morgana::domain::schema
