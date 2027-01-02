#pragma once

#include "morgana/server/AdminBackend.hpp"
#include "morgana/server/AdminModels.hpp"
#include "morgana/server/ServerGuiInfo.hpp"
#include "morgana/server/ServerLogBuffer.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server::admin {

// Exact port of server-app/.../admin/AdminApi.kt (transport-agnostic routing, auth, validation).
class AdminApi {
public:
    static constexpr const char* kActor = "web-admin";
    static constexpr size_t kMaxBody = 8 * 1024;
    static constexpr size_t kMaxContentBody = 8 * 1024 * 1024;
    static constexpr size_t kMaxPassword = 128;
    static constexpr int kMaxGive = 9999;
    static constexpr size_t kMaxName = 32;
    static constexpr size_t kMaxMessage = 300;
    static constexpr size_t kMaxConsoleCommand = 500;
    static constexpr int kDefaultLogLimit = 300;
    static constexpr int kMaxLogLimit = 2000;
    static constexpr int kDefaultAudit = 50;
    static constexpr int kMaxAudit = 500;
    static constexpr int kMaxAuthFailures = 10;
    static constexpr int64_t kWindowMs = 60'000;
    static constexpr size_t kMaxTrackedAddresses = 1000;

    static constexpr const char* kPanelCsp =
        "default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; "
        "img-src 'self' data: blob:; media-src 'self' blob:; base-uri 'none'; "
        "form-action 'none'; frame-ancestors 'none'";

    using BackendProvider = std::function<AdminBackend*()>;
    using ClockFn = std::function<int64_t()>;
    using ResourceFn = std::function<std::optional<std::vector<uint8_t>>(const std::string&)>;

    AdminApi(
        BackendProvider backendProvider,
        std::string token,
        ClockFn clock = {},
        ResourceFn resource = {},
        ServerLogBuffer* logBuffer = nullptr,
        ServerLifecycle* lifecycle = nullptr
    );

    AdminApi(
        AdminBackend& backend,
        std::string token,
        ClockFn clock = {},
        ResourceFn resource = {},
        ServerLogBuffer* logBuffer = nullptr,
        ServerLifecycle* lifecycle = nullptr
    );

    AdminResponse handle(
        std::string_view method,
        std::string_view uri,
        const std::string& body,
        const std::optional<std::string>& authorization,
        const std::string& remote
    );

    static std::map<std::string, std::string> parseQuery(std::string_view raw);
    static const std::map<std::string, std::string>& securityHeaders();
    static const std::map<std::string, std::pair<std::string, std::string>>& panelFiles();

private:
    AdminResponse route(
        const std::string& verb,
        const std::string& path,
        const std::map<std::string, std::string>& query,
        const std::string& body
    );
    AdminResponse routeExtended(
        const std::string& verb,
        const std::string& path,
        const std::map<std::string, std::string>& query,
        const std::string& body,
        AdminBackend& backend
    );
    AdminResponse lifecycleStatus() const;
    AdminResponse lifecycleSave();
    AdminResponse lifecycleStop();
    AdminResponse lifecycleStart();
    AdminResponse lifecycleRestart();
    AdminResponse logsGet(const std::map<std::string, std::string>& query) const;
    AdminResponse logsClear();
    AdminResponse consoleExec(const std::string& body);
    AdminResponse content(const std::string& verb, const std::string& rest, const std::string& body, AdminBackend& backend);

    static std::string checkName(const std::string& raw);
    static std::string cleanReason(const std::string& raw, bool allowBlank = true);
    static AdminResponse jsonResponse(int status, const std::string& jsonText);
    static AdminResponse resultResponse(const AdminResult& r);
    static AdminResponse errorResponse(int status, const std::string& message);

    bool tokenMatches(const std::optional<std::string>& header) const noexcept;
    bool tooManyFailures(const std::string& remote);
    void recordFailure(const std::string& remote);

    BackendProvider backendProvider_;
    std::string token_;
    ClockFn clock_;
    ResourceFn resource_;
    ServerLogBuffer* logBuffer_;
    ServerLifecycle* lifecycle_;

    std::mutex failuresMu_;
    std::map<std::string, std::deque<int64_t>> failures_;
};

} // namespace morgana::server::admin
