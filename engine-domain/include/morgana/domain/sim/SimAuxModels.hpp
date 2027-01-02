#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapExtras.hpp"
#include "morgana/domain/spatial/GridPathfinder.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace morgana::domain::sim {

struct MapInstances {
    static constexpr int kFirstId = 1'000'000;
    static constexpr bool isInstanceId(int mapId) noexcept { return mapId >= kFirstId; }
    static std::string ownerKey(const entity::CharacterState& player) {
        return player.partyId.has_value() ? ("party:" + *player.partyId) : ("solo:" + player.id);
    }
    static std::string guildKey(std::string_view guildId) {
        return "guild:" + std::string(guildId);
    }
};

struct InstanceSettings {
    static constexpr int64_t kDefaultEmptyTicks = 60LL * 20LL;
    static constexpr int kDefaultMaxInstances = 200;

    int64_t emptyTicks = kDefaultEmptyTicks;
    int maxInstances = kDefaultMaxInstances;

    void validate() const {
        if (emptyTicks < 0) throw std::invalid_argument("emptyTicks must not be negative");
        if (maxInstances < 1) throw std::invalid_argument("maxInstances must be at least 1");
    }
};

struct MapInstance {
    int mapId = 0;
    int templateMapId = 0;
    std::string ownerKey;
    int64_t createdTick = 0;
    std::set<std::string> memberIds;
    std::optional<int64_t> emptySinceTick = std::nullopt;
    std::optional<int> entryX = std::nullopt;
    std::optional<int> entryY = std::nullopt;
    int64_t seed = 0;
    int tier = 0;
};

struct ReturnPortal {
    std::string ownerKey;
    int targetMapId = 0;
    int targetX = 0;
    int targetY = 0;
    int64_t createdTick = 0;
};

struct ShopSession {
    int shopId = 0;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
};

struct ShopBuybackEntry {
    item::ItemStack stack;
    int price = 0;
};

struct ShopBuybackList {
    static constexpr size_t kLimit = 10;
    int shopId = 0;
    std::vector<ShopBuybackEntry> entries;
};

struct CraftingAnchor {
    content::CraftingStationType stationType = content::CraftingStationType::ANYWHERE;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
};

struct PendingDialogue {
    int eventId = 0;
    std::vector<event::DialogueChoice> choices;
    std::vector<std::vector<event::EventCommand>> remaining;
    std::vector<event::EventCommand> root;
};

struct PendingEventWait {
    int eventId = 0;
    int64_t resumeAtTick = 0;
    std::vector<std::vector<event::EventCommand>> remaining;
    std::vector<event::EventCommand> root;
};

struct PendingTextInput {
    int eventId = 0;
    std::string variableId;
    event::VariableScope scope = event::VariableScope::PLAYER;
    bool isNumeric = false;
    int maxLength = 64;
    std::vector<std::vector<event::EventCommand>> remaining;
    std::vector<event::EventCommand> root;
};

struct WorldObjectPlaced {
    entity::WorldObject obj;
};

struct WorldObjectRefused {
    std::string reason;
};

using WorldObjectResult = std::variant<WorldObjectPlaced, WorldObjectRefused>;

struct EventTraceEntry {
    int64_t tick = 0;
    int eventId = 0;
    std::string eventName;
    std::string playerId;
    std::string trigger;
    int pageChosen = 0;
    std::vector<std::string> conditionChecks;
    std::vector<std::string> commandsRun;
};

struct WorldSnapshot {
    int64_t currentTick = 0;
    int64_t worldEpochTicks = 0;
    int64_t entitySeq = 1;
    std::map<std::string, bool> worldSwitches;
    std::map<std::string, int> worldVariables;
    std::map<std::string, std::string> worldStringVariables;
    std::map<int, map::WeatherType> mapWeatherOverrides;
    std::map<std::string, entity::CharacterState> players;
    std::vector<entity::WorldObject> worldObjects;
    std::map<int, std::vector<entity::MapNpcInstance>> mapNpcs;
    std::map<int, std::vector<entity::MapGroundItem>> mapGroundItems;
};

struct FlowFieldCacheKey {
    int mapId = 0;
    std::vector<spatial::TileCoord> goals;
    int maxRange = 0;
    int64_t navVersion = 0;
    bool operator<(const FlowFieldCacheKey& o) const noexcept {
        if (mapId != o.mapId) return mapId < o.mapId;
        if (maxRange != o.maxRange) return maxRange < o.maxRange;
        if (navVersion != o.navVersion) return navVersion < o.navVersion;
        return goals < o.goals;
    }
};

struct CachedNpcPath {
    int mapId = 0;
    spatial::TileCoord targetTile;
    std::vector<spatial::TileCoord> steps;
    size_t cursor = 0;
    int64_t computedAtTick = 0;
    int64_t navVersion = 0;
};

struct StallListing {
    int slotIndex = 0;
    item::ItemStack stack;
    int unitPrice = 0;
};

struct Stall {
    std::string title;
    std::vector<StallListing> listings;
    bool open = false;
};

struct GuildWarState {
    bool active = false;
    int64_t startedTick = 0;
    std::map<std::string, int64_t> damage;
};

struct ArenaTicket {
    std::string characterId;
    int size = 1;
    int64_t queuedTick = 0;
};

struct ArenaMatch {
    int id = 0;
    int mapId = 0;
    int size = 1;
    std::vector<std::string> teamA;
    std::vector<std::string> teamB;
    int64_t startTick = 0;
    int64_t endTick = 0;
    std::map<std::string, spatial::WorldPosition> returns;
    std::set<std::string> eliminated;

    int teamOf(std::string_view characterId) const noexcept {
        if (std::find(teamA.begin(), teamA.end(), characterId) != teamA.end()) return 0;
        if (std::find(teamB.begin(), teamB.end(), characterId) != teamB.end()) return 1;
        return -1;
    }

    bool canFight(std::string_view attackerId, std::string_view defenderId, int64_t tick) const noexcept {
        if (tick < startTick) return false;
        const int a = teamOf(attackerId);
        const int d = teamOf(defenderId);
        return a >= 0 && d >= 0 && a != d &&
               !eliminated.contains(std::string(attackerId)) &&
               !eliminated.contains(std::string(defenderId));
    }

    std::vector<std::string> alive(int team) const {
        const auto& src = (team == 0) ? teamA : teamB;
        std::vector<std::string> out;
        for (const auto& id : src) {
            if (!eliminated.contains(id)) out.push_back(id);
        }
        return out;
    }
};

} // namespace morgana::domain::sim
