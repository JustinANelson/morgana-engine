#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/domain/game/GameTimeAndFarming.hpp"
#include "morgana/domain/map/MapPatch.hpp"
#include "morgana/domain/map/MapSummary.hpp"
#include "morgana/domain/sim/SimExtensionHooks.hpp"
#include "morgana/domain/validation/ContentCatalogs.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <tuple>

namespace morgana::server {

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;
namespace fs = std::filesystem;

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string toUpper(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool eqIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string readTextFile(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void writeTextFile(const fs::path& p, std::string_view text) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string joinStrings(const std::vector<std::string>& vals, std::string_view sep) {
    std::string out;
    for (size_t i = 0; i < vals.size(); ++i) {
        if (i > 0) out += sep;
        out += vals[i];
    }
    return out;
}

std::string weatherName(map::WeatherType w) {
    switch (w) {
        case map::WeatherType::NONE: return "NONE";
        case map::WeatherType::RAIN: return "RAIN";
        case map::WeatherType::SNOW: return "SNOW";
        case map::WeatherType::FOG: return "FOG";
        case map::WeatherType::ASH: return "ASH";
    }
    return "NONE";
}

std::string clockPhaseLower(game::DayPhase p) {
    switch (p) {
        case game::DayPhase::DAWN: return "dawn";
        case game::DayPhase::DAY: return "day";
        case game::DayPhase::DUSK: return "dusk";
        case game::DayPhase::NIGHT: return "night";
    }
    return "day";
}

std::string questStatusName(event::QuestStatus s) {
    switch (s) {
        case event::QuestStatus::IN_PROGRESS: return "IN_PROGRESS";
        case event::QuestStatus::COMPLETED: return "COMPLETED";
    }
    return "IN_PROGRESS";
}

map::MapSummaryCatalog toMapSummaryCatalog(const validation::ContentCatalog& c) {
    return map::MapSummaryCatalog{c.maps, c.shops, c.resources, c.items, c.npcs, c.events, c.classes};
}

} // namespace

admin::AdminStatus MorganaWorldCoordinator::adminStatus() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    admin::AdminStatus s;
    s.serverTick = sim_->effectiveWorldTick();
    s.uptimeSeconds = (wallClockMillis_() - startedAtMillis_) / 1000LL;
    s.playersOnline = static_cast<int>(sessionByCharacterId_.size());
    s.accounts = dataStore_.accounts.documents().count();
    s.characters = dataStore_.characters.documents().count();
    s.maps = static_cast<int>(sim_->contentMaps().size());
    s.tickAvgMs = tickAvgMicros_ / 1000.0;
    s.tickMaxMs = static_cast<double>(tickMaxMicros_) / 1000.0;
    s.heapUsedMb = 0;
    s.heapMaxMb = 0;
    s.protocolVersion = kProtocolVersion;
    s.disabledModules = sim_->modules.disabledKeys();
    s.openReports = static_cast<int>(moderation_.openReports().size());
    s.activeBans = static_cast<int>(moderation_.activeList(SanctionKind::BAN).size());
    s.activeMutes = static_cast<int>(moderation_.activeList(SanctionKind::MUTE).size());
    return s;
}

std::vector<admin::AdminErrorEntry> MorganaWorldCoordinator::adminRecentErrors(int limit) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const size_t n = static_cast<size_t>(std::clamp(limit, 1, 200));
    const size_t start = recentAdminErrors_.size() > n ? (recentAdminErrors_.size() - n) : 0;
    return std::vector<admin::AdminErrorEntry>(recentAdminErrors_.begin() + static_cast<ptrdiff_t>(start), recentAdminErrors_.end());
}

