#pragma once

#include "morgana/domain/chat/RolePlayChat.hpp"
#include "morgana/domain/entity/CharacterSubStates.hpp"
#include "morgana/domain/entity/RuntimeEntities.hpp"
#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/replay/ReplayModels.hpp"
#include "morgana/domain/script/ScriptRuntime.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/ServerState.hpp"
#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/protocol/PluginWindowDto.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/RealmsModels.hpp"
#include "morgana/protocol/ServerPackets.hpp"
#include "morgana/server/AdminModels.hpp"
#include "morgana/server/AreaOfInterest.hpp"
#include "morgana/server/AsyncPersistenceWriter.hpp"
#include "morgana/server/ConnectionGate.hpp"
#include "morgana/server/CoordinatorTypes.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/LuaPluginLoader.hpp"
#include "morgana/server/ModerationService.hpp"
#include "morgana/server/MoveInputQueue.hpp"
#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/server/PacketLimits.hpp"
#include "morgana/server/ResumeTokens.hpp"
#include "morgana/server/SeamViews.hpp"
#include "morgana/server/ServerHooks.hpp"
#include "morgana/server/TickProfiler.hpp"
#include "morgana/server/TipService.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../MorganaWorldCoordinator.kt + core Coordinator*.kt handlers.
// Single-threaded authoritative coordinator guarded by a recursive mutex (internal handlers
// re-enter synchronized entry points such as onSessionDisconnected and reloadContent).
class MorganaWorldCoordinator {
public:
    static constexpr int64_t kVisibleRefreshTicks = 20;
    static constexpr int64_t kWikiCacheMs = 10'000;

    using WikiBuilderFn = std::function<std::map<std::string, std::vector<uint8_t>>(
        const domain::sim::WorldSimulation&,
        const domain::validation::ContentCatalog&
    )>;

    struct CredentialCheck {
        std::optional<std::string> storedHash;
        bool verified = false;
        std::optional<std::string> freshHash;
    };

    struct Options {
        std::optional<domain::sim::ModuleFlags> modules = std::nullopt;
        std::optional<PacketLimitSettings> packetLimits = std::nullopt;
        std::function<int64_t()> wallClockMillis = {};
        std::optional<OwnerPolicy> ownerPolicy = std::nullopt;
        std::shared_ptr<EventHookRegistry> hookRegistry = nullptr;
        WikiBuilderFn wikiBuilder = {};
        std::optional<std::filesystem::path> pluginsDir = std::nullopt;
    };

    explicit MorganaWorldCoordinator(
        persistence::MorganaDataStore& dataStore,
        std::unique_ptr<domain::sim::WorldSimulation> sim = nullptr
    );
    MorganaWorldCoordinator(
        persistence::MorganaDataStore& dataStore,
        std::unique_ptr<domain::sim::WorldSimulation> sim,
        Options options
    );
    ~MorganaWorldCoordinator();

    MorganaWorldCoordinator(const MorganaWorldCoordinator&) = delete;
    MorganaWorldCoordinator& operator=(const MorganaWorldCoordinator&) = delete;

    struct AppliedMapPatch {
        std::string id;
        domain::map::MapPatch undo;
        std::map<int, int> revisions;
    };

    // Public read accessors
    persistence::MorganaDataStore& dataStore() noexcept { return dataStore_; }
    const persistence::MorganaDataStore& dataStore() const noexcept { return dataStore_; }
    domain::sim::WorldSimulation& simulation() noexcept { return *sim_; }
    const domain::sim::WorldSimulation& simulation() const noexcept { return *sim_; }
    EventHookRegistry& hookRegistry() noexcept { return *hookRegistry_; }
    const OwnerPolicy& ownerPolicy() const noexcept { return ownerPolicy_; }
    ModerationService& moderation() noexcept { return moderation_; }
    TipService& tips() noexcept { return tips_; }
    ResumeTokens& resumeTokens() noexcept { return resumeTokens_; }
    PacketLimiter& limiter() noexcept { return limiter_; }
    TickProfiler& tickProfiler() noexcept { return tickProfiler_; }
    const persistence::SessionConfig& sessionConfig() const noexcept { return sessionConfig_; }
    const domain::chat::RolePlayChatSettings& rolePlayChat() const noexcept { return rolePlayChat_; }

