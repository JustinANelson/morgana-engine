#pragma once

#include "morgana/server/AdminBackend.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"

namespace morgana::server::admin {

// Exact port of server-app/.../admin/CoordinatorAdminBackend.kt.
class CoordinatorAdminBackend final : public AdminBackend {
public:
    explicit CoordinatorAdminBackend(MorganaWorldCoordinator& coordinator);

    AdminStatus status() override;
    std::vector<AdminMetricSample> metrics() override;
    std::vector<AdminPlayer> players() override;
    AdminResult kick(const std::string& name, const std::string& reason, const std::string& actor) override;
    AdminResult sanction(
        SanctionKind kind,
        const std::string& name,
        int64_t durationMillis,
        const std::string& reason,
        const std::string& actor
    ) override;
    AdminResult lift(SanctionKind kind, const std::string& name, const std::string& actor) override;
    std::vector<Sanction> sanctions(SanctionKind kind) override;
    std::vector<Report> openReports() override;
    AdminResult closeReport(int id, const std::string& note, const std::string& actor) override;
    std::vector<AuditEntry> audit(const std::optional<std::string>& name, int limit) override;
    AdminResult reloadContent(const std::string& actor) override;
    AdminResult broadcast(const std::string& message, const std::string& actor) override;

    std::vector<AdminAccount> accounts() override;
    AdminResult createAccount(const std::string& username, const std::string& password, const std::string& actor) override;
    AdminResult deleteAccount(const std::string& username, const std::string& actor) override;
    AdminResult resetPassword(const std::string& username, const std::string& newPassword, const std::string& actor) override;
    AdminResult setAccess(const std::string& username, const std::string& access, const std::string& actor) override;
    std::vector<AdminCharacter> characters(const std::optional<std::string>& account) override;
    AdminResult createCharacter(
        const std::string& account,
        const std::string& name,
        int classId,
        int spriteId,
        const std::string& actor
    ) override;
    AdminResult deleteCharacter(const std::string& name, const std::string& actor) override;

    std::optional<AdminTicket> mintTicket(const std::string& username, int64_t ttlSeconds, const std::string& actor) override;
    AdminResult warp(const std::string& name, int mapId, int x, int y, const std::string& actor) override;
    AdminResult give(const std::string& name, int itemId, int amount, const std::string& actor) override;

    std::vector<AdminContentEntry> contentList(const std::optional<std::string>& collection) override;
    std::optional<std::string> contentGet(const std::string& collection, int id) override;
    AdminResult contentPut(const std::string& collection, int id, const std::string& json, const std::string& actor) override;
    AdminResult contentDelete(const std::string& collection, int id, const std::string& actor) override;

    AdminModulesResponse modulesGet() override;
    AdminResult modulesPut(const std::vector<std::string>& disabled, const std::string& actor) override;

    AdminAssetListResponse assetsList() override;
    std::optional<AdminBinaryResponse> assetFile(const std::string& path) override;
    AdminResult assetUploadPng(
        const std::string& kind,
        int assetId,
        const std::string& pngBase64,
        const std::string& actor
    ) override;

    std::optional<AdminPlayerDetail> inspectPlayer(const std::string& name) override;
    std::optional<AdminMapDetail> inspectMap(int mapId, bool summary = false, bool ascii = false) override;
    std::vector<AdminErrorEntry> recentErrors(int limit) override;

    std::optional<std::string> gameJsonGet() override;
    AdminResult gameJsonPut(const std::string& json, const std::string& actor) override;

    AdminProfileReport profile() override;

    std::vector<std::string> schemaList() override;
    std::optional<std::string> schemaGet(const std::string& name) override;

    AdminWorldState worldState() override;
    AdminResult setWorldFlag(const std::string& id, bool value, const std::string& actor) override;
    std::map<std::string, std::string> worldText(const std::string& prefix = "") override;
    AdminResult setWorldText(const std::string& key, const std::string& value, const std::string& actor) override;
    AdminResult advanceTicks(int ticks, const std::string& actor) override;
    std::vector<AdminSnapshotInfo> listSnapshots() override;
    AdminResult createSnapshot(const std::string& name, const std::string& actor) override;
    AdminResult restoreSnapshot(const std::string& name, const std::string& actor) override;
    AdminResult setWeather(int mapId, const std::string& weather, const std::string& actor) override;
    AdminResult setClock(
        std::optional<int64_t> day,
        const std::optional<std::string>& season,
        std::optional<int> timeOfDayPermille,
        const std::string& actor
    ) override;
    AdminLuaEvalResult evalLua(const std::string& code, bool dryRun, const std::string& actor) override;
    std::vector<AdminEventTraceEntry> eventTrace(
        std::optional<int> eventId = std::nullopt,
        const std::optional<std::string>& player = std::nullopt,
        int limit = 50
    ) override;
    std::optional<domain::validation::PlayabilityReport> playability() override;
    AdminMapPatchResult mapPatch(const std::string& patchJson, bool dryRun, const std::string& actor) override;
    AdminMapPatchResult mapPatchUndo(const std::string& undoId, bool dryRun, const std::string& actor) override;

private:
    MorganaWorldCoordinator& coordinator_;
};

} // namespace morgana::server::admin
