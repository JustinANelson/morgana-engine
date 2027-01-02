#include "morgana/server/CoordinatorAdminBackend.hpp"
#include "morgana/persistence/ContentSchemaExporter.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::server::admin {

namespace {

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string stripSuffix(std::string s, std::string_view suffix) {
    if (s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0) {
        s.resize(s.size() - suffix.size());
    }
    return s;
}

} // namespace

CoordinatorAdminBackend::CoordinatorAdminBackend(MorganaWorldCoordinator& coordinator)
    : coordinator_(coordinator) {}

AdminStatus CoordinatorAdminBackend::status() { return coordinator_.adminStatus(); }
std::vector<AdminMetricSample> CoordinatorAdminBackend::metrics() { return coordinator_.adminMetrics(); }
std::vector<AdminPlayer> CoordinatorAdminBackend::players() { return coordinator_.adminPlayers(); }

AdminResult CoordinatorAdminBackend::kick(const std::string& name, const std::string& reason, const std::string& actor) {
    return coordinator_.adminKick(name, reason, actor);
}

AdminResult CoordinatorAdminBackend::sanction(
    SanctionKind kind,
    const std::string& name,
    int64_t durationMillis,
    const std::string& reason,
    const std::string& actor
) {
    return coordinator_.adminSanction(kind, name, durationMillis, reason, actor);
}

AdminResult CoordinatorAdminBackend::lift(SanctionKind kind, const std::string& name, const std::string& actor) {
    return coordinator_.adminLift(kind, name, actor);
}

std::vector<Sanction> CoordinatorAdminBackend::sanctions(SanctionKind kind) {
    return coordinator_.moderation().activeList(kind);
}

std::vector<Report> CoordinatorAdminBackend::openReports() {
    return coordinator_.moderation().openReports();
}

AdminResult CoordinatorAdminBackend::closeReport(int id, const std::string& note, const std::string& actor) {
    const auto closed = coordinator_.moderation().closeReport(id, actor, note);
    return closed.has_value()
        ? AdminResult{true, "Closed report #" + std::to_string(id) + "."}
        : AdminResult{false, "No open report #" + std::to_string(id) + "."};
}

std::vector<AuditEntry> CoordinatorAdminBackend::audit(const std::optional<std::string>& name, int limit) {
    return coordinator_.moderation().recentAudit(name, limit);
}

AdminResult CoordinatorAdminBackend::reloadContent(const std::string& actor) {
    return coordinator_.adminReload(actor);
}

AdminResult CoordinatorAdminBackend::broadcast(const std::string& message, const std::string& actor) {
    return coordinator_.adminBroadcast(message, actor);
}

std::vector<AdminAccount> CoordinatorAdminBackend::accounts() { return coordinator_.adminAccounts(); }

AdminResult CoordinatorAdminBackend::createAccount(const std::string& username, const std::string& password, const std::string& actor) {
    return coordinator_.adminCreateAccount(username, password, actor);
}

AdminResult CoordinatorAdminBackend::deleteAccount(const std::string& username, const std::string& actor) {
    return coordinator_.adminDeleteAccount(username, actor);
}

AdminResult CoordinatorAdminBackend::resetPassword(const std::string& username, const std::string& newPassword, const std::string& actor) {
    return coordinator_.adminResetPassword(username, newPassword, actor);
}

AdminResult CoordinatorAdminBackend::setAccess(const std::string& username, const std::string& access, const std::string& actor) {
    return coordinator_.adminSetAccess(username, access, actor);
}

std::vector<AdminCharacter> CoordinatorAdminBackend::characters(const std::optional<std::string>& account) {
    return coordinator_.adminCharacters(account);
}

AdminResult CoordinatorAdminBackend::createCharacter(
    const std::string& account,
    const std::string& name,
    int classId,
    int spriteId,
    const std::string& actor
) {
    return coordinator_.adminCreateCharacter(account, name, classId, spriteId, actor);
}

AdminResult CoordinatorAdminBackend::deleteCharacter(const std::string& name, const std::string& actor) {
    return coordinator_.adminDeleteCharacter(name, actor);
}

std::optional<AdminTicket> CoordinatorAdminBackend::mintTicket(const std::string& username, int64_t ttlSeconds, const std::string& actor) {
    return coordinator_.adminMintTicket(username, ttlSeconds, actor);
}

AdminResult CoordinatorAdminBackend::warp(const std::string& name, int mapId, int x, int y, const std::string& actor) {
    return coordinator_.adminWarp(name, mapId, x, y, actor);
}

AdminResult CoordinatorAdminBackend::give(const std::string& name, int itemId, int amount, const std::string& actor) {
    return coordinator_.adminGive(name, itemId, amount, actor);
}

std::vector<AdminContentEntry> CoordinatorAdminBackend::contentList(const std::optional<std::string>& collection) {
    return coordinator_.adminContentList(collection);
}

std::optional<std::string> CoordinatorAdminBackend::contentGet(const std::string& collection, int id) {
    return coordinator_.adminContentGet(collection, id);
}

AdminResult CoordinatorAdminBackend::contentPut(const std::string& collection, int id, const std::string& json, const std::string& actor) {
    return coordinator_.adminContentPut(collection, id, json, actor);
}

AdminResult CoordinatorAdminBackend::contentDelete(const std::string& collection, int id, const std::string& actor) {
    return coordinator_.adminContentDelete(collection, id, actor);
}

AdminModulesResponse CoordinatorAdminBackend::modulesGet() { return coordinator_.adminModulesGet(); }