admin::AdminWorldState MorganaWorldCoordinator::adminWorldState() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    admin::AdminWorldState st;
    st.worldTick = sim_->effectiveWorldTick();
    if (const auto c = sim_->clockNow(); c.has_value()) {
        st.clockText = c->clockText();
        st.day = c->day;
        st.dayOfSeason = c->dayOfSeason;
        st.season = c->seasonName;
        st.year = c->year;
        st.timeOfDayPermille = c->timeOfDayPermille;
        st.phase = clockPhaseLower(c->phase);
    }
    if (sim_->game.definition().worldFlags.has_value()) {
        for (const auto& f : sim_->game.definition().worldFlags->flags) {
            auto it = sim_->worldSwitches.find(f.id);
            st.flags[f.id] = (it != sim_->worldSwitches.end() && it->second);
        }
    }
    st.worldTextCount = static_cast<int>(sim_->worldStringVariables.size());
    return st;
}

admin::AdminResult MorganaWorldCoordinator::adminSetWorldFlag(
    const std::string& id,
    bool value,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (trim(id).empty()) return admin::AdminResult{false, "Flag id is required."};
    if (!sim_->game.definition().worldFlags.has_value() || !sim_->game.definition().worldFlags->flag(id)) {
        return admin::AdminResult{false, "Unknown world flag '" + id + "'."};
    }
    if (recorder_) recorder_->markGap("admin world flag");
    std::vector<sim::WorldSimulationEvent> events;
    bool changed = false;
    if (auto& fn = sim::simExtensionHooks().setWorldFlag) {
        changed = fn(*sim_, id, value, events);
    }
    if (!events.empty()) dispatchEvents(events);
    moderation_.audit(actor, "world_flag", id, value ? "on" : "off");
    const std::string vText = value ? "ON" : "OFF";
    return admin::AdminResult{true, changed
        ? ("Set world flag '" + id + "' to " + vText + ".")
        : ("World flag '" + id + "' was already " + vText + ".")};
}

std::map<std::string, std::string> MorganaWorldCoordinator::adminWorldText(const std::string& prefix) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::map<std::string, std::string> out;
    const bool filter = !trim(prefix).empty();
    for (const auto& [k, v] : sim_->worldStringVariables) {
        if (filter && k.compare(0, prefix.size(), prefix) != 0) continue;
        out[k] = v;
        if (out.size() >= 200) break;
    }
    return out;
}

admin::AdminResult MorganaWorldCoordinator::adminSetWorldText(
    const std::string& key,
    const std::string& value,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (trim(key).empty()) return admin::AdminResult{false, "Key is required."};
    if (value.empty()) {
        sim_->worldStringVariables.erase(key);
        moderation_.audit(actor, "world_text", key, "deleted");
        return admin::AdminResult{true, "Removed world_text '" + key + "'."};
    }
    sim_->worldStringVariables[key] = value;
    moderation_.audit(actor, "world_text", key, "set (" + std::to_string(value.size()) + " chars)");
    return admin::AdminResult{true, "Updated world_text '" + key + "'."};
}

admin::AdminResult MorganaWorldCoordinator::adminAdvanceTicks(int ticks, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (ticks < 1 || ticks > 5000) return admin::AdminResult{false, "ticks must be between 1 and 5000."};
    if (recorder_) recorder_->markGap("admin advance ticks");
    for (int i = 0; i < ticks; ++i) stepServerTick();
    moderation_.audit(actor, "advance_ticks", std::to_string(ticks), "tick=" + std::to_string(sim_->effectiveWorldTick()));
    std::string clockSuffix;
    if (const auto c = sim_->clockNow(); c.has_value()) {
        clockSuffix = " (" + c->clockText() + ", " + c->seasonName + " Day " + std::to_string(c->dayOfSeason) + ")";
    }
    return admin::AdminResult{true, "Advanced " + std::to_string(ticks) + " tick(s) to tick " +
        std::to_string(sim_->effectiveWorldTick()) + clockSuffix + "."};
}

std::vector<admin::AdminSnapshotInfo> MorganaWorldCoordinator::adminListSnapshots() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::vector<admin::AdminSnapshotInfo> out;
    out.reserve(simSnapshots_.size());
    for (const auto& [name, pair] : simSnapshots_) {
        out.push_back(admin::AdminSnapshotInfo{
            name, pair.first.worldEpochTicks + pair.first.currentTick, pair.second
        });
    }
    return out;
}

