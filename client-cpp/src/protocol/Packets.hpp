#pragma once

#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <map>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace morgana::protocol {

inline constexpr int PROTOCOL_VERSION = 4;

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

struct PluginWindowRow {
    std::string label;
    std::string value;
    std::string action; // non-empty: the row can be tapped, sending a PluginAction with this as its button id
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
};

struct PluginWindowDto {
    std::string id;
    std::string title;
    std::vector<std::string> lines;
    std::vector<PluginWindowRow> rows;
    std::vector<PluginWindowButton> buttons;
    std::vector<PluginWindowInput> inputs;
};

// The server may send binary CBOR frames (the same tree as the JSON, "cbor_frames") to a client that asks for them. Asked for
// only where the platform socket delivers binary messages; the Android and Apple bridges pass text only.
inline std::vector<std::string> defaultClientCapabilities() {
    std::vector<std::string> caps = {"character_select", "map_cache", "tips", "dialogue_flow", "world_objects", "tile_edits", "plugin_ui", "art_v2", "character_art", "soft_seams"};
#if !defined(__ANDROID__) && !defined(__APPLE__)
    caps.emplace_back("cbor_frames");
#endif
    return caps;
}

// ---- Client Packets ----

struct AuthenticatePacket {
    std::string username;
    std::string password;
    bool registerIfNew = true;
    int requestedClassId = 1;
    int requestedSpriteId = 1;
    int protocolVersion = PROTOCOL_VERSION;
    std::vector<std::string> capabilities = defaultClientCapabilities();
};

struct ResumeSessionPacket {
    std::string token;
    int protocolVersion = PROTOCOL_VERSION;
    std::vector<std::string> capabilities = defaultClientCapabilities();
};

struct ChooseCharacterPacket {
    std::string characterId;
};

struct CreateCharacterPacket {
    std::string name;
    int classId = 1;
    int spriteId = 0;
    std::optional<CharacterAppearanceChoice> appearance;
};

struct DeleteCharacterPacket {
    std::string characterId;
    std::string confirmName;
};

struct UpdateAppearancePacket {
    CharacterAppearanceChoice appearance;
};

struct EquipUltimatePacket {
    int skillId = 0;
};

struct MoveInputPacket {
    Direction direction = Direction::DOWN;
    MovementMode mode = MovementMode::GRID_LOCKED;
    float deltaPixelsX = 0.0f;
    float deltaPixelsY = 0.0f;
    int seq = 0;
};

struct FaceDirectionPacket {
    Direction direction = Direction::DOWN;
};

struct AttackPacket {};
struct InteractPacket {};
struct PickupPacket {};

struct UseInventorySlotPacket {
    int slotIndex = 0;
};

struct DropInventorySlotPacket {
    int slotIndex = 0;
    int amount = 1;
};

struct SortInventoryPacket {};

struct UnequipSlotPacket {
    std::string slot;
};

struct AllocateStatPointPacket {
    std::string attributeId;
};

struct ShopBuyPacket {
    int shopId = 0;
    int entryIndex = 0;
    int quantity = 1;
};

struct ShopSellPacket {
    int shopId = 0;
    int inventorySlotIndex = -1;
    int quantity = 1;
};

struct CastSpellPacket {
    int spellId = 0;
    std::string targetEntityId;
    int targetTileX = 0;
    int targetTileY = 0;
};

struct CraftRecipePacket {
    int recipeId = 0;
};

struct BankDepositPacket {
    int inventorySlotIndex = 0;
    int amount = 1;
};

struct BankWithdrawPacket {
    int bankSlotIndex = 0;
    int amount = 1;
};

struct SetHotbarSlotPacket {
    int hotbarIndex = 0;
    std::string type = "ITEM";
    int targetId = 0;
};

struct ShopBuybackPacket {
    int shopId = 0;
    int entryIndex = 0;
};

struct SwapInventorySlotsPacket {
    int fromSlot = 0;
    int toSlot = 0;
};

