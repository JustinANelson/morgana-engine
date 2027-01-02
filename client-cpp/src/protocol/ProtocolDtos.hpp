#pragma once

#include "morgana/protocol/ProtocolCapabilities.hpp"

#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <map>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace morgana::protocol::inline client_wire {

inline constexpr int PROTOCOL_VERSION = kProtocolVersion;

enum class Direction { DOWN, LEFT, RIGHT, UP, UP_LEFT, UP_RIGHT, DOWN_LEFT, DOWN_RIGHT };
enum class MovementMode { GRID_LOCKED, SUB_TILE };

enum class PaperdollSlot {
    MOUNT,
    BACK,
    BODY,
    EYES,
    FEET,
    LEGS,
    TORSO,
    HANDS,
    HAIR,
    ACCESSORY,
    HEAD,
    OFF_HAND,
    MAIN_HAND,
    TOOL
};

struct PaperdollLayer {
    PaperdollSlot slot = PaperdollSlot::BODY;
    int spriteId = 0;
    std::optional<std::string> tintHex;
    std::vector<PaperdollSlot> hidesSlots;
    bool glow = false;
};

struct AppearanceColorOption {
    std::string id;
    std::string name;
    std::string hex;
};

struct AppearanceLayerOption {
    std::string id;
    std::string name;
    int spriteId = 0;
};

struct CharacterAppearanceChoice {
    std::string skinColorId;
    std::string hairStyleId;
    std::string hairColorId;
    std::string shirtStyleId;
    std::string shirtColorId;
    std::string pantsStyleId;
    std::string pantsColorId;
    std::string eyeColorId;
};

struct CharacterAppearanceCatalog {
    int bodySpriteId = 0;
    std::vector<AppearanceColorOption> skinTones;
    int eyeSpriteId = 0;
    std::vector<AppearanceColorOption> eyeColors;
    std::vector<AppearanceLayerOption> hairStyles;
    std::vector<AppearanceColorOption> hairColors;
    std::vector<AppearanceLayerOption> shirtStyles;
    std::vector<AppearanceColorOption> shirtColors;
    std::vector<AppearanceLayerOption> pantsStyles;
    std::vector<AppearanceColorOption> pantsColors;

    CharacterAppearanceChoice defaultChoice() const;
    CharacterAppearanceChoice normalize(const CharacterAppearanceChoice& choice) const;
    std::vector<PaperdollLayer> resolveBaseLayers(const std::optional<CharacterAppearanceChoice>& choice) const;
};

struct RealmClassSummary {
    int id = 1;
    std::string name;
    std::string description;
    int spriteId = 1;
};

struct CharacterSlot {
    std::string id;
    std::string name;
    int classId = 1;
    std::string className;
    int level = 1;
    int spriteId = 1;
};

struct WorldPosition {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    Direction direction = Direction::DOWN;
    bool subPixel = false;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    int zLevel = 0;
    float altitudePx = 0.0f;
};

struct PublicPlayerSnapshot {
    std::string characterId;
    std::string name;
    int level = 1;
    int spriteId = 1;
    WorldPosition position;
    int hp = 100;
    int maxHp = 100;
    bool isGhost = false;
    int castingSpellId = 0;
    int castTotalTicks = 0;
    int castRemainingTicks = 0;
    std::vector<PaperdollLayer> paperdollLayers;
};

struct MapNpcInstance {
    std::string instanceId;
    int npcId = 0;
    std::string name;
    int spriteId = 1;
    int tileX = 0;
    int tileY = 0;
    Direction direction = Direction::DOWN;
    int hp = 100;
    int maxHp = 100;
    bool alive = true;
    bool subPixel = false;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    float altitudePx = 0.0f;
    int levelBonus = 0;    // how many levels an instanced map's scaling added (`scale.levelBonus`)
    std::string ownerId;   // the character a pet or companion belongs to; empty for everyone else
};

struct NpcMoved {
    std::string instanceId;
    int tileX = 0;
    int tileY = 0;
    Direction direction = Direction::DOWN;
    bool subPixel = false;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    float altitudePx = 0.0f;
    int mapId = 0;
};

struct PlayerMoved {
    std::string characterId;
    WorldPosition position;
    int mapId = 0;
};

