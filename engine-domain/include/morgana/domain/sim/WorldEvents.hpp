#pragma once

#include "morgana/domain/content/WorldContentModels.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/event/EventCommand.hpp"
#include "morgana/domain/game/GameCoreRules.hpp"
#include "morgana/domain/game/GameWorldSystems.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"
#include "morgana/domain/sim/SimAuxModels.hpp"
#include "morgana/domain/sim/SimRules.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

namespace morgana::domain::sim {

enum class SchedulePhase { WARNING, FIRE };

struct ScheduleTrigger {
    std::string scheduleId;
    std::string name;
    SchedulePhase phase = SchedulePhase::FIRE;
    int secondsBefore = 0;
    int64_t occurrenceMillis = 0;
    bool recurring = false;
    std::map<std::string, std::string> data;
};

namespace ev {

struct CharacterUpdated { entity::CharacterState character; };
struct PlayerMoved { entity::CharacterState character; int previousMapId = 0; int currentMapId = 0; };
struct NpcUpdated { entity::MapNpcInstance npc; };
struct MapRuntimeReset { int mapId = 0; };
struct TilesChanged { int mapId = 0; std::vector<map::TileChange> changes; };
struct GroundItemsChanged { int mapId = 0; std::vector<entity::MapGroundItem> items; };
struct ProjectilesChanged { int mapId = 0; std::vector<entity::MapProjectile> projectiles; };
struct ResourceNodeChanged { entity::MapResourceState resource; };

struct FloatingTextEmitted {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string text;
    std::string category;
    std::string colorHex;
    std::optional<std::string> targetCharacterId = std::nullopt;
};

struct SkillEffect {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string effect;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float toX = 0.0f;
    float toY = 0.0f;
    float radius = 0.0f;
    int delayTicks = 0;
    int spanTicks = 0;
    std::string sourceId;
};

struct MomentumChanged { std::string characterId; int momentum = 0; int empoweredTicks = 0; };
struct OrbsChanged { int mapId = 0; std::vector<entity::HealthOrb> orbs; };

struct AnimationTriggered {
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    int animationId = 0;
    std::string soundId;
    std::string casterEntityId;
    int spellId = 0;
};

struct SoundPlayed { std::string characterId; int mapId = 0; std::string soundId; };
struct MusicChanged { std::string characterId; int mapId = 0; std::string trackId; int fadeMs = 1200; bool restoreDefault = false; };
struct AmbientChanged { std::string characterId; int mapId = 0; std::string trackId; int fadeMs = 1200; bool restoreDefault = false; };
struct PictureShown { std::string characterId; std::string pictureId; std::string title; int durationTicks = 0; };

struct ScreenEffectTriggered {
    std::string characterId;
    int mapId = 0;
    std::string kind;
    std::string colorHex = "#ffffff";
    float alpha = 0.6f;
    int durationTicks = 20;
    float intensity = 0.5f;
    bool hold = false;
};

struct CameraCommandIssued {
    std::string characterId;
    int mapId = 0;
    std::string mode;
    float tileX = 0.0f;
    float tileY = 0.0f;
    std::string targetEntityId;
    float zoom = 0.0f;
    int durationTicks = 0;
    std::vector<event::CameraWaypoint> rail;
};

struct TurnStateChanged { int mapId = 0; std::optional<game::TurnState> state = std::nullopt; };
struct TileHighlightsChanged { std::string characterId; int mapId = 0; std::string group; std::vector<game::TileHighlight> tiles; };
struct SwarmSnapshotChanged { int mapId = 0; std::vector<SwarmEntity> entities; };

struct TextInputRequested {
    std::string characterId;
    int eventId = 0;
    std::string prompt;
    bool isNumeric = false;
    std::string defaultValue;
    int maxLength = 64;
};

struct BossTelegraph {
    int mapId = 0;
    int centerX = 0;
    int centerY = 0;
    int radius = 0;
    int windUpTicks = 0;
    std::string label;
};

struct ScriptWindowOpened { std::string characterId; script::ScriptWindow window; };
struct ScriptWindowClosed { std::string characterId; std::string name; };

struct ChatEmitted {
    std::string channel;
    int mapId = 0;
    std::string senderId;
    std::string senderName;
    std::optional<std::string> targetCharacterId = std::nullopt;
    std::string message;
    bool showOverheadBubble = true;
    std::string colorHex = "#E2E8F0";
    std::optional<std::string> notice = std::nullopt;
};

struct WorldObjectsChanged {
    int mapId = 0;
    std::vector<entity::WorldObject> upserted;
    std::vector<std::string> removedIds;
};

struct ScheduleTriggered { ScheduleTrigger trigger; };

struct OpenUiRequested {
    std::string characterId;
    std::string windowType;
    int shopId = 0;
    content::CraftingStationType stationType = content::CraftingStationType::ANYWHERE;
    int eventId = 0;
    std::string speakerName;
    std::string dialogueText;
    std::vector<std::string> choiceLabels;
};

struct ShopBuybackChanged { std::string characterId; int shopId = 0; std::vector<ShopBuybackEntry> entries; };
struct TradeUpdated { std::vector<std::string> participantIds; std::optional<entity::TradeSessionState> session = std::nullopt; };
struct StallViewed { std::string viewerId; game::StallView view; };
struct PartyUpdated { std::vector<std::string> memberIds; std::optional<entity::PartyState> party = std::nullopt; };
struct GuildWarResult { std::vector<entity::GuildDocument> guilds; };

struct OfflineTrainingCompleted {
    std::string characterId;
    int minutesTrained = 0;
    std::string focusKind;
    std::string focusId;
    std::string focusName;
    int hitsAwarded = 0;
    int startLevel = 0;
    int endLevel = 0;
    int remainingFuelSeconds = 0;
};

struct GuildUpdated { std::vector<std::string> memberIds; std::optional<entity::GuildDocument> guild = std::nullopt; };
struct PlayerModerated { std::string targetCharacterId; std::string action; std::string reason; };

struct ScriptMailRequested {
    std::string characterId;
    std::string senderName;
    std::string subject;
    std::string body;
    int itemId = 0;
    int amount = 0;
};

struct CustomHookRequested {
    std::string characterId;
    int eventId = 0;
    std::string hookId;
    std::map<std::string, std::string> payload;
};

struct ItemUsed { std::string characterId; int itemId = 0; int slotIndex = 0; };
struct SpellCast { std::string characterId; int spellId = 0; int mapId = 0; };
struct SpellCooldownStarted { std::string characterId; int spellId = 0; int durationTicks = 0; };
struct ActionSkillCooldownStarted { std::string characterId; int skillId = 0; int durationTicks = 0; };
struct SpellCastStarted { std::string characterId; int spellId = 0; int mapId = 0; int castTimeTicks = 0; };
struct SpellCastInterrupted { std::string characterId; int spellId = 0; int mapId = 0; std::string reason; };
struct NpcKilled { std::string npcInstanceId; int npcId = 0; int mapId = 0; std::optional<std::string> killerCharacterId = std::nullopt; };
struct PlayerDied { std::string characterId; int mapId = 0; };
struct MapHotSwapped { map::MapDefinition map; };
struct GuildBankChanged { std::string guildId; };
struct InstanceClosed { int mapId = 0; int templateMapId = 0; };
struct CharacterPermadeath { std::string characterId; std::string characterName; game::PermadeathMode mode = game::PermadeathMode::OFF; };
struct SpectateChanged { std::string viewerId; std::optional<std::string> targetId = std::nullopt; };

struct RunEnded {
    std::string runId;
    std::string ownerKey;
    std::set<std::string> memberIds;
    std::string outcome;
    int64_t seed = 0;
    int depth = 0;
    int kills = 0;
    int deaths = 0;
    int64_t durationTicks = 0;
};

struct ContentCatalogHotSwapped { std::string summary; };

} // namespace ev

using WorldSimulationEvent = std::variant<
    ev::CharacterUpdated, ev::PlayerMoved, ev::NpcUpdated, ev::MapRuntimeReset, ev::TilesChanged,
    ev::GroundItemsChanged, ev::ProjectilesChanged, ev::ResourceNodeChanged, ev::FloatingTextEmitted,
    ev::SkillEffect, ev::MomentumChanged, ev::OrbsChanged, ev::AnimationTriggered, ev::SoundPlayed,
    ev::MusicChanged, ev::AmbientChanged, ev::PictureShown, ev::ScreenEffectTriggered,
    ev::CameraCommandIssued, ev::TurnStateChanged, ev::TileHighlightsChanged, ev::SwarmSnapshotChanged,
    ev::TextInputRequested, ev::BossTelegraph, ev::ScriptWindowOpened, ev::ScriptWindowClosed,
    ev::ChatEmitted, ev::WorldObjectsChanged, ev::ScheduleTriggered, ev::OpenUiRequested,
    ev::ShopBuybackChanged, ev::TradeUpdated, ev::StallViewed, ev::PartyUpdated, ev::GuildWarResult,
    ev::OfflineTrainingCompleted, ev::GuildUpdated, ev::PlayerModerated, ev::ScriptMailRequested,
    ev::CustomHookRequested, ev::ItemUsed, ev::SpellCast, ev::SpellCooldownStarted,
    ev::ActionSkillCooldownStarted, ev::SpellCastStarted, ev::SpellCastInterrupted, ev::NpcKilled,
    ev::PlayerDied, ev::MapHotSwapped, ev::GuildBankChanged, ev::InstanceClosed,
    ev::CharacterPermadeath, ev::SpectateChanged, ev::RunEnded, ev::ContentCatalogHotSwapped
>;

} // namespace morgana::domain::sim
