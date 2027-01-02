#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/access/AccessLevel.hpp"
#include "morgana/domain/validation/ContentCatalogs.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/ReloadStatusFile.hpp"

#include <algorithm>
#include <fstream>
#include <set>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;

template <typename T>
bool jsonDifferent(const T& a, const T& b) {
    return schema::toJson(a) != schema::toJson(b);
}

template <typename T>
void syncCollection(const char* label, std::map<int, T>& live, const std::map<int, T>& incoming, std::vector<std::string>& changed) {
    std::set<int> keys;
    for (const auto& [k, _] : live) keys.insert(k);
    for (const auto& [k, _] : incoming) keys.insert(k);
    for (int id : keys) {
        auto lit = live.find(id);
        auto iit = incoming.find(id);
        if (iit == incoming.end()) {
            live.erase(lit);
            changed.push_back(std::string(label) + "#" + std::to_string(id) + " removed");
        } else if (lit == live.end() || jsonDifferent(lit->second, iit->second)) {
            live[id] = iit->second;
            changed.push_back(std::string(label) + "#" + std::to_string(id));
        }
    }
}

std::vector<uint8_t> readAllBytes(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

} // namespace

void MorganaWorldCoordinator::handleSaveGame(
    ClientSession* session,
    const std::string& charId,
    const game::GameDefinition& gameDef
) {
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return;
    if (!access::hasPermission(pit->second.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE)) {
        sendSystemMessage(session, "Save rejected for game rules: changing the game's rules needs server maintenance rights.");
        return;
    }
    const auto issues = persistence::GameDefinitionLoader::issues(gameDef);
    if (!issues.empty()) {
        std::string msg;
        const size_t cap = std::min<size_t>(3, issues.size());
        for (size_t i = 0; i < cap; ++i) {
            if (i) msg += "; ";
            msg += issues[i].pointer + ": " + issues[i].message;
        }
        if (issues.size() > 3) msg += " (+" + std::to_string(issues.size() - 3) + " more)";
        sendSystemMessage(session, "Save rejected for game rules: " + msg);
        return;
    }
    const auto report = validation::ContentValidator::validate(validation::toContentCatalog(*sim_), gameDef);
    if (!report.isValid()) {
        const auto errs = report.errors();
        std::string shown;
        for (size_t i = 0; i < std::min<size_t>(3, errs.size()); ++i) {
            if (i) shown += "; ";
            shown += std::string(validation::contentCollectionDirectory(errs[i].collection)) +
                     " #" + std::to_string(errs[i].id) + ": " + errs[i].message;
        }
        sendSystemMessage(session, "Save rejected for game rules: existing content would break (" +
            std::to_string(errs.size()) + " problem(s)): " + shown);
        return;
    }
    std::filesystem::path dir = dataStore_.gameDir();
    if (!std::filesystem::exists(persistence::GameDefinitionLoader::fileIn(dir)) &&
        std::filesystem::exists(persistence::GameDefinitionLoader::fileIn(dataStore_.rootDir()))) {
        dir = dataStore_.rootDir();
    }
    std::filesystem::create_directories(dir);
    const auto file = persistence::GameDefinitionLoader::fileIn(dir);
    const std::string encoded = persistence::GameDefinitionLoader::encode(gameDef);
    persistence::detail::atomicWriteText(file, encoded);

    if (isLiveSwappableGameChange(sim_->game.definition(), gameDef)) {
        auto compiled = persistence::GameDefinitionLoader::compile(file, encoded);
        if (recorder_) recorder_->markGap("game rules hot-reloaded");
        sim_->hotSwapGameRules(std::move(compiled));
        gameJsonChanged_ = false;
        publishReloadStatus();
        sendSystemMessage(session, std::string("Game rules saved to ") + persistence::GameDefinitionLoader::kFileName + " and applied live.");
    } else {
        if (recorder_) recorder_->markGap("game rules saved");
        gameJsonChanged_ = !(gameDef == sim_->game.definition());
        publishReloadStatus();
        sendSystemMessage(session, std::string("Game rules saved to ") + persistence::GameDefinitionLoader::kFileName + ". They take effect after the server restarts.");
    }
}