    int tickRateHz() const noexcept { return sim_->game.definition().tickRateHz(); }
    int tickDeltaMs() const noexcept { return sim_->game.definition().tickDeltaMs(); }
    int onlineCount() const;
    std::set<std::string> ghostCharacterIds() const;
    domain::script::ScriptHealthStatus lastScriptHealth() const;

    void setConnectionGate(ConnectionGate* gate);
    void setDevTickets(DevTickets* tickets);
    void setAssetBaseUrl(std::optional<std::string> url);
    std::shared_ptr<const GameAssets> gameAssets() const;
    void setWikiBuilder(WikiBuilderFn fn);
    void setLuaPlugins(LuaPluginDiscovery discovery);

    // Lifecycle & tick loop
    void loadScripts();
    void startRecording(int64_t seed = domain::sim::WorldSimulation::kDefaultSeed);
    std::optional<domain::replay::ReplayLog> stopRecording();
    bool placeWorldObject(
        std::string_view kind, int mapId, int tileX, int tileY,
        std::optional<std::string> ownerCharacterId = std::nullopt,
        std::optional<std::string> ownerGuildId = std::nullopt,
        const std::map<std::string, std::string>& data = {}
    );
    bool removeWorldObject(std::string_view id, std::string_view reason = "removed");
    std::vector<domain::sim::WorldSimulationEvent> applyScriptEffect(const domain::script::ScriptEffect& effect);

    void onSessionConnected(ClientSession* session);
    bool isSignedIn(const ClientSession* session) const;
    void onSessionDisconnected(ClientSession* session);
    void disconnectBanned(const std::string& key);

    void stepServerTick(int deltaMs = -1);
    void runScriptHeartbeat();
    void saveServerState();
    void flushPersistence();
    void close();

    // Packet & plugin entry points
    void handleClientPacketOffLock(ClientSession* session, const protocol::ClientPacket& packet);
    void handleClientPacket(ClientSession* session, const protocol::ClientPacket& packet);
    bool messagePlayer(const std::string& characterId, const std::string& text);
    bool sendPluginMessage(
        const std::string& characterId,
        const std::string& channel,
        const std::map<std::string, std::string>& payload
    );
    bool openPluginWindow(const std::string& characterId, const protocol::PluginWindowDto& window);
    bool closePluginWindow(const std::string& characterId, const std::string& windowId);
    std::set<std::string> openPluginWindowIds(const std::string& characterId) const;

    // Hot reload & assets
    std::vector<std::string> refreshAssets();
    bool noteGameFileChanged();
    ContentReloadResult reloadContent();
    std::map<std::string, std::vector<uint8_t>> gameWikiPages();
    protocol::WorldContentCatalogDto buildCatalogDto() const;
    void recordAdminError(std::string_view source, std::string_view message);

