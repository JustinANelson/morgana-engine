#include "morgana/server/GameWiki.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/sim/EventAdminOps.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/SystemScheduleCalendar.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/script/LuaScriptRuntime.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <bcrypt.h>
#endif

namespace morgana::server {

namespace {

std::unique_ptr<domain::sim::WorldSimulation> buildDefaultSim(persistence::MorganaDataStore& store) {
    auto game = persistence::GameDefinitionLoader::loadFor(store.gameDir(), store.rootDir());
    auto scripts = std::make_unique<script::LuaScriptRuntime>();
    return std::make_unique<domain::sim::WorldSimulation>(
        std::make_unique<domain::sim::SeededRandomSource>(domain::sim::WorldSimulation::kDefaultSeed),
        std::move(game),
        std::move(scripts)
    );
}

void fillRandomBytes(uint8_t* dst, size_t len) {
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, dst, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0) {
        return;
    }
#else
    std::ifstream ur("/dev/urandom", std::ios::binary);
    if (ur && ur.read(reinterpret_cast<char*>(dst), static_cast<std::streamsize>(len))) {
        return;
    }
#endif
    const uint64_t seed = static_cast<uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count()
    );
    uint64_t x = seed ^ 0x9e3779b97f4a7c15ULL;
    for (size_t i = 0; i < len; ++i) {
        x ^= x >> 12;
        x ^= x << 25;
        x ^= x >> 27;
        dst[i] = static_cast<uint8_t>((x * 0x2545F4914F6CDD1DULL) >> 56);
    }
}

persistence::ServerConfig loadCfgSafe(const std::filesystem::path& rootDir) {
    return persistence::ServerConfig::load(rootDir);
}

std::optional<AreaOfInterest> buildAoi(const persistence::ServerConfig& cfg) {
    if (!cfg.areaOfInterest.has_value() || !cfg.areaOfInterest->enabled) return std::nullopt;
    const auto& a = *cfg.areaOfInterest;
    return AreaOfInterest(a.cellTiles, a.radiusCells, a.maxVisiblePlayers);
}

PacketLimitSettings resolvePacketLimits(const persistence::ServerConfig& cfg, const std::optional<PacketLimitSettings>& overrideSettings) {
    if (overrideSettings.has_value()) return *overrideSettings;
    if (cfg.limits.has_value()) return PacketLimitSettings{cfg.limits->enabled, cfg.limits->scale};
    return PacketLimitSettings{};
}

} // namespace

std::string MorganaWorldCoordinator::randomHex(size_t hexChars) {
    const size_t nBytes = (hexChars + 1) / 2;
    std::vector<uint8_t> buf(nBytes, 0);
    fillRandomBytes(buf.data(), buf.size());
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(nBytes * 2);
    for (uint8_t b : buf) {
        out.push_back(kHex[(b >> 4) & 0xF]);
        out.push_back(kHex[b & 0xF]);
    }
    out.resize(hexChars);
    return out;
}

int64_t MorganaWorldCoordinator::systemNowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

MorganaWorldCoordinator::MorganaWorldCoordinator(
    persistence::MorganaDataStore& dataStore,
    std::unique_ptr<domain::sim::WorldSimulation> sim
) : MorganaWorldCoordinator(dataStore, std::move(sim), Options{}) {}