admin::AdminResult MorganaWorldCoordinator::adminCreateSnapshot(const std::string& name, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    static const std::regex kSnapName("[A-Za-z0-9._-]+");
    if (trim(name).empty() || name.size() > 64 || !std::regex_match(name, kSnapName)) {
        return admin::AdminResult{false, "Snapshot name must match [A-Za-z0-9._-]{1,64}."};
    }
    if (!simSnapshots_.contains(name) && simSnapshots_.size() >= 16) {
        return admin::AdminResult{false, "Snapshot limit reached (max 16). Overwrite an existing name."};
    }
    auto snap = sim_->captureSnapshot();
    const int64_t wt = snap.worldEpochTicks + snap.currentTick;
    simSnapshots_[name] = {std::move(snap), wallClockMillis_()};
    moderation_.audit(actor, "sim_snapshot", name, "tick=" + std::to_string(wt));
    return admin::AdminResult{true, "Saved snapshot '" + name + "' at tick " + std::to_string(wt) + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminRestoreSnapshot(const std::string& name, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto it = simSnapshots_.find(name);
    if (it == simSnapshots_.end()) return admin::AdminResult{false, "Unknown snapshot '" + name + "'."};
    if (recorder_) recorder_->markGap("admin restore snapshot " + name);
    sim_->restoreSnapshot(it->second.first);
    moderation_.audit(actor, "sim_restore", name, "tick=" + std::to_string(sim_->effectiveWorldTick()));
    return admin::AdminResult{true, "Restored snapshot '" + name + "' at tick " + std::to_string(sim_->effectiveWorldTick()) + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminSetWeather(
    int mapId,
    const std::string& weather,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!sim_->maps.contains(mapId)) return admin::AdminResult{false, "Unknown mapId " + std::to_string(mapId) + "."};
    const std::string normalized = toUpper(trim(weather));
    std::optional<map::WeatherType> parsed;
    if (normalized.empty() || normalized == "AUTO" || normalized == "CLEAR_OVERRIDE" || normalized == "DEFAULT") {
        parsed = std::nullopt;
    } else if (normalized == "CLEAR" || normalized == "NONE") {
        parsed = map::WeatherType::NONE;
    } else if (normalized == "RAIN") {
        parsed = map::WeatherType::RAIN;
    } else if (normalized == "SNOW") {
        parsed = map::WeatherType::SNOW;
    } else if (normalized == "FOG") {
        parsed = map::WeatherType::FOG;
    } else if (normalized == "ASH") {
        parsed = map::WeatherType::ASH;
    } else {
        return admin::AdminResult{false, "Unknown weather '" + weather + "'. Use AUTO, NONE, RAIN, SNOW, FOG, or ASH."};
    }
    if (recorder_) recorder_->markGap("admin weather override");
    sim_->setMapWeatherOverride(mapId, parsed);
    const std::string label = parsed.has_value() ? weatherName(*parsed) : "AUTO";
    moderation_.audit(actor, "set_weather", "map:" + std::to_string(mapId), label);
    return admin::AdminResult{true, "Map " + std::to_string(mapId) + " weather set to " + label + "."};
}

admin::AdminResult MorganaWorldCoordinator::adminSetClock(
    std::optional<int64_t> day,
    const std::optional<std::string>& season,
    std::optional<int> timeOfDayPermille,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (!sim_->game.definition().clock.has_value()) {
        return admin::AdminResult{false, "This game has no clock configured in game.json."};
    }
    const game::WorldClock clock(*sim_->game.definition().clock);
    const auto& def = clock.definition();
    const auto cur = clock.at(sim_->effectiveWorldTick());
    const int64_t dayLen = static_cast<int64_t>(def.dayLengthTicks);
    const int64_t perSeason = static_cast<int64_t>(def.daysPerSeason);
    const auto& seasons = def.seasons;

    int targetSeasonIdx = cur.seasonIndex;
    if (season.has_value() && !trim(*season).empty()) {
        int found = -1;
        for (size_t i = 0; i < seasons.size(); ++i) {
            if (eqIgnoreCase(seasons[i], *season)) { found = static_cast<int>(i); break; }
        }
        if (found < 0) {
            return admin::AdminResult{false, "Unknown season '" + *season + "'. Valid: " + joinStrings(seasons, ", ") + "."};
        }
        targetSeasonIdx = found;
    }

    int64_t targetDay = cur.day;
    if (day.has_value() && *day >= 0) {
        targetDay = *day;
    } else if (season.has_value() && !trim(*season).empty()) {
        targetDay = (cur.year * static_cast<int64_t>(seasons.size()) + static_cast<int64_t>(targetSeasonIdx)) *
                        perSeason +
                    static_cast<int64_t>(cur.dayOfSeason - 1);
    }
    const int targetPermille = std::clamp(timeOfDayPermille.value_or(cur.timeOfDayPermille), 0, 999);
    const int64_t startOffset = static_cast<int64_t>(def.startTimePermille) * dayLen / 1000LL;
    const int64_t targetAbsoluteTick = std::max<int64_t>(0, targetDay * dayLen + static_cast<int64_t>(targetPermille) * dayLen / 1000LL - startOffset);
    if (recorder_) recorder_->markGap("admin set clock");
    sim_->worldEpochTicks = std::max<int64_t>(0, targetAbsoluteTick - sim_->currentTick);
    const auto updated = clock.at(sim_->effectiveWorldTick());
    moderation_.audit(actor, "set_clock", updated.clockText(), updated.seasonName + " Day " + std::to_string(updated.dayOfSeason));
    return admin::AdminResult{true, "Clock set to " + updated.clockText() + " (" + updated.seasonName +
        " Day " + std::to_string(updated.dayOfSeason) + ", Year " + std::to_string(updated.year + 1) + ")."};
}

admin::AdminLuaEvalResult MorganaWorldCoordinator::adminEvalLua(
    const std::string& code,
    bool dryRun,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    admin::AdminLuaEvalResult out;
    out.dryRun = dryRun;
    if (trim(code).empty()) {
        out.error = "code is required.";
        return out;
    }
    if (code.size() > 16384) {
        out.error = "code exceeds 16 KB limit.";
        return out;
    }
    if (!dryRun && !devTickets_.load()) {
        out.error = "Non-dry-run Lua eval requires --dev-login / --agent mode.";
        return out;
    }
    if (!sim_->scripts || !sim_->delegates.makeScriptWorldView) {
        out.error = "Script runtime is not attached.";
        return out;
    }
    auto view = sim_->delegates.makeScriptWorldView(*sim_);
    const auto res = sim_->scripts->evalSnippet(code, *view);
    moderation_.audit(actor, "lua_eval", dryRun ? "dry-run" : "live",
        std::string("ok=") + (res.ok ? "true" : "false") + " effects=" + std::to_string(res.effects.size()));
    out.ok = res.ok;
    out.effects = res.effects;
    out.instructionsUsed = res.instructionsUsed;
    out.returnValue = res.returnValue;
    out.error = res.error;
    return out;
}

std::optional<std::string> MorganaWorldCoordinator::adminGameJsonGet() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    std::error_code ec;
    for (const auto& dir : {dataStore_.gameDir(), dataStore_.rootDir()}) {
        const auto file = persistence::GameDefinitionLoader::fileIn(dir);
        if (fs::exists(file, ec)) return readTextFile(file);
    }
    return persistence::GameDefinitionLoader::encode(sim_->game.definition());
}

admin::AdminResult MorganaWorldCoordinator::adminGameJsonPut(const std::string& jsonText, const std::string& actor) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const fs::path targetDir = dataStore_.gameDir();
    const fs::path file = persistence::GameDefinitionLoader::fileIn(targetDir);
    game::CompiledGame compiled = sim_->game;
    try {
        compiled = persistence::GameDefinitionLoader::compile(file, jsonText);
    } catch (const std::exception& e) {
        return admin::AdminResult{false, e.what()};
    }
    fs::create_directories(targetDir);
    const fs::path tmp = targetDir / (std::string(persistence::GameDefinitionLoader::kFileName) + ".tmp");
    writeTextFile(tmp, persistence::GameDefinitionLoader::encode(compiled.definition()));
    fs::rename(tmp, file);
    moderation_.audit(actor, "game_json", compiled.definition().id, "saved");
    if (isLiveSwappableGameChange(sim_->game.definition(), compiled.definition())) {
        if (recorder_) recorder_->markGap("game rules hot-reloaded");
        sim_->hotSwapGameRules(compiled);
        gameJsonChanged_ = false;
        publishReloadStatus();
        return admin::AdminResult{true, "Saved and hot-reloaded game.json live (no restart needed)."};
    }
    gameJsonChanged_ = (schema::toJson(compiled.definition()) != schema::toJson(sim_->game.definition()));
    publishReloadStatus();
    return admin::AdminResult{true, "Saved game.json (validated). Restart server for structural changes."};
}

std::optional<admin::AdminPlayerDetail> MorganaWorldCoordinator::adminInspectPlayer(const std::string& name) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const auto* player = onlinePlayerByName(name);
    if (!player) return std::nullopt;
    const auto acc = dataStore_.accounts.findById(player->accountId);
    admin::AdminPlayerDetail d;
    d.name = player->name;
    d.account = acc.has_value() ? acc->username : player->accountId;
    d.online = true;
    d.mapId = player->position.mapId;
    d.x = player->position.tileX;
    d.y = player->position.tileY;
    d.level = player->level;
    for (const auto& [k, v] : player->vitals) {
        d.vitals[k] = v.cur;
        d.maxVitals[k] = v.max;
    }
    for (size_t i = 0; i < player->inventory.slots.size(); ++i) {
        if (player->inventory.slots[i].has_value()) {
            const auto& stk = *player->inventory.slots[i];
            d.bag.push_back(admin::AdminItemStack{static_cast<int>(i + 1), stk.itemId, stk.amount});
        }
    }
    for (const auto& [slot, stk] : player->equipment.equipped) {
        d.equipment[slot.name()] = stk.itemId;
    }
    for (const auto& [qid, qst] : player->quests) {
        d.quests[std::to_string(qid)] = questStatusName(qst.status);
    }
    d.variables = player->variables;
    return d;
}