    // Public admin API entry points (CoordinatorAdminAccounts.cpp, CoordinatorAdminContent.cpp, CoordinatorAdminWorld.cpp)
    // Note: adminReload intentionally runs outside mu_, matching CoordinatorAdminApi.kt.
    admin::AdminStatus adminStatus();
    std::vector<admin::AdminErrorEntry> adminRecentErrors(int limit);
    admin::AdminWorldState adminWorldState();
    admin::AdminResult adminSetWorldFlag(const std::string& id, bool value, const std::string& actor);
    std::map<std::string, std::string> adminWorldText(const std::string& prefix = "");
    admin::AdminResult adminSetWorldText(const std::string& key, const std::string& value, const std::string& actor);
    admin::AdminResult adminAdvanceTicks(int ticks, const std::string& actor);
    std::vector<admin::AdminSnapshotInfo> adminListSnapshots();
    admin::AdminResult adminCreateSnapshot(const std::string& name, const std::string& actor);
    admin::AdminResult adminRestoreSnapshot(const std::string& name, const std::string& actor);
    admin::AdminResult adminSetWeather(int mapId, const std::string& weather, const std::string& actor);
    admin::AdminResult adminSetClock(
        std::optional<int64_t> day,
        const std::optional<std::string>& season,
        std::optional<int> timeOfDayPermille,
        const std::string& actor
    );
    admin::AdminLuaEvalResult adminEvalLua(const std::string& code, bool dryRun, const std::string& actor);
    std::optional<std::string> adminGameJsonGet();
    admin::AdminResult adminGameJsonPut(const std::string& json, const std::string& actor);
    std::optional<admin::AdminPlayerDetail> adminInspectPlayer(const std::string& name);
    std::optional<admin::AdminMapDetail> adminInspectMap(int mapId, bool summary = false, bool ascii = false);
    admin::AdminMapPatchResult adminMapPatch(const std::string& patchJson, bool dryRun, const std::string& actor);
    admin::AdminMapPatchResult adminMapPatchUndo(const std::string& undoId, bool dryRun, const std::string& actor);
    domain::validation::PlayabilityReport adminPlayability();
    std::vector<admin::AdminEventTraceEntry> adminEventTrace(
        std::optional<int> eventId = std::nullopt,
        const std::optional<std::string>& player = std::nullopt,
        int limit = 50
    );
    std::vector<admin::AdminMetricSample> adminMetrics();
    admin::AdminProfileReport adminProfile();
    admin::AdminResult adminKick(const std::string& name, const std::string& reason, const std::string& actor);
    admin::AdminResult adminSanction(
        SanctionKind kind,
        const std::string& name,
        int64_t durationMillis,
        const std::string& reason,
        const std::string& actor
    );
    admin::AdminResult adminLift(SanctionKind kind, const std::string& name, const std::string& actor);
    admin::AdminResult adminBroadcast(const std::string& message, const std::string& actor);
    admin::AdminResult adminReload(const std::string& actor);
    admin::AdminResult adminCreateAccount(const std::string& username, const std::string& password, const std::string& actor);
    admin::AdminResult adminSetAccess(const std::string& username, const std::string& access, const std::string& actor);
    std::vector<admin::AdminCharacter> adminCharacters(const std::optional<std::string>& account);
    admin::AdminResult adminCreateCharacter(
        const std::string& account,
        const std::string& name,
        int classId,
        int spriteId,
        const std::string& actor
    );
    admin::AdminResult adminDeleteAccount(const std::string& username, const std::string& actor);
    admin::AdminResult adminResetPassword(const std::string& username, const std::string& newPassword, const std::string& actor);
    admin::AdminResult adminDeleteCharacter(const std::string& name, const std::string& actor);
    std::optional<admin::AdminTicket> adminMintTicket(const std::string& username, int64_t ttlSeconds, const std::string& actor);
    admin::AdminResult adminWarp(const std::string& name, int mapId, int x, int y, const std::string& actor);
    admin::AdminResult adminGive(const std::string& name, int itemId, int amount, const std::string& actor);
    std::vector<admin::AdminContentEntry> adminContentList(const std::optional<std::string>& collection);
    std::optional<std::string> adminContentGet(const std::string& collection, int id);
    admin::AdminResult adminContentPut(const std::string& collection, int id, const std::string& json, const std::string& actor);
    admin::AdminResult adminContentDelete(const std::string& collection, int id, const std::string& actor);
    admin::AdminModulesResponse adminModulesGet();
    admin::AdminResult adminModulesPut(const std::vector<std::string>& disabled, const std::string& actor);
    admin::AdminAssetListResponse adminAssetsList();
    std::optional<admin::AdminBinaryResponse> adminAssetFile(const std::string& path);
    admin::AdminResult adminAssetUploadPng(
        const std::string& kind,
        int assetId,
        const std::string& pngBase64,
        const std::string& actor
    );
    std::vector<admin::AdminPlayer> adminPlayers();
    std::vector<admin::AdminAccount> adminAccounts();

private:
    struct ModTarget {
        std::string accountId;
        std::string name;
        int rank = 0;
        std::optional<std::string> onlineCharId;
    };