MorganaWorldCoordinator::MorganaWorldCoordinator(
    persistence::MorganaDataStore& dataStore,
    std::unique_ptr<domain::sim::WorldSimulation> sim,
    Options options
) : dataStore_(dataStore),
    sim_(sim ? std::move(sim) : buildDefaultSim(dataStore_)),
    hookRegistry_(options.hookRegistry ? std::move(options.hookRegistry) : std::make_shared<EventHookRegistry>()),
    ownerPolicy_(options.ownerPolicy.has_value() ? std::move(*options.ownerPolicy) : OwnerPolicy(dataStore_.rootDir())),
    wallClockMillis_(options.wallClockMillis ? std::move(options.wallClockMillis) : std::function<int64_t()>(systemNowMillis)),
    sessionConfig_(loadCfgSafe(dataStore_.rootDir()).session.value_or(persistence::SessionConfig{})),
    rolePlayChat_(loadCfgSafe(dataStore_.rootDir()).roleplay.value_or(persistence::RolePlayConfig{}).toSettings()),
    moderation_(dataStore_.rootDir(), [this]() { return wallClockMillis_(); }),
    tips_(dataStore_.accounts, *sim_, [this](const std::string& charId, const protocol::ServerPacket& pkt) -> bool {
        auto it = sessionByCharacterId_.find(charId);
        if (it == sessionByCharacterId_.end() || !it->second) return false;
        auto cit = clientCapabilitiesBySession_.find(it->second->sessionId());
        if (cit == clientCapabilitiesBySession_.end() || !cit->second.contains(std::string(protocol::ProtocolCapabilities::kTips))) {
            return false;
        }
        it->second->send(pkt);
        return true;
    }),
    resumeTokens_(static_cast<int64_t>(sessionConfig_.graceMinutes) * 60'000LL),
    limiter_(
        resolvePacketLimits(loadCfgSafe(dataStore_.rootDir()), options.packetLimits),
        std::max(1.0, static_cast<double>(sim_->game.definition().tickRateHz()) / 20.0),
        [this]() { return sim_->currentTick * static_cast<int64_t>(sim_->game.definition().tickDeltaMs()); }
    ),
    persistenceWriter_(dataStore_),
    gameAssets_(std::make_shared<GameAssets>(GameAssets::scan(
        dataStore_.gameDir(),
        sim_->game.definition().id,
        "1.0.0",
        sim_->game.definition().sprites,
        sim_->game.definition().tileArtSize
    ))),
    wikiBuilder_(options.wikiBuilder ? std::move(options.wikiBuilder)
        : WikiBuilderFn([](const domain::sim::WorldSimulation& s, const domain::validation::ContentCatalog& c) {
              return wiki::GameWiki(s.game, c).pages();
          })),
    seamViews_(*sim_, [this](const domain::entity::CharacterState& ch) { return toPublicSnapshot(ch); }),
    startedAtMillis_(wallClockMillis_()),
    areaOfInterest_(buildAoi(loadCfgSafe(dataStore_.rootDir()))) {
    if (options.pluginsDir.has_value()) {
        luaPlugins_ = LuaPluginLoader::discover(*options.pluginsDir);
    }

    const auto cfg = loadCfgSafe(dataStore_.rootDir());
    const auto serverState = dataStore_.loadServerState();
    sim_->worldEpochTicks = serverState.worldEpochTicks;
    for (const auto& [k, v] : serverState.worldSwitches) sim_->worldSwitches[k] = v;
    for (const auto& [k, v] : serverState.worldVariables) sim_->worldVariables[k] = v;
    for (const auto& [k, v] : serverState.worldStringVariables) sim_->worldStringVariables[k] = v;
    sim_->scheduleCalendar = &persistence::SystemScheduleCalendar::instance();
    sim_->scheduleCursorMillis = serverState.scheduleCursorMillis;
    for (const auto& [k, v] : serverState.scheduleLastFired) sim_->scheduleLastFired[k] = v;
    for (const auto& [k, v] : serverState.scheduleOneShots) sim_->scheduleOneShots[k] = v;

    if (dataStore_.gameDir() == dataStore_.rootDir()) {
        persistence::GameScaffolder::seedIfEmpty(dataStore_.world);
    }
    dataStore_.world.loadIntoSimulation(*sim_);
    sim_->loadWorldObjects(dataStore_.worldObjects.loadAll());
    sim_->loadHomes(dataStore_.homes.loadAll());
    for (const auto& g : dataStore_.social.guilds->findAll()) sim_->guilds[g.id] = g;
    sim_->modules = options.modules.has_value() ? *options.modules : cfg.moduleFlags();
    sim_->instanceSettings = cfg.instances.value_or(persistence::InstancesConfig{}).toSettings(tickRateHz());
    sim_->tickProfiler = [this](std::string_view section, const std::function<void()>& block) {
        tickProfiler_.measure(std::string(section), block);
    };
    if (auto* luaRt = dynamic_cast<script::LuaScriptRuntime*>(sim_->scripts.get())) {
        luaRt->hookProfiler = [this](std::string_view hook, const std::function<void()>& block) {
            tickProfiler_.measure(std::string(hook), block);
        };
    }
    loadScripts();
}

MorganaWorldCoordinator::~MorganaWorldCoordinator() {
    close();
}

int MorganaWorldCoordinator::onlineCount() const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    return static_cast<int>(sessionByCharacterId_.size());
}