std::optional<admin::AdminMapDetail> MorganaWorldCoordinator::adminInspectMap(int mapId, bool summary, bool ascii) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    auto mit = sim_->maps.find(mapId);
    if (mit == sim_->maps.end()) return std::nullopt;
    const auto& map = mit->second;

    admin::AdminMapDetail detail;
    detail.mapId = map.id;
    detail.name = map.name;
    detail.width = map.width;
    detail.height = map.height;

    for (const auto& [id, p] : sim_->players) {
        if (!sessionByCharacterId_.contains(id) || p.position.mapId != mapId) continue;
        detail.players.push_back(admin::AdminMapEntity{p.id, p.name, p.position.tileX, p.position.tileY});
    }
    std::sort(detail.players.begin(), detail.players.end(), [](const auto& a, const auto& b) {
        return toLower(a.name) < toLower(b.name);
    });

    const std::string& lifeId = sim_->game.lifeVitalId();
    if (auto nit = sim_->mapNpcs.find(mapId); nit != sim_->mapNpcs.end()) {
        auto npcs = nit->second;
        std::sort(npcs.begin(), npcs.end(), [](const auto& a, const auto& b) { return a.instanceId < b.instanceId; });
        for (const auto& n : npcs) {
            int hp = 0, maxHp = 0;
            if (auto vit = n.vitals.find(lifeId); vit != n.vitals.end()) {
                hp = vit->second.cur;
                maxHp = vit->second.max;
            }
            const auto dit = sim_->npcs.find(n.npcId);
            const std::string npcName = (dit != sim_->npcs.end()) ? dit->second.name : ("NPC #" + std::to_string(n.npcId));
            detail.npcs.push_back(admin::AdminMapNpc{n.instanceId, n.npcId, npcName, n.tileX, n.tileY, hp, maxHp});
        }
    }

    auto objs = sim_->worldObjectsOn(mapId);
    std::sort(objs.begin(), objs.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    for (const auto& o : objs) {
        int maxHp = o.hp;
        if (sim_->game.definition().worldObjects.has_value()) {
            for (const auto& k : sim_->game.definition().worldObjects->kinds) {
                if (k.id == o.kind) { maxHp = k.maxHp; break; }
            }
        }
        detail.objects.push_back(admin::AdminMapObject{o.id, o.kind, o.tileX, o.tileY, o.hp, maxHp, o.data});
    }

    if (auto git = sim_->mapGroundItems.find(mapId); git != sim_->mapGroundItems.end()) {
        for (const auto& d : git->second) {
            detail.drops.push_back(admin::AdminMapDrop{d.instanceId, d.stack.itemId, d.stack.amount, d.tileX, d.tileY});
        }
    }
    for (const auto& r : map.regions) {
        detail.regions.push_back(admin::AdminMapRegion{r.id, r.name, r.x, r.y, r.width, r.height, r.tags});
    }
    if (summary) {
        const auto catalog = validation::toContentCatalog(*sim_);
        map::MapDefinition live = map;
        if (!catalog.maps.contains(mapId)) live.generator = std::nullopt;
        map::MapSummaryOptions opts;
        opts.includeAscii = ascii;
        detail.summary = map::MapSummarizer::summarize(live, toMapSummaryCatalog(catalog), opts);
    }
    return detail;
}

