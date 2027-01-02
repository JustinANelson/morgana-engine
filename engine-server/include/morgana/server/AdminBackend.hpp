#pragma once

#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/server/AdminModels.hpp"
#include "morgana/server/ModerationService.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace morgana::server::admin {

// Exact port of server-app/.../admin/AdminBackend.kt.
class AdminBackend {
public:
    virtual ~AdminBackend() = default;

    virtual AdminStatus status() = 0;
    virtual std::vector<AdminMetricSample> metrics() = 0;
    virtual std::vector<AdminPlayer> players() = 0;

    virtual AdminResult kick(const std::string& name, const std::string& reason, const std::string& actor) = 0;
    virtual AdminResult sanction(
        SanctionKind kind,
        const std::string& name,
        int64_t durationMillis,
        const std::string& reason,
        const std::string& actor
    ) = 0;
    virtual AdminResult lift(SanctionKind kind, const std::string& name, const std::string& actor) = 0;
    virtual std::vector<Sanction> sanctions(SanctionKind kind) = 0;
    virtual std::vector<Report> openReports() = 0;
    virtual AdminResult closeReport(int id, const std::string& note, const std::string& actor) = 0;
    virtual std::vector<AuditEntry> audit(const std::optional<std::string>& name, int limit) = 0;
    virtual AdminResult reloadContent(const std::string& actor) = 0;
    virtual AdminResult broadcast(const std::string& message, const std::string& actor) = 0;

    virtual std::vector<AdminAccount> accounts() = 0;
    virtual AdminResult createAccount(const std::string& username, const std::string& password, const std::string& actor) = 0;
    virtual AdminResult deleteAccount(const std::string& /*username*/, const std::string& /*actor*/) {
        return AdminResult{false, "Account deletion is not supported."};
    }
    virtual AdminResult resetPassword(const std::string& /*username*/, const std::string& /*newPassword*/, const std::string& /*actor*/) {
        return AdminResult{false, "Password reset is not supported."};
    }
    virtual AdminResult setAccess(const std::string& username, const std::string& access, const std::string& actor) = 0;
    virtual std::vector<AdminCharacter> characters(const std::optional<std::string>& account) = 0;
    virtual AdminResult createCharacter(
        const std::string& account,
        const std::string& name,
        int classId,
        int spriteId,
        const std::string& actor
    ) = 0;
    virtual AdminResult deleteCharacter(const std::string& /*name*/, const std::string& /*actor*/) {
        return AdminResult{false, "Character deletion is not supported."};
    }

    virtual std::optional<AdminTicket> mintTicket(const std::string& username, int64_t ttlSeconds, const std::string& actor) = 0;
    virtual AdminResult warp(const std::string& name, int mapId, int x, int y, const std::string& actor) = 0;
    virtual AdminResult give(const std::string& name, int itemId, int amount, const std::string& actor) = 0;

    virtual std::vector<AdminContentEntry> contentList(const std::optional<std::string>& collection) = 0;
    virtual std::optional<std::string> contentGet(const std::string& collection, int id) = 0;
    virtual AdminResult contentPut(const std::string& collection, int id, const std::string& json, const std::string& actor) = 0;
    virtual AdminResult contentDelete(const std::string& /*collection*/, int /*id*/, const std::string& /*actor*/) {
        return AdminResult{false, "Content deletion is not supported."};
    }

    virtual AdminModulesResponse modulesGet() { return AdminModulesResponse{}; }
    virtual AdminResult modulesPut(const std::vector<std::string>& /*disabled*/, const std::string& /*actor*/) {
        return AdminResult{false, "Module configuration is not supported."};
    }

    virtual AdminAssetListResponse assetsList() { return AdminAssetListResponse{}; }
    virtual std::optional<AdminBinaryResponse> assetFile(const std::string& /*path*/) { return std::nullopt; }
    virtual AdminResult assetUploadPng(
        const std::string& /*kind*/,
        int /*assetId*/,
        const std::string& /*pngBase64*/,
        const std::string& /*actor*/
    ) {
        return AdminResult{false, "Asset upload is not supported."};
    }

