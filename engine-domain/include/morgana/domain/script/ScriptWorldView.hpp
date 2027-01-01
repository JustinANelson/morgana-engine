#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/script/ScriptVillagers.hpp"
#include "morgana/domain/sim/KinematicBody.hpp"
#include "morgana/domain/spatial/GridPathfinder.hpp"
#include "morgana/domain/spatial/GridVisibility.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/domain/stats/StatsAndVitals.hpp"

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace morgana::domain::script {

inline constexpr int kPixelsPerTile = 32;

struct ScriptPlayerSnapshot {
    std::string id;
    std::string name;
    int mapId = 0;
    int x = 0;
    int y = 0;
    spatial::Direction direction = spatial::Direction::DOWN;
    int level = 1;
    std::map<std::string, int> attributes;
    std::map<std::string, int> effectiveAttributes;
    std::map<std::string, stats::VitalState> vitals;
    int accessLevel = 0;
    int classId = 1;
    int64_t lastAttackTick = 0;
    std::optional<int> weaponItemId = std::nullopt;
    std::optional<int> ammoItemId = std::nullopt;
    int pixelX = 0;
    int pixelY = 0;
    std::map<std::string, int> variables;
    std::vector<int> companionNpcIds;
    int partySize = 1;

    static ScriptPlayerSnapshot withDefaultPixels(ScriptPlayerSnapshot s) {
        s.pixelX = s.x * kPixelsPerTile + kPixelsPerTile / 2;
        s.pixelY = s.y * kPixelsPerTile + kPixelsPerTile / 2;
        if (s.effectiveAttributes.empty()) s.effectiveAttributes = s.attributes;
        return s;
    }
};

struct ScriptNpcSnapshot {
    std::string instanceId;
    int npcId = 0;
    std::string name;
    int mapId = 0;
    int x = 0;
    int y = 0;
    spatial::Direction direction = spatial::Direction::DOWN;
    std::map<std::string, stats::VitalState> vitals;
    std::map<std::string, int> attributes;
    bool isAlive = true;
    int pixelX = 0;
    int pixelY = 0;
    std::optional<std::string> targetId = std::nullopt;
    std::map<std::string, int> threat;
    std::optional<std::string> variant = std::nullopt;
};

struct ScriptEntitySnapshot {
    bool isPlayer = false;
    std::string id;
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::string name;
    int pixelX = 0;
    int pixelY = 0;
};

struct ScriptMapSnapshot {
    int id = 0;
    std::string name;
    int width = 0;
    int height = 0;
    std::string moral;
    int templateId = 0;
    int64_t instanceTick = 0;
    int tier = 0;
};

struct ScriptBagSlot {
    int slot = 0;
    int itemId = 0;
    int amount = 0;
    int plus = 0;
    std::string rarity;
};

struct ItemCropRoles {
    std::optional<std::string> seedOf = std::nullopt;
    std::optional<std::string> harvestOf = std::nullopt;
};

struct ScriptHomeSnapshot {
    std::string ownerId;
    int tier = 1;
    std::string access;
    std::vector<std::string> invitedIds;
    int objectCount = 0;
    int maxObjects = 0;
};

struct ScriptObjectSnapshot {
    std::string id;
    std::string kind;
    int mapId = 0;
    int x = 0;
    int y = 0;
    std::optional<std::string> ownerId = std::nullopt;
    std::optional<std::string> guildId = std::nullopt;
    int hp = 0;
    std::map<std::string, std::string> data;
    int maxHp = 0;
    int width = 1;
    int height = 1;
};

class ScriptWorldView {
public:
    virtual ~ScriptWorldView() = default;

    virtual int64_t currentTick() const = 0;
    virtual int64_t wallClockMillis() const { return 0; }
    virtual std::optional<ScriptObjectSnapshot> getWorldObject(std::string_view /*id*/) const { return std::nullopt; }
    virtual std::vector<ScriptObjectSnapshot> worldObjectsNear(int /*mapId*/, int /*x*/, int /*y*/, int /*radius*/) const { return {}; }
    virtual std::vector<ScriptObjectSnapshot> worldObjectsOnMap(int /*mapId*/) const { return {}; }
    virtual std::optional<game::ClockTime> clock() const { return std::nullopt; }

    virtual int random(int minVal, int maxVal) = 0;
    virtual std::optional<ScriptPlayerSnapshot> getPlayer(std::string_view playerId) const = 0;
    virtual std::optional<ScriptNpcSnapshot> getNpc(int mapId, std::string_view instanceId) const = 0;
    virtual std::optional<ScriptMapSnapshot> getMap(int mapId) const = 0;
    virtual std::optional<item::ItemDefinition> getItem(int itemId) const = 0;
    virtual ItemCropRoles itemCropRoles(int /*itemId*/) const { return {}; }
    virtual std::optional<content::SpellDefinition> getSpell(int spellId) const = 0;
    virtual std::vector<ScriptEntitySnapshot> getEntitiesInRange(int mapId, int x, int y, int radius) const = 0;

    virtual std::optional<nlohmann::json> getContent(std::string_view /*kind*/, int /*id*/) const { return std::nullopt; }
    virtual int populationPercent(int /*mapId*/) const { return 100; }
    virtual int itemCount(std::string_view /*playerId*/, int /*itemId*/) const { return 0; }
    virtual std::vector<ScriptBagSlot> bag(std::string_view /*playerId*/) const { return {}; }
    virtual std::optional<ScriptFriendship> friendship(std::string_view /*playerId*/, int /*npcId*/) const { return std::nullopt; }
    virtual std::optional<ScriptGiftPreview> giftPreview(std::string_view /*playerId*/, int /*npcId*/, int /*itemId*/) const { return std::nullopt; }
    virtual std::optional<ScriptNpcSchedule> npcSchedule(int /*npcId*/) const { return std::nullopt; }
    virtual std::optional<bool> worldFlag(std::string_view /*id*/) const { return std::nullopt; }
    virtual std::map<std::string, nlohmann::json> equippedGear(std::string_view /*playerId*/) const { return {}; }

    virtual std::vector<ScriptPlayerSnapshot> allPlayers() const { return {}; }
    virtual std::vector<ScriptPlayerSnapshot> playersOnMap(int /*mapId*/) const { return {}; }
    virtual std::vector<ScriptNpcSnapshot> npcsOnMap(int /*mapId*/) const { return {}; }
    virtual std::optional<std::map<std::string, std::string>> getState(std::string_view /*key*/) const { return std::nullopt; }
    virtual std::vector<std::string> stateKeys(std::string_view /*prefix*/) const { return {}; }
    virtual std::optional<std::string> getWorldText(std::string_view /*key*/) const { return std::nullopt; }
    virtual std::vector<std::string> worldTextKeys(std::string_view /*prefix*/) const { return {}; }

    virtual std::optional<ScriptTileSnapshot> getTile(int /*mapId*/, int /*x*/, int /*y*/) const { return std::nullopt; }
    virtual bool isWalkable(int /*mapId*/, int /*x*/, int /*y*/) const { return false; }
    virtual std::optional<std::vector<spatial::TileCoord>> findPath(
        int /*mapId*/, int /*fromX*/, int /*fromY*/, int /*toX*/, int /*toY*/, int /*maxNodes*/
    ) const { return std::nullopt; }

    virtual std::optional<std::vector<spatial::TileCoord>> findPathEx(
        int mapId, int fromX, int fromY, int toX, int toY,
        int maxNodes = spatial::GridPathfinder::kDefaultMaxNodes,
        bool /*diagonal*/ = false,
        bool /*ignoreEntities*/ = false,
        bool /*ignoreObjects*/ = false,
        int /*stopDistance*/ = 0,
        int /*maxClimb*/ = 8,
        int /*maxDrop*/ = 8,
        bool /*useTerrainCost*/ = false,
        const std::map<std::string, int>& /*terrainCosts*/ = {}
    ) const {
        return findPath(mapId, fromX, fromY, toX, toY, maxNodes);
    }

    virtual std::map<spatial::TileCoord, int> reachableTiles(
        int /*mapId*/, int /*fromX*/, int /*fromY*/, int /*maxSteps*/,
        bool /*allowDiagonal*/ = false,
        bool /*ignoreEntities*/ = false,
        bool /*ignoreObjects*/ = false,
        int /*maxClimb*/ = 8,
        int /*maxDrop*/ = 8,
        bool /*useTerrainCost*/ = false,
        const std::map<std::string, int>& /*terrainCosts*/ = {}
    ) const { return {}; }

    virtual std::optional<std::pair<spatial::Direction, int>> flowStep(
        int /*mapId*/, int /*fromX*/, int /*fromY*/,
        const std::vector<spatial::TileCoord>& /*goals*/,
        int /*maxRange*/ = spatial::GridPathfinder::kDefaultFlowMaxRange
    ) const { return std::nullopt; }

    virtual bool lineOfSight(int /*mapId*/, int /*x0*/, int /*y0*/, int /*x1*/, int /*y1*/) const { return false; }
    virtual std::optional<spatial::RaycastHit> raycast(
        int /*mapId*/, int /*x0*/, int /*y0*/, int /*x1*/, int /*y1*/,
        int /*maxSteps*/ = spatial::GridVisibility::kDefaultMaxRaySteps
    ) const { return std::nullopt; }

    virtual std::vector<spatial::TileCoord> visibleTiles(
        int /*mapId*/, int /*x*/, int /*y*/, int /*radius*/,
        std::optional<spatial::Direction> /*facing*/ = std::nullopt,
        int /*coneHalfAngleDeg*/ = 180
    ) const { return {}; }

    virtual std::optional<ScriptHomeSnapshot> homeOf(std::string_view /*ownerId*/) const { return std::nullopt; }
    virtual std::optional<std::string> homeOwnerOnMap(int /*mapId*/) const { return std::nullopt; }
    virtual bool claimAllows(std::string_view ownerId, std::string_view targetId) const { return ownerId == targetId; }
    virtual std::optional<game::TurnState> turnState(int /*mapId*/) const { return std::nullopt; }
    virtual int swarmCount(int /*mapId*/, std::optional<std::string_view> /*kind*/ = std::nullopt) const { return 0; }
    virtual std::optional<sim::KinematicBody> physicsState(std::string_view /*entityId*/) const { return std::nullopt; }
    virtual std::pair<std::string, float> weatherAt(int /*mapId*/) const { return {"NONE", 0.0f}; }
    virtual std::vector<std::string> regionsAt(int /*mapId*/, int /*x*/, int /*y*/) const { return {}; }
    virtual bool playerInRegion(std::string_view /*playerId*/, std::string_view /*regionId*/) const { return false; }
};

} // namespace morgana::domain::script
