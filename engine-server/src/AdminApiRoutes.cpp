#include "morgana/server/AdminApi.hpp"
#include "morgana/server/AdminRequests.hpp"
#include "morgana/server/ModerationService.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <nlohmann/json.hpp>
#include <regex>
#include <stdexcept>

namespace morgana::server::admin {

namespace {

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

std::optional<int> parseInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto* begin = s.data();
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(begin, end, v);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return v;
}

std::string queryVal(const std::map<std::string, std::string>& q, const std::string& key) {
    auto it = q.find(key);
    return (it == q.end()) ? "" : it->second;
}

template <typename T>
T parseBody(const std::string& body) {
    return domain::schema::fromJson<T>(nlohmann::json::parse(trim(body).empty() ? "{}" : body));
}

template <typename T>
std::string toJsonStr(const T& val) {
    return domain::schema::toJson(val).dump();
}

} // namespace

AdminResponse AdminApi::routeExtended(
    const std::string& verb,
    const std::string& path,
    const std::map<std::string, std::string>& query,
    const std::string& body,
    AdminBackend& backend
) {
    auto needs = [&](std::string_view expected) -> std::optional<AdminResponse> {
        if (verb != expected) return errorResponse(405, "Use " + std::string(expected) + " for " + path);
        return std::nullopt;
    };

    if (path == "/api/status") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.status())); }
    if (path == "/api/metrics") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.metrics())); }
    if (path == "/api/profile") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.profile())); }
    if (path == "/api/players") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.players())); }
    if (path == "/api/players/kick") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<NameRequest>(body);
        return resultResponse(backend.kick(checkName(req.name), cleanReason(req.reason), kActor));
    }
    if (path == "/api/players/mute") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<SanctionRequest>(body);
        const auto dur = ModerationService::parseDuration(req.duration);
        if (!dur.has_value()) throw std::invalid_argument("duration must look like 30m, 12h, 7d or perm");
        return resultResponse(backend.sanction(SanctionKind::MUTE, checkName(req.name), *dur, cleanReason(req.reason), kActor));
    }
    if (path == "/api/players/unmute") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<NameRequest>(body);
        return resultResponse(backend.lift(SanctionKind::MUTE, checkName(req.name), kActor));
    }
    if (path == "/api/players/ban") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<SanctionRequest>(body);
        int64_t dur = 0;
        if (!trim(req.duration).empty()) {
            const auto parsed = ModerationService::parseDuration(req.duration);
            if (!parsed.has_value()) throw std::invalid_argument("duration must look like 30m, 12h, 7d or perm");
            dur = *parsed;
        }
        return resultResponse(backend.sanction(SanctionKind::BAN, checkName(req.name), dur, cleanReason(req.reason), kActor));
    }
    if (path == "/api/players/unban") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<NameRequest>(body);
        return resultResponse(backend.lift(SanctionKind::BAN, checkName(req.name), kActor));
    }
    if (path == "/api/sanctions") {
        if (auto r = needs("GET")) return *r;
        const std::string kindStr = toLower(queryVal(query, "kind"));
        if (kindStr == "ban") return jsonResponse(200, toJsonStr(backend.sanctions(SanctionKind::BAN)));
        if (kindStr == "mute") return jsonResponse(200, toJsonStr(backend.sanctions(SanctionKind::MUTE)));
        throw std::invalid_argument("kind must be ban or mute");
    }
    if (path == "/api/reports") {
        if (auto r = needs("GET")) return *r;
        return jsonResponse(200, toJsonStr(backend.openReports()));
    }
    if (path == "/api/reports/close") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<CloseReportRequest>(body);
        if (req.id <= 0) throw std::invalid_argument("a report id is required");
        return resultResponse(backend.closeReport(req.id, cleanReason(req.note, true), kActor));
    }
    if (path == "/api/audit") {
        if (auto r = needs("GET")) return *r;
        int limit = kDefaultAudit;
        if (auto p = parseInt(queryVal(query, "limit")); p.has_value()) limit = std::clamp(*p, 1, kMaxAudit);
        const std::string n = queryVal(query, "name");
        const std::optional<std::string> filter = trim(n).empty() ? std::nullopt : std::optional<std::string>(n.substr(0, std::min(kMaxName, n.size())));
        return jsonResponse(200, toJsonStr(backend.audit(filter, limit)));
    }
    if (path == "/api/reload") {
        if (auto r = needs("POST")) return *r;
        return resultResponse(backend.reloadContent(kActor));
    }
    if (path == "/api/broadcast") {
        if (auto r = needs("POST")) return *r;
        const std::string msg = trim(parseBody<BroadcastRequest>(body).message);
        if (msg.empty()) throw std::invalid_argument("a message is required");
        if (msg.size() > kMaxMessage) throw std::invalid_argument("the message is too long (max " + std::to_string(kMaxMessage) + " characters)");
        return resultResponse(backend.broadcast(msg, kActor));
    }
    if (path == "/api/accounts") {
        if (verb == "GET") return jsonResponse(200, toJsonStr(backend.accounts()));
        if (verb == "POST") {
            const auto req = parseBody<CreateAccountRequest>(body);
            if (req.password.size() > kMaxPassword) throw std::invalid_argument("the password is too long");
            return resultResponse(backend.createAccount(checkName(req.username), req.password, kActor));
        }
        return errorResponse(405, "Use GET or POST for " + path);
    }
    if (path == "/api/accounts/access") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<SetAccessRequest>(body);
        return resultResponse(backend.setAccess(checkName(req.username), trim(req.access), kActor));
    }
    if (path == "/api/characters") {
        if (verb == "GET") {
            const std::string acc = queryVal(query, "account");
            const std::optional<std::string> filter = trim(acc).empty() ? std::nullopt : std::optional<std::string>(acc.substr(0, std::min(kMaxName, acc.size())));
            return jsonResponse(200, toJsonStr(backend.characters(filter)));
        }
        if (verb == "POST") {
            const auto req = parseBody<CreateCharacterRequest>(body);
            return resultResponse(backend.createCharacter(checkName(req.account), trim(req.name), req.classId, req.spriteId, kActor));
        }
        return errorResponse(405, "Use GET or POST for " + path);
    }
    if (path == "/api/tickets") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<TicketRequest>(body);
        const int64_t ttl = std::clamp<int64_t>(req.ttlSeconds, 1, 86'400);
        const auto ticket = backend.mintTicket(checkName(req.username), ttl, kActor);
        if (!ticket.has_value()) {
            return errorResponse(400, "Dev login is off: start the server with --dev-login (or MORGANA_DEV_LOGIN=1), or the account does not exist.");
        }
        return jsonResponse(200, toJsonStr(*ticket));
    }
    if (path == "/api/players/warp") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<WarpRequest>(body);
        return resultResponse(backend.warp(checkName(req.name), req.mapId, req.x, req.y, kActor));
    }
    if (path == "/api/players/give") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<GiveRequest>(body);
        if (req.amount < 1 || req.amount > kMaxGive) throw std::invalid_argument("amount must be 1 to " + std::to_string(kMaxGive));
        return resultResponse(backend.give(checkName(req.name), req.itemId, req.amount, kActor));
    }
    if (path == "/api/content") {
        if (auto r = needs("GET")) return *r;
        const std::string colStr = queryVal(query, "collection");
        const std::optional<std::string> col = trim(colStr).empty() ? std::nullopt : std::optional<std::string>(colStr);
        const auto entries = backend.contentList(col);
        if (queryVal(query, "full") == "true" && col.has_value()) {
            std::string payload = "[";
            bool first = true;
            for (const auto& entry : entries) {
                const auto doc = backend.contentGet(entry.collection, entry.id);
                if (!doc.has_value()) continue;
                const std::string t = trim(*doc);
                if (t.empty() || t.front() != '{') continue;
                if (!first) payload.push_back(',');
                first = false;
                payload += t;
            }
            payload.push_back(']');
            return jsonResponse(200, payload);
        }
        return jsonResponse(200, toJsonStr(entries));
    }
    if (path == "/api/inspect/player") {
        if (auto r = needs("GET")) return *r;
        const auto player = backend.inspectPlayer(checkName(queryVal(query, "name")));
        if (!player.has_value()) return errorResponse(404, "Player not found or offline.");
        return jsonResponse(200, toJsonStr(*player));
    }
    if (path == "/api/inspect/map") {
        if (auto r = needs("GET")) return *r;
        const auto mapId = parseInt(queryVal(query, "mapId"));
        if (!mapId.has_value()) throw std::invalid_argument("a valid mapId query parameter is required");
        const bool ascii = (queryVal(query, "ascii") == "true");
        const bool summary = ascii || (queryVal(query, "summary") != "false");
        const auto map = backend.inspectMap(*mapId, summary, ascii);
        if (!map.has_value()) return errorResponse(404, "Map " + std::to_string(*mapId) + " not found.");
        return jsonResponse(200, toJsonStr(*map));
    }
    if (path == "/api/errors") {
        if (auto r = needs("GET")) return *r;
        int limit = 50;
        if (auto p = parseInt(queryVal(query, "limit")); p.has_value()) limit = std::clamp(*p, 1, 200);
        return jsonResponse(200, toJsonStr(backend.recentErrors(limit)));
    }
    if (path == "/api/game-json") {
        if (verb == "GET") {
            const auto doc = backend.gameJsonGet();
            if (!doc.has_value()) return errorResponse(404, "game.json not found.");
            return jsonResponse(200, *doc);
        }
        if (verb == "PUT") {
            if (trim(body).empty()) throw std::invalid_argument("a JSON document is required");
            return resultResponse(backend.gameJsonPut(body, kActor));
        }
        return errorResponse(405, "Use GET or PUT for /api/game-json");
    }
    if (path == "/api/schemas") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.schemaList())); }
    if (path == "/api/modules") {
        if (verb == "GET") return jsonResponse(200, toJsonStr(backend.modulesGet()));
        if (verb == "PUT") return resultResponse(backend.modulesPut(parseBody<SetModulesRequest>(body).disabled, kActor));
        return errorResponse(405, "Use GET or PUT for /api/modules");
    }
    if (path == "/api/assets") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.assetsList())); }
    if (path == "/api/assets/upload") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<AssetUploadRequest>(body);
        return resultResponse(backend.assetUploadPng(trim(req.kind), req.assetId, trim(req.pngBase64), kActor));
    }
    if (path == "/api/world/state") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.worldState())); }
    if (path == "/api/world/flag") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<WorldFlagRequest>(body);
        return resultResponse(backend.setWorldFlag(trim(req.id), req.value, kActor));
    }
    if (path == "/api/world/text") {
        if (verb == "GET") return jsonResponse(200, toJsonStr(backend.worldText(queryVal(query, "prefix"))));
        if (verb == "PUT") {
            const auto req = parseBody<WorldTextRequest>(body);
            return resultResponse(backend.setWorldText(trim(req.key), req.value, kActor));
        }
        return errorResponse(405, "Use GET or PUT for /api/world/text");
    }
    if (path == "/api/world/advance-ticks") {
        if (auto r = needs("POST")) return *r;
        return resultResponse(backend.advanceTicks(parseBody<AdvanceTicksRequest>(body).ticks, kActor));
    }
    if (path == "/api/world/weather") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<WeatherOverrideRequest>(body);
        return resultResponse(backend.setWeather(req.mapId, trim(req.weather), kActor));
    }
    if (path == "/api/world/clock") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<SetClockRequest>(body);
        std::optional<std::string> season = req.season.has_value() ? std::optional<std::string>(trim(*req.season)) : std::nullopt;
        return resultResponse(backend.setClock(req.day, season, req.timeOfDayPermille, kActor));
    }
    if (path == "/api/sim/snapshots") { if (auto r = needs("GET")) return *r; return jsonResponse(200, toJsonStr(backend.listSnapshots())); }
    if (path == "/api/sim/snapshot") {
        if (auto r = needs("POST")) return *r;
        return resultResponse(backend.createSnapshot(trim(parseBody<SnapshotRequest>(body).name), kActor));
    }
    if (path == "/api/sim/restore") {
        if (auto r = needs("POST")) return *r;
        return resultResponse(backend.restoreSnapshot(trim(parseBody<SnapshotRequest>(body).name), kActor));
    }
    if (path == "/api/lua/eval") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<LuaEvalRequest>(body);
        return jsonResponse(200, toJsonStr(backend.evalLua(req.code, req.dryRun, kActor)));
    }
    if (path == "/api/events/trace") {
        if (auto r = needs("GET")) return *r;
        const std::optional<int> eventId = parseInt(queryVal(query, "eventId"));
        const std::string p = queryVal(query, "player");
        const std::optional<std::string> player = trim(p).empty() ? std::nullopt : std::optional<std::string>(p.substr(0, std::min(kMaxName, p.size())));
        int limit = 50;
        if (auto lp = parseInt(queryVal(query, "limit")); lp.has_value()) limit = std::clamp(*lp, 1, 128);
        return jsonResponse(200, toJsonStr(backend.eventTrace(eventId, player, limit)));
    }
    if (path == "/api/maps/patch") {
        if (auto r = needs("POST")) return *r;
        const auto j = nlohmann::json::parse(trim(body).empty() ? "{}" : body);
        const std::string patchStr = j.contains("patch") ? j["patch"].dump() : "null";
        const bool dryRun = j.value("dryRun", true);
        return jsonResponse(200, toJsonStr(backend.mapPatch(patchStr, dryRun, kActor)));
    }
    if (path == "/api/maps/undo") {
        if (auto r = needs("POST")) return *r;
        const auto req = parseBody<MapPatchUndoRequest>(body);
        const std::string id = trim(req.undoId);
        return jsonResponse(200, toJsonStr(backend.mapPatchUndo(id.substr(0, std::min(kMaxName, id.size())), req.dryRun, kActor)));
    }
    if (path == "/api/lint/playability") {
        if (auto r = needs("GET")) return *r;
        auto report = backend.playability();
        if (!report.has_value()) return errorResponse(404, "This server has no content to lint.");
        const std::string sev = toLower(queryVal(query, "severity"));
        auto minimum = domain::validation::PlayabilitySeverity::WARNING;
        if (sev == "error") minimum = domain::validation::PlayabilitySeverity::ERROR;
        else if (sev == "info") minimum = domain::validation::PlayabilitySeverity::INFO;
        std::vector<domain::validation::PlayabilityIssue> filtered;
        for (const auto& i : report->issues) {
            if (static_cast<int>(i.severity) <= static_cast<int>(minimum)) filtered.push_back(i);
        }
        report->issues = std::move(filtered);
        return jsonResponse(200, toJsonStr(*report));
    }
    if (path.compare(0, 13, "/api/schemas/") == 0) {
        if (verb != "GET") return errorResponse(405, "Use GET for " + path);
        const std::string name = path.substr(13);
        static const std::regex kSchemaPat("[a-z0-9_.-]{1,40}");
        if (!std::regex_match(name, kSchemaPat)) throw std::invalid_argument("Invalid schema name.");
        const auto raw = backend.schemaGet(name);
        if (!raw.has_value()) return errorResponse(404, "Unknown schema '" + name + "'.");
        return jsonResponse(200, *raw);
    }
    if (path.compare(0, 12, "/api/assets/") == 0) {
        if (verb != "GET") return errorResponse(405, "Use GET for " + path);
        const std::string rel = path.substr(12);
        static const std::regex kAssetPat("[a-zA-Z0-9_./-]{1,120}");
        if (rel.find("..") != std::string::npos || !std::regex_match(rel, kAssetPat)) {
            throw std::invalid_argument("Invalid asset path.");
        }
        const auto bin = backend.assetFile(rel);
        if (!bin.has_value()) return errorResponse(404, "Asset '" + rel + "' not found.");
        return AdminResponse{200, bin->contentType, bin->bytes, securityHeaders()};
    }
    if (path.compare(0, 13, "/api/content/") == 0) {
        return content(verb, path.substr(13), body, backend);
    }
    return errorResponse(404, "Not found");
}

