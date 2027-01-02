#pragma once

#include "morgana/server/ConnectionGate.hpp"
#include "morgana/server/MorganaWorldCoordinator.hpp"
#include "morgana/server/ServerTls.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace morgana::server {

// Exact port of RawFloodGuard in MorganaNettyServer.kt.
class RawFloodGuard {
public:
    static constexpr int kMaxPerSecond = 400;
    static constexpr size_t kMaxPreAuthChars = 8192;

    bool allow(int64_t nowNanos) noexcept;

private:
    int64_t windowStartNanos_ = 0;
    int count_ = 0;
};

// Exact port of server-app/.../MorganaNettyServer.kt using Standalone Asio + Mbed TLS 3.6.3.
class MorganaTcpServer {
public:
    static constexpr int kDefaultPort = 7001;
    static constexpr int kDefaultIdleTimeoutSeconds = 75;
    static constexpr size_t kMaxFrameBytes = 2 * 1024 * 1024;
    static constexpr const char* kWebSocketPortEnv = "MORGANA_WS_PORT";
    static constexpr const char* kBindHostEnv = "MORGANA_BIND_HOST";

    using WikiSourceFn = std::function<std::map<std::string, std::vector<uint8_t>>()>;

    struct Options {
        int port = kDefaultPort;
        std::shared_ptr<tls::ServerTls> tls = nullptr;
        ConnectionGate* gate = nullptr;
        std::optional<int> webSocketPort = std::nullopt;
        int idleTimeoutSeconds = kDefaultIdleTimeoutSeconds;
        std::optional<std::filesystem::path> webClientDir = std::nullopt;
        WikiSourceFn wikiSource = {};
    };

    explicit MorganaTcpServer(MorganaWorldCoordinator& coordinator);
    MorganaTcpServer(MorganaWorldCoordinator& coordinator, Options options);
    ~MorganaTcpServer();

    MorganaTcpServer(const MorganaTcpServer&) = delete;
    MorganaTcpServer& operator=(const MorganaTcpServer&) = delete;

    void start();
    void close();

    int boundPort() const noexcept;
    std::optional<int> boundWebSocketPort() const noexcept;
    ConnectionGate* gate() const noexcept;
    std::shared_ptr<tls::ServerTls> tls() const noexcept;

    static std::vector<std::pair<std::string, std::string>> browserAddresses();

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace morgana::server