    // Core helpers (MorganaWorldCoordinator.cpp)
    std::vector<domain::sim::WorldSimulationEvent> runInput(const domain::replay::SimInput& input);
    void setPlayerState(const domain::entity::CharacterState& character);
    void reportAbuse(ClientSession* session, std::string_view reason);
    void removeFromWorld(const domain::entity::CharacterState& player);
    void expireGhosts(bool all = false);
    void saveChangedWorldObjects(int64_t everyTicks, bool synchronous = false);
    void saveChangedHomes(int64_t everyTicks, bool synchronous = false);
    void reportWallClock();
    void applyQueuedMoves();
    void applyMove(const std::string& charId, MoveInputQueue& queue, const protocol::client_pkt::MoveInput& step);
    protocol::server_pkt::CharacterSync characterSync(const domain::entity::CharacterState& character) const;
    persistence::ServerState currentServerStateSnapshot() const;
    static std::string randomHex(size_t hexChars);
    static int64_t systemNowMillis();

    // CoordinatorAuth.cpp
    void rejectLogin(ClientSession* session, const std::string& message);
    void handleAuthentication(ClientSession* session, const protocol::client_pkt::Authenticate& pkt, const CredentialCheck* check);
    std::vector<protocol::realms::RealmClassSummary> realmClassSummaries() const;
    domain::entity::CharacterState buildNewCharacter(
        const std::string& id,
        const std::string& accountId,
        const std::string& name,
        const domain::content::ClassDefinition& classDef,
        int requestedSpriteId,
        domain::access::AccessLevel access
    ) const;
    void offerCharacters(ClientSession* session, const domain::entity::AccountDocument& account, const std::string& message = "");
    void handleCharacterRequest(ClientSession* session, const protocol::ClientPacket& packet);
    void handleResume(ClientSession* session, const protocol::client_pkt::ResumeSession& pkt);
    void evictExistingSession(const std::string& characterId, ClientSession* replacement);
    void completeLogin(ClientSession* session, const domain::entity::AccountDocument& account, const std::optional<std::string>& requestedCharacterId = std::nullopt);
    static std::optional<domain::sim::OptionalModule> moduleOf(const protocol::ClientPacket& packet);
    static std::optional<PlayerAction> playerActionOf(const domain::entity::CharacterState& player, const protocol::ClientPacket& packet);

    // CoordinatorBroadcasts.cpp
    void sendSeamViews();
    void resyncMaps(ClientSession* session);
    void sendFullMapSnapshotTo(ClientSession* session, int mapId);
    protocol::PublicPlayerSnapshot toPublicSnapshot(const domain::entity::CharacterState& player) const;
    void broadcastTileChanges(int mapId, const std::vector<domain::map::TileChange>& changes);
    void broadcastWorldObjects(int mapId, const protocol::ServerPacket& packet);
    void broadcastToMap(int mapId, const protocol::ServerPacket& packet, const std::function<bool(const domain::entity::CharacterState&)>& exclude = {});
    void broadcastNear(
        int mapId, int tileX, int tileY, const protocol::ServerPacket& packet,
        int alsoX, int alsoY, const std::string& alwaysTo = "",
        const std::function<bool(const domain::entity::CharacterState&)>& exclude = {}
    );
    void broadcastPlayerUpdate(const domain::entity::CharacterState& character);
    std::function<bool(const domain::entity::CharacterState&)> viewerExcludeFor(const std::string& subjectId, int mapId, int x, int y) const;
    bool viewerSeesTile(const domain::entity::CharacterState* viewer, int mapId, int tx, int ty) const;
    void syncLosEntitiesForViewer(const domain::entity::CharacterState& viewer);
    std::function<bool(const domain::entity::CharacterState&)> capExclude(const std::string& characterId) const;
    static protocol::PublicPlayerSnapshot lookOf(const protocol::PublicPlayerSnapshot& s);
    bool isHiddenForViewer(const domain::entity::CharacterState* viewer, const domain::entity::MapNpcInstance& npc) const;
    void syncConditionalNpcsForViewer(const domain::entity::CharacterState& character);
    bool isShadowedByCompanion(const domain::entity::CharacterState* viewer, const domain::entity::MapNpcInstance& npc) const;
    void syncShadowedResidentForCompanion(const domain::entity::MapNpcInstance& companion, const domain::entity::MapNpcInstance* prev);
    void broadcastNpcUpdate(const domain::entity::MapNpcInstance& npc);
    std::vector<std::string> crossBorderViewers(int mapId, int tileX, int tileY) const;
    void crossBorderSend(int mapId, int tileX, int tileY, const protocol::ServerPacket& packet);
    static domain::entity::MapNpcInstance npcLook(const domain::entity::MapNpcInstance& n);
    void broadcastNearDelta(
        int mapId, int tileX, int tileY, int alsoX, int alsoY,
        const protocol::ServerPacket& full, const protocol::ServerPacket& compact,
        const std::string& alwaysTo = "",
        const std::function<bool(const domain::entity::CharacterState&)>& exclude = {}
    );
    static bool freeFlightAdvanced(const domain::entity::MapProjectile& a, const domain::entity::MapProjectile& b);
    void syncViewerArea(const domain::entity::CharacterState& character);
    void broadcastToAll(const protocol::ServerPacket& packet);

