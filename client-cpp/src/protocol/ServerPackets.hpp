#pragma once

#include "protocol/ProtocolDtos.hpp"

namespace morgana::protocol::inline client_wire {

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
    std::string uiSkin;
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

struct CameraWaypoint {
    float tileX = 0.0f;
    float tileY = 0.0f;
    int durationTicks = 20;
    float zoom = 0.0f;
};

/** s_screen_effect: flash, fade_out, fade_in, tint, shake, letterbox, or clear. */
struct ScreenEffectPacket {
    std::string kind;
    std::string colorHex = "#ffffff";
    float alpha = 0.6f;
    int durationTicks = 20;
    float intensity = 0.5f;
    bool hold = false;
};

/** s_camera_cmd: follow, point, npc, rail, free, zoom, or reset. */
struct CameraCommandPacket {
    std::string mode;
    float tileX = 0.0f;
    float tileY = 0.0f;
    std::string targetEntityId;
    float zoom = 0.0f;
    int durationTicks = 0;
    std::vector<CameraWaypoint> rail;
};

struct TileHighlightDto {
    int x = 0;
    int y = 0;
    std::string colorHex = "#38bdf8";
    float alpha = 0.35f;
    std::string label;
};

/** s_turn_state: turn/phase state for a map. */
struct TurnStateUpdatePacket {
    int mapId = 0;
    bool active = false;
    int round = 1;
    std::string phase;
    std::string activeParticipantId;
    int ticksRemaining = 0;
};

/** s_tile_highlights: colored tactical overlay tiles for a map/group. */
struct TileHighlightsPacket {
    int mapId = 0;
    std::string group = "default";
    std::vector<TileHighlightDto> tiles;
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

struct SwarmEntityDto {
    int id = 0;
    std::string kind;
    int spriteId = 0;
    float x = 0.0f;
    float y = 0.0f;
    int hp = 1;
    int maxHp = 1;
    float radiusTiles = 0.35f;
};

struct SwarmSnapshotPacket {
    int mapId = 0;
    std::vector<SwarmEntityDto> entities;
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
    ScreenEffectPacket,
    CameraCommandPacket,
    TurnStateUpdatePacket,
    TileHighlightsPacket,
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
    SwarmSnapshotPacket,
    UnknownServerPacket
>;

} // namespace morgana::protocol::inline client_wire