admin::AdminMapPatchResult MorganaWorldCoordinator::adminMapPatch(
    const std::string& patchJson,
    bool dryRun,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    map::MapPatch patch;
    try {
        patch = schema::fromJson<map::MapPatch>(nlohmann::json::parse(patchJson));
    } catch (const std::exception& e) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = std::string("Not a valid map patch: ") + std::string(e.what()).substr(0, 200);
        return r;
    }
    if (patch.ops.empty()) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = "The patch has no steps.";
        return r;
    }
    if (static_cast<int>(patch.ops.size()) > CoordinatorConstants::kMaxMapPatchOps) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = "At most " + std::to_string(CoordinatorConstants::kMaxMapPatchOps) + " steps per patch.";
        return r;
    }
    return applyMapPatch(patch, dryRun, actor, true);
}

admin::AdminMapPatchResult MorganaWorldCoordinator::adminMapPatchUndo(
    const std::string& undoId,
    bool dryRun,
    const std::string& actor
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    if (appliedMapPatches_.empty()) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = "There is no map patch to undo.";
        return r;
    }
    const auto last = appliedMapPatches_.back();
    if (last.id != undoId) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = "Only the most recent patch (" + last.id + ") can be undone; undo patches newest first.";
        return r;
    }
    std::vector<std::string> edited;
    for (const auto& [id, rev] : last.revisions) {
        auto mit = sim_->maps.find(id);
        if (mit == sim_->maps.end() || mit->second.revision != rev) edited.push_back(std::to_string(id));
    }
    if (!edited.empty()) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = "Map(s) " + joinStrings(edited, ", ") + " changed after patch " + last.id +
            "; undoing would lose those edits.";
        return r;
    }
    auto res = applyMapPatch(last.undo, dryRun, actor, false);
    if (res.applied) appliedMapPatches_.pop_back();
    res.undoId = res.applied ? "" : last.id;
    return res;
}