struct GroundItem {
    std::string instanceId;
    int tileX = 0;
    int tileY = 0;
    int itemId = 0;
    int quantity = 1;
};

struct MapProjectile {
    std::string projectileId;
    int tileX = 0;
    int tileY = 0;
    int spriteId = 0;
    Direction direction = Direction::DOWN;
    bool free = false;
    float px = 0.0f;
    float py = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float remainingPixels = 0.0f;
    bool isFromPlayer = true;
    float accel = 0.0f;
    float turnRateRad = 0.0f;
    float waveAmp = 0.0f;
    float waveFreq = 0.0f;
    float ageTicks = 0.0f;
    float hitRadiusPx = 0.0f;
};

struct RolledAffix {
    std::string id;
    std::string stat;
    std::string statId;
    int value = 0;
};

struct InventorySlot {
    int itemId = 0;
    int amount = 1;
    int plus = 0;
    std::string rarity;
    int compositionPoints = 0;
    std::vector<int> sockets;
    std::vector<RolledAffix> affixes;
};

struct HotbarSlot {
    int index = 0;
    std::string type = "NONE";
    int targetId = 0;
};

struct PlayerQuestState {
    int questId = 0;
    std::string status = "IN_PROGRESS";
    std::vector<int> objectiveCounts;
};

struct HealthOrb {
    std::string id;
    float x = 0.0f;
    float y = 0.0f;
    int healPercent = 0;
};

struct MapResourceState {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int resourceId = 0;
    int currentHealth = 0;
    bool depleted = false;
};

struct VitalValue {
    int cur = 0;
    int max = 0;
};

struct WorldObject {
    std::string id;
    std::string kind;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int hp = 0;
    /** The world tick it was placed on. */
    long long createdAtTick = 0;
    /** What a system keeps on it (a crop and its stage ticks on farm soil). */
    std::map<std::string, std::string> data;
};

struct ShopBuybackEntry {
    InventorySlot stack;
    int price = 0;
};

struct TileLayerRef {
    int tilesetId = 0;
    int srcTileX = 0;
    int srcTileY = 0;
};

struct TileChange {
    int x = 0;
    int y = 0;
    bool blocked = false;
    std::array<std::optional<TileLayerRef>, 5> layers;
};

struct QuestGuide {
    int questId = 0;
    int objectiveIndex = 0;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string targetMapName;
    std::string viaMapName;
    std::string kind = "OBJECTIVE";
    std::string label;
};

struct WorldMapOverviewEntry {
    int mapId = 0;
    std::string name;
    int gridX = 0;
    int gridY = 0;
    int minLevel = 0;
    int maxLevel = 0;
    std::string hubName;
};

struct TileOffset {
    int dx = 0;
    int dy = 0;
};

struct NeighborMapEntities {
    int mapId = 0;
    std::vector<MapNpcInstance> npcs;
    std::vector<PublicPlayerSnapshot> players;
    std::vector<GroundItem> groundItems;
    std::vector<MapResourceState> resources;
};

struct PartyState {
    std::string partyId;
    std::string leaderCharacterId;
    std::vector<std::string> memberCharacterIds;
    bool shareXp = true;
};

struct GuildSummary {
    std::string id;
    std::string name;
    std::string tag;
    std::string founderCharacterId;
    std::unordered_map<std::string, std::string> memberRanks;
    std::string motd;
    bool holdsGuildArea = false;
    std::vector<std::optional<InventorySlot>> bankSlots;
    std::string bankWithdrawRank;
    std::vector<std::string> bankLog;
};

struct TradeSessionState {
    std::string sessionId;
    std::string initiatorId;
    std::string partnerId;
    std::vector<InventorySlot> initiatorOffer;
    std::vector<InventorySlot> partnerOffer;
    bool initiatorLocked = false;
    bool partnerLocked = false;
    bool initiatorConfirmed = false;
    bool partnerConfirmed = false;
};

struct MarketListing {
    std::string id;
    std::string sellerCharacterId;
    std::string sellerName;
    InventorySlot item;
    int priceCurrencyAmount = 0;
    long long createdAtTick = 0;
};

struct StallGood {
    int number = 0;
    int itemId = 0;
    int plus = 0;
    int amount = 1;
    int unitPrice = 0;
};

