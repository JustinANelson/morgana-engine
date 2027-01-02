#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/MapPatch.hpp"
#include "morgana/domain/map/MapSummary.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::server::admin {

// Exact port of response DTOs in server-app/.../admin/AdminModels.kt.
struct AdminResult {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminResult"; }
    bool ok = false;
    std::string message;
    bool operator==(const AdminResult&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("ok", &AdminResult::ok),
            domain::schema::field("message", &AdminResult::message)
        );
    }
};

struct AdminPlayer {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminPlayer"; }
    std::string characterId;
    std::string name;
    std::string accountId;
    int level = 1;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    std::string access;
    bool operator==(const AdminPlayer&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("characterId", &AdminPlayer::characterId),
            domain::schema::field("name", &AdminPlayer::name),
            domain::schema::field("accountId", &AdminPlayer::accountId),
            domain::schema::field("level", &AdminPlayer::level),
            domain::schema::field("mapId", &AdminPlayer::mapId),
            domain::schema::field("tileX", &AdminPlayer::tileX),
            domain::schema::field("tileY", &AdminPlayer::tileY),
            domain::schema::field("access", &AdminPlayer::access)
        );
    }
};

struct AdminMetricSample {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMetricSample"; }
    int64_t atMillis = 0;
    int players = 0;
    double tickAvgMs = 0.0;
    bool operator==(const AdminMetricSample&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("atMillis", &AdminMetricSample::atMillis),
            domain::schema::field("players", &AdminMetricSample::players),
            domain::schema::field("tickAvgMs", &AdminMetricSample::tickAvgMs)
        );
    }
};

struct AdminStatus {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminStatus"; }
    int64_t serverTick = 0;
    int64_t uptimeSeconds = 0;
    int playersOnline = 0;
    int accounts = 0;
    int characters = 0;
    int maps = 0;
    double tickAvgMs = 0.0;
    double tickMaxMs = 0.0;
    int64_t heapUsedMb = 0;
    int64_t heapMaxMb = 0;
    int protocolVersion = 0;
    std::vector<std::string> disabledModules;
    int openReports = 0;
    int activeBans = 0;
    int activeMutes = 0;
    bool operator==(const AdminStatus&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("serverTick", &AdminStatus::serverTick),
            domain::schema::field("uptimeSeconds", &AdminStatus::uptimeSeconds),
            domain::schema::field("playersOnline", &AdminStatus::playersOnline),
            domain::schema::field("accounts", &AdminStatus::accounts),
            domain::schema::field("characters", &AdminStatus::characters),
            domain::schema::field("maps", &AdminStatus::maps),
            domain::schema::field("tickAvgMs", &AdminStatus::tickAvgMs),
            domain::schema::field("tickMaxMs", &AdminStatus::tickMaxMs),
            domain::schema::field("heapUsedMb", &AdminStatus::heapUsedMb),
            domain::schema::field("heapMaxMb", &AdminStatus::heapMaxMb),
            domain::schema::field("protocolVersion", &AdminStatus::protocolVersion),
            domain::schema::field("disabledModules", &AdminStatus::disabledModules),
            domain::schema::field("openReports", &AdminStatus::openReports),
            domain::schema::field("activeBans", &AdminStatus::activeBans),
            domain::schema::field("activeMutes", &AdminStatus::activeMutes)
        );
    }
};

struct AdminAccount {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminAccount"; }
    std::string id;
    std::string username;
    std::string access;
    int characters = 0;
    bool banned = false;
    bool operator==(const AdminAccount&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminAccount::id),
            domain::schema::field("username", &AdminAccount::username),
            domain::schema::field("access", &AdminAccount::access),
            domain::schema::field("characters", &AdminAccount::characters),
            domain::schema::field("banned", &AdminAccount::banned)
        );
    }
};

struct AdminCharacter {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminCharacter"; }
    std::string id;
    std::string name;
    std::string accountId;
    int classId = 0;
    int level = 1;
    int mapId = 0;
    int tileX = 0;
    int tileY = 0;
    bool online = false;
    bool operator==(const AdminCharacter&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminCharacter::id),
            domain::schema::field("name", &AdminCharacter::name),
            domain::schema::field("accountId", &AdminCharacter::accountId),
            domain::schema::field("classId", &AdminCharacter::classId),
            domain::schema::field("level", &AdminCharacter::level),
            domain::schema::field("mapId", &AdminCharacter::mapId),
            domain::schema::field("tileX", &AdminCharacter::tileX),
            domain::schema::field("tileY", &AdminCharacter::tileY),
            domain::schema::field("online", &AdminCharacter::online)
        );
    }
};

