#pragma once

#include "protocol/Packets.hpp"
#include "state/ActionPrediction.hpp"
#include "state/CameraFxState.hpp"
#include "state/TacticsState.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace morgana::world {
struct MapDefinition;
}

namespace morgana::state {

struct PlayerEntity {
    std::string characterId;
    std::string name;
    int level = 1;
    int spriteId = 1;
    protocol::Direction direction = protocol::Direction::DOWN;
    float targetX = 0.0f;
    float targetY = 0.0f;
    float visX = 0.0f;
    float visY = 0.0f;
    int zLevel = 0;
    float targetAltitudePx = 0.0f;
    float visAltitudePx = 0.0f;
    int hp = 100;
    int maxHp = 100;
    std::vector<protocol::PaperdollLayer> paperdollLayers;
    std::uint64_t attackUntilMs = 0;
    bool moving = false;
    bool isGhost = false;
    int castingSpellId = 0;
    int castTotalTicks = 0;
    int castRemainingTicks = 0;
    float hitFlashSec = 0.0f;
    float hitRecoilX = 0.0f;
    float hitRecoilY = 0.0f;
    float dustTimerSec = 0.0f;
};

struct NpcEntity {
    std::string instanceId;
    int npcId = 0;
    std::string name;
    int spriteId = 1;
    protocol::Direction direction = protocol::Direction::DOWN;
    float targetX = 0.0f;
    float targetY = 0.0f;
    float visX = 0.0f;
    float visY = 0.0f;
    int zLevel = 0;
    float targetAltitudePx = 0.0f;
    float visAltitudePx = 0.0f;
    int hp = 100;
    int maxHp = 100;
    bool alive = true;
    bool moving = false;
    float hitFlashSec = 0.0f;
    float hitRecoilX = 0.0f;
    float hitRecoilY = 0.0f;
    int levelBonus = 0;
    std::string ownerId;
    std::uint64_t attackStartMs = 0;
    std::uint64_t attackUntilMs = 0;
    float estSpeed = 0.0f;
    float moveHoldSec = 0.0f;
    float sinceStepSec = 0.0f;
};

/** One row of the party frames: another member of your party, or a companion or pet travelling with you. */
struct PartyRow {
    std::string id;
    std::string name;
    int hp = 0;
    int maxHp = 0;
    bool here = false;     // on your map, so its health is known
    bool leader = false;
    bool companion = false;
    int npcId = 0;         // a companion's NPC id, for its catalog name when the server sends none
    int spriteId = 0;      // sprite sheet id for party-frame head portraits
};

struct SeamEntityMotion {
    float visX = 0.0f;
    float visY = 0.0f;
    float targetX = 0.0f;
    float targetY = 0.0f;
    bool moving = false;
};

struct FloatingTextEntry {
    float tileX = 0.0f;
    float tileY = 0.0f;
    std::string text;
    std::string colorHex = "#ff5555";
    float ageSec = 0.0f;
    float durationSec = 1.2f;
    float vx = 0.0f;
    bool isCrit = false;
};

struct ParticleEntry {
    float tileX = 0.0f;
    float tileY = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float size = 3.0f;
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    float ageSec = 0.0f;
    float durationSec = 0.45f;
    float gravity = 0.0f;
    bool additive = false;
    bool streak = false;
};

struct ChatLogEntry {
    std::string sender;
    std::string message;
    std::string colorHex = "#e8eefc";
    std::uint64_t receivedMs = 0;
};

struct SpeechBubble {
    std::string text;
    std::uint64_t expiresMs = 0;
};

struct BossTelegraphEntry {
    int centerX = 0;
    int centerY = 0;
    int radius = 1;
    std::string label;
    float ageSec = 0.0f;
    float durationSec = 1.0f;
};

struct SkillEffectEntry {
    std::string effect;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float toX = 0.0f;
    float toY = 0.0f;
    float radius = 24.0f;
    float ageSec = 0.0f;
    float durationSec = 0.5f;
};

struct ToastEntry {
    std::string title;
    std::string text;
    std::string kind = "INFO";
    float ageSec = 0.0f;
    float durationSec = 4.0f;
};

struct ActiveAnimationEntry {
    int tileX = 0;
    int tileY = 0;
    int animationId = 0;
    float ageSec = 0.0f;
    float durationSec = 0.6f;
    float angleDeg = 0.0f;
    bool additive = true;
};

struct ActivePictureOverlay {
    std::string pictureId;
    std::string title;
    float ageSec = 0.0f;
    float durationSec = 0.0f;
};

/**
 * Pure C++20 client world state synchronized from Morgana server packets.
 * Handles entity upserts, removals, and smooth visual interpolation.
 */
class WorldState {
public:
    std::string localCharacterId;
    int activeMapId = 0;
    long long serverTick = 0;
    int lastAckMoveSeq = 0;
    int localHp = 100;
    int localMaxHp = 100;
    int localMp = 20;
    int localMaxMp = 20;
    int localStamina = 100;
    int localMaxStamina = 100;
    int localLevel = 1;
    int localClassId = 1;
    long long localXp = 0;
    long long localXpToNext = 0;
    int unspentStatPoints = 0;
    std::unordered_map<std::string, int> variables;
    std::unordered_map<std::string, bool> switches;
    std::unordered_map<std::string, std::string> stringVariables;
    std::unordered_map<std::string, int> attributes;
    std::unordered_map<std::string, protocol::VitalValue> vitals;
    std::unordered_map<std::string, protocol::InventorySlot> equipped;
    std::vector<protocol::HotbarSlot> hotbar;
    std::vector<int> knownSpellIds;
    std::unordered_map<std::string, int> weaponProficiencyLevels;
    std::unordered_map<std::string, int> equipmentProficiencyLevels;
    std::vector<int> learnedUltimateSkillIds;
    /** Gear skills the character has learned for good (usable without the item). */
    std::vector<int> learnedItemSkillIds;
    int equippedUltimateSkillId = 0;
    std::unordered_map<int, std::uint64_t> spellCooldownUntilMs;
    std::unordered_map<int, std::uint64_t> skillCooldownUntilMs;
    std::vector<protocol::PaperdollLayer> localBaseLayers;
    std::vector<std::optional<protocol::InventorySlot>> inventorySlots;
    std::vector<std::optional<protocol::InventorySlot>> bankSlots;
    std::optional<protocol::OpenUiWindowPacket> activeDialogue;
    int activeShopId = 0;
    std::string activeCraftingStation;
    bool bankOpen = false;
    bool guildBankOpen = false;
    std::optional<protocol::TradeSessionState> tradeSession;
    std::vector<protocol::MarketListing> marketListings;
    std::optional<protocol::StallView> activeStall;
    std::optional<protocol::TextInputPromptPacket> activeTextInput;
    std::string textInputDraft;
    std::optional<protocol::PluginWindowDto> activePluginWindow;
    std::uint64_t pluginWindowSerial = 0; // counts PluginWindow packets, so the UI knows when the window changed
    std::unordered_map<std::string, std::string> pluginInputValues;
    std::optional<ActivePictureOverlay> activePicture;
    std::optional<protocol::OfflineTrainingReportPacket> offlineTrainingReport;
    bool localAfkTraining = false;
    bool localIsGhost = false;
    /** The player the camera follows while the local character has fallen (`/spectate`); empty for the local character. */
    std::string spectateTargetId;
    /** Decoupled camera mode (free-pan, scripted target/rail, zoom override) and screen effects (fade, tint, letterbox). */
    CameraFxState cameraFx;
    /** Turn/phase engine view, tactical tile highlights, and multi-unit selection. */
    TacticsState tactics;
    /** Optimistic local action prediction (swing/lunge impulse and cooldown preview). */
    ActionPredictionState actionPrediction;
    /** Lightweight swarm entities synced via `s_swarm`. */
    std::vector<protocol::SwarmEntityDto> swarmEntities;
    /** Active game simulation tick rate (20, 30 or 60 TPS), synced from `game.tickRateHz`. */
    int tickRateHz = 20;
    /** `ticks` of the game's simulation in milliseconds (0 for a negative count). */
    std::uint64_t ticksToMs(int ticks) const {
        return static_cast<std::uint64_t>(ticks > 0 ? ticks : 0) * 1000ULL / static_cast<std::uint64_t>(tickRateHz > 0 ? tickRateHz : 20);
    }
    int localCastingSpellId = 0;
    int localCastTotalTicks = 0;
    long long localCastFinishTick = 0;
    int momentum = 0;
    int empoweredTicks = 0;
    int buybackShopId = 0;
    std::vector<protocol::ShopBuybackEntry> shopBuybacks;
    std::unordered_map<int, protocol::PlayerQuestState> quests;
    std::unordered_map<std::string, PlayerEntity> players;
    std::unordered_map<std::string, NpcEntity> npcs;
    std::vector<protocol::GroundItem> groundItems;
    std::vector<protocol::HealthOrb> healthOrbs;
    std::unordered_map<std::string, protocol::MapResourceState> resources;
    std::unordered_map<std::string, protocol::WorldObject> worldObjects;
    std::unordered_map<std::string, protocol::MapProjectile> projectiles;
    std::vector<FloatingTextEntry> floatingTexts;
    std::vector<ParticleEntry> particles;
    std::vector<BossTelegraphEntry> bossTelegraphs;
    std::vector<SkillEffectEntry> skillEffects;
    std::vector<ActiveAnimationEntry> activeAnimations;
    float pendingShake = 0.0f;
    float pendingHitStopSec = 0.0f;
    bool pendingGlitchBurst = false;
    float pendingFlashAlpha = 0.0f;
    std::uint8_t pendingFlashR = 255;
    std::uint8_t pendingFlashG = 255;
    std::uint8_t pendingFlashB = 255;
    std::uint32_t fxSeed = 0x51A7BEEFu;
    std::deque<ToastEntry> toasts;
    struct PendingSoundCue {
        std::string soundId;
        bool spatial = false;
        int tileX = 0;
        int tileY = 0;
    };
    struct PendingTrackCue {
        std::string trackId;
        int fadeMs = 1200;
        bool restoreDefault = false;
    };
    std::vector<PendingSoundCue> pendingSounds;
    std::optional<PendingTrackCue> pendingMusicCue;
    std::optional<PendingTrackCue> pendingAmbientCue;
    std::vector<protocol::QuestGuide> questGuides;
    std::unordered_map<int, std::string> npcQuestMarkers;
    std::vector<protocol::WorldMapOverviewEntry> worldMapOverview;
    std::unordered_set<int> exploredMapIds;
    std::vector<protocol::TileChange> pendingTileChanges;
    std::unordered_map<int, protocol::TileOffset> neighborOffsets;
    std::vector<protocol::NeighborMapEntities> seamMaps;
    std::unordered_map<std::string, SeamEntityMotion> seamMotion;
    std::optional<protocol::PartyState> party;
    std::optional<protocol::GuildSummary> guild;
    std::vector<protocol::GuildMemberEntry> guildRoster;
    std::vector<protocol::FriendEntry> friends;
    std::vector<std::string> ignoredNames;
    std::vector<protocol::MailMessage> mailInbox;
    std::deque<ChatLogEntry> chatLog;
    std::unordered_map<std::string, SpeechBubble> speechBubbles;
    std::string lastChatLine;

