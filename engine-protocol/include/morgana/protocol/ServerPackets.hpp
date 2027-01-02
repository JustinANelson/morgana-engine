#pragma once

#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/event/QuestModels.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GamePresentation.hpp"
#include "morgana/domain/game/GameWorldSystems.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"
#include "morgana/domain/sim/SimAuxModels.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"
#include "morgana/protocol/PluginWindowDto.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/RealmsModels.hpp"

#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace morgana::protocol {

// Exact port of shared-protocol/.../ServerPackets.kt (ServerPacket sealed interface).
namespace server_pkt {

struct Unknown {
    static constexpr const char* kWireType = "s_unknown";
    std::string rawType;
    std::string rawPayload;
    bool operator==(const Unknown&) const = default;
};

struct AuthResult {
    static constexpr const char* kWireType = "s_auth_res";
    bool success = false;
    std::string message;
    std::optional<domain::entity::CharacterState> character = std::nullopt;
    std::optional<WorldContentCatalogDto> catalog = std::nullopt;
    std::optional<domain::game::GameDefinition> gameDefinition = std::nullopt;
    int serverProtocolVersion = kProtocolVersion;
    std::vector<std::string> disabledModules;
    std::optional<realms::AssetManifest> assetManifest = std::nullopt;
    std::optional<std::string> assetBaseUrl = std::nullopt;
    std::optional<std::string> resumeToken = std::nullopt;
    int64_t serverTick = 0;
    std::vector<std::string> capabilities;
    bool operator==(const AuthResult&) const = default;
};

struct SessionEnded {
    static constexpr const char* kWireType = "s_session_end";
    std::string reason;
    bool resumable = false;
    bool operator==(const SessionEnded&) const = default;
};

struct Pong {
    static constexpr const char* kWireType = "s_pong";
    int64_t clientTimestampMs = 0;
    int64_t serverTick = 0;
    bool healthy = true;
    std::vector<std::string> degradedSystems;
    bool operator==(const Pong&) const = default;
};

struct RealmInfo {
    static constexpr const char* kWireType = "s_realm_info";
    std::string gameId;
    std::string gameName;
    std::vector<realms::RealmClassSummary> classes;
    bool operator==(const RealmInfo&) const = default;
};

struct MapStateSnapshot {
    static constexpr const char* kWireType = "s_map_snapshot";
    std::optional<domain::map::MapDefinition> activeMap = std::nullopt;
    std::map<int, domain::map::MapDefinition> neighborMaps;
    std::vector<MapRef> mapRefs;
    std::map<int, domain::map::TileOffset> neighborOffsets;
    std::vector<PublicPlayerSnapshot> players;
    std::vector<domain::entity::MapNpcInstance> npcs;
    std::vector<domain::entity::MapGroundItem> groundItems;
    std::vector<domain::entity::MapProjectile> projectiles;
    std::vector<domain::entity::MapResourceState> resources;
    std::vector<domain::entity::WorldObject> worldObjects;
    int64_t serverTick = 0;
    bool operator==(const MapStateSnapshot&) const = default;
};

struct SeamView {
    static constexpr const char* kWireType = "s_seam_view";
    std::vector<NeighborMapEntities> maps;
    bool operator==(const SeamView&) const = default;
};

struct CharacterSync {
    static constexpr const char* kWireType = "s_char_sync";
    domain::entity::CharacterState character;
    int ackMoveSeq = 0;
    std::optional<int64_t> xpToNext = std::nullopt;
    bool operator==(const CharacterSync&) const = default;
};

struct PlayerUpdated {
    static constexpr const char* kWireType = "s_player_moved";
    PublicPlayerSnapshot player;
    bool operator==(const PlayerUpdated&) const = default;
};

struct PlayerLeftMap {
    static constexpr const char* kWireType = "s_player_left";
    std::string characterId;
    int mapId = 0;
    bool operator==(const PlayerLeftMap&) const = default;
};

struct SpectateTarget {
    static constexpr const char* kWireType = "s_spectate";
    std::optional<std::string> characterId = std::nullopt;
    bool operator==(const SpectateTarget&) const = default;
};

struct ScreenEffect {
    static constexpr const char* kWireType = "s_screen_effect";
    std::string kind;
    std::string colorHex = "#ffffff";
    float alpha = 0.6f;
    int durationTicks = 20;
    float intensity = 0.5f;
    bool hold = false;
    bool operator==(const ScreenEffect&) const = default;
};

struct CameraCommand {
    static constexpr const char* kWireType = "s_camera_cmd";
    std::string mode;
    float tileX = 0.0f;
    float tileY = 0.0f;
    std::string targetEntityId;
    float zoom = 0.0f;
    int durationTicks = 0;
    std::vector<domain::event::CameraWaypoint> rail;
    bool operator==(const CameraCommand&) const = default;
};

struct TurnStateUpdate {
    static constexpr const char* kWireType = "s_turn_state";
    int mapId = 0;
    bool active = false;
    int round = 1;
    std::string phase;
    std::string activeParticipantId;
    int ticksRemaining = 0;
    bool operator==(const TurnStateUpdate&) const = default;
};

struct TileHighlights {
    static constexpr const char* kWireType = "s_tile_highlights";
    int mapId = 0;
    std::string group = "default";
    std::vector<domain::game::TileHighlight> tiles;
    bool operator==(const TileHighlights&) const = default;
};

struct NpcUpdated {
    static constexpr const char* kWireType = "s_npc_sync";
    domain::entity::MapNpcInstance npc;
    bool operator==(const NpcUpdated&) const = default;
};

struct NpcMoved {
    static constexpr const char* kWireType = "s_npc_pos";
    std::string instanceId;
    int tileX = 0;
    int tileY = 0;
    domain::spatial::Direction direction = domain::spatial::Direction::DOWN;
    int64_t lastMoveTick = 0;
    bool subPixel = false;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    int wanderX = -1;
    int wanderY = -1;
    int mapId = 0;
    float altitudePx = 0.0f;
    bool operator==(const NpcMoved&) const = default;
};

struct PlayerMoved {
    static constexpr const char* kWireType = "s_player_pos";
    std::string characterId;
    domain::spatial::WorldPosition position;
    int mapId = 0;
    bool operator==(const PlayerMoved&) const = default;
};

struct EntityMoves {
    static constexpr const char* kWireType = "s_moves";
    std::vector<NpcMoved> npcs;
    std::vector<PlayerMoved> players;
    bool operator==(const EntityMoves&) const = default;
};

struct GroundItemsUpdated {
    static constexpr const char* kWireType = "s_ground_items";
    int mapId = 0;
    std::vector<domain::entity::MapGroundItem> items;
    bool operator==(const GroundItemsUpdated&) const = default;
};

struct HealthOrbsUpdated {
    static constexpr const char* kWireType = "s_orbs";
    int mapId = 0;
    std::vector<domain::entity::HealthOrb> orbs;
    bool operator==(const HealthOrbsUpdated&) const = default;
};

struct ProjectilesDelta {
    static constexpr const char* kWireType = "s_proj_delta";
    int mapId = 0;
    std::vector<domain::entity::MapProjectile> upserted;
    std::vector<std::string> removedIds;
    bool operator==(const ProjectilesDelta&) const = default;
};

struct ProjectilesUpdated {
    static constexpr const char* kWireType = "s_projectiles";
    int mapId = 0;
    std::vector<domain::entity::MapProjectile> projectiles;
    bool operator==(const ProjectilesUpdated&) const = default;
};

struct WorldObjectsUpdated {
    static constexpr const char* kWireType = "s_world_objects";
    int mapId = 0;
    std::vector<domain::entity::WorldObject> upserted;
    std::vector<std::string> removedIds;
    bool operator==(const WorldObjectsUpdated&) const = default;
};

struct MapTilesChanged {
    static constexpr const char* kWireType = "s_map_tiles";
    int mapId = 0;
    std::vector<domain::map::TileChange> changes;
    bool operator==(const MapTilesChanged&) const = default;
};

struct ResourceNodeUpdated {
    static constexpr const char* kWireType = "s_resource_sync";
    domain::entity::MapResourceState resource;
    bool operator==(const ResourceNodeUpdated&) const = default;
};

struct ChatBroadcast {
    static constexpr const char* kWireType = "s_chat";
    ChatChannel channel = ChatChannel::MAP;
    std::string senderEntityId;
    std::string senderName;
    std::string message;
    bool showOverheadBubble = true;
    std::string colorHex = std::string(chatChannelColorHex(ChatChannel::MAP));
    domain::chat::ChatStyle style = domain::chat::ChatStyle::NORMAL;
    std::optional<NoticeKind> notice = std::nullopt;
    bool operator==(const ChatBroadcast&) const = default;
};

struct FloatingText {
    static constexpr const char* kWireType = "s_float_text";
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string text;
    FloatingTextCategory category = FloatingTextCategory::DAMAGE;
    std::string colorHex = std::string(floatingTextColorHex(FloatingTextCategory::DAMAGE));
    bool operator==(const FloatingText&) const = default;
};

struct Momentum {
    static constexpr const char* kWireType = "s_momentum";
    int momentum = 0;
    int empoweredTicks = 0;
    bool operator==(const Momentum&) const = default;
};

struct SkillEffect {
    static constexpr const char* kWireType = "s_skill_fx";
    int mapId = 0;
    std::string effect;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float toX = 0.0f;
    float toY = 0.0f;
    float radius = 0.0f;
    int delayTicks = 0;
    int spanTicks = 1;
    std::string sourceId;
    bool operator==(const SkillEffect&) const = default;
};

struct TriggerAnimation {
    static constexpr const char* kWireType = "s_play_anim";
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int animationId = 0;
    std::string soundId;
    std::string casterEntityId;
    int spellId = 0;
    bool operator==(const TriggerAnimation&) const = default;
};

struct OpenUiWindow {
    static constexpr const char* kWireType = "s_open_ui";
    ServerUiWindowType windowType = ServerUiWindowType::SHOP;
    int shopId = 0;
    domain::content::CraftingStationType stationType = domain::content::CraftingStationType::ANYWHERE;
    int eventId = 0;
    std::string speakerName;
    std::string dialogueText;
    std::vector<std::string> choiceLabels;
    bool operator==(const OpenUiWindow&) const = default;
};

struct CharacterList {
    static constexpr const char* kWireType = "s_character_list";
    std::vector<CharacterSlot> characters;
    int maxCharacters = 1;
    std::vector<realms::RealmClassSummary> classes;
    std::string message;
    std::optional<domain::game::CharacterAppearanceCatalog> appearance = std::nullopt;
    std::string gameName;
    std::optional<domain::game::SpriteProfile> sprites = std::nullopt;
    std::optional<realms::AssetManifest> assetManifest = std::nullopt;
    std::optional<std::string> assetBaseUrl = std::nullopt;
    bool assetBatch = false;
    std::string uiSkin;
    bool operator==(const CharacterList&) const = default;
};

struct Tip {
    static constexpr const char* kWireType = "s_tip";
    std::string id;
    std::string title;
    std::string text;
    bool operator==(const Tip&) const = default;
};

struct PluginMessage {
    static constexpr const char* kWireType = "s_plugin_msg";
    std::string channel;
    std::map<std::string, std::string> payload;
    bool operator==(const PluginMessage&) const = default;
};

struct PluginWindow {
    static constexpr const char* kWireType = "s_plugin_window";
    PluginWindowDto window;
    bool operator==(const PluginWindow&) const = default;
};

struct PluginWindowClose {
    static constexpr const char* kWireType = "s_plugin_window_close";
    std::string windowId;
    bool operator==(const PluginWindowClose&) const = default;
};

struct PlaySound {
    static constexpr const char* kWireType = "s_play_sound";
    std::string soundId;
    bool operator==(const PlaySound&) const = default;
};

struct PlayMusic {
    static constexpr const char* kWireType = "s_play_music";
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
    bool operator==(const PlayMusic&) const = default;
};

struct PlayAmbient {
    static constexpr const char* kWireType = "s_play_ambient";
    std::string trackId;
    int fadeMs = 1200;
    bool restoreDefault = false;
    bool operator==(const PlayAmbient&) const = default;
};

struct SpellCooldown {
    static constexpr const char* kWireType = "s_spell_cooldown";
    int spellId = 0;
    int durationTicks = 0;
    bool operator==(const SpellCooldown&) const = default;
};

struct ActionSkillCooldown {
    static constexpr const char* kWireType = "s_skill_cooldown";
    int skillId = 0;
    int durationTicks = 0;
    bool operator==(const ActionSkillCooldown&) const = default;
};

struct OfflineTrainingReport {
    static constexpr const char* kWireType = "s_offline_training_report";
    int minutesTrained = 0;
    std::string focusKind;
    std::string focusId;
    std::string focusName;
    int hitsAwarded = 0;
    int startLevel = 0;
    int endLevel = 0;
    int remainingFuelSeconds = 0;
    bool operator==(const OfflineTrainingReport&) const = default;
};

struct ShowPicture {
    static constexpr const char* kWireType = "s_show_picture";
    std::string pictureId;
    std::string title;
    int durationTicks = 0;
    bool operator==(const ShowPicture&) const = default;
};

struct TextInputPrompt {
    static constexpr const char* kWireType = "s_text_input";
    int eventId = 0;
    std::string prompt;
    bool isNumeric = false;
    std::string defaultValue;
    int maxLength = 64;
    bool operator==(const TextInputPrompt&) const = default;
};

struct TradeUpdated {
    static constexpr const char* kWireType = "s_trade_sync";
    std::optional<domain::entity::TradeSessionState> session = std::nullopt;
    bool operator==(const TradeUpdated&) const = default;
};

struct PartyUpdated {
    static constexpr const char* kWireType = "s_party_sync";
    std::optional<domain::entity::PartyState> party = std::nullopt;
    bool operator==(const PartyUpdated&) const = default;
};

struct GuildUpdated {
    static constexpr const char* kWireType = "s_guild_sync";
    std::optional<domain::entity::GuildDocument> guild = std::nullopt;
    bool operator==(const GuildUpdated&) const = default;
};

struct BossTelegraph {
    static constexpr const char* kWireType = "s_boss_telegraph";
    int mapId = 0;
    int centerX = 0;
    int centerY = 0;
    int radius = 0;
    int windUpTicks = 0;
    std::string label;
    bool operator==(const BossTelegraph&) const = default;
};

struct StallViewed {
    static constexpr const char* kWireType = "s_stall_view";
    domain::game::StallView view;
    bool operator==(const StallViewed&) const = default;
};

struct QuestGuides {
    static constexpr const char* kWireType = "s_quest_guides";
    std::vector<domain::event::QuestGuide> guides;
    std::map<int, std::string> npcMarkers;
    bool operator==(const QuestGuides&) const = default;
};

struct Exploration {
    static constexpr const char* kWireType = "s_explored";
    std::vector<ExploredMapInfo> maps;
    bool operator==(const Exploration&) const = default;
};

struct WorldMapDetail {
    static constexpr const char* kWireType = "s_world_map";
    std::vector<WorldMapDetailEntry> maps;
    std::vector<WorldMapOverviewEntry> overview;
    bool operator==(const WorldMapDetail&) const = default;
};

struct ExplorationUpdate {
    static constexpr const char* kWireType = "s_explored_map";
    ExploredMapInfo map;
    bool operator==(const ExplorationUpdate&) const = default;
};

struct GuildRoster {
    static constexpr const char* kWireType = "s_guild_roster";
    std::vector<GuildMemberEntry> members;
    bool operator==(const GuildRoster&) const = default;
};

struct ShopBuyback {
    static constexpr const char* kWireType = "s_shop_buyback";
    int shopId = 0;
    std::vector<domain::sim::ShopBuybackEntry> entries;
    bool operator==(const ShopBuyback&) const = default;
};

struct IgnoreList {
    static constexpr const char* kWireType = "s_ignore";
    std::vector<std::string> names;
    bool operator==(const IgnoreList&) const = default;
};

struct MarketListings {
    static constexpr const char* kWireType = "s_market";
    std::vector<domain::entity::MarketListingDocument> listings;
    bool operator==(const MarketListings&) const = default;
};

struct FriendList {
    static constexpr const char* kWireType = "s_friends";
    std::vector<FriendEntry> friends;
    bool operator==(const FriendList&) const = default;
};

struct MailInbox {
    static constexpr const char* kWireType = "s_mail_inbox";
    std::vector<domain::entity::MailMessageDocument> messages;
    bool operator==(const MailInbox&) const = default;
};

struct MapDefinitionUpdated {
    static constexpr const char* kWireType = "s_admin_map_updated";
    domain::map::MapDefinition map;
    bool operator==(const MapDefinitionUpdated&) const = default;
};

struct ContentCatalogUpdated {
    static constexpr const char* kWireType = "s_admin_catalog_updated";
    WorldContentCatalogDto catalog;
    std::string summaryMessage = "World content updated.";
    bool operator==(const ContentCatalogUpdated&) const = default;
};

struct GameArtUpdated {
    static constexpr const char* kWireType = "s_admin_art_updated";
    realms::AssetManifestEntry entry;
    realms::AssetManifest manifest;
    std::string pngBase64;
    bool operator==(const GameArtUpdated&) const = default;
};

struct SwarmEntityDto {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.ServerPacket.SwarmEntityDto"; }
    int id = 0;
    std::string kind;
    int spriteId = 0;
    float x = 0.0f;
    float y = 0.0f;
    int hp = 0;
    int maxHp = 0;
    float radiusTiles = 0.35f;
    bool operator==(const SwarmEntityDto&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &SwarmEntityDto::id),
            domain::schema::field("kind", &SwarmEntityDto::kind),
            domain::schema::field("spriteId", &SwarmEntityDto::spriteId),
            domain::schema::field("x", &SwarmEntityDto::x),
            domain::schema::field("y", &SwarmEntityDto::y),
            domain::schema::field("hp", &SwarmEntityDto::hp),
            domain::schema::field("maxHp", &SwarmEntityDto::maxHp),
            domain::schema::field("radiusTiles", &SwarmEntityDto::radiusTiles)
        );
    }
};

