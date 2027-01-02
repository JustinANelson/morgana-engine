#include "morgana/server/AdminApi.hpp"
#include "morgana/protocol/CryptoSha256.hpp"
#include "morgana/server/AdminRequests.hpp"
#include "morgana/server/ServerConsoleCommands.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace morgana::server::admin {

namespace {

int64_t systemNowMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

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

bool startsWithIgnoreCase(std::string_view s, std::string_view prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

int hexDigit(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string urlDecode(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = hexDigit(s[i + 1]);
            const int lo = hexDigit(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
            } else {
                out.push_back(s[i]);
            }
        } else {
            out.push_back(s[i]);
        }
    }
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

struct ServerStoppedError : std::runtime_error {
    ServerStoppedError() : std::runtime_error("stopped") {}
};

bool isContentBodyPath(std::string_view path) {
    return path.compare(0, 13, "/api/content/") == 0 ||
           path == "/api/game-json" ||
           path == "/api/maps/patch" ||
           path == "/api/assets/upload";
}

} // namespace

AdminApi::AdminApi(
    BackendProvider backendProvider,
    std::string token,
    ClockFn clock,
    ResourceFn resource,
    ServerLogBuffer* logBuffer,
    ServerLifecycle* lifecycle
) : backendProvider_(std::move(backendProvider)),
    token_(std::move(token)),
    clock_(clock ? std::move(clock) : ClockFn(systemNowMillis)),
    resource_(std::move(resource)),
    logBuffer_(logBuffer),
    lifecycle_(lifecycle) {}

AdminApi::AdminApi(
    AdminBackend& backend,
    std::string token,
    ClockFn clock,
    ResourceFn resource,
    ServerLogBuffer* logBuffer,
    ServerLifecycle* lifecycle
) : AdminApi([&backend]() { return &backend; }, std::move(token), std::move(clock), std::move(resource), logBuffer, lifecycle) {}

const std::map<std::string, std::string>& AdminApi::securityHeaders() {
    static const std::map<std::string, std::string> kHeaders = {
        {"Cache-Control", "no-store"},
        {"X-Content-Type-Options", "nosniff"},
        {"X-Frame-Options", "DENY"},
        {"Referrer-Policy", "no-referrer"}
    };
    return kHeaders;
}

const std::map<std::string, std::pair<std::string, std::string>>& AdminApi::panelFiles() {
    static const std::map<std::string, std::pair<std::string, std::string>> kFiles = {
        {"/", {"index.html", "text/html; charset=utf-8"}},
        {"/index.html", {"index.html", "text/html; charset=utf-8"}},
        {"/app-studio-schema.js", {"app-studio-schema.js", "text/javascript; charset=utf-8"}},
        {"/app-studio-visuals.js", {"app-studio-visuals.js", "text/javascript; charset=utf-8"}},
        {"/app-studio.js", {"app-studio.js", "text/javascript; charset=utf-8"}},
        {"/app-world.js", {"app-world.js", "text/javascript; charset=utf-8"}},
        {"/app-world-atlas.js", {"app-world-atlas.js", "text/javascript; charset=utf-8"}},
        {"/app-workbench-tools.js", {"app-workbench-tools.js", "text/javascript; charset=utf-8"}},
        {"/app.js", {"app.js", "text/javascript; charset=utf-8"}},
        {"/admin.css", {"admin.css", "text/css; charset=utf-8"}}
    };
    return kFiles;
}

std::map<std::string, std::string> AdminApi::parseQuery(std::string_view raw) {
    std::map<std::string, std::string> out;
    size_t pos = 0;
    while (pos <= raw.size()) {
        const size_t amp = raw.find('&', pos);
        const std::string_view pair = (amp == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, amp - pos);
        const size_t eq = pair.find('=');
        if (eq != std::string_view::npos) {
            out[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
        }
        if (amp == std::string_view::npos) break;
        pos = amp + 1;
    }
    return out;
}

AdminResponse AdminApi::handle(
    std::string_view method,
    std::string_view uri,
    const std::string& body,
    const std::optional<std::string>& authorization,
    const std::string& remote
) {
    const size_t qPos = uri.find('?');
    const size_t hPos = uri.find('#');
    const size_t endPos = std::min(qPos, hPos);
    const std::string path(uri.substr(0, endPos));
    const std::string queryStr = (qPos != std::string_view::npos && (hPos == std::string_view::npos || qPos < hPos))
        ? std::string(uri.substr(qPos + 1, hPos == std::string_view::npos ? std::string_view::npos : hPos - qPos - 1))
        : "";
    const auto query = parseQuery(queryStr);
    const std::string verb = toUpper(method);

    if (auto it = panelFiles().find(path); it != panelFiles().end()) {
        if (verb != "GET" && verb != "HEAD") return errorResponse(405, "Method not allowed");
        if (!resource_) return errorResponse(404, "Not found");
        const auto bytes = resource_(it->second.first);
        if (!bytes.has_value()) return errorResponse(404, "Not found");
        auto hdrs = securityHeaders();
        if (it->second.second.compare(0, 9, "text/html") == 0) {
            hdrs["Content-Security-Policy"] = kPanelCsp;
        }
        return AdminResponse{200, it->second.second, (verb == "HEAD") ? std::vector<uint8_t>{} : *bytes, std::move(hdrs)};
    }

    if (path.compare(0, 5, "/api/") != 0) return errorResponse(404, "Not found");

    if (tooManyFailures(remote)) return errorResponse(429, "Too many failed attempts. Try again in a minute.");
    if (!tokenMatches(authorization)) {
        recordFailure(remote);
        return errorResponse(401, "A valid token is required.");
    }
    const size_t maxBytes = isContentBodyPath(path) ? kMaxContentBody : kMaxBody;
    if (body.size() > maxBytes) return errorResponse(413, "Request too large.");

    try {
        return route(verb, path, query, body);
    } catch (const ServerStoppedError&) {
        return errorResponse(503, "Server is stopped. Start it from Overview or Console.");
    } catch (const nlohmann::json::exception&) {
        return errorResponse(400, "The request body is not valid JSON of the expected shape.");
    } catch (const std::invalid_argument& e) {
        return errorResponse(400, std::string(e.what()).empty() ? "Bad request." : e.what());
    }
}

AdminResponse AdminApi::route(
    const std::string& verb,
    const std::string& path,
    const std::map<std::string, std::string>& query,
    const std::string& body
) {
    auto needs = [&](std::string_view expected) -> std::optional<AdminResponse> {
        if (verb != expected) return errorResponse(405, "Use " + std::string(expected) + " for " + path);
        return std::nullopt;
    };

    if (path == "/api/lifecycle") { if (auto r = needs("GET")) return *r; return lifecycleStatus(); }
    if (path == "/api/lifecycle/save") { if (auto r = needs("POST")) return *r; return lifecycleSave(); }
    if (path == "/api/lifecycle/stop") { if (auto r = needs("POST")) return *r; return lifecycleStop(); }
    if (path == "/api/lifecycle/start") { if (auto r = needs("POST")) return *r; return lifecycleStart(); }
    if (path == "/api/lifecycle/restart") { if (auto r = needs("POST")) return *r; return lifecycleRestart(); }
    if (path == "/api/logs") { if (auto r = needs("GET")) return *r; return logsGet(query); }
    if (path == "/api/logs/clear") { if (auto r = needs("POST")) return *r; return logsClear(); }
    if (path == "/api/console") { if (auto r = needs("POST")) return *r; return consoleExec(body); }

    AdminBackend* backend = backendProvider_ ? backendProvider_() : nullptr;
    if (!backend) throw ServerStoppedError{};
    return routeExtended(verb, path, query, body, *backend);
}

AdminResponse AdminApi::lifecycleStatus() const {
    if (!lifecycle_) {
        AdminLifecycleStatus st;
        st.running = (backendProvider_ && backendProvider_() != nullptr);
        st.canControl = false;
        return jsonResponse(200, domain::schema::toJson(st).dump());
    }
    const auto info = lifecycle_->currentInfo();
    AdminLifecycleStatus st;
    st.running = lifecycle_->isRunning();
    st.canControl = true;
    st.gameName = info.gameName;
    st.portsSummary = formatPortsSummary(info);
    st.tcpPort = info.tcpPort;
    st.webSocketPort = info.webSocketPort;
    st.adminPort = info.adminPort;
    st.devLogin = info.devLogin;
    return jsonResponse(200, domain::schema::toJson(st).dump());
}

AdminResponse AdminApi::lifecycleSave() {
    if (!lifecycle_) return errorResponse(400, "Server lifecycle control is not available.");
    if (!lifecycle_->isRunning()) return errorResponse(400, "Server is stopped.");
    const bool saved = lifecycle_->saveWorld();
    return resultResponse(AdminResult{saved, saved ? "Saved server state." : "Save failed."});
}

AdminResponse AdminApi::lifecycleStop() {
    if (!lifecycle_) return errorResponse(400, "Server lifecycle control is not available.");
    if (!lifecycle_->isRunning()) return resultResponse(AdminResult{true, "Server is already stopped."});
    lifecycle_->stopServer();
    if (logBuffer_) logBuffer_->append("INFO", "Workbench", "Server stopped via Admin Workbench.");
    return resultResponse(AdminResult{true, "Server stopped."});
}

AdminResponse AdminApi::lifecycleStart() {
    if (!lifecycle_) return errorResponse(400, "Server lifecycle control is not available.");
    if (lifecycle_->isRunning()) return resultResponse(AdminResult{true, "Server is already running."});
    const auto info = lifecycle_->startServer();
    const std::string msg = "Server started (" + formatPortsSummary(info) + ").";
    if (logBuffer_) logBuffer_->append("INFO", "Workbench", msg + " via Admin Workbench.");
    return resultResponse(AdminResult{true, msg});
}

AdminResponse AdminApi::lifecycleRestart() {
    if (!lifecycle_) return errorResponse(400, "Server lifecycle control is not available.");
    if (lifecycle_->isRunning()) lifecycle_->stopServer();
    const auto info = lifecycle_->startServer();
    const std::string msg = "Server restarted (" + formatPortsSummary(info) + ").";
    if (logBuffer_) logBuffer_->append("INFO", "Workbench", msg + " via Admin Workbench.");
    return resultResponse(AdminResult{true, msg});
}

AdminResponse AdminApi::logsGet(const std::map<std::string, std::string>& query) const {
    if (!logBuffer_) {
        return jsonResponse(200, domain::schema::toJson(AdminLogsResponse{false, 0, {}}).dump());
    }
    std::string level = "ALL";
    if (auto it = query.find("level"); it != query.end() && !trim(it->second).empty()) level = trim(it->second);
    std::string filter;
    if (auto it = query.find("filter"); it != query.end()) filter = it->second;
    int limit = kDefaultLogLimit;
    if (auto it = query.find("limit"); it != query.end()) {
        if (auto p = parseInt(it->second); p.has_value()) limit = std::clamp(*p, 1, kMaxLogLimit);
    }
    const auto snap = logBuffer_->snapshot(level, filter);
    const size_t start = snap.size() > static_cast<size_t>(limit) ? (snap.size() - static_cast<size_t>(limit)) : 0;
    AdminLogsResponse resp;
    resp.available = true;
    resp.version = logBuffer_->latestVersion();
    for (size_t i = start; i < snap.size(); ++i) {
        resp.entries.push_back(AdminLogEntry{snap[i].timestampMillis, snap[i].level, snap[i].logger, snap[i].message});
    }
    return jsonResponse(200, domain::schema::toJson(resp).dump());
}

AdminResponse AdminApi::logsClear() {
    if (!logBuffer_) return errorResponse(400, "Log buffer is not attached.");
    logBuffer_->clear();
    return resultResponse(AdminResult{true, "Logs cleared."});
}

AdminResponse AdminApi::consoleExec(const std::string& body) {
    const auto req = domain::schema::fromJson<ConsoleCommandRequest>(nlohmann::json::parse(trim(body).empty() ? "{}" : body));
    const std::string cmd = trim(req.command);
    if (cmd.empty()) throw std::invalid_argument("a command is required");
    if (cmd.size() > kMaxConsoleCommand) {
        throw std::invalid_argument("the command is too long (max " + std::to_string(kMaxConsoleCommand) + " characters)");
    }
    if (logBuffer_) logBuffer_->append("INFO", "Console", "> " + cmd);

    const std::string lower = toLower(cmd);
    if (lower == "start") {
        AdminConsoleResponse resp;
        if (!lifecycle_) { resp = {false, {"Lifecycle control is not available."}}; }
        else if (lifecycle_->isRunning()) { resp = {true, {"Server is already running."}}; }
        else {
            const auto info = lifecycle_->startServer();
            resp = {true, {"Server started (" + formatPortsSummary(info) + ")."}};
        }
        if (logBuffer_) for (const auto& l : resp.lines) logBuffer_->append(resp.ok ? "INFO" : "WARN", "Console", l);
        return jsonResponse(200, domain::schema::toJson(resp).dump());
    }
    if (lower == "restart") {
        AdminConsoleResponse resp;
        if (!lifecycle_) { resp = {false, {"Lifecycle control is not available."}}; }
        else {
            if (lifecycle_->isRunning()) lifecycle_->stopServer();
            const auto info = lifecycle_->startServer();
            resp = {true, {"Server restarted (" + formatPortsSummary(info) + ")."}};
        }
        if (logBuffer_) for (const auto& l : resp.lines) logBuffer_->append(resp.ok ? "INFO" : "WARN", "Console", l);
        return jsonResponse(200, domain::schema::toJson(resp).dump());
    }

    AdminBackend* active = backendProvider_ ? backendProvider_() : nullptr;
    if (!active) {
        AdminConsoleResponse resp = (lower == "help" || lower == "?")
            ? AdminConsoleResponse{true, {"Server is stopped. Available commands: start, restart, help."}}
            : AdminConsoleResponse{false, {"Server is stopped. Type 'start' or click Start Server."}};
        if (logBuffer_) for (const auto& l : resp.lines) logBuffer_->append(resp.ok ? "INFO" : "WARN", "Console", l);
        return jsonResponse(200, domain::schema::toJson(resp).dump());
    }

    std::function<void()> onRestart;
    if (lifecycle_) {
        onRestart = [lc = lifecycle_]() {
            if (lc->isRunning()) lc->stopServer();
            lc->startServer();
        };
    }
    const auto out = ServerConsoleCommands(
        *active,
        [lc = lifecycle_]() { if (lc) lc->saveWorld(); },
        [lc = lifecycle_]() { if (lc) lc->stopServer(); },
        onRestart,
        kActor
    ).execute(cmd);
    if (logBuffer_) {
        for (const auto& l : out.lines) logBuffer_->append(out.ok ? "INFO" : "WARN", "Console", l);
    }
    return jsonResponse(200, domain::schema::toJson(AdminConsoleResponse{out.ok, out.lines}).dump());
}

std::string AdminApi::checkName(const std::string& raw) {
    const std::string n = trim(raw);
    if (n.empty()) throw std::invalid_argument("a player name is required");
    if (n.size() > kMaxName) throw std::invalid_argument("that player name is too long");
    return n;
}

std::string AdminApi::cleanReason(const std::string& raw, bool allowBlank) {
    const std::string r = trim(raw);
    if (!allowBlank && r.empty()) throw std::invalid_argument("a reason is required");
    return r.substr(0, std::min(ModerationService::kMaxReason, r.size()));
}

AdminResponse AdminApi::jsonResponse(int status, const std::string& jsonText) {
    return AdminResponse{
        status,
        "application/json; charset=utf-8",
        std::vector<uint8_t>(jsonText.begin(), jsonText.end()),
        securityHeaders()
    };
}

AdminResponse AdminApi::resultResponse(const AdminResult& r) {
    return r.ok ? jsonResponse(200, domain::schema::toJson(r).dump()) : errorResponse(400, r.message);
}

AdminResponse AdminApi::errorResponse(int status, const std::string& message) {
    return jsonResponse(status, domain::schema::toJson(AdminError{message}).dump());
}

bool AdminApi::tokenMatches(const std::optional<std::string>& header) const noexcept {
    if (!header.has_value() || !startsWithIgnoreCase(*header, "Bearer ")) return false;
    const std::string given = trim(std::string_view(*header).substr(7));
    return protocol::CryptoSha256::constantTimeEquals(
        reinterpret_cast<const uint8_t*>(given.data()), given.size(),
        reinterpret_cast<const uint8_t*>(token_.data()), token_.size()
    );
}

bool AdminApi::tooManyFailures(const std::string& remote) {
    std::lock_guard<std::mutex> lock(failuresMu_);
    auto it = failures_.find(remote);
    if (it == failures_.end()) return false;
    const int64_t now = clock_();
    auto& q = it->second;
    while (!q.empty() && (now - q.front()) > kWindowMs) q.pop_front();
    if (q.empty()) {
        failures_.erase(it);
        return false;
    }
    return static_cast<int>(q.size()) >= kMaxAuthFailures;
}

void AdminApi::recordFailure(const std::string& remote) {
    std::lock_guard<std::mutex> lock(failuresMu_);
    if (failures_.size() > kMaxTrackedAddresses) failures_.clear();
    failures_[remote].push_back(clock_());
}

} // namespace morgana::server::admin