struct AdminContentEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminContentEntry"; }
    std::string collection;
    int id = 0;
    std::string file;
    bool operator==(const AdminContentEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("collection", &AdminContentEntry::collection),
            domain::schema::field("id", &AdminContentEntry::id),
            domain::schema::field("file", &AdminContentEntry::file)
        );
    }
};

struct AdminTicket {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminTicket"; }
    std::string ticket;
    std::string username;
    int64_t expiresInSeconds = 600;
    bool operator==(const AdminTicket&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("ticket", &AdminTicket::ticket),
            domain::schema::field("username", &AdminTicket::username),
            domain::schema::field("expiresInSeconds", &AdminTicket::expiresInSeconds)
        );
    }
};

struct AdminErrorEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminErrorEntry"; }
    int64_t atMillis = 0;
    std::string source;
    std::string message;
    bool operator==(const AdminErrorEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("atMillis", &AdminErrorEntry::atMillis),
            domain::schema::field("source", &AdminErrorEntry::source),
            domain::schema::field("message", &AdminErrorEntry::message)
        );
    }
};

struct AdminSnapshotInfo {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminSnapshotInfo"; }
    std::string name;
    int64_t worldTick = 0;
    int64_t capturedAtMs = 0;
    bool operator==(const AdminSnapshotInfo&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &AdminSnapshotInfo::name),
            domain::schema::field("worldTick", &AdminSnapshotInfo::worldTick),
            domain::schema::field("capturedAtMs", &AdminSnapshotInfo::capturedAtMs)
        );
    }
};

struct AdminWorldState {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminWorldState"; }
    int64_t worldTick = 0;
    std::string clockText;
    int64_t day = 0;
    int dayOfSeason = 0;
    std::string season;
    int64_t year = 0;
    int timeOfDayPermille = 0;
    std::string phase;
    std::map<std::string, bool> flags;
    int worldTextCount = 0;
    bool operator==(const AdminWorldState&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("worldTick", &AdminWorldState::worldTick),
            domain::schema::field("clockText", &AdminWorldState::clockText),
            domain::schema::field("day", &AdminWorldState::day),
            domain::schema::field("dayOfSeason", &AdminWorldState::dayOfSeason),
            domain::schema::field("season", &AdminWorldState::season),
            domain::schema::field("year", &AdminWorldState::year),
            domain::schema::field("timeOfDayPermille", &AdminWorldState::timeOfDayPermille),
            domain::schema::field("phase", &AdminWorldState::phase),
            domain::schema::field("flags", &AdminWorldState::flags),
            domain::schema::field("worldTextCount", &AdminWorldState::worldTextCount)
        );
    }
};

struct AdminLuaEvalResult {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminLuaEvalResult"; }
    bool ok = false;
    bool dryRun = true;
    std::vector<std::string> effects;
    int instructionsUsed = 0;
    std::string returnValue;
    std::string error;
    bool operator==(const AdminLuaEvalResult&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("ok", &AdminLuaEvalResult::ok),
            domain::schema::field("dryRun", &AdminLuaEvalResult::dryRun),
            domain::schema::field("effects", &AdminLuaEvalResult::effects),
            domain::schema::field("instructionsUsed", &AdminLuaEvalResult::instructionsUsed),
            domain::schema::field("returnValue", &AdminLuaEvalResult::returnValue),
            domain::schema::field("error", &AdminLuaEvalResult::error)
        );
    }
};

struct AdminError {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminError"; }
    std::string error;
    bool operator==(const AdminError&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("error", &AdminError::error));
    }
};

struct AdminItemStack {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminItemStack"; }
    int slot = 0;
    int itemId = 0;
    int amount = 0;
    bool operator==(const AdminItemStack&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("slot", &AdminItemStack::slot),
            domain::schema::field("itemId", &AdminItemStack::itemId),
            domain::schema::field("amount", &AdminItemStack::amount)
        );
    }
};