void MorganaWorldCoordinator::handleSetModules(
    ClientSession* session,
    const std::string& charId,
    const std::vector<std::string>& disabled
) {
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return;
    if (!access::hasPermission(pit->second.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE)) {
        sendSystemMessage(session, "Save rejected for systems: switching systems on or off needs server maintenance rights.");
        return;
    }
    std::string unknown;
    for (const auto& k : disabled) {
        if (!sim::optionalModuleFromConfigKey(k).has_value()) {
            if (!unknown.empty()) unknown += ", ";
            unknown += k;
        }
    }
    if (!unknown.empty()) {
        sendSystemMessage(session, "Save rejected for systems: unknown system(s) " + unknown + ".");
        return;
    }
    const std::set<std::string> disabledSet(disabled.begin(), disabled.end());
    auto cfg = persistence::ServerConfig::load(dataStore_.rootDir());
    std::map<std::string, bool> nextModules;
    for (const auto& [k, v] : cfg.modules) {
        if (!sim::optionalModuleFromConfigKey(k).has_value()) nextModules[k] = v;
    }
    for (const auto& info : sim::allOptionalModules()) {
        const std::string key(info.configKey);
        nextModules[key] = !disabledSet.contains(key);
    }
    cfg.modules = std::move(nextModules);
    persistence::ServerConfig::save(dataStore_.rootDir(), cfg);
    sim_->modules = cfg.moduleFlags();
    if (recorder_) recorder_->markGap("optional systems changed");
    if (disabledSet.empty()) {
        sendSystemMessage(session, std::string("Systems saved to ") + persistence::ServerConfig::kFileName + ": all on.");
    } else {
        std::string offList;
        for (const auto& k : disabledSet) { if (!offList.empty()) offList += ", "; offList += k; }
        sendSystemMessage(session, std::string("Systems saved to ") + persistence::ServerConfig::kFileName + ": off: " + offList + ".");
    }
}

void MorganaWorldCoordinator::publishReloadStatus(
    const ContentReloadResult* result,
    const std::vector<validation::RejectedDocument>& rejected
) {
    if (result) {
        lastContentResult_ = *result;
        lastRejected_ = rejected;
    }
    ReloadStatus st;
    st.atMillis = wallClockMillis_();
    st.applied = lastContentResult_.has_value() ? lastContentResult_->applied : true;
    st.summary = lastContentResult_.has_value() ? lastContentResult_->summary : "No content reload yet.";
    if (lastContentResult_.has_value()) {
        st.changed = lastContentResult_->changed;
        st.warnings = lastContentResult_->report.warnings();
    }
    st.rejected = lastRejected_;
    st.assetsUpdated = lastAssetsUpdated_;
    st.assetErrors = lastAssetErrors_;
    st.restartRequired = gameJsonChanged_;
    ReloadStatusFile::write(dataStore_.gameDir(), st);
}

std::vector<std::string> MorganaWorldCoordinator::refreshAssets() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (recorder_) recorder_->markGap("game art refreshed");
    auto fresh = std::make_shared<GameAssets>(GameAssets::scan(
        dataStore_.gameDir(),
        sim_->game.definition().id,
        "1.0.0",
        sim_->game.definition().sprites,
        sim_->game.definition().tileArtSize
    ));
    const auto& before = gameAssets_->manifest.assets;
    std::vector<realms::AssetManifestEntry> changed;
    for (const auto& [path, entry] : fresh->manifest.assets) {
        auto bit = before.find(path);
        if (bit == before.end() || bit->second.sha256 != entry.sha256) {
            changed.push_back(entry);
        }
    }
    gameAssets_ = fresh;
    std::vector<std::string> sent;
    for (const auto& entry : changed) {
        const auto file = fresh->fileFor(entry.path);
        if (!file.has_value()) continue;
        std::vector<uint8_t> bytes;
        try {
            bytes = readAllBytes(*file);
        } catch (...) {
            continue;
        }
        const std::string encoded = Base64Codec::encode(bytes);
        for (const auto& [_, target] : sessionByCharacterId_) {
            if (!target) continue;
            auto cit = clientCapabilitiesBySession_.find(target->sessionId());
            const bool artV2 = (cit != clientCapabilitiesBySession_.end() && cit->second.contains(std::string(ProtocolCapabilities::kArtV2)));
            if (artV2 || entry.kind == realms::AssetKind::TILESET || entry.kind == realms::AssetKind::SPRITE) {
                target->send(server_pkt::GameArtUpdated{entry, fresh->manifestFor(artV2), encoded});
            }
        }
        sent.push_back(entry.path);
    }
    lastAssetsUpdated_ = sent;
    lastAssetErrors_ = fresh->errors;
    publishReloadStatus();
    return sent;
}

bool MorganaWorldCoordinator::isLiveSwappableGameChange(
    const game::GameDefinition& current,
    const game::GameDefinition& updated
) const {
    auto copy = updated;
    copy.tuning = current.tuning;
    copy.farming = current.farming;
    copy.worldObjects = current.worldObjects;
    copy.hud = current.hud;
    copy.ui = current.ui;
    return copy == current;
}

bool MorganaWorldCoordinator::noteGameFileChanged() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    try {
        auto onDisk = persistence::GameDefinitionLoader::loadFor(dataStore_.gameDir(), dataStore_.rootDir());
        if (onDisk.definition() == sim_->game.definition()) {
            gameJsonChanged_ = false;
            publishReloadStatus();
            return false;
        }
        if (isLiveSwappableGameChange(sim_->game.definition(), onDisk.definition())) {
            if (recorder_) recorder_->markGap("game rules hot-reloaded");
            sim_->hotSwapGameRules(std::move(onDisk));
            gameJsonChanged_ = false;
            publishReloadStatus();
            return false;
        }
        gameJsonChanged_ = true;
        publishReloadStatus();
        return true;
    } catch (...) {
        return false;
    }
}