struct MergeGearPacket {
    int targetSlotIndex = 0;
    int materialSlotIndex = 0;
};

struct SelectDialogueChoicePacket {
    int eventId = 0;
    int choiceIndex = -1;
};

struct SendChatPacket {
    std::string channel = "MAP";
    std::string message;
};

struct PingPacket {
    long long clientTimestampMs = 0;
};

struct RequestWorldMapPacket {};

struct CustomActionPacket {
    std::string actionId;
    std::unordered_map<std::string, std::string> params;
};

struct PartyActionPacket {
    std::string action;
    std::string targetPlayerName;
};

struct GuildActionPacket {
    std::string action;
    std::string primaryArg;
    std::string secondaryArg;
};

struct FriendActionPacket {
    std::string action;
    std::string name;
};

struct IgnoreActionPacket {
    std::string action;
    std::string name;
};

struct MailActionPacket {
    std::string action;
    std::string mailId;
};

struct SendMailPacket {
    std::string recipientName;
    std::string subject;
    std::string body;
    int inventorySlotIndex = -1;
    int amount = 1;
};

struct TradeActionPacket {
    std::string action;
    std::string targetPlayerName;
    int inventorySlotIndex = 0;
    int amount = 1;
};

struct MarketActionPacket {
    std::string action;
    std::string listingId;
    int inventorySlotIndex = -1;
    int amount = 1;
    int price = 0;
};

struct GuildBankDepositPacket {
    int inventorySlotIndex = 0;
    int amount = 1;
    int tab = -1;
};

struct GuildBankWithdrawPacket {
    int bankSlotIndex = 0;
    int amount = 1;
};

struct GuildBankUpgradePacket {};

struct GuildBankSetAccessPacket {
    std::string rank;
};

struct SubmitTextInputPacket {
    int eventId = 0;
    std::string value;
    bool cancelled = false;
};

struct PluginActionPacket {
    std::string windowId;
    std::string buttonId;
    std::unordered_map<std::string, std::string> values;
};

struct PluginWindowClosedPacket {
    std::string windowId;
};

struct SetTrainingFocusPacket {
    std::string focusKind;
    std::string focusId;
};

struct FuelOfflineTrainingPacket {
    int slotIndex = 0;
    int amount = 1;
};

struct ClearOfflineTrainingFuelPacket {};

struct ToggleAfkTrainingPacket {
    bool active = false;
};

struct LifeskillActionPacket {
    std::string action;
    std::string branchId;
};

struct RequestRealmInfoPacket {};
struct RequestMapResyncPacket {};
struct SetPkModePacket { std::string mode = "PEACE"; };
struct JumpToPacket { int targetX = 0; int targetY = 0; };
struct TipsControlPacket { std::string action = "TOGGLE"; };
struct ClientPluginMessagePacket {
    std::string channel;
    std::unordered_map<std::string, std::string> payload;
};
struct AdminSlashCommandPacket { std::string commandLine; };
struct RequestAdminCatalogPacket {};
struct AdminSaveMapPacket { nlohmann::json map = nlohmann::json::object(); };
struct AdminSaveItemPacket { nlohmann::json item = nlohmann::json::object(); };
struct AdminSaveNpcPacket { nlohmann::json npc = nlohmann::json::object(); };
struct AdminSaveSpellPacket { nlohmann::json spell = nlohmann::json::object(); };
struct AdminSaveShopPacket { nlohmann::json shop = nlohmann::json::object(); };
struct AdminSaveResourcePacket { nlohmann::json resource = nlohmann::json::object(); };
struct AdminSaveGamePacket { nlohmann::json game = nlohmann::json::object(); };
struct AdminSaveActionSkillPacket { nlohmann::json skill = nlohmann::json::object(); };
struct AdminSaveWeaponSetPacket { nlohmann::json weaponSet = nlohmann::json::object(); };
struct AdminSetModulesPacket { std::vector<std::string> disabled; };
struct AdminSaveClassPacket { nlohmann::json classDefinition = nlohmann::json::object(); };
struct AdminSaveRecipePacket { nlohmann::json recipe = nlohmann::json::object(); };
struct AdminSaveQuestPacket { nlohmann::json quest = nlohmann::json::object(); };
struct AdminSaveEventPacket { nlohmann::json event = nlohmann::json::object(); };
struct AdminTestEventPacket {
    int eventId = 0;
    nlohmann::json commands = nlohmann::json::array();
};
struct AdminSaveCommonEventPacket { nlohmann::json commonEvent = nlohmann::json::object(); };
struct AdminSaveAnimationPacket { nlohmann::json animation = nlohmann::json::object(); };
struct AdminSaveTilesetPacket { nlohmann::json tileset = nlohmann::json::object(); };
struct AdminImportArtPacket {
    std::string kind;
    std::string assetId;
    std::string pngBase64;
};