struct AdminPlayerDetail {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminPlayerDetail"; }
    std::string name;
    std::string account;
    bool online = false;
    int mapId = 0;
    int x = 0;
    int y = 0;
    int level = 1;
    std::map<std::string, int> vitals;
    std::map<std::string, int> maxVitals;
    std::vector<AdminItemStack> bag;
    std::map<std::string, int> equipment;
    std::map<std::string, std::string> quests;
    std::map<std::string, int> variables;
    bool operator==(const AdminPlayerDetail&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &AdminPlayerDetail::name),
            domain::schema::field("account", &AdminPlayerDetail::account),
            domain::schema::field("online", &AdminPlayerDetail::online),
            domain::schema::field("mapId", &AdminPlayerDetail::mapId),
            domain::schema::field("x", &AdminPlayerDetail::x),
            domain::schema::field("y", &AdminPlayerDetail::y),
            domain::schema::field("level", &AdminPlayerDetail::level),
            domain::schema::field("vitals", &AdminPlayerDetail::vitals),
            domain::schema::field("maxVitals", &AdminPlayerDetail::maxVitals),
            domain::schema::field("bag", &AdminPlayerDetail::bag),
            domain::schema::field("equipment", &AdminPlayerDetail::equipment),
            domain::schema::field("quests", &AdminPlayerDetail::quests),
            domain::schema::field("variables", &AdminPlayerDetail::variables)
        );
    }
};

struct AdminMapEntity {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapEntity"; }
    std::string id;
    std::string name;
    int x = 0;
    int y = 0;
    bool operator==(const AdminMapEntity&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminMapEntity::id),
            domain::schema::field("name", &AdminMapEntity::name),
            domain::schema::field("x", &AdminMapEntity::x),
            domain::schema::field("y", &AdminMapEntity::y)
        );
    }
};

struct AdminMapNpc {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapNpc"; }
    std::string instanceId;
    int npcId = 0;
    std::string name;
    int x = 0;
    int y = 0;
    int hp = 0;
    int maxHp = 0;
    bool operator==(const AdminMapNpc&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("instanceId", &AdminMapNpc::instanceId),
            domain::schema::field("npcId", &AdminMapNpc::npcId),
            domain::schema::field("name", &AdminMapNpc::name),
            domain::schema::field("x", &AdminMapNpc::x),
            domain::schema::field("y", &AdminMapNpc::y),
            domain::schema::field("hp", &AdminMapNpc::hp),
            domain::schema::field("maxHp", &AdminMapNpc::maxHp)
        );
    }
};

struct AdminMapObject {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapObject"; }
    std::string id;
    std::string kind;
    int x = 0;
    int y = 0;
    int hp = 0;
    int maxHp = 0;
    std::map<std::string, std::string> data;
    bool operator==(const AdminMapObject&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminMapObject::id),
            domain::schema::field("kind", &AdminMapObject::kind),
            domain::schema::field("x", &AdminMapObject::x),
            domain::schema::field("y", &AdminMapObject::y),
            domain::schema::field("hp", &AdminMapObject::hp),
            domain::schema::field("maxHp", &AdminMapObject::maxHp),
            domain::schema::field("data", &AdminMapObject::data)
        );
    }
};

struct AdminMapDrop {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapDrop"; }
    std::string id;
    int itemId = 0;
    int amount = 0;
    int x = 0;
    int y = 0;
    bool operator==(const AdminMapDrop&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminMapDrop::id),
            domain::schema::field("itemId", &AdminMapDrop::itemId),
            domain::schema::field("amount", &AdminMapDrop::amount),
            domain::schema::field("x", &AdminMapDrop::x),
            domain::schema::field("y", &AdminMapDrop::y)
        );
    }
};

struct AdminMapRegion {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapRegion"; }
    std::string id;
    std::string name;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::vector<std::string> tags;
    bool operator==(const AdminMapRegion&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminMapRegion::id),
            domain::schema::field("name", &AdminMapRegion::name),
            domain::schema::field("x", &AdminMapRegion::x),
            domain::schema::field("y", &AdminMapRegion::y),
            domain::schema::field("width", &AdminMapRegion::width),
            domain::schema::field("height", &AdminMapRegion::height),
            domain::schema::field("tags", &AdminMapRegion::tags)
        );
    }
};

struct AdminEventTraceEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminEventTraceEntry"; }
    int64_t tick = 0;
    int eventId = 0;
    std::string eventName;
    std::string playerId;
    std::string trigger;
    int pageChosen = 0;
    std::vector<std::string> conditionChecks;
    std::vector<std::string> commandsRun;
    bool operator==(const AdminEventTraceEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("tick", &AdminEventTraceEntry::tick),
            domain::schema::field("eventId", &AdminEventTraceEntry::eventId),
            domain::schema::field("eventName", &AdminEventTraceEntry::eventName),
            domain::schema::field("playerId", &AdminEventTraceEntry::playerId),
            domain::schema::field("trigger", &AdminEventTraceEntry::trigger),
            domain::schema::field("pageChosen", &AdminEventTraceEntry::pageChosen),
            domain::schema::field("conditionChecks", &AdminEventTraceEntry::conditionChecks),
            domain::schema::field("commandsRun", &AdminEventTraceEntry::commandsRun)
        );
    }
};