AdminResponse AdminApi::content(
    const std::string& verb,
    const std::string& rest,
    const std::string& body,
    AdminBackend& backend
) {
    const size_t slash = rest.find('/');
    static const std::regex kColPat("[a-z_]{1,24}");
    if (slash == std::string::npos || rest.find('/', slash + 1) != std::string::npos) {
        throw std::invalid_argument("use /api/content/<collection>/<id>");
    }
    const std::string col = rest.substr(0, slash);
    const auto id = parseInt(rest.substr(slash + 1));
    if (!id.has_value() || *id <= 0 || !std::regex_match(col, kColPat)) {
        throw std::invalid_argument("use /api/content/<collection>/<id>");
    }
    if (verb == "GET") {
        const auto doc = backend.contentGet(col, *id);
        if (!doc.has_value()) return errorResponse(404, "No such document.");
        return jsonResponse(200, *doc);
    }
    if (verb == "PUT") {
        if (trim(body).empty()) throw std::invalid_argument("a JSON document is required");
        return resultResponse(backend.contentPut(col, *id, body, kActor));
    }
    if (verb == "DELETE") {
        return resultResponse(backend.contentDelete(col, *id, kActor));
    }
    return errorResponse(405, "Use GET, PUT or DELETE for /api/content/" + col + "/" + std::to_string(*id));
}

} // namespace morgana::server::admin
