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

// Exact port of core DTOs in server-app/.../admin/AdminModels.kt.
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
    std::string id;
    std::string username;
    std::string access;
    int characters = 0;
    bool banned = false;
    bool operator==(const AdminAccount&) const = default;
};

struct AdminCharacter {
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
};

struct AdminContentEntry {
    std::string collection;
    int id = 0;
    std::string file;
    bool operator==(const AdminContentEntry&) const = default;
};

struct AdminTicket {
    std::string ticket;
    std::string username;
    int64_t expiresInSeconds = 600;
    bool operator==(const AdminTicket&) const = default;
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
    std::string name;
    int64_t worldTick = 0;
    int64_t capturedAtMs = 0;
    bool operator==(const AdminSnapshotInfo&) const = default;
};

struct AdminWorldState {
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
};

struct AdminLuaEvalResult {
    bool ok = false;
    bool dryRun = true;
    std::vector<std::string> effects;
    int instructionsUsed = 0;
    std::string returnValue;
    std::string error;
    bool operator==(const AdminLuaEvalResult&) const = default;
};

struct AdminItemStack {
    int slot = 0;
    int itemId = 0;
    int amount = 0;
    bool operator==(const AdminItemStack&) const = default;
};

struct AdminPlayerDetail {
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
};

struct AdminMapEntity { std::string id; std::string name; int x = 0; int y = 0; };
struct AdminMapNpc { std::string instanceId; int npcId = 0; std::string name; int x = 0; int y = 0; int hp = 0; int maxHp = 0; };
struct AdminMapObject { std::string id; std::string kind; int x = 0; int y = 0; int hp = 0; int maxHp = 0; std::map<std::string, std::string> data; };
struct AdminMapDrop { std::string id; int itemId = 0; int amount = 0; int x = 0; int y = 0; };
struct AdminMapRegion { std::string id; std::string name; int x = 0; int y = 0; int width = 0; int height = 0; std::vector<std::string> tags; };

struct AdminMapDetail {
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
};

struct AdminMapPatchResult {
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
};

struct AdminProfileSection {
    std::string name;
    int64_t count = 0;
    double avgUs = 0.0;
    double p95Us = 0.0;
    double maxUs = 0.0;
    double lastUs = 0.0;
};

struct AdminMapPopulation {
    int mapId = 0;
    std::string name;
    int players = 0;
    int npcs = 0;
    int worldObjects = 0;
    int groundItems = 0;
};

struct AdminProfileReport {
    int64_t tickCount = 0;
    std::vector<AdminProfileSection> sections;
    std::vector<AdminMapPopulation> maps;
};

struct AdminModuleDescriptor {
    std::string id;
    std::string displayName;
    std::string description;
    bool enabled = true;
    bool builtIn = true;
    std::vector<std::string> tags;
    std::vector<std::string> requiresKeys;
};

struct AdminModulesResponse {
    std::vector<AdminModuleDescriptor> modules;
    std::map<std::string, std::string> genreTitles;
};

struct AdminAssetEntry {
    std::string path;
    std::string kind;
    int64_t sizeBytes = 0;
    std::string sha256;
};

struct AdminAssetListResponse {
    std::vector<AdminAssetEntry> assets;
    std::vector<std::string> errors;
};

struct AdminBinaryResponse {
    std::string contentType;
    std::vector<uint8_t> bytes;
};

} // namespace morgana::server::admin
