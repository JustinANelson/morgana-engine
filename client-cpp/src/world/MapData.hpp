#pragma once

#include "protocol/Packets.hpp"

#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace morgana::world {

struct SpriteProfile {
    int cellWidth = 64;
    int cellHeight = 64;
    int idleFrames = 2;
    int walkFrames = 4;
    int attackFrames = 6;
    int castFrames = 4;
    int harvestFrames = 4;
    int jumpFrames = 3;
    int hurtFrames = 2;
    int pickupFrames = 4;
    bool paperdollingV2 = false;
};

struct AttributeDef {
    std::string id;
    std::string name;
    std::string shortName;
    int base = 10;
    bool allocatable = true;
};

struct VitalDef {
    std::string id;
    std::string name;
    std::string shortName;
    std::string colorHex = "#dc2626";
    std::string role;
};

struct EquipmentSlotDef {
    std::string id;
    std::string label;
};

struct GameMetadata {
    std::string id;
    std::string name;
    SpriteProfile sprites;
    bool actionCombat = false;
    std::optional<protocol::CharacterAppearanceCatalog> appearance;
    std::vector<AttributeDef> attributes;
    std::vector<VitalDef> vitals;
    std::vector<EquipmentSlotDef> equipmentSlots;
};

struct TileRef {
    int tilesetId = 0;
    int srcTileX = 0;
    int srcTileY = 0;
    int animationFrames = 1;
    int animationSpeedMs = 250;
    int animationFrameStep = 1;
};

enum class MapLayer : int {
    GROUND = 0,
    MASK_1 = 1,
    MASK_2 = 2,
    FRINGE_1 = 3,
    FRINGE_2 = 4
};

struct MapCell {
    std::array<std::optional<TileRef>, 5> layers;
    bool blocked = false;
};

struct MapDefinition {
    int id = 0;
    std::string name;
    int width = 0;
    int height = 0;
    int tileSize = 32;
    std::string bgmTrackId;
    std::string weather = "NONE";
    float weatherIntensity = 0.5f;
    std::string ambientLightHex = "#FFFFFF";
    std::vector<MapCell> cells;

    const MapCell* cellAt(int x, int y) const;
    bool isBlocked(int x, int y) const;
    void applyTileChange(const protocol::TileChange& tc);
};

struct ItemSummary {
    int id = 0;
    std::string name;
    std::string type;
    int iconId = 0;
    int price = 0;
    std::string description;
};

struct ShopEntry {
    int itemId = 0;
    int amount = 1;
    int currencyItemId = 5;
    int priceOverride = 0;
};

struct ShopSummary {
    int id = 0;
    std::string name;
    int buyRatePercent = 100;
    int sellRatePercent = 50;
    int currencyItemId = 5;
    std::vector<ShopEntry> entries;
};

struct SpellSummary {
    int id = 0;
    std::string name;
    int iconId = 0;
    int mpCost = 0;
};

struct QuestObjectiveSummary {
    std::string description;
    int requiredCount = 1;
};

struct QuestSummary {
    int id = 0;
    std::string name;
    std::string summary;
    std::vector<QuestObjectiveSummary> objectives;
};

struct RecipeIngredient {
    int itemId = 0;
    int amount = 1;
};

struct RecipeSummary {
    int id = 0;
    std::string name;
    std::string stationType = "ANYWHERE";
    int levelReq = 1;
    int outputItemId = 0;
    int outputAmount = 1;
    std::vector<RecipeIngredient> ingredients;
};

struct ResourceSummary {
    int id = 0;
    std::string name;
    std::string category;
    int maxHealth = 3;
};

struct AnimationSummary {
    int id = 0;
    std::string name;
    int spriteSheetId = 0;
    int frameCount = 1;
    int frameDurationMs = 80;
    std::string soundId;
    bool renderAboveEntities = true;
};

struct ActionSkillSummary {
    int id = 0;
    std::string name;
    int iconId = 0;
    int levelReq = 1;
    bool groundTarget = false;
    float radiusPixels = 96.0f;
    float maxRangePixels = 280.0f;
};

struct WeaponSetEntry {
    std::string input;
    int skillId = 0;
};

struct WeaponSetSummary {
    int id = 0;
    std::string name;
    std::vector<int> classIds;
    std::vector<WeaponSetEntry> entries;
};

struct NpcSummary {
    int id = 0;
    std::string name;
    std::string title;
    int spriteId = 1;
    std::string behavior;
    int level = 1;
};

GameMetadata loadGameMetadata(const std::string& gameJsonPath);
MapDefinition loadMapDefinition(const std::string& mapJsonPath);
int findFirstMapId(const std::string& gameDir);
std::pair<int, std::string> resolveCurrencyItem(const std::unordered_map<int, ItemSummary>& items);
std::unordered_map<int, ItemSummary> loadItemCatalog(const std::string& gameDir);
std::unordered_map<int, ShopSummary> loadShopCatalog(const std::string& gameDir);
std::unordered_map<int, SpellSummary> loadSpellCatalog(const std::string& gameDir);
std::unordered_map<int, QuestSummary> loadQuestCatalog(const std::string& gameDir);
std::unordered_map<int, RecipeSummary> loadRecipeCatalog(const std::string& gameDir);
std::unordered_map<int, ResourceSummary> loadResourceCatalog(const std::string& gameDir);
std::unordered_map<int, AnimationSummary> loadAnimationCatalog(const std::string& gameDir);
std::unordered_map<int, ActionSkillSummary> loadActionSkillCatalog(const std::string& gameDir);
std::unordered_map<int, WeaponSetSummary> loadWeaponSetCatalog(const std::string& gameDir);
std::unordered_map<int, NpcSummary> loadNpcCatalog(const std::string& gameDir);

} // namespace morgana::world