AdminResult CoordinatorAdminBackend::modulesPut(const std::vector<std::string>& disabled, const std::string& actor) {
    return coordinator_.adminModulesPut(disabled, actor);
}

AdminAssetListResponse CoordinatorAdminBackend::assetsList() { return coordinator_.adminAssetsList(); }

std::optional<AdminBinaryResponse> CoordinatorAdminBackend::assetFile(const std::string& path) {
    return coordinator_.adminAssetFile(path);
}

AdminResult CoordinatorAdminBackend::assetUploadPng(
    const std::string& kind,
    int assetId,
    const std::string& pngBase64,
    const std::string& actor
) {
    return coordinator_.adminAssetUploadPng(kind, assetId, pngBase64, actor);
}

std::optional<AdminPlayerDetail> CoordinatorAdminBackend::inspectPlayer(const std::string& name) {
    return coordinator_.adminInspectPlayer(name);
}

std::optional<AdminMapDetail> CoordinatorAdminBackend::inspectMap(int mapId, bool summary, bool ascii) {
    return coordinator_.adminInspectMap(mapId, summary, ascii);
}

std::vector<AdminErrorEntry> CoordinatorAdminBackend::recentErrors(int limit) {
    return coordinator_.adminRecentErrors(limit);
}

std::optional<std::string> CoordinatorAdminBackend::gameJsonGet() { return coordinator_.adminGameJsonGet(); }

AdminResult CoordinatorAdminBackend::gameJsonPut(const std::string& json, const std::string& actor) {
    return coordinator_.adminGameJsonPut(json, actor);
}

AdminProfileReport CoordinatorAdminBackend::profile() { return coordinator_.adminProfile(); }

std::vector<std::string> CoordinatorAdminBackend::schemaList() {
    std::vector<std::string> out;
    out.push_back("game");
    for (const auto& e : domain::schema::EnumTraits<domain::validation::ContentCollection>::entries()) {
        out.push_back(domain::validation::contentCollectionDirectory(e.value));
    }
    return out;
}

std::optional<std::string> CoordinatorAdminBackend::schemaGet(const std::string& name) {
    std::string normalized = stripSuffix(stripSuffix(toLower(name), ".schema.json"), ".json");
    if (normalized == "game") {
        return persistence::ContentSchemaExporter::gameDefinitionSchema().dump();
    }
    for (const auto& e : domain::schema::EnumTraits<domain::validation::ContentCollection>::entries()) {
        const std::string dir = domain::validation::contentCollectionDirectory(e.value);
        if (dir == normalized || stripSuffix(dir, "s") == normalized) {
            return persistence::ContentSchemaExporter::schemaFor(e.value).dump();
        }
    }
    return std::nullopt;
}

AdminWorldState CoordinatorAdminBackend::worldState() { return coordinator_.adminWorldState(); }

AdminResult CoordinatorAdminBackend::setWorldFlag(const std::string& id, bool value, const std::string& actor) {
    return coordinator_.adminSetWorldFlag(id, value, actor);
}

std::map<std::string, std::string> CoordinatorAdminBackend::worldText(const std::string& prefix) {
    return coordinator_.adminWorldText(prefix);
}

AdminResult CoordinatorAdminBackend::setWorldText(const std::string& key, const std::string& value, const std::string& actor) {
    return coordinator_.adminSetWorldText(key, value, actor);
}

AdminResult CoordinatorAdminBackend::advanceTicks(int ticks, const std::string& actor) {
    return coordinator_.adminAdvanceTicks(ticks, actor);
}

std::vector<AdminSnapshotInfo> CoordinatorAdminBackend::listSnapshots() {
    return coordinator_.adminListSnapshots();
}

AdminResult CoordinatorAdminBackend::createSnapshot(const std::string& name, const std::string& actor) {
    return coordinator_.adminCreateSnapshot(name, actor);
}

AdminResult CoordinatorAdminBackend::restoreSnapshot(const std::string& name, const std::string& actor) {
    return coordinator_.adminRestoreSnapshot(name, actor);
}

AdminResult CoordinatorAdminBackend::setWeather(int mapId, const std::string& weather, const std::string& actor) {
    return coordinator_.adminSetWeather(mapId, weather, actor);
}

AdminResult CoordinatorAdminBackend::setClock(
    std::optional<int64_t> day,
    const std::optional<std::string>& season,
    std::optional<int> timeOfDayPermille,
    const std::string& actor
) {
    return coordinator_.adminSetClock(day, season, timeOfDayPermille, actor);
}

AdminLuaEvalResult CoordinatorAdminBackend::evalLua(const std::string& code, bool dryRun, const std::string& actor) {
    return coordinator_.adminEvalLua(code, dryRun, actor);
}

std::vector<AdminEventTraceEntry> CoordinatorAdminBackend::eventTrace(
    std::optional<int> eventId,
    const std::optional<std::string>& player,
    int limit
) {
    return coordinator_.adminEventTrace(eventId, player, limit);
}

std::optional<domain::validation::PlayabilityReport> CoordinatorAdminBackend::playability() {
    return coordinator_.adminPlayability();
}

AdminMapPatchResult CoordinatorAdminBackend::mapPatch(const std::string& patchJson, bool dryRun, const std::string& actor) {
    return coordinator_.adminMapPatch(patchJson, dryRun, actor);
}

AdminMapPatchResult CoordinatorAdminBackend::mapPatchUndo(const std::string& undoId, bool dryRun, const std::string& actor) {
    return coordinator_.adminMapPatchUndo(undoId, dryRun, actor);
}

} // namespace morgana::server::admin