void MorganaWorldCoordinator::handleReloadCommand(ClientSession* session, const std::string& charId) {
    auto pit = sim_->players.find(charId);
    if (pit == sim_->players.end()) return;
    if (!access::hasPermission(pit->second.accessLevel, access::PermissionFlag::SERVER_MAINTENANCE)) return;
    const auto result = reloadContent();
    sendSystemMessage(session, result.summary);
    const auto errs = result.report.errors();
    for (size_t i = 0; i < std::min<size_t>(5, errs.size()); ++i) {
        sendSystemMessage(session, std::string(validation::contentCollectionDirectory(errs[i].collection)) +
            " #" + std::to_string(errs[i].id) + ": " + errs[i].message);
    }
}

ContentReloadResult MorganaWorldCoordinator::reloadContent() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (recorder_) recorder_->markGap("content hot reload");
    const auto loaded = persistence::ContentLoader::load(dataStore_.contentDir());
    const auto liveCatalog = validation::toContentCatalog(*sim_);
    const auto salvage = validation::ContentSalvage::salvage(
        loaded.catalog, loaded.fileIssues, liveCatalog, sim_->game.definition()
    );
    if (!salvage.applicable) {
        ContentReloadResult res;
        res.applied = false;
        res.report = salvage.report;
        res.summary = "Reload rejected: " + std::to_string(salvage.report.errors().size()) +
                      " error(s) that could not be set aside; live world unchanged.";
        publishReloadStatus(&res, salvage.rejected);
        return res;
    }

    std::vector<std::string> changed;
    const auto& c = salvage.catalog;
    syncCollection("class", sim_->classes, c.classes, changed);
    syncCollection("item", sim_->items, c.items, changed);
    syncCollection("npc", sim_->npcs, c.npcs, changed);
    syncCollection("spell", sim_->spells, c.spells, changed);
    syncCollection("shop", sim_->shops, c.shops, changed);
    syncCollection("resource", sim_->resources, c.resources, changed);
    syncCollection("recipe", sim_->recipes, c.recipes, changed);
    syncCollection("quest", sim_->quests, c.quests, changed);
    syncCollection("event", sim_->events, c.events, changed);
    syncCollection("commonEvent", sim_->commonEvents, c.commonEvents, changed);
    syncCollection("animation", sim_->animations, c.animations, changed);
    syncCollection("actionSkill", sim_->actionSkills, c.actionSkills, changed);
    syncCollection("weaponSet", sim_->weaponSets, c.weaponSets, changed);
    syncCollection("tileset", sim_->tilesets, c.tilesets, changed);

    if (sim_->scripts) sim_->scripts->reset();
    loadScripts();

    std::vector<sim::WorldSimulationEvent> events;
    if (!changed.empty()) {
        events.push_back(sim::ev::ContentCatalogHotSwapped{"Content reloaded: " + std::to_string(changed.size()) + " definition(s) changed."});
    }
    for (const auto& [_, map] : c.maps) {
        const auto live = sim_->authoredMap(map.id);
        if (live.has_value()) {
            auto lCopy = *live; lCopy.revision = 0;
            auto mCopy = map; mCopy.revision = 0;
            if (lCopy == mCopy) continue;
        }
        auto bumped = map;
        bumped.revision = std::max(bumped.revision, (live.has_value() ? live->revision : 0) + 1);
        sim_->registerMap(bumped);
        changed.push_back("map#" + std::to_string(map.id));
        events.push_back(sim::ev::MapHotSwapped{bumped});
        auto settled = sim_->settlePlayersOn(map.id);
        events.insert(events.end(), settled.begin(), settled.end());
    }
    if (!c.maps.empty()) {
        std::vector<int> ids;
        for (const auto& [id, _] : sim_->maps) {
            if (!c.maps.contains(id)) ids.push_back(id);
        }
        for (int id : ids) {
            if (sim_->unloadContentMap(id, events)) changed.push_back("map#" + std::to_string(id) + " removed");
        }
    }
    dispatchEvents(events);

    const size_t warnCount = salvage.report.warnings().size();
    const std::string warnings = warnCount > 0 ? (" (" + std::to_string(warnCount) + " warning(s))") : "";
    const std::string left = !salvage.rejected.empty()
        ? ("; " + std::to_string(salvage.rejected.size()) + " file(s) kept as they were because of errors")
        : "";
    ContentReloadResult res;
    res.applied = true;
    res.changed = std::move(changed);
    res.report = salvage.report;
    res.summary = "Content reloaded: " + std::to_string(res.changed.size()) + " change(s)" + warnings + left + ".";
    publishReloadStatus(&res, salvage.rejected);
    return res;
}

} // namespace morgana::server