admin::AdminMapPatchResult MorganaWorldCoordinator::applyMapPatch(
    const map::MapPatch& patch,
    bool dryRun,
    const std::string& actor,
    bool recordUndo
) {
    const auto catalog = validation::toContentCatalog(*sim_);
    const auto result = map::MapPatcher::apply(catalog.maps, patch);
    if (!result.ok()) {
        admin::AdminMapPatchResult r;
        r.dryRun = dryRun;
        r.message = "Nothing changed: a step could not be applied.";
        r.problems = result.problems;
        return r;
    }
    if (result.changed.empty()) {
        admin::AdminMapPatchResult r;
        r.ok = true;
        r.dryRun = dryRun;
        r.message = "The patch changes nothing.";
        return r;
    }

    auto after = catalog;
    for (const auto& [id, m] : result.changed) after.maps[id] = m;

    std::vector<std::string> valErrors;
    for (const auto& issue : validation::ContentValidator::validate(after, sim_->game.definition()).issues) {
        if (issue.severity == validation::IssueSeverity::ERROR &&
            issue.collection == validation::ContentCollection::MAPS &&
            result.changed.contains(issue.id)) {
            valErrors.push_back("map " + std::to_string(issue.id) + " " + issue.pointer +
                                " [" + issue.code + "] " + issue.message);
        }
    }

    const auto before = validation::PlayabilityLint::lint(catalog).issues;
    const auto lintAfter = validation::PlayabilityLint::lint(after).issues;
    auto keyOf = [](const validation::PlayabilityIssue& i) {
        return std::make_tuple(i.code, i.message, static_cast<int>(i.severity));
    };
    std::set<std::tuple<std::string, std::string, int>> beforeKeys, afterKeys;
    for (const auto& i : before) beforeKeys.insert(keyOf(i));
    for (const auto& i : lintAfter) afterKeys.insert(keyOf(i));

    std::vector<validation::PlayabilityIssue> added, resolved;
    for (const auto& i : lintAfter) {
        if (!beforeKeys.contains(keyOf(i)) && i.severity != validation::PlayabilitySeverity::INFO) added.push_back(i);
    }
    for (const auto& i : before) {
        if (!afterKeys.contains(keyOf(i)) && i.severity != validation::PlayabilitySeverity::INFO) resolved.push_back(i);
    }

    std::map<std::string, std::vector<std::string>> preview;
    for (const auto& b : result.bounds) {
        const auto& m = result.changed.at(b.mapId);
        map::MapSummaryOptions opts;
        opts.includeAscii = true;
        opts.maxSites = 0;
        opts.maxRoutes = 0;
        const auto art = map::MapSummarizer::summarize(m, toMapSummaryCatalog(after), opts).ascii;
        const int x0 = std::max(0, b.minX - 2);
        const int x1 = std::min(m.width - 1, b.maxX + 2);
        const int y0 = std::max(0, b.minY - 2);
        const int y1 = std::min(m.height - 1, b.maxY + 2);
        std::vector<std::string> rows;
        for (int y = y0; y <= y1 && y < static_cast<int>(art.size()); ++y) {
            if (x0 < static_cast<int>(art[static_cast<size_t>(y)].size())) {
                rows.push_back(art[static_cast<size_t>(y)].substr(static_cast<size_t>(x0), static_cast<size_t>(x1 - x0 + 1)));
            }
        }
        preview["map " + std::to_string(b.mapId) + " x " + std::to_string(x0) + ".." + std::to_string(x1) +
                " y " + std::to_string(y0) + ".." + std::to_string(y1)] = std::move(rows);
    }

    int newErrors = 0;
    for (const auto& i : added) {
        if (i.severity == validation::PlayabilitySeverity::ERROR) ++newErrors;
    }

    auto makeOut = [&](bool ok, bool applied, std::string msg, std::string undoId = "") {
        admin::AdminMapPatchResult r;
        r.ok = ok;
        r.applied = applied;
        r.dryRun = dryRun;
        r.message = std::move(msg);
        r.changed = result.bounds;
        r.validationErrors = valErrors;
        r.newIssues = added;
        r.resolvedIssues = resolved;
        r.preview = preview;
        r.undoId = std::move(undoId);
        return r;
    };

    if (!valErrors.empty() || newErrors > 0) {
        return makeOut(false, false, "Nothing changed: the patch would leave " + std::to_string(valErrors.size()) +
            " validation error(s) and " + std::to_string(newErrors) + " new playability error(s).");
    }
    if (dryRun) {
        return makeOut(true, false, "Preview only: " + std::to_string(result.changed.size()) +
            " map(s) would change. Send again with dryRun=false to apply.");
    }

    if (recorder_) recorder_->markGap("map patch");
    std::vector<sim::WorldSimulationEvent> events;
    std::map<int, int> revisions;
    std::vector<std::string> mapIds;
    for (const auto& [id, m] : result.changed) {
        auto bumped = m;
        auto curIt = sim_->maps.find(id);
        const int curRev = (curIt != sim_->maps.end()) ? curIt->second.revision : 0;
        bumped.revision = std::max(bumped.revision, curRev + 1);
        sim_->registerMap(bumped);
        dataStore_.world.maps.save(id, bumped);
        revisions[id] = bumped.revision;
        mapIds.push_back(std::to_string(id));
        events.emplace_back(sim::ev::MapHotSwapped{bumped});
    }
    dispatchEvents(events);

    std::string undoId;
    if (recordUndo) {
        undoId = "patch-" + std::to_string(++mapPatchCounter_);
        appliedMapPatches_.push_back(AppliedMapPatch{undoId, result.undo, std::move(revisions)});
        while (static_cast<int>(appliedMapPatches_.size()) > CoordinatorConstants::kMaxMapPatchUndo) {
            appliedMapPatches_.pop_front();
        }
    }
    moderation_.audit(actor, recordUndo ? "map_patch" : "map_patch_undo",
        joinStrings(mapIds, ","), patch.description.substr(0, std::min<size_t>(200, patch.description.size())));
    return makeOut(true, true, "Applied to " + std::to_string(result.changed.size()) + " map(s).", std::move(undoId));
}