    virtual std::optional<AdminPlayerDetail> inspectPlayer(const std::string& /*name*/) { return std::nullopt; }
    virtual std::optional<AdminMapDetail> inspectMap(int /*mapId*/, bool /*summary*/ = false, bool /*ascii*/ = false) {
        return std::nullopt;
    }
    virtual std::vector<AdminErrorEntry> recentErrors(int /*limit*/) { return {}; }

    virtual std::optional<std::string> gameJsonGet() { return std::nullopt; }
    virtual AdminResult gameJsonPut(const std::string& /*json*/, const std::string& /*actor*/) {
        return AdminResult{false, "game.json editing is not supported."};
    }

    virtual AdminProfileReport profile() { return AdminProfileReport{}; }

    virtual std::vector<std::string> schemaList() { return {}; }
    virtual std::optional<std::string> schemaGet(const std::string& /*name*/) { return std::nullopt; }

    virtual AdminWorldState worldState() { return AdminWorldState{}; }
    virtual AdminResult setWorldFlag(const std::string& /*id*/, bool /*value*/, const std::string& /*actor*/) {
        return AdminResult{false, "World flags are not supported."};
    }
    virtual std::map<std::string, std::string> worldText(const std::string& /*prefix*/ = "") { return {}; }
    virtual AdminResult setWorldText(const std::string& /*key*/, const std::string& /*value*/, const std::string& /*actor*/) {
        return AdminResult{false, "World text editing is not supported."};
    }
    virtual AdminResult advanceTicks(int /*ticks*/, const std::string& /*actor*/) {
        return AdminResult{false, "Clock advance is not supported."};
    }
    virtual std::vector<AdminSnapshotInfo> listSnapshots() { return {}; }
    virtual AdminResult createSnapshot(const std::string& /*name*/, const std::string& /*actor*/) {
        return AdminResult{false, "Snapshots are not supported."};
    }
    virtual AdminResult restoreSnapshot(const std::string& /*name*/, const std::string& /*actor*/) {
        return AdminResult{false, "Snapshots are not supported."};
    }
    virtual AdminResult setWeather(int /*mapId*/, const std::string& /*weather*/, const std::string& /*actor*/) {
        return AdminResult{false, "Weather override is not supported."};
    }
    virtual AdminResult setClock(
        std::optional<int64_t> /*day*/,
        const std::optional<std::string>& /*season*/,
        std::optional<int> /*timeOfDayPermille*/,
        const std::string& /*actor*/
    ) {
        return AdminResult{false, "Clock override is not supported."};
    }
    virtual AdminLuaEvalResult evalLua(const std::string& /*code*/, bool dryRun, const std::string& /*actor*/) {
        AdminLuaEvalResult r;
        r.ok = false;
        r.dryRun = dryRun;
        r.error = "Lua eval is not supported.";
        return r;
    }
    virtual std::vector<AdminEventTraceEntry> eventTrace(
        std::optional<int> /*eventId*/ = std::nullopt,
        const std::optional<std::string>& /*player*/ = std::nullopt,
        int /*limit*/ = 50
    ) {
        return {};
    }
    virtual std::optional<domain::validation::PlayabilityReport> playability() { return std::nullopt; }
    virtual AdminMapPatchResult mapPatch(const std::string& /*patchJson*/, bool dryRun, const std::string& /*actor*/) {
        AdminMapPatchResult r;
        r.ok = false;
        r.applied = false;
        r.dryRun = dryRun;
        r.message = "Map patches are not supported.";
        return r;
    }
    virtual AdminMapPatchResult mapPatchUndo(const std::string& /*undoId*/, bool dryRun, const std::string& /*actor*/) {
        AdminMapPatchResult r;
        r.ok = false;
        r.applied = false;
        r.dryRun = dryRun;
        r.message = "Map patches are not supported.";
        return r;
    }
};

} // namespace morgana::server::admin