using ClientPacket = std::variant<
    AuthenticatePacket,
    ResumeSessionPacket,
    ChooseCharacterPacket,
    CreateCharacterPacket,
    DeleteCharacterPacket,
    UpdateAppearancePacket,
    EquipUltimatePacket,
    MoveInputPacket,
    FaceDirectionPacket,
    AttackPacket,
    InteractPacket,
    PickupPacket,
    UseInventorySlotPacket,
    DropInventorySlotPacket,
    SortInventoryPacket,
    UnequipSlotPacket,
    AllocateStatPointPacket,
    ShopBuyPacket,
    ShopSellPacket,
    CastSpellPacket,
    CraftRecipePacket,
    BankDepositPacket,
    BankWithdrawPacket,
    SetHotbarSlotPacket,
    ShopBuybackPacket,
    SwapInventorySlotsPacket,
    MergeGearPacket,
    SelectDialogueChoicePacket,
    SendChatPacket,
    PingPacket,
    RequestWorldMapPacket,
    CustomActionPacket,
    PartyActionPacket,
    GuildActionPacket,
    FriendActionPacket,
    IgnoreActionPacket,
    MailActionPacket,
    SendMailPacket,
    TradeActionPacket,
    MarketActionPacket,
    GuildBankDepositPacket,
    GuildBankWithdrawPacket,
    GuildBankUpgradePacket,
    GuildBankSetAccessPacket,
    SubmitTextInputPacket,
    PluginActionPacket,
    PluginWindowClosedPacket,
    SetTrainingFocusPacket,
    FuelOfflineTrainingPacket,
    ClearOfflineTrainingFuelPacket,
    ToggleAfkTrainingPacket,
    LifeskillActionPacket,
    RequestRealmInfoPacket,
    RequestMapResyncPacket,
    SetPkModePacket,
    JumpToPacket,
    TipsControlPacket,
    ClientPluginMessagePacket,
    AdminSlashCommandPacket,
    RequestAdminCatalogPacket,
    AdminSaveMapPacket,
    AdminSaveItemPacket,
    AdminSaveNpcPacket,
    AdminSaveSpellPacket,
    AdminSaveShopPacket,
    AdminSaveResourcePacket,
    AdminSaveGamePacket,
    AdminSaveActionSkillPacket,
    AdminSaveWeaponSetPacket,
    AdminSetModulesPacket,
    AdminSaveClassPacket,
    AdminSaveRecipePacket,
    AdminSaveQuestPacket,
    AdminSaveEventPacket,
    AdminTestEventPacket,
    AdminSaveCommonEventPacket,
    AdminSaveAnimationPacket,
    AdminSaveTilesetPacket,
    AdminImportArtPacket
>;

// ---- Server Packets ----

struct AuthResultPacket {
    bool success = false;
    std::string message;
    std::string characterId;
    int serverProtocolVersion = 0;
    std::string resumeToken;
    /** The game's rules and content definitions, as sent; read with world::parseGameMetadata and parseContentCatalog. */
    nlohmann::json gameDefinition;
    nlohmann::json catalog;
    /** The game's art and audio, when it ships any: see assets::parseManifest. */
    nlohmann::json assetManifest;
    std::string assetBaseUrl;
    bool assetBatch = false;
};