std::set<std::string> MorganaWorldCoordinator::ghostCharacterIds() const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::set<std::string> out;
    for (const auto& [id, _] : ghostRemoveAtTick_) out.insert(id);
    return out;
}

domain::script::ScriptHealthStatus MorganaWorldCoordinator::lastScriptHealth() const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    return lastScriptHealth_;
}

void MorganaWorldCoordinator::setConnectionGate(ConnectionGate* gate) {
    connectionGate_.store(gate);
}

void MorganaWorldCoordinator::setDevTickets(DevTickets* tickets) {
    devTickets_.store(tickets);
}

void MorganaWorldCoordinator::setAssetBaseUrl(std::optional<std::string> url) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    assetBaseUrl_ = std::move(url);
}

std::shared_ptr<const GameAssets> MorganaWorldCoordinator::gameAssets() const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    return gameAssets_;
}

void MorganaWorldCoordinator::setWikiBuilder(WikiBuilderFn fn) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    wikiBuilder_ = std::move(fn);
    wikiCache_.clear();
}

void MorganaWorldCoordinator::setLuaPlugins(LuaPluginDiscovery discovery) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    luaPlugins_ = std::move(discovery);
}

void MorganaWorldCoordinator::loadScripts() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!sim_->scripts) return;
    std::vector<std::filesystem::path> dirs;
    dirs.push_back(dataStore_.gameDir() / "scripts");
    if (dataStore_.rootDir() != dataStore_.gameDir()) {
        dirs.push_back(dataStore_.rootDir() / "scripts");
    }
    auto worldView = sim_->delegates.makeScriptWorldView ? sim_->delegates.makeScriptWorldView(*sim_) : nullptr;
    if (!worldView) return;
    for (const auto& scriptsDir : dirs) {
        std::error_code ec;
        if (!std::filesystem::is_directory(scriptsDir, ec)) continue;
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(scriptsDir, ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".lua") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const auto& file : files) {
            const std::string rel = file.lexically_relative(scriptsDir).generic_string();
            if (!sim_->scripts->hasModule(rel)) {
                sim_->scripts->loadModule(rel, persistence::detail::readAllText(file), *worldView);
            }
        }
    }
}

void MorganaWorldCoordinator::startRecording(int64_t seed) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (recorder_) throw std::runtime_error("Already recording");
    if (sim_->currentTick != 0 || !sim_->players.empty()) {
        throw std::runtime_error("Recording must start before the first tick or login");
    }
    recorder_ = std::make_unique<domain::replay::InputRecorder>(*sim_, seed);
}

std::optional<domain::replay::ReplayLog> MorganaWorldCoordinator::stopRecording() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!recorder_) return std::nullopt;
    auto log = recorder_->finish();
    recorder_.reset();
    return log;
}

std::vector<domain::sim::WorldSimulationEvent> MorganaWorldCoordinator::runInput(const domain::replay::SimInput& input) {
    if (recorder_) return recorder_->apply(input);
    return domain::replay::applySimInput(*sim_, input);
}

bool MorganaWorldCoordinator::placeWorldObject(
    std::string_view kind, int mapId, int tileX, int tileY,
    std::optional<std::string> ownerCharacterId,
    std::optional<std::string> ownerGuildId,
    const std::map<std::string, std::string>& data
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    domain::replay::input::PlaceWorldObject inp;
    inp.kind = std::string(kind);
    inp.mapId = mapId;
    inp.tileX = tileX;
    inp.tileY = tileY;
    inp.ownerCharacterId = std::move(ownerCharacterId);
    inp.ownerGuildId = std::move(ownerGuildId);
    inp.data = data;
    auto events = runInput(inp);
    dispatchEvents(events);
    for (const auto& ev : events) {
        if (std::holds_alternative<domain::sim::ev::WorldObjectsChanged>(ev)) return true;
    }
    return false;
}

bool MorganaWorldCoordinator::removeWorldObject(std::string_view id, std::string_view reason) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto events = runInput(domain::replay::input::RemoveWorldObject{std::string(id), std::string(reason)});
    dispatchEvents(events);
    for (const auto& ev : events) {
        if (std::holds_alternative<domain::sim::ev::WorldObjectsChanged>(ev)) return true;
    }
    return false;
}

std::vector<domain::sim::WorldSimulationEvent> MorganaWorldCoordinator::applyScriptEffect(
    const domain::script::ScriptEffect& effect
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto events = runInput(domain::replay::input::ExecuteScriptEffect{effect});
    dispatchEvents(events);
    return events;
}

