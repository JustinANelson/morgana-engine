#pragma once

#include "world/UiRules.hpp"
#include "protocol/Packets.hpp"
#include "ui/CustomHud.hpp"

#include "world/GameClock.hpp"

#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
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
    int directions = 4; // 4 (cardinal) or 8 (cardinal + diagonal in protocol::Direction order)
    std::unordered_map<int, int> uiHeights;

    int rowForDirection(protocol::Direction dir) const {
        if (directions == 8) return std::clamp(static_cast<int>(dir), 0, 7);
        return static_cast<int>(protocol::primaryCardinal(dir));
    }

    float uiHeightFor(int spriteId) const {
        if (auto it = uiHeights.find(spriteId); it != uiHeights.end() && it->second > 0) {
            return static_cast<float>(std::clamp(it->second, 16, cellHeight));
        }
        return static_cast<float>(cellHeight);
    }
};

struct AttributeDef {
    std::string id;
    std::string name;
    std::string shortName;
    int base = 10;
    bool allocatable = true;
    /** What raising it does, in the player's words; empty when the game does not say. */
    std::string description;
};

/** One quality level of `loot.rarities`: how it is worded and coloured. */
struct RarityDef {
    std::string id;
    std::string name;
    std::string colorHex;
    /** The plain level (`unlabeled`, or the first of the list): shown without a colour. */
    bool plain = false;
    /** Percent of a piece's own stats this quality adds (`statPercent`). */
    int statPercent = 0;
};

/** What `+` levels add to worn gear (`tuning` in game.json); the same rules as `GearRules` in core-domain. */
struct GearRules {
    int plusWeaponDamage = 3;
    int plusArmorDefense = 2;
    int plusRingHp = 15;
    int plusPercentPerLevel = 0;
    int plusMinPerLevel = 0;
    bool plusAllStats = false;
};

/** A piece's damage and defence with everything counted, and how much of each its `+` levels give. */
struct GearTotals {
    int attack = 0;
    int defense = 0;
    int plusAttack = 0;
    int plusDefense = 0;
    int plusHp = 0;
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

struct EquipmentPassiveCategorySummary {
    std::string id;
    std::string name;
    std::vector<std::string> itemTypes;
    int unlockProficiencyLevel = 3;
    std::string passiveName;
    std::string passiveDescription;
};

struct PhysicsConfig {
    std::string mode = "TOP_DOWN";
    float gravityPxPerSec2 = 980.0f;
    float jumpVelocityPxPerSec = 340.0f;
    float maxRunSpeedPxPerSec = 180.0f;
};

struct LightingProfile {
    bool dynamicShadows = false;
    float shadowSoftness = 0.35f;
    float bloomIntensity = 0.0f;
    bool waterReflections = false;
    bool gpuPreferred = false;
};

struct GameMetadata {
    std::string id;
    std::string name;
    SpriteProfile sprites;
    bool actionCombat = false;
    std::optional<protocol::CharacterAppearanceCatalog> appearance;
    std::vector<AttributeDef> attributes;
    std::vector<VitalDef> vitals;
    /** `loot.rarities`, lowest first; empty for a game without loot rules. */
    std::vector<RarityDef> rarities;
    GearRules gearRules;
    /** Gear can be fed to gear (`gearUpgrade.composition`): the bag then offers Compose. */
    bool gearComposition = false;
    std::vector<EquipmentSlotDef> equipmentSlots;
    std::vector<EquipmentPassiveCategorySummary> equipmentPassives;
    /** The game's own panels, readouts and buttons (`hud`); empty when the game has none. */
    ui::HudDef hud;
    /** The camera the game opens with (`ui.camera`): 0 flat, 1 tilted, 2 steep. The player's own choice wins unless [cameraLock] is true. */
    int defaultCameraTilt = 0;
    /** Default camera yaw in radians (`ui.cameraYawDeg`), applied when camera is tilted/steep. */
    float defaultCameraYawRad = 0.0f;
    /** The turned camera settles on multiples of this from the opening yaw (`ui.cameraYawSnapDeg`, radians); 0 never. */
    float cameraYawSnapRad = 0.0f;
    /** Lens of the tilted camera (`ui.cameraPerspective`, percent): 1 strong perspective, 0 none. */
    float cameraPerspective = 1.0f;
    /** Colour beyond the edge of outdoor maps in the tilted view (`ui.backdropHex`); empty for none. */
    std::string backdropHex;
    /** When true (`ui.cameraLock`), locks camera tilt and yaw to the game's defaults. */
    bool cameraLock = false;
    /** Optional 2D shadowcast line-of-sight fog of war (`exploration` in game.json). */
    bool losFogEnabled = false;
    int losVisionRadius = 8;
    bool losHideEntities = false;
    bool losShroudMemory = true;
    bool losSafeZonesFullVision = true;
    /** `ui.mapTransition`: what is shown on changing map (`none`, `fade`, `data`). */
    std::string mapTransition = "none";
    /** `ui.skin`: HUD panel/bar theme (`classic`, `terminal`, or `cozy`). */
    std::string uiSkin = "classic";
    /** The rest of `ui`: where controls work, the Menu, the command wheel, wording and the in-game desktop. */
    UiRules ui;
    /** `ui.nameRangeTiles`: names of others shown within this many tiles (fading over two more); 0 = every name. */
    int nameRangeTiles = 0;
    /** `farming.tillableMapIds` (empty: every map) and `farming.tillToolItemIds`; no `farming` section leaves hasFarming false. */
    bool hasFarming = false;
    /** Authoritative simulation tick rate (`simulation.tickRateHz`: 20, 30 or 60; default 20). */
    int tickRateHz = 20;
    /** Optional kinematic physics configuration (`physics` in `game.json`). */
    PhysicsConfig physics;
    /** Optional progressive GPU lighting and post-processing profile (`lighting` in `game.json`). */
    LightingProfile lighting;
    /** `clock`: the calendar; `present` false when the game has none. */
    GameClock clock;
    std::vector<int> tillableMapIds;
    std::vector<int> tillToolItemIds;
};

struct TileRef {
    int tilesetId = 0;
    int srcTileX = 0;
    int srcTileY = 0;
    int animationFrames = 1;
    int animationSpeedMs = 250;
    int animationFrameStep = 1;
    bool operator==(const TileRef&) const = default;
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
    /** Canonical non-"none" tile attributes on this cell (stored with "_type" as discriminator). */
    std::vector<nlohmann::json> attributes;
    bool blocked = false;
    bool isWarp = false;
    bool isZGateway = false;
    int zGatewayTarget = 0;
    std::uint8_t zBlockMask = 0;
    bool isTallGrass = false;
    std::string tallGrassColorHex = "#3E8E41";
    std::string tallGrassTipColorHex = "#74C365";
    float tallGrassSway = 1.0f;
    std::string tallGrassSoundId;
    bool isShallowWater = false;
    bool isOneWayPlatform = false;
    bool isLadder = false;
    int elevation = 0;
    std::string shallowWaterColorHex = "#3A8EC2";
    std::string shallowWaterFoamColorHex = "#BCE8FF";
    float shallowWaterRipple = 1.0f;
    std::string shallowWaterSoundId;