struct SessionEndedPacket {
    std::string reason;
    bool resumable = false;
};

struct CharacterListPacket {
    std::vector<CharacterSlot> characters;
    int maxCharacters = 3;
    std::vector<RealmClassSummary> classes;
    std::string message;
    std::optional<CharacterAppearanceCatalog> appearance;
    std::string gameName;
    nlohmann::json sprites;
    nlohmann::json assetManifest;
    std::string assetBaseUrl;
    bool assetBatch = false;
};

struct ChatBroadcastPacket {
    std::string channel = "MAP";
    std::string senderEntityId;
    std::string senderName;
    std::string message;
    bool showOverheadBubble = true;
    std::string colorHex = "#e8eefc";
    std::string notice;
};

struct PongPacket {
    long long clientTimestampMs = 0;
    long long serverTick = 0;
    bool healthy = true;
    std::vector<std::string> degradedSystems;
};

struct MapStateSnapshotPacket {
    int activeMapId = 0;
    /** The maps this packet carries (the active one and neighbours not sent before); read with world::parseMapDefinition. */
    std::vector<nlohmann::json> maps;
    std::unordered_map<int, TileOffset> neighborOffsets;
    std::vector<PublicPlayerSnapshot> players;
    std::vector<MapNpcInstance> npcs;
    std::vector<GroundItem> groundItems;
    std::vector<MapProjectile> projectiles;
    std::vector<MapResourceState> resources;
    std::vector<WorldObject> worldObjects;
    long long serverTick = 0;
};

struct CharacterSyncPacket {
    std::string characterId;
    std::string name;
    int classId = 1;
    int level = 1;
    long long xp = 0;
    /** Experience the current bar holds when full (0 when the server does not say, or at the end of the track). */
    long long xpToNext = 0;
    int spriteId = 1;
    WorldPosition position;
    int hp = 100;
    int maxHp = 100;
    int mp = 20;
    int maxMp = 20;
    int stamina = 100;
    int maxStamina = 100;
    int unspentStatPoints = 0;
    std::unordered_map<std::string, int> attributes;
    std::unordered_map<std::string, VitalValue> vitals;
    std::unordered_map<std::string, InventorySlot> equipped;
    std::vector<HotbarSlot> hotbar;
    std::vector<int> knownSpellIds;
    std::unordered_map<std::string, int> weaponProficiencyLevels;
    std::unordered_map<std::string, int> equipmentProficiencyLevels;
    std::vector<int> learnedUltimateSkillIds;
    std::vector<int> learnedItemSkillIds;
    int equippedUltimateSkillId = 0;
    std::unordered_map<int, PlayerQuestState> quests;
    std::vector<PaperdollLayer> paperdollBaseLayers;
    std::vector<std::optional<InventorySlot>> inventorySlots;
    std::vector<std::optional<InventorySlot>> bankSlots;
    bool isGhost = false;
    int castingSpellId = 0;
    int castTotalTicks = 0;
    long long castFinishTick = 0;
    int ackMoveSeq = 0;
    /** The character's script state (`world.set_variable` and event switches), read by the game's own HUD. */
    std::unordered_map<std::string, int> variables;
    std::unordered_map<std::string, bool> switches;
    std::unordered_map<std::string, std::string> stringVariables;
};

struct PlayerUpdatedPacket {
    PublicPlayerSnapshot player;
};

struct PlayerLeftMapPacket {
    std::string characterId;
    int mapId = 0;
};

/** s_spectate: watch this player while fallen (empty: back to your own character). */
struct SpectateTargetPacket {
    std::string characterId;
};

struct NpcUpdatedPacket {
    MapNpcInstance npc;
};

struct NpcMovedPacket {
    NpcMoved move;
};

struct PlayerMovedPacket {
    PlayerMoved move;
};

struct EntityMovesPacket {
    std::vector<NpcMoved> npcs;
    std::vector<PlayerMoved> players;
};