struct AdminMapDetail {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapDetail"; }
    int mapId = 0;
    std::string name;
    int width = 0;
    int height = 0;
    std::vector<AdminMapEntity> players;
    std::vector<AdminMapNpc> npcs;
    std::vector<AdminMapObject> objects;
    std::vector<AdminMapDrop> drops;
    std::vector<AdminMapRegion> regions;
    std::optional<domain::map::MapSummary> summary = std::nullopt;
    bool operator==(const AdminMapDetail&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &AdminMapDetail::mapId),
            domain::schema::field("name", &AdminMapDetail::name),
            domain::schema::field("width", &AdminMapDetail::width),
            domain::schema::field("height", &AdminMapDetail::height),
            domain::schema::field("players", &AdminMapDetail::players),
            domain::schema::field("npcs", &AdminMapDetail::npcs),
            domain::schema::field("objects", &AdminMapDetail::objects),
            domain::schema::field("drops", &AdminMapDetail::drops),
            domain::schema::field("regions", &AdminMapDetail::regions),
            domain::schema::field("summary", &AdminMapDetail::summary)
        );
    }
};

struct AdminMapPatchResult {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapPatchResult"; }
    bool ok = false;
    bool applied = false;
    bool dryRun = true;
    std::string message;
    std::vector<domain::map::MapPatchBounds> changed;
    std::vector<std::string> problems;
    std::vector<std::string> validationErrors;
    std::vector<domain::validation::PlayabilityIssue> newIssues;
    std::vector<domain::validation::PlayabilityIssue> resolvedIssues;
    std::map<std::string, std::vector<std::string>> preview;
    std::string undoId;
    bool operator==(const AdminMapPatchResult&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("ok", &AdminMapPatchResult::ok),
            domain::schema::field("applied", &AdminMapPatchResult::applied),
            domain::schema::field("dryRun", &AdminMapPatchResult::dryRun),
            domain::schema::field("message", &AdminMapPatchResult::message),
            domain::schema::field("changed", &AdminMapPatchResult::changed),
            domain::schema::field("problems", &AdminMapPatchResult::problems),
            domain::schema::field("validationErrors", &AdminMapPatchResult::validationErrors),
            domain::schema::field("newIssues", &AdminMapPatchResult::newIssues),
            domain::schema::field("resolvedIssues", &AdminMapPatchResult::resolvedIssues),
            domain::schema::field("preview", &AdminMapPatchResult::preview),
            domain::schema::field("undoId", &AdminMapPatchResult::undoId)
        );
    }
};

struct AdminProfileSection {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminProfileSection"; }
    std::string name;
    int64_t count = 0;
    double avgUs = 0.0;
    double p95Us = 0.0;
    double maxUs = 0.0;
    double lastUs = 0.0;
    bool operator==(const AdminProfileSection&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &AdminProfileSection::name),
            domain::schema::field("count", &AdminProfileSection::count),
            domain::schema::field("avgUs", &AdminProfileSection::avgUs),
            domain::schema::field("p95Us", &AdminProfileSection::p95Us),
            domain::schema::field("maxUs", &AdminProfileSection::maxUs),
            domain::schema::field("lastUs", &AdminProfileSection::lastUs)
        );
    }
};

struct AdminMapPopulation {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminMapPopulation"; }
    int mapId = 0;
    std::string name;
    int players = 0;
    int npcs = 0;
    int worldObjects = 0;
    int groundItems = 0;
    bool operator==(const AdminMapPopulation&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &AdminMapPopulation::mapId),
            domain::schema::field("name", &AdminMapPopulation::name),
            domain::schema::field("players", &AdminMapPopulation::players),
            domain::schema::field("npcs", &AdminMapPopulation::npcs),
            domain::schema::field("worldObjects", &AdminMapPopulation::worldObjects),
            domain::schema::field("groundItems", &AdminMapPopulation::groundItems)
        );
    }
};

struct AdminProfileReport {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminProfileReport"; }
    int64_t tickCount = 0;
    std::vector<AdminProfileSection> sections;
    std::vector<AdminMapPopulation> maps;
    bool operator==(const AdminProfileReport&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("tickCount", &AdminProfileReport::tickCount),
            domain::schema::field("sections", &AdminProfileReport::sections),
            domain::schema::field("maps", &AdminProfileReport::maps)
        );
    }
};