    bool hasZAttribute() const { return isZGateway || zBlockMask != 0; }
    bool isBlockedAtZ(int zLevel) const {
        return blocked || (zLevel >= 0 && zLevel < 8 && (zBlockMask & (1u << zLevel)) != 0);
    }
    bool operator==(const MapCell&) const = default;
};

struct MapLight {
    float tileX = 0.0f;
    float tileY = 0.0f;
    float radiusTiles = 3.5f;
    std::string colorHex = "#FFCC77";
    float intensity = 0.85f;
    bool flicker = true;
    bool operator==(const MapLight&) const = default;
};

struct MapParallaxLayer {
    std::string asset;
    float scrollX = 0.5f;
    float scrollY = 0.5f;
    float driftX = 0.0f;
    float driftY = 0.0f;
    float alpha = 1.0f;
    bool above = false;
    bool repeatX = true;
    bool repeatY = true;
    bool operator==(const MapParallaxLayer&) const = default;
};

struct MapRegion {
    std::string id;
    std::string name;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::vector<std::string> tags;
    std::string bgmTrackId;
    std::string ambientTrackId;
    std::string weather;
    bool contains(int tx, int ty) const { return tx >= x && tx < x + width && ty >= y && ty < y + height; }
    bool operator==(const MapRegion&) const = default;
};

struct MapDefinition {
    int id = 0;
    int revision = 0;
    std::string name;
    int width = 0;
    int height = 0;
    int tileSize = 32;
    std::string bgmTrackId;
    std::string ambientTrackId;
    std::vector<MapRegion> regions;
    std::vector<MapParallaxLayer> parallax;
    std::string projection = "orthogonal";
    std::string weather = "NONE";
    float weatherIntensity = 0.5f;
    std::string ambientLightHex = "#FFFFFF";
    std::string moral = "SAFE_ZONE"; // MapMoral: SAFE_ZONE, OPEN_PVP, ARENA, INSTANCED_DUNGEON, ...
    std::vector<MapLight> lights;
    std::vector<MapCell> cells;
    /** `walls.faceRows`: how many rows of a wall are its face (1 to 3), so a tilted camera can raise walls; 0 = flat. */
    int wallFaceRows = 0;
    bool indoors = false; // `isIndoors`: interiors and dungeons (no sky; the far side fades to dark)
    /** `motes`: ambient particles (`data`, `embers`, `dust`, `fireflies`); style empty for the client's default motes. */
    std::string motesStyle;
    std::string motesColorHex = "#7FD4FF";
    float motesDensity = 0.5f;
    /** `island`: drawn floating in open sky when tilted (an underside of soil over rock [islandDepthTiles] deep). */
    bool island = false;
    std::string islandSoilHex = "#6B4A2E";
    std::string islandRockHex = "#4A4458";
    int islandDepthTiles = 4;
    /** `grade`: a colour grade over the world (warm key light from one side, cool shade, vignette); off when !grade. */
    bool grade = false;
    std::string gradeKeyHex = "#FFD9A0";
    std::string gradeShadowHex = "#5A6B9A";
    float gradeStrength = 0.5f;
    std::string gradeLightFrom = "north_west";
    float gradeVignette = 0.3f;
    float gradeShadows = 0.0f;      // cast shadows of standing things, 0 none to 1 dark (tilted camera)
    float gradeShadowLength = 0.6f; // times the caster's height
    /** Preserved top-level map fields not actively edited (npcSpawns, eventIds, neighbors, zoneId, generator, etc.). */
    nlohmann::json extraFields = nlohmann::json::object();