    // CoordinatorEvents.cpp
    static std::set<size_t> supersededPlayerBroadcasts(const std::vector<domain::sim::WorldSimulationEvent>& events);
    bool capAllows(const domain::entity::CharacterState& viewer, const std::string& otherId) const;
    void refreshVisiblePlayers();
    void queueMove(const std::string& viewerId, const protocol::ServerPacket& compact);
    void flushMoves();
    void sendQuestGuides(const domain::entity::CharacterState& character, bool force = false);
    void dispatchEvents(const std::vector<domain::sim::WorldSimulationEvent>& events);

    // CoordinatorPackets.cpp
    std::optional<std::string> lookupPasswordHash(const std::string& username);
    bool admit(ClientSession* session, const protocol::ClientPacket& packet);
    void handleClientPacketLocked(ClientSession* session, const protocol::ClientPacket& packet, const CredentialCheck* check);
    void applyClientPacket(ClientSession* session, const protocol::ClientPacket& packet, const CredentialCheck* check);
    void handleAuthenticatedPacket(ClientSession* session, const std::string& charId, const protocol::ClientPacket& packet);
    void openScriptWindow(const std::string& characterId, const domain::script::ScriptWindow& window);
    bool supportsPluginUi(const std::string& characterId) const;
    bool acceptEdit(
        ClientSession* session,
        domain::validation::ContentCollection collection,
        int id,
        std::string_view action,
        const std::function<domain::validation::ContentCatalog(domain::validation::ContentCatalog)>& withCandidate
    );

    // CoordinatorSocial.cpp
    void handleChat(ClientSession* session, const std::string& charId, const protocol::client_pkt::SendChat& pkt);
    void handlePartyAction(const std::string& charId, const protocol::client_pkt::PartyAction& pkt);
    static int guildRank(std::string_view rank) noexcept;
    std::vector<protocol::GuildMemberEntry> guildRoster(const domain::entity::GuildDocument& guild) const;
    void saveGuild(const domain::entity::GuildDocument& guild);
    void pushGuild(const domain::entity::GuildDocument& guild);
    void setGuildMembership(const std::string& characterId, const std::optional<std::string>& guildId, const std::string& rank);
    void announceGuildOnLogin(ClientSession* session, const domain::entity::CharacterState& character);
    void handleGuildAction(const std::string& charId, const protocol::client_pkt::GuildAction& pkt);
    bool isIgnoredBy(const std::string& recipientId, const domain::entity::CharacterState& sender) const;
    void deliverChat(const std::string& recipientId, const domain::entity::CharacterState& sender, const protocol::ServerPacket& packet);
    void sendIgnoreList(const std::string& characterId);
    void changeIgnore(const std::string& charId, const std::string& name, bool add);
    void handleIgnoreAction(const std::string& charId, const protocol::client_pkt::IgnoreAction& pkt);
    bool handleIgnoreCommand(ClientSession* session, const std::string& charId, const std::string& line);
    std::vector<protocol::FriendEntry> friendEntries(const domain::entity::CharacterState& owner) const;
    void sendFriends(const std::string& characterId);
    void notifyFriendWatchers(const std::string& name, bool online, const std::string& exceptId);
    void announceFriendsOnLogin(ClientSession* session, const domain::entity::CharacterState& character);
    void handleFriendAction(const std::string& charId, const protocol::client_pkt::FriendAction& pkt);