    /** The party frames' rows: the other party members (in party order), then the NPCs following you, at most [limit]. */
    std::vector<PartyRow> partyRows(std::size_t limit = 5) const;

    /**
     * Adds a chat line. A loot line ("+12 Gold") from the same sender within [kLootMergeMs] of the last one joins it
     * ("+12 Gold, Data Scrap") instead of pushing older chat away.
     */
    void addChatLine(const std::string& sender, const std::string& message, const std::string& colorHex, std::uint64_t nowMs);
    static constexpr std::uint64_t kLootMergeMs = 4000;

    /** Applies [pkt] and returns true if [activeMapId] changed. */
    bool apply(const protocol::ServerPacket& pkt, std::uint64_t nowMs);

    /** Smoothly interpolates remote entities toward their server coordinates. */
    void stepInterpolation(float dt);
    /** Removes extrapolated free-flight projectiles that have entered out-of-bounds or blocked tiles. */
    void pruneBlockedProjectiles(const world::MapDefinition& map);

    void spawnBurst(
        float tx,
        float ty,
        int count,
        std::uint8_t r,
        std::uint8_t g,
        std::uint8_t b,
        float speed,
        float duration,
        float size = 3.0f,
        float gravity = 0.0f,
        bool additive = false,
        bool streak = false
    );
    void triggerFlash(float alpha, std::uint8_t r, std::uint8_t g, std::uint8_t b);

    const PlayerEntity* localPlayer() const;
    PlayerEntity* localPlayerMut();
    int countItem(int itemId) const;

private:
    void applyFxAndSocialPacket(const protocol::ServerPacket& pkt, std::uint64_t nowMs);
};

} // namespace morgana::state