    bool operator==(const MapDefinition&) const = default;
    const MapCell* cellAt(int x, int y) const;
    MapCell* cellAtMut(int x, int y);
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
    int levelReq = 1;
    std::vector<int> classReqIds;
    int attackDamage = 0;
    int armorDefense = 0;
    std::string equipSlot;
    std::string weaponType;
    /** Action skills usable while this item is worn (`grantedActionSkillIds`). */
    std::vector<int> grantedActionSkillIds;
    std::unordered_map<std::string, int> attributeBonuses;
    std::unordered_map<std::string, int> vitalMaxBonuses;
    /** Vitals given back when used (`restore`), by vital id. */
    std::vector<std::pair<std::string, int>> restores;
    /** A named boss unique: no sockets or gems, fixed quality. */
    bool unique = false;
    bool boundOnPickup = false;
    struct FixedAffix { std::string stat; std::string statId; int value = 0; };
    /** Affixes the item always carries (a unique's crit, dodge, life leech, magic find...). */
    std::vector<FixedAffix> fixedAffixes;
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
    std::string description;
    /** What a cast spends, by vital id. */
    std::vector<std::pair<std::string, int>> costs;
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
    std::string shortName;
    std::string description;
    int iconId = 0;
    int levelReq = 1;
    int weaponProficiencyLevelReq = 0;
    std::string ultimateStyle;
    bool groundTarget = false;
    int cancelTicks = 0;
    float radiusPixels = 96.0f;
    float maxRangePixels = 280.0f;
    /** What one use spends, by vital id (`costs` in the skill's file), e.g. {"stamina", 6}. */
    std::vector<std::pair<std::string, int>> costs;
};

struct WeaponSetEntry {
    std::string input;
    int skillId = 0;
};

struct WeaponSetSummary {
    int id = 0;
    std::string name;
    std::vector<int> classIds;
    std::vector<std::string> weaponTypes;
    std::vector<WeaponSetEntry> entries;
};

/** An NPC's `aura` (a ground light under it); style empty when it has none. */
struct NpcAuraDef {
    std::string style;
    std::string colorHex = "#7FD4FF";
    int radiusPixels = 40;
    int rings = 3;
    int glyphsPerRing = 12;
    int turnMillis = 8000;
};

struct NpcSummary {
    int id = 0;
    std::string name;
    std::string title;
    int spriteId = 1;
    std::string behavior;
    int level = 1;
    NpcAuraDef aura;
    int footprintWidth = 1;
    int footprintHeight = 1;
    /** It has a scripted `encounter`: the HUD may give it a boss bar, marked at [bossPhases] (life percents, high to low). */
    bool boss = false;
    std::vector<int> bossPhases;
};

/** Every content definition the client looks things up in, from the server's catalog or a local game folder. */
struct ContentCatalog {
    std::unordered_map<int, ItemSummary> items;
    std::unordered_map<int, ShopSummary> shops;
    std::unordered_map<int, SpellSummary> spells;
    std::unordered_map<int, QuestSummary> quests;
    std::unordered_map<int, RecipeSummary> recipes;
    std::unordered_map<int, ResourceSummary> resources;
    std::unordered_map<int, AnimationSummary> animations;
    std::unordered_map<int, ActionSkillSummary> actionSkills;
    std::unordered_map<int, WeaponSetSummary> weaponSets;
    std::unordered_map<int, NpcSummary> npcs;
    /** Class names by class id. */
    std::unordered_map<int, std::string> classNames;
    /** Raw EventDefinition JSON objects normalized to use "pkt" as command discriminator. */
    std::unordered_map<int, nlohmann::json> events;
    /** Raw CommonEventDefinition JSON objects normalized to use "pkt" as command discriminator. */
    std::unordered_map<int, nlohmann::json> commonEvents;
    /** Full raw JSON objects per canonical folder key ("items", "npcs", "classes", "tilesets", etc.). */
    std::unordered_map<std::string, std::unordered_map<int, nlohmann::json>> rawByFolder;
};

/** The maps this connection holds. The server leaves out a map it has already sent, so every one received is kept. */
class MapCache {
public:
    void put(MapDefinition map);
    const MapDefinition* find(int mapId) const;
    void applyTileChanges(int mapId, const std::vector<protocol::TileChange>& changes);
    void clear() { maps_.clear(); }
    const std::unordered_map<int, MapDefinition>& all() const { return maps_; }

private:
    std::unordered_map<int, MapDefinition> maps_;
};

/** Rewrites polymorphic command discriminator keys (e.g., "_type" <-> "pkt") recursively. */
nlohmann::json rewriteCommandDiscriminator(const nlohmann::json& j, const std::string& fromKey, const std::string& toKey);

// Parsers for what the server sends; the same shapes as the game's JSON files.
GameMetadata parseGameMetadata(const nlohmann::json& gameDefinition);
/** The game's own quality levels and whether its gear can be composed (in UiRules.cpp). */
void parseGearDisplay(const nlohmann::json& gameDefinition, GameMetadata& out);
/** What [stack] of [def] gives when worn (gems aside), as the server counts it (in UiRules.cpp). */
GearTotals gearTotals(const GameMetadata& game, const ItemSummary& def, const protocol::InventorySlot& stack);
/** An attribute or vital bonus [base] of a piece, with what its quality and `+` levels add to it. */
int gearBonus(const GameMetadata& game, int base, const protocol::InventorySlot& stack);
SpriteProfile parseSpriteProfile(const nlohmann::json& sprites);
/** Reads a map in its wire form (palette and runs) or either file form. Throws on a malformed map. */
MapDefinition parseMapDefinition(const nlohmann::json& map);
nlohmann::json serializeMapDefinition(const MapDefinition& map, const char* attrDiscriminator = "pkt");
bool setCellBlockedAttribute(MapCell& cell, bool setBlocked);
void setCellLightAttribute(MapCell& cell, float radiusPixels, const std::string& colorHex, float intensity, bool flicker);
bool removeCellLightAttribute(MapCell& cell);
void setCellTallGrassAttribute(
    MapCell& cell,
    const std::string& colorHex = "#3E8E41",
    const std::string& tipColorHex = "#74C365",
    float swayStrength = 1.0f,
    const std::string& rustleSoundId = ""
);
bool removeCellTallGrassAttribute(MapCell& cell);
void setCellShallowWaterAttribute(
    MapCell& cell,
    const std::string& colorHex = "#3A8EC2",
    const std::string& foamColorHex = "#BCE8FF",
    float rippleStrength = 1.0f,
    const std::string& splashSoundId = ""
);
bool removeCellShallowWaterAttribute(MapCell& cell);
ContentCatalog parseContentCatalog(const nlohmann::json& catalog);

// Loaders for a local game folder (offline viewing and tests).
nlohmann::json loadRawJsonFile(const std::string& jsonPath);
GameMetadata loadGameMetadata(const std::string& gameJsonPath);
MapDefinition loadMapDefinition(const std::string& mapJsonPath);
void parseParallaxLayers(const nlohmann::json& j, std::vector<MapParallaxLayer>& out);
int findFirstMapId(const std::string& gameDir);
ContentCatalog loadContentCatalog(const std::string& gameDir);
std::pair<int, std::string> resolveCurrencyItem(const std::unordered_map<int, ItemSummary>& items);
/** True when a warp cell represents an entrance/exit returning to a safe zone rather than descending deeper. */
bool isReturnExitWarp(const MapCell& cell, int currentMapId, const std::unordered_set<int>* safeMapIds = nullptr);
/**
 * The label on a small skill button: the skill's `shortName`, else its name when it has at most 8 characters, else
 * the first word of 4 to 8 letters ("Shoulder Charge" -> "Shoulder"), else the first 8 characters.
 */
std::string skillButtonLabel(const ActionSkillSummary& skill);

} // namespace morgana::world