validation::PlayabilityReport MorganaWorldCoordinator::adminPlayability() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    return validation::PlayabilityLint::lint(validation::toContentCatalog(*sim_));
}

std::vector<admin::AdminEventTraceEntry> MorganaWorldCoordinator::adminEventTrace(
    std::optional<int> eventId,
    const std::optional<std::string>& player,
    int limit
) {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    const int maxEntries = std::clamp(limit, 1, 128);
    const bool filterPlayer = player.has_value() && !trim(*player).empty();
    std::vector<admin::AdminEventTraceEntry> filtered;
    for (const auto& t : sim_->eventTraceBuffer) {
        if (eventId.has_value() && t.eventId != *eventId) continue;
        if (filterPlayer && t.playerId != *player) continue;
        filtered.push_back(admin::AdminEventTraceEntry{
            t.tick, t.eventId, t.eventName, t.playerId, t.trigger,
            t.pageChosen, t.conditionChecks, t.commandsRun
        });
    }
    if (static_cast<int>(filtered.size()) > maxEntries) {
        filtered.erase(filtered.begin(), filtered.begin() + static_cast<ptrdiff_t>(filtered.size() - static_cast<size_t>(maxEntries)));
    }
    return filtered;
}

std::vector<admin::AdminMetricSample> MorganaWorldCoordinator::adminMetrics() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    return std::vector<admin::AdminMetricSample>(metricSamples_.begin(), metricSamples_.end());
}