struct SwarmSnapshotPacket {
    static constexpr const char* kWireType = "s_swarm";
    int mapId = 0;
    std::vector<SwarmEntityDto> entities;
    bool operator==(const SwarmSnapshotPacket&) const = default;
};

} // namespace server_pkt

using ServerPacket = std::variant<
    server_pkt::Unknown,
    server_pkt::AuthResult,
    server_pkt::SessionEnded,
    server_pkt::Pong,
    server_pkt::RealmInfo,
    server_pkt::MapStateSnapshot,
    server_pkt::SeamView,
    server_pkt::CharacterSync,
    server_pkt::PlayerUpdated,
    server_pkt::PlayerLeftMap,
    server_pkt::SpectateTarget,
    server_pkt::ScreenEffect,
    server_pkt::CameraCommand,
    server_pkt::TurnStateUpdate,
    server_pkt::TileHighlights,
    server_pkt::NpcUpdated,
    server_pkt::NpcMoved,
    server_pkt::PlayerMoved,
    server_pkt::EntityMoves,
    server_pkt::GroundItemsUpdated,
    server_pkt::HealthOrbsUpdated,
    server_pkt::ProjectilesDelta,
    server_pkt::ProjectilesUpdated,
    server_pkt::WorldObjectsUpdated,
    server_pkt::MapTilesChanged,
    server_pkt::ResourceNodeUpdated,
    server_pkt::ChatBroadcast,
    server_pkt::FloatingText,
    server_pkt::Momentum,
    server_pkt::SkillEffect,
    server_pkt::TriggerAnimation,
    server_pkt::OpenUiWindow,
    server_pkt::CharacterList,
    server_pkt::Tip,
    server_pkt::PluginMessage,
    server_pkt::PluginWindow,
    server_pkt::PluginWindowClose,
    server_pkt::PlaySound,
    server_pkt::PlayMusic,
    server_pkt::PlayAmbient,
    server_pkt::SpellCooldown,
    server_pkt::ActionSkillCooldown,
    server_pkt::OfflineTrainingReport,
    server_pkt::ShowPicture,
    server_pkt::TextInputPrompt,
    server_pkt::TradeUpdated,
    server_pkt::PartyUpdated,
    server_pkt::GuildUpdated,
    server_pkt::BossTelegraph,
    server_pkt::StallViewed,
    server_pkt::QuestGuides,
    server_pkt::Exploration,
    server_pkt::WorldMapDetail,
    server_pkt::ExplorationUpdate,
    server_pkt::GuildRoster,
    server_pkt::ShopBuyback,
    server_pkt::IgnoreList,
    server_pkt::MarketListings,
    server_pkt::FriendList,
    server_pkt::MailInbox,
    server_pkt::MapDefinitionUpdated,
    server_pkt::ContentCatalogUpdated,
    server_pkt::GameArtUpdated,
    server_pkt::SwarmSnapshotPacket
>;

nlohmann::json serverPacketToJson(const ServerPacket& packet, bool omitDefaults);
ServerPacket serverPacketFromJson(const nlohmann::json& j);

} // namespace morgana::protocol