void MorganaWorldCoordinator::setPlayerState(const domain::entity::CharacterState& character) {
    runInput(domain::replay::input::SetPlayerState{character});
}

void MorganaWorldCoordinator::reportAbuse(ClientSession* session, std::string_view reason) {
    if (!session) return;
    auto addr = session->remoteAddress();
    if (!addr.has_value() || addr->empty()) return;
    if (auto* gate = connectionGate_.load()) gate->strike(*addr, reason);
}

void MorganaWorldCoordinator::disconnectBanned(const std::string& key) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::vector<ClientSession*> victims;
    for (const auto& [_, sess] : sessionsById_) {
        if (!sess) continue;
        auto addr = sess->remoteAddress();
        if (addr.has_value() && ConnectionGate::keyOf(*addr) == key) victims.push_back(sess);
    }
    for (auto* sess : victims) {
        sendSystemMessage(sess, "Your address has been temporarily banned for abusive behavior.");
        sess->close("IP ban");
    }
}

void MorganaWorldCoordinator::onSessionConnected(ClientSession* session) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!session) return;
    sessionsById_[session->sessionId()] = session;
}

bool MorganaWorldCoordinator::isSignedIn(const ClientSession* session) const {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!session) return false;
    return session->characterId().has_value() || pendingAccountBySession_.contains(session->sessionId());
}

void MorganaWorldCoordinator::onSessionDisconnected(ClientSession* session) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!session) return;
    const std::string sid = session->sessionId();
    sessionsById_.erase(sid);
    moveQueues_.erase(sid);
    clientCapabilitiesBySession_.erase(sid);
    pendingAccountBySession_.erase(sid);
    mapRevisionsSent_.erase(sid);
    authFailures_.erase(sid);
    limiter_.forget(sid);
    resumeTokens_.sessionEnded(sid);

    const auto charIdOpt = session->characterId();
    if (!charIdOpt.has_value()) return;
    const std::string charId = *charIdOpt;
    seamViews_.forget(charId);

    auto curIt = sessionByCharacterId_.find(charId);
    if (curIt == sessionByCharacterId_.end() || curIt->second != session) return;
    sessionByCharacterId_.erase(curIt);
    questGuideKeys_.erase(charId);
    viewerAreas_.erase(charId);
    visiblePlayers_.erase(charId);
    spectating_.erase(charId);
    revealedConditionalNpcs_.erase(charId);
    losVisibleEntities_.erase(charId);
    lastEntityTile_.erase("p:" + charId);
    lastPlayerSent_.erase(charId);
    tips_.forget(charId);
    pluginWindows_.erase(charId);
    scriptWindowHooks_.erase(charId);

    auto pit = sim_->players.find(charId);
    if (pit != sim_->players.end()) {
        const auto player = pit->second;
        persistenceWriter_.saveCharacterNow(player);
        const int64_t combatTicks = static_cast<int64_t>(sessionConfig_.combatLogSeconds) * tickRateHz();
        if (combatTicks > 0 && sim_->inPvpCombat(charId, combatTicks)) {
            ghostRemoveAtTick_[charId] = sim_->currentTick + combatTicks;
        } else {
            removeFromWorld(player);
        }
    }
}

void MorganaWorldCoordinator::removeFromWorld(const domain::entity::CharacterState& player) {
    auto pit = sim_->players.find(player.id);
    if (pit == sim_->players.end()) return;
    const auto live = pit->second;
    const auto events = runInput(domain::replay::input::RemovePlayer{live.id});
    domain::entity::CharacterState finalState = live;
    for (const auto& ev : events) {
        if (const auto* cu = std::get_if<domain::sim::ev::CharacterUpdated>(&ev)) {
            if (cu->character.id == live.id) finalState = cu->character;
        }
    }
    persistenceWriter_.saveCharacterNow(finalState);
    hookRegistry_->dispatchLogout(finalState, *sim_);
    notifyFriendWatchers(finalState.name, false, finalState.id);
    if (auto eit = exploration_.find(finalState.id); eit != exploration_.end()) {
        persistenceWriter_.saveExplorationNow(eit->second);
        exploration_.erase(eit);
    }
    dispatchEvents(events);
    broadcastToMap(live.position.mapId, protocol::server_pkt::PlayerLeftMap{live.id, live.position.mapId});
    if (finalState.position.mapId != live.position.mapId) {
        broadcastToMap(finalState.position.mapId, protocol::server_pkt::PlayerLeftMap{live.id, finalState.position.mapId});
    }
}