    // CoordinatorEconomyMail.cpp
    void sendMarket(const std::string& characterId);
    void postMarketMail(const std::string& recipientId, const std::string& subject, const std::string& body, const domain::item::ItemStack& attached);
    void postScriptMail(const domain::sim::ev::ScriptMailRequested& ev);
    void expireMarketListings();
    void handleMarketAction(const std::string& charId, const protocol::client_pkt::MarketAction& pkt);
    protocol::ExploredMapInfo exploredInfo(const domain::map::MapDefinition& map, const domain::explore::ExploredMap& explored) const;
    void announceExplorationOnLogin(ClientSession* session, const domain::entity::CharacterState& character);
    void sendWorldMapDetail(ClientSession* session);
    void updateExploration();
    void sendInbox(const std::string& characterId);
    void announceMailOnLogin(ClientSession* session, const std::string& characterId);
    void handleSendMail(const std::string& charId, const protocol::client_pkt::SendMail& pkt);
    void handleMailAction(const std::string& charId, const protocol::client_pkt::MailAction& pkt);
    void handleTradeAction(const std::string& charId, const protocol::client_pkt::TradeAction& pkt);

    // CoordinatorCommands.cpp
    void sendSystemMessage(ClientSession* session, const std::string& text) const;
    bool handleIpCommand(ClientSession* session, const std::string& charId, const std::string& line);
    bool handleServerCommand(ClientSession* session, const std::string& charId, const std::string& line);
    bool handleUnstuckCommand(ClientSession* session, const std::string& charId, const std::string& line);
    bool handleWhisperCommand(ClientSession* session, const std::string& charId, const std::string& line);
    bool handleTipsCommand(ClientSession* session, const std::string& charId, const std::string& line);
    std::optional<domain::chat::RolePlayLine> rolePlayCommandOf(const std::string& line) const;
    static protocol::ChatChannel channelFor(domain::chat::ChatStyle style) noexcept;
    bool handleRolePlayCommand(ClientSession* session, const std::string& charId, const std::string& line);
    bool refuseIfMuted(ClientSession* session, const domain::entity::CharacterState& sender);
    void deliverSpeech(ClientSession* session, const domain::entity::CharacterState& sender, const domain::chat::RolePlayLine& line);
    std::optional<std::string> banMessage(const domain::entity::AccountDocument& account);
    void recordTick(int64_t startedNanos);
    std::optional<ModTarget> findModTarget(const std::string& name) const;
    void disconnectWithReason(const std::string& characterId, const std::string& text);
    bool handleModerationCommand(ClientSession* session, const std::string& charId, const std::string& line);
    bool handlePluginCommand(ClientSession* session, const std::string& charId, const std::string& line);

    // CoordinatorContentReload.cpp
    void handleSaveGame(ClientSession* session, const std::string& charId, const domain::game::GameDefinition& game);
    void handleSetModules(ClientSession* session, const std::string& charId, const std::vector<std::string>& disabled);
    void publishReloadStatus(const ContentReloadResult* result = nullptr, const std::vector<domain::validation::RejectedDocument>& rejected = {});
    bool isLiveSwappableGameChange(const domain::game::GameDefinition& current, const domain::game::GameDefinition& updated) const;
    void handleReloadCommand(ClientSession* session, const std::string& charId);

    // CoordinatorAdminAccounts.cpp & CoordinatorAdminWorld.cpp helpers
    std::optional<domain::entity::AccountDocument> accountByName(const std::string& name) const;
    domain::entity::CharacterState* onlinePlayerByName(const std::string& name);
    static std::optional<domain::validation::ContentCollection> collectionNamed(const std::optional<std::string>& name);
    std::filesystem::path contentFile(domain::validation::ContentCollection col, int id) const;
    admin::AdminMapPatchResult applyMapPatch(
        const domain::map::MapPatch& patch,
        bool dryRun,
        const std::string& actor,
        bool recordUndo
    );

