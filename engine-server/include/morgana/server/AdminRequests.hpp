#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::server::admin {

// Exact port of request DTOs in server-app/.../admin/AdminModels.kt.
struct NameRequest {
    std::string name;
    std::string reason;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &NameRequest::name),
            domain::schema::field("reason", &NameRequest::reason)
        );
    }
};

struct SanctionRequest {
    std::string name;
    std::string duration;
    std::string reason;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &SanctionRequest::name),
            domain::schema::field("duration", &SanctionRequest::duration),
            domain::schema::field("reason", &SanctionRequest::reason)
        );
    }
};

struct CloseReportRequest {
    int id = 0;
    std::string note;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &CloseReportRequest::id),
            domain::schema::field("note", &CloseReportRequest::note)
        );
    }
};

struct BroadcastRequest {
    std::string message;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("message", &BroadcastRequest::message));
    }
};

struct CreateAccountRequest {
    std::string username;
    std::string password;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("username", &CreateAccountRequest::username),
            domain::schema::field("password", &CreateAccountRequest::password)
        );
    }
};

struct SetAccessRequest {
    std::string username;
    std::string access;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("username", &SetAccessRequest::username),
            domain::schema::field("access", &SetAccessRequest::access)
        );
    }
};

struct CreateCharacterRequest {
    std::string account;
    std::string name;
    int classId = 0;
    int spriteId = 0;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("account", &CreateCharacterRequest::account),
            domain::schema::field("name", &CreateCharacterRequest::name),
            domain::schema::field("classId", &CreateCharacterRequest::classId),
            domain::schema::field("spriteId", &CreateCharacterRequest::spriteId)
        );
    }
};

struct TicketRequest {
    std::string username;
    int64_t ttlSeconds = 600;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("username", &TicketRequest::username),
            domain::schema::field("ttlSeconds", &TicketRequest::ttlSeconds)
        );
    }
};

struct WarpRequest {
    std::string name;
    int mapId = 0;
    int x = 0;
    int y = 0;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &WarpRequest::name),
            domain::schema::field("mapId", &WarpRequest::mapId),
            domain::schema::field("x", &WarpRequest::x),
            domain::schema::field("y", &WarpRequest::y)
        );
    }
};

struct GiveRequest {
    std::string name;
    int itemId = 0;
    int amount = 1;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &GiveRequest::name),
            domain::schema::field("itemId", &GiveRequest::itemId),
            domain::schema::field("amount", &GiveRequest::amount)
        );
    }
};

struct WorldFlagRequest {
    std::string id;
    bool value = true;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &WorldFlagRequest::id),
            domain::schema::field("value", &WorldFlagRequest::value)
        );
    }
};

struct WorldTextRequest {
    std::string key;
    std::string value;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("key", &WorldTextRequest::key),
            domain::schema::field("value", &WorldTextRequest::value)
        );
    }
};

struct AdvanceTicksRequest {
    int ticks = 0;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("ticks", &AdvanceTicksRequest::ticks));
    }
};

struct WeatherOverrideRequest {
    int mapId = 0;
    std::string weather;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("mapId", &WeatherOverrideRequest::mapId),
            domain::schema::field("weather", &WeatherOverrideRequest::weather)
        );
    }
};

struct SetClockRequest {
    std::optional<int64_t> day = std::nullopt;
    std::optional<std::string> season = std::nullopt;
    std::optional<int> timeOfDayPermille = std::nullopt;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("day", &SetClockRequest::day),
            domain::schema::field("season", &SetClockRequest::season),
            domain::schema::field("timeOfDayPermille", &SetClockRequest::timeOfDayPermille)
        );
    }
};

struct SnapshotRequest {
    std::string name;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("name", &SnapshotRequest::name));
    }
};

struct MapPatchRequest {
    nlohmann::json patch = nullptr;
    bool dryRun = true;
};

struct MapPatchUndoRequest {
    std::string undoId;
    bool dryRun = false;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("undoId", &MapPatchUndoRequest::undoId),
            domain::schema::field("dryRun", &MapPatchUndoRequest::dryRun)
        );
    }
};

struct LuaEvalRequest {
    std::string code;
    bool dryRun = true;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("code", &LuaEvalRequest::code),
            domain::schema::field("dryRun", &LuaEvalRequest::dryRun)
        );
    }
};

struct ConsoleCommandRequest {
    std::string command;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("command", &ConsoleCommandRequest::command));
    }
};

struct SetModulesRequest {
    std::vector<std::string> disabled;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(domain::schema::field("disabled", &SetModulesRequest::disabled));
    }
};

struct AssetUploadRequest {
    std::string kind;
    int assetId = 0;
    std::string pngBase64;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("kind", &AssetUploadRequest::kind),
            domain::schema::field("assetId", &AssetUploadRequest::assetId),
            domain::schema::field("pngBase64", &AssetUploadRequest::pngBase64)
        );
    }
};

} // namespace morgana::server::admin