void MorganaWorldCoordinator::expireGhosts(bool all) {
    if (ghostRemoveAtTick_.empty()) return;
    std::vector<std::string> due;
    for (const auto& [id, until] : ghostRemoveAtTick_) {
        if (all || until <= sim_->currentTick) due.push_back(id);
    }
    for (const auto& id : due) {
        ghostRemoveAtTick_.erase(id);
        if (auto it = sim_->players.find(id); it != sim_->players.end()) {
            removeFromWorld(it->second);
        }
    }
}

void MorganaWorldCoordinator::stepServerTick(int deltaMs) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto startedNanos = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
    const int dt = (deltaMs > 0) ? deltaMs : tickDeltaMs();
    dispatchEvents(runInput(domain::replay::input::Tick{dt}));
    if (sim_->currentTick % CoordinatorConstants::kWallClockIntervalTicks == 0) reportWallClock();
    if (sim_->currentTick % CoordinatorConstants::kScriptHeartbeatIntervalTicks == 0) runScriptHeartbeat();
    applyQueuedMoves();
    expireGhosts();
    if (sim_->currentTick % SeamViews::kIntervalTicks == 0) sendSeamViews();

    if (sim_->currentTick % 200 == 0) {
        std::vector<domain::entity::CharacterState> online;
        online.reserve(sim_->players.size());
        for (const auto& [_, ch] : sim_->players) online.push_back(ch);
        persistenceWriter_.enqueueAutosave(online, currentServerStateSnapshot());
    }
    saveChangedWorldObjects(200);
    saveChangedHomes(200);
    if (sim_->currentTick % 1200 == 0) expireMarketListings();
    if (sim_->currentTick % 10 == 0) updateExploration();
    refreshVisiblePlayers();
    flushMoves();
    recordTick(startedNanos);
}

void MorganaWorldCoordinator::saveChangedWorldObjects(int64_t everyTicks, bool synchronous) {
    if (sim_->dirtyWorldObjectMaps.empty()) return;
    if (!synchronous && sim_->currentTick % everyTicks != 0) return;
    std::vector<int> dirty(sim_->dirtyWorldObjectMaps.begin(), sim_->dirtyWorldObjectMaps.end());
    for (int mapId : dirty) {
        if (domain::sim::MapInstances::isInstanceId(mapId)) continue;
        const auto snapshot = sim_->worldObjectsOn(mapId);
        if (synchronous) persistenceWriter_.saveWorldObjectsNow(mapId, snapshot);
        else persistenceWriter_.enqueueWorldObjects(mapId, snapshot);
    }
    sim_->dirtyWorldObjectMaps.clear();
}

void MorganaWorldCoordinator::saveChangedHomes(int64_t everyTicks, bool synchronous) {
    if (sim_->dirtyHomeOwners.empty()) return;
    if (!synchronous && sim_->currentTick % everyTicks != 0) return;
    std::vector<std::string> dirty(sim_->dirtyHomeOwners.begin(), sim_->dirtyHomeOwners.end());
    for (const auto& ownerId : dirty) {
        auto it = sim_->homes.find(ownerId);
        if (it == sim_->homes.end()) continue;
        if (synchronous) persistenceWriter_.saveHomeNow(it->second);
        else persistenceWriter_.enqueueHome(it->second);
    }
    sim_->dirtyHomeOwners.clear();
}

void MorganaWorldCoordinator::reportWallClock() {
    auto events = runInput(domain::replay::input::WallClock{wallClockMillis_()});
    if (events.empty()) return;
    dispatchEvents(events);
    for (const auto& ev : events) {
        if (std::holds_alternative<domain::sim::ev::ScheduleTriggered>(ev)) {
            saveServerState();
            break;
        }
    }
}