    // Fields
    mutable std::recursive_mutex mu_;
    persistence::MorganaDataStore& dataStore_;
    std::unique_ptr<domain::sim::WorldSimulation> sim_;
    std::shared_ptr<EventHookRegistry> hookRegistry_;
    OwnerPolicy ownerPolicy_;
    std::function<int64_t()> wallClockMillis_;
    persistence::SessionConfig sessionConfig_;
    domain::chat::RolePlayChatSettings rolePlayChat_;
    ModerationService moderation_;
    TipService tips_;
    ResumeTokens resumeTokens_;
    PacketLimiter limiter_;
    TickProfiler tickProfiler_;
    AsyncPersistenceWriter persistenceWriter_;

    std::atomic<ConnectionGate*> connectionGate_{nullptr};
    std::atomic<DevTickets*> devTickets_{nullptr};
    std::shared_ptr<const GameAssets> gameAssets_;
    std::optional<std::string> assetBaseUrl_;
    WikiBuilderFn wikiBuilder_;
    std::optional<LuaPluginDiscovery> luaPlugins_;

    domain::script::ScriptHealthStatus lastScriptHealth_{true, {}, std::nullopt};
    std::optional<std::string> lastReportedScriptError_;
    std::unique_ptr<domain::replay::InputRecorder> recorder_;

    std::map<std::string, int> authFailures_;
    std::map<std::string, ClientSession*> sessionsById_;
    std::map<std::string, ClientSession*> sessionByCharacterId_;
    std::map<std::string, MoveInputQueue> moveQueues_;
    std::map<std::string, std::set<std::string>> clientCapabilitiesBySession_;
    std::map<std::string, std::string> pendingAccountBySession_;
    std::map<std::string, std::map<int, int>> mapRevisionsSent_;
    std::map<std::string, int64_t> ghostRemoveAtTick_;

    SeamViews seamViews_;

    std::map<std::string, std::map<std::string, protocol::PluginWindowDto>> pluginWindows_;
    std::map<std::string, std::map<std::string, std::string>> scriptWindowHooks_;
    std::map<std::string, int64_t> lastUnstuckAtMs_;
    std::map<std::string, std::string> lastWhisperFrom_;
    std::map<std::string, std::string> pendingGuildInvites_;

    int64_t startedAtMillis_ = 0;
    double tickAvgMicros_ = 0.0;
    int64_t tickMaxMicros_ = 0;
    std::deque<admin::AdminMetricSample> metricSamples_;
    std::deque<admin::AdminErrorEntry> recentAdminErrors_;
    std::map<std::string, std::pair<domain::sim::WorldSnapshot, int64_t>> simSnapshots_;
    std::deque<AppliedMapPatch> appliedMapPatches_;
    int64_t mapPatchCounter_ = 0;

    std::optional<ContentReloadResult> lastContentResult_;
    std::vector<domain::validation::RejectedDocument> lastRejected_;
    std::vector<std::string> lastAssetsUpdated_;
    std::vector<std::string> lastAssetErrors_;
    bool gameJsonChanged_ = false;

    std::map<std::string, std::vector<uint8_t>> wikiCache_;
    int64_t wikiBuiltAtMs_ = 0;

    std::map<std::string, domain::entity::ExplorationDocument> exploration_;
    std::optional<AreaOfInterest> areaOfInterest_;
    std::map<std::string, std::set<std::string>> visiblePlayers_;
    std::map<std::string, std::string> spectating_;
    std::map<std::string, std::pair<int, int>> lastEntityTile_;
    std::map<std::string, domain::entity::MapNpcInstance> lastNpcSent_;
    std::map<std::string, protocol::PublicPlayerSnapshot> lastPlayerSent_;
    std::map<std::string, std::map<std::string, protocol::ServerPacket>> pendingMoves_;
    std::map<int, std::vector<domain::entity::MapProjectile>> lastProjectilesSent_;
    std::map<std::string, std::tuple<int, int, int>> viewerAreas_;
    std::map<std::string, std::set<std::string>> revealedConditionalNpcs_;
    std::map<std::string, std::set<std::string>> losVisibleEntities_;
    std::map<std::string, int> questGuideKeys_;
};

} // namespace morgana::server