admin::AdminProfileReport MorganaWorldCoordinator::adminProfile() {
    std::lock_guard<std::recursive_mutex> lock(mu_);
    admin::AdminProfileReport report;
    report.tickCount = sim_->currentTick;
    for (const auto& s : tickProfiler_.snapshot()) {
        report.sections.push_back(admin::AdminProfileSection{
            s.name, s.count, s.avgUs, s.p95Us, s.maxUs, s.lastUs
        });
    }
    std::map<int, int> playersByMap;
    for (const auto& [id, p] : sim_->players) {
        if (sessionByCharacterId_.contains(id)) playersByMap[p.position.mapId] += 1;
    }
    for (const auto& [mapId, m] : sim_->maps) {
        admin::AdminMapPopulation pop;
        pop.mapId = mapId;
        pop.name = m.name;
        if (auto pit = playersByMap.find(mapId); pit != playersByMap.end()) pop.players = pit->second;
        if (auto nit = sim_->mapNpcs.find(mapId); nit != sim_->mapNpcs.end()) pop.npcs = static_cast<int>(nit->second.size());
        if (auto oit = sim_->worldObjects.find(mapId); oit != sim_->worldObjects.end()) pop.worldObjects = static_cast<int>(oit->second.size());
        if (auto git = sim_->mapGroundItems.find(mapId); git != sim_->mapGroundItems.end()) pop.groundItems = static_cast<int>(git->second.size());
        report.maps.push_back(std::move(pop));
    }
    return report;
}

} // namespace morgana::server
