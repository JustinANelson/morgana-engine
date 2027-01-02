#pragma once

#include "morgana/persistence/ServerConfig.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace morgana::server::tls {

// Exact port of server-app/.../tls/ServerTls.kt using Mbed TLS 3.6.3.
// The server must never silently fall back to plaintext when TLS setup fails.
class TlsSetupException : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct TlsIdentity {
    std::string certPem;
    std::string keyPem;
    std::vector<uint8_t> certDer;
    std::string fingerprint;
    std::string notAfterUtc;
};

struct SelfSignedCertificates {
    static constexpr int kValidYears = 10;
    static constexpr const char* kAutoFileName = "server.pem";

    static TlsIdentity generate(const std::string& commonName = "Morgana World");
    static TlsIdentity loadOrCreate(const std::filesystem::path& dir);
    static TlsIdentity load(const std::filesystem::path& file, const std::string& password = "");
};

class ServerTls {
public:
    struct Impl;

    ~ServerTls();
    ServerTls(const ServerTls&) = delete;
    ServerTls& operator=(const ServerTls&) = delete;

    static std::shared_ptr<ServerTls> load(
        const std::filesystem::path& dataDir,
        const std::optional<persistence::TlsConfig>& config,
        persistence::TlsMode defaultMode = persistence::TlsMode::OFF,
        const std::function<std::optional<std::string>(const std::string&)>& env = {}
    );

    persistence::TlsMode mode() const noexcept { return mode_; }
    const std::string& fingerprint() const noexcept { return identity_.fingerprint; }
    const std::string& notAfterUtc() const noexcept { return identity_.notAfterUtc; }
    const std::vector<uint8_t>& certDer() const noexcept { return identity_.certDer; }
    const std::string& certPem() const noexcept { return identity_.certPem; }

    Impl* impl() noexcept { return impl_.get(); }
    const Impl* impl() const noexcept { return impl_.get(); }

private:
    ServerTls(persistence::TlsMode mode, TlsIdentity identity, std::unique_ptr<Impl> impl);

    persistence::TlsMode mode_;
    TlsIdentity identity_;
    std::unique_ptr<Impl> impl_;
};

// Exact port of ContentTool.kt's `tlsCommand`.
int runTlsCommand(
    const std::filesystem::path& dataDir,
    const std::string& publicHost,
    int port,
    std::ostream& out,
    std::ostream& err
);

} // namespace morgana::server::tls