struct FloatingTextPacket {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string text;
    std::string colorHex = "#ff5555";
};

struct GroundItemsUpdatedPacket {
    int mapId = 0;
    std::vector<GroundItem> items;
};

struct ProjectilesUpdatedPacket {
    int mapId = 0;
    std::vector<MapProjectile> projectiles;
};

struct ProjectilesDeltaPacket {
    int mapId = 0;
    std::vector<MapProjectile> upserted;
    std::vector<std::string> removedIds;
};

struct OpenUiWindowPacket {
    std::string windowType;
    int shopId = 0;
    std::string stationType = "ANYWHERE";
    int eventId = 0;
    std::string speakerName;
    std::string dialogueText;
    std::vector<std::string> choiceLabels;
};

struct SpellCooldownPacket {
    int spellId = 0;
    int durationTicks = 0;
};

struct PlaySoundPacket {
    std::string soundId;
};

struct PlayMusicPacket {
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
};

struct PlayAmbientPacket {
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
};

struct TriggerAnimationPacket {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int animationId = 0;
    std::string soundId;
    std::string casterEntityId;
};

struct BossTelegraphPacket {
    int mapId = 0;
    int centerX = 0;
    int centerY = 0;
    int radius = 0;
    int windUpTicks = 0;
    std::string label;
};

struct SkillEffectPacket {
    int mapId = 0;
    std::string effect;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float toX = 0.0f;
    float toY = 0.0f;
    float radius = 0.0f;
    int spanTicks = 10;
};

struct MomentumPacket {
    int momentum = 0;
    int empoweredTicks = 0;
};

struct HealthOrbsUpdatedPacket {
    int mapId = 0;
    std::vector<HealthOrb> orbs;
};

struct ResourceNodeUpdatedPacket {
    MapResourceState resource;
};

struct TipPacket {
    std::string id;
    std::string title;
    std::string text;
};

struct WorldObjectsUpdatedPacket {
    int mapId = 0;
    std::vector<WorldObject> upserted;
    std::vector<std::string> removedIds;
};

struct ShopBuybackUpdatedPacket {
    int shopId = 0;
    std::vector<ShopBuybackEntry> entries;
};

struct MapDefinitionUpdatedPacket {
    nlohmann::json map;
};

struct ContentCatalogUpdatedPacket {
    nlohmann::json catalog;
};

struct GameArtUpdatedPacket {
    nlohmann::json manifest;
    std::string path;
    std::string dataBase64;
};

struct MapTilesChangedPacket {
    int mapId = 0;
    std::vector<TileChange> changes;
};

struct QuestGuidesPacket {
    std::vector<QuestGuide> guides;
    std::unordered_map<int, std::string> npcMarkers;
};

struct WorldMapDetailPacket {
    std::vector<WorldMapOverviewEntry> overview;
    std::vector<int> exploredMapIds;
};

struct ExplorationPacket {
    std::vector<int> exploredMapIds;
};

struct ExplorationUpdatePacket {
    int mapId = 0;
};

struct ActionSkillCooldownPacket {
    int skillId = 0;
    int durationTicks = 0;
};

struct SeamViewPacket {
    std::vector<NeighborMapEntities> maps;
};

struct PartyUpdatedPacket {
    std::optional<PartyState> party;
};

struct GuildUpdatedPacket {
    std::optional<GuildSummary> guild;
};

struct GuildRosterPacket {
    std::vector<GuildMemberEntry> members;
};

struct FriendListPacket {
    std::vector<FriendEntry> friends;
};

struct IgnoreListPacket {
    std::vector<std::string> names;
};

struct MailInboxPacket {
    std::vector<MailMessage> messages;
};

struct TradeUpdatedPacket {
    std::optional<TradeSessionState> session;
};

struct MarketListingsPacket {
    std::vector<MarketListing> listings;
};

struct StallViewedPacket {
    StallView view;
};

struct TextInputPromptPacket {
    int eventId = 0;
    std::string prompt;
    bool isNumeric = false;
    std::string defaultValue;
    int maxLength = 64;
};