struct AdminResponse {
    int status = 200;
    std::string contentType;
    std::vector<uint8_t> body;
    std::map<std::string, std::string> headers;
};

struct AdminLogEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminLogEntry"; }
    int64_t timestampMillis = 0;
    std::string level;
    std::string logger;
    std::string message;
    bool operator==(const AdminLogEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("timestampMillis", &AdminLogEntry::timestampMillis),
            domain::schema::field("level", &AdminLogEntry::level),
            domain::schema::field("logger", &AdminLogEntry::logger),
            domain::schema::field("message", &AdminLogEntry::message)
        );
    }
};

struct AdminLogsResponse {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminLogsResponse"; }
    bool available = false;
    int64_t version = 0;
    std::vector<AdminLogEntry> entries;
    bool operator==(const AdminLogsResponse&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("available", &AdminLogsResponse::available),
            domain::schema::field("version", &AdminLogsResponse::version),
            domain::schema::field("entries", &AdminLogsResponse::entries)
        );
    }
};

struct AdminConsoleResponse {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminConsoleResponse"; }
    bool ok = false;
    std::vector<std::string> lines;
    bool operator==(const AdminConsoleResponse&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("ok", &AdminConsoleResponse::ok),
            domain::schema::field("lines", &AdminConsoleResponse::lines)
        );
    }
};

struct AdminLifecycleStatus {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminLifecycleStatus"; }
    bool running = false;
    bool canControl = false;
    std::string gameName;
    std::string portsSummary;
    int tcpPort = 0;
    std::optional<int> webSocketPort = std::nullopt;
    std::optional<int> adminPort = std::nullopt;
    bool devLogin = false;
    bool operator==(const AdminLifecycleStatus&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("running", &AdminLifecycleStatus::running),
            domain::schema::field("canControl", &AdminLifecycleStatus::canControl),
            domain::schema::field("gameName", &AdminLifecycleStatus::gameName),
            domain::schema::field("portsSummary", &AdminLifecycleStatus::portsSummary),
            domain::schema::field("tcpPort", &AdminLifecycleStatus::tcpPort),
            domain::schema::field("webSocketPort", &AdminLifecycleStatus::webSocketPort),
            domain::schema::field("adminPort", &AdminLifecycleStatus::adminPort),
            domain::schema::field("devLogin", &AdminLifecycleStatus::devLogin)
        );
    }
};

struct AdminModuleDescriptor {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminModuleDescriptor"; }
    std::string id;
    std::string displayName;
    std::string description;
    bool enabled = true;
    bool builtIn = true;
    std::vector<std::string> tags;
    std::vector<std::string> requiresKeys;
    bool operator==(const AdminModuleDescriptor&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &AdminModuleDescriptor::id),
            domain::schema::field("displayName", &AdminModuleDescriptor::displayName),
            domain::schema::field("description", &AdminModuleDescriptor::description),
            domain::schema::field("enabled", &AdminModuleDescriptor::enabled),
            domain::schema::field("builtIn", &AdminModuleDescriptor::builtIn),
            domain::schema::field("tags", &AdminModuleDescriptor::tags),
            domain::schema::field("requires", &AdminModuleDescriptor::requiresKeys)
        );
    }
};

struct AdminModulesResponse {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminModulesResponse"; }
    std::vector<AdminModuleDescriptor> modules;
    std::map<std::string, std::string> genreTitles;
    bool operator==(const AdminModulesResponse&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("modules", &AdminModulesResponse::modules),
            domain::schema::field("genreTitles", &AdminModulesResponse::genreTitles)
        );
    }
};

struct AdminAssetEntry {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminAssetEntry"; }
    std::string path;
    std::string kind;
    int64_t sizeBytes = 0;
    std::string sha256;
    bool operator==(const AdminAssetEntry&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("path", &AdminAssetEntry::path),
            domain::schema::field("kind", &AdminAssetEntry::kind),
            domain::schema::field("sizeBytes", &AdminAssetEntry::sizeBytes),
            domain::schema::field("sha256", &AdminAssetEntry::sha256)
        );
    }
};

struct AdminAssetListResponse {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.admin.AdminAssetListResponse"; }
    std::vector<AdminAssetEntry> assets;
    std::vector<std::string> errors;
    bool operator==(const AdminAssetListResponse&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("assets", &AdminAssetListResponse::assets),
            domain::schema::field("errors", &AdminAssetListResponse::errors)
        );
    }
};

struct AdminBinaryResponse {
    std::string contentType;
    std::vector<uint8_t> bytes;
};

} // namespace morgana::server::admin