struct StallView {
    std::string ownerName;
    std::string title;
    bool own = false;
    bool open = false;
    std::vector<StallGood> goods;
};

struct GuildMemberEntry {
    std::string name;
    std::string rank;
    bool online = false;
    int level = 1;
};

struct FriendEntry {
    std::string name;
    bool online = false;
    int level = 1;
    int mapId = 0;
};

struct MailMessage {
    std::string id;
    std::string senderName;
    std::string recipientCharacterId;
    std::string subject;
    std::string body;
    std::optional<InventorySlot> attachedItem;
    bool read = false;
    bool claimed = false;
    long long sentAtTick = 0;
};

struct PluginWindowTab {
    std::string id;
    std::string label;
    bool active = false;
};

struct PluginWindowBar {
    std::string label;
    int value = 0;
    int max = 100;
    std::string color;
    std::string text;
};

struct PluginWindowCard {
    std::string id;
    std::string title;
    std::string subtitle;
    std::string badge;
    std::string badgeColor;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string barColor;
    std::string color;
    std::string action;
    bool selected = false;
    bool enabled = true;
};

struct PluginWindowRow {
    std::string label;
    std::string value;
    std::string action; // non-empty: the row can be tapped, sending a PluginAction with this as its button id
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string barColor;
    std::string badge;
    std::string badgeColor;
    std::string color;
};

struct PluginWindowInput {
    std::string id;
    std::string label;
    std::string hint;
    std::string initial;
    int maxLength = 100;
};

struct PluginWindowButton {
    std::string id;
    std::string label;
    bool enabled = true;
    std::string color;
    int iconId = 0;
};

struct PluginWindowCanvasNode {
    std::string id;
    std::string kind = "panel";
    float x = 0.0f;
    float y = 0.0f;
    float w = 120.0f;
    float h = 80.0f;
    int zIndex = 0;
    float alpha = 1.0f;
    float rotationDeg = 0.0f;
    std::string text;
    std::string subtitle;
    std::string color;
    std::string bgColor;
    std::string picture;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string badge;
    std::string badgeColor;
    std::string action;
    bool draggable = false;
    std::string dragGroup;
    bool dropTarget = false;
    std::string acceptGroup;
    std::string dropAction;
    int tweenMs = 0;
    std::string easing = "ease_out";
    float hoverScale = 1.0f;
    bool enabled = true;
    bool selected = false;
};

struct PluginWindowDto {
    std::string id;
    std::string title;
    std::vector<std::string> lines;
    std::vector<PluginWindowRow> rows;
    std::vector<PluginWindowButton> buttons;
    std::vector<PluginWindowInput> inputs;
    std::string layout = "modal";
    bool closable = true;
    std::vector<PluginWindowTab> tabs;
    std::vector<PluginWindowBar> bars;
    std::vector<PluginWindowCard> cards;
    int cardColumns = 0;
    std::vector<PluginWindowCanvasNode> canvasNodes;
    int canvasWidth = 1000;
    int canvasHeight = 600;
    std::string backdrop = "window";
};

// The server may send binary CBOR frames (the same tree as the JSON, "cbor_frames") to a client that asks for them. Asked for
// only where the platform socket delivers binary messages; the Android and Apple bridges pass text only.
inline std::vector<std::string> defaultClientCapabilities() {
    std::vector<std::string> caps = {
        std::string(ProtocolCapabilities::kCharacterSelect),
        std::string(ProtocolCapabilities::kMapCache),
        std::string(ProtocolCapabilities::kTips),
        std::string(ProtocolCapabilities::kDialogueFlow),
        std::string(ProtocolCapabilities::kWorldObjects),
        std::string(ProtocolCapabilities::kTileEdits),
        std::string(ProtocolCapabilities::kPluginUi),
        std::string(ProtocolCapabilities::kArtV2),
        std::string(ProtocolCapabilities::kCharacterArt),
        std::string(ProtocolCapabilities::kSoftSeams),
    };
#if !defined(__ANDROID__) && !defined(__APPLE__)
    caps.emplace_back(ProtocolCapabilities::kCborFrames);
#endif
    return caps;
}

} // namespace morgana::protocol::inline client_wire