struct PluginWindowPacket {
    PluginWindowDto window;
};

struct PluginWindowClosePacket {
    std::string windowId;
};

struct ShowPicturePacket {
    std::string pictureId;
    std::string title;
    int durationTicks = 0;
};

struct OfflineTrainingReportPacket {
    int minutesTrained = 0;
    std::string focusKind;
    std::string focusId;
    std::string focusName;
    int hitsAwarded = 0;
    int startLevel = 0;
    int endLevel = 0;
    int remainingFuelSeconds = 0;
};

struct RealmInfoPacket {
    std::string gameId;
    std::string gameName;
    std::vector<RealmClassSummary> classes;
};

struct ServerPluginMessagePacket {
    std::string channel;
    std::unordered_map<std::string, std::string> payload;
};

struct UnknownServerPacket {
    std::string rawType;
    std::string rawPayload;
};

using ServerPacket = std::variant<
    AuthResultPacket,
    MapDefinitionUpdatedPacket,
    ContentCatalogUpdatedPacket,
    GameArtUpdatedPacket,
    SessionEndedPacket,
    CharacterListPacket,
    ChatBroadcastPacket,
    PongPacket,
    MapStateSnapshotPacket,
    CharacterSyncPacket,
    PlayerUpdatedPacket,
    PlayerLeftMapPacket,
    SpectateTargetPacket,
    NpcUpdatedPacket,
    NpcMovedPacket,
    PlayerMovedPacket,
    EntityMovesPacket,
    FloatingTextPacket,
    GroundItemsUpdatedPacket,
    ProjectilesUpdatedPacket,
    ProjectilesDeltaPacket,
    OpenUiWindowPacket,
    SpellCooldownPacket,
    PlaySoundPacket,
    PlayMusicPacket,
    PlayAmbientPacket,
    TriggerAnimationPacket,
    BossTelegraphPacket,
    SkillEffectPacket,
    MomentumPacket,
    HealthOrbsUpdatedPacket,
    ResourceNodeUpdatedPacket,
    TipPacket,
    WorldObjectsUpdatedPacket,
    ShopBuybackUpdatedPacket,
    MapTilesChangedPacket,
    QuestGuidesPacket,
    WorldMapDetailPacket,
    ExplorationPacket,
    ExplorationUpdatePacket,
    ActionSkillCooldownPacket,
    SeamViewPacket,
    PartyUpdatedPacket,
    GuildUpdatedPacket,
    GuildRosterPacket,
    FriendListPacket,
    IgnoreListPacket,
    MailInboxPacket,
    TradeUpdatedPacket,
    MarketListingsPacket,
    StallViewedPacket,
    TextInputPromptPacket,
    PluginWindowPacket,
    PluginWindowClosePacket,
    ShowPicturePacket,
    OfflineTrainingReportPacket,
    RealmInfoPacket,
    ServerPluginMessagePacket,
    UnknownServerPacket
>;

std::string toString(Direction d);
Direction directionFromString(const std::string& s);
Direction primaryCardinal(Direction d);
std::string toString(PaperdollSlot s);
PaperdollSlot paperdollSlotFromString(const std::string& s);

std::string encodeClientJson(const ClientPacket& packet);
ServerPacket decodeServerJson(const std::string& payload);

/** True when [payload] is a binary CBOR frame rather than JSON text (a CBOR map starts with a byte from 0xA0 to 0xBF; JSON with '{'). */
bool isCborPayload(const std::string& payload);

/** Parses a server frame, JSON text or CBOR, into the same JSON tree. Throws on a malformed frame. */
nlohmann::json parseServerPayload(const std::string& payload);

void from_json(const nlohmann::json& j, CharacterAppearanceCatalog& out);
void from_json(const nlohmann::json& j, CharacterAppearanceChoice& out);
void to_json(nlohmann::json& j, const CharacterAppearanceChoice& in);

} // namespace morgana::protocol