void MorganaWorldCoordinator::runScriptHeartbeat() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!sim_->scripts) return;
    const auto status = sim_->scripts->probeHealth();
    lastScriptHealth_ = status;
    if (!status.healthy) {
        const std::string reason = status.lastError.value_or("disabled");
        if (!lastReportedScriptError_.has_value() || *lastReportedScriptError_ != reason) {
            recordAdminError("script-heartbeat", reason);
            protocol::server_pkt::ChatBroadcast pkt;
            pkt.channel = protocol::ChatChannel::SYSTEM;
            pkt.senderName = "Server";
            pkt.message = "Server warning: script system degraded (" + reason + "). Some interactions may not work.";
            pkt.notice = protocol::NoticeKind::WARNING;
            pkt.showOverheadBubble = false;
            broadcastToAll(pkt);
            lastReportedScriptError_ = reason;
        }
    } else if (lastReportedScriptError_.has_value()) {
        protocol::server_pkt::ChatBroadcast pkt;
        pkt.channel = protocol::ChatChannel::SYSTEM;
        pkt.senderName = "Server";
        pkt.message = "Server notice: script system recovered.";
        pkt.notice = protocol::NoticeKind::GOOD;
        pkt.showOverheadBubble = false;
        broadcastToAll(pkt);
        lastReportedScriptError_.reset();
    }
}

void MorganaWorldCoordinator::applyQueuedMoves() {
    if (moveQueues_.empty()) return;
    std::vector<std::string> keys;
    keys.reserve(moveQueues_.size());
    for (const auto& [k, _] : moveQueues_) keys.push_back(k);
    for (const auto& sid : keys) {
        auto qit = moveQueues_.find(sid);
        if (qit == moveQueues_.end()) continue;
        const auto* head = qit->second.peek();
        if (!head) continue;
        auto sit = sessionsById_.find(sid);
        const auto charIdOpt = (sit != sessionsById_.end() && sit->second) ? sit->second->characterId() : std::nullopt;
        if (!charIdOpt.has_value() || !sim_->players.contains(*charIdOpt)) {
            qit->second.clear();
            continue;
        }
        const std::string charId = *charIdOpt;
        if (auto ready = qit->second.pollReady(sim_->moveAllowedNow(charId, head->mode)); ready.has_value()) {
            applyMove(charId, qit->second, *ready);
        }
    }
}

void MorganaWorldCoordinator::applyMove(
    const std::string& charId,
    MoveInputQueue& queue,
    const protocol::client_pkt::MoveInput& step
) {
    queue.markHandled(step);
    dispatchEvents(runInput(domain::replay::input::Move{charId, step.direction, step.mode, step.deltaPixelsX, step.deltaPixelsY}));
}

protocol::server_pkt::CharacterSync MorganaWorldCoordinator::characterSync(
    const domain::entity::CharacterState& character
) const {
    protocol::server_pkt::CharacterSync sync;
    sync.character = character;
    if (auto sit = sessionByCharacterId_.find(character.id); sit != sessionByCharacterId_.end() && sit->second) {
        if (auto qit = moveQueues_.find(sit->second->sessionId()); qit != moveQueues_.end()) {
            sync.ackMoveSeq = qit->second.lastHandledSeq();
        }
    }
    sync.xpToNext = sim_->game.xpToNext(character);
    return sync;
}

persistence::ServerState MorganaWorldCoordinator::currentServerStateSnapshot() const {
    persistence::ServerState st;
    st.worldEpochTicks = sim_->effectiveWorldTick();
    st.worldSwitches = sim_->worldSwitches;
    st.worldVariables = sim_->worldVariables;
    st.worldStringVariables = sim_->worldStringVariables;
    st.scheduleCursorMillis = sim_->scheduleCursorMillis;
    st.scheduleLastFired = sim_->scheduleLastFired;
    st.scheduleOneShots = sim_->scheduleOneShots;
    return st;
}

void MorganaWorldCoordinator::saveServerState() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    persistenceWriter_.saveServerStateNow(currentServerStateSnapshot());
}

void MorganaWorldCoordinator::flushPersistence() {
    persistenceWriter_.flush();
}

void MorganaWorldCoordinator::close() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    expireGhosts(true);
    saveChangedWorldObjects(0, true);
    saveChangedHomes(0, true);
    saveServerState();
    persistenceWriter_.close();
}

void MorganaWorldCoordinator::recordAdminError(std::string_view source, std::string_view message) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (recentAdminErrors_.size() >= 200) recentAdminErrors_.pop_front();
    admin::AdminErrorEntry e;
    e.atMillis = wallClockMillis_();
    e.source = std::string(source);
    e.message = std::string(message.substr(0, std::min<size_t>(message.size(), 500)));
    recentAdminErrors_.push_back(std::move(e));
}

} // namespace morgana::server
