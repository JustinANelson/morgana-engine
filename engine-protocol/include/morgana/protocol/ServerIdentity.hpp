#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::protocol::tls {

// Exact port of shared-protocol/.../tls/ServerIdentity.kt.
struct Fingerprint {
    static std::string ofDer(const uint8_t* der, size_t len);
    static std::string ofDer(const std::vector<uint8_t>& der);
    static std::optional<std::string> normalize(std::string_view text);
    static std::string display(std::string_view fingerprint);
};

struct InviteCode {
    static constexpr std::string_view kScheme = "morgana://";
    static constexpr int kDefaultPort = 7001;

    std::string host;
    int port = kDefaultPort;
    std::optional<std::string> fingerprint = std::nullopt;

    std::string format() const;
    bool operator==(const InviteCode&) const = default;

    static bool hasExplicitPort(std::string_view text);
    static std::optional<InviteCode> parse(std::string_view text);
};

class KnownHostStore {
public:
    virtual ~KnownHostStore() = default;
    virtual std::optional<std::string> fingerprintFor(std::string_view host, int port) const = 0;
    virtual void remember(std::string_view host, int port, std::string_view fingerprint) = 0;
    virtual void forget(std::string_view host, int port) = 0;
};

class InMemoryKnownHosts final : public KnownHostStore {
public:
    static std::string key(std::string_view host, int port);
    std::optional<std::string> fingerprintFor(std::string_view host, int port) const override;
    void remember(std::string_view host, int port, std::string_view fingerprint) override;
    void forget(std::string_view host, int port) override;

private:
    mutable std::mutex mutex_;
    std::map<std::string, std::string> map_;
};

class FileKnownHosts final : public KnownHostStore {
public:
    explicit FileKnownHosts(std::string filePath);
    std::optional<std::string> fingerprintFor(std::string_view host, int port) const override;
    void remember(std::string_view host, int port, std::string_view fingerprint) override;
    void forget(std::string_view host, int port) override;

private:
    void saveLocked() const;

    std::string filePath_;
    mutable std::mutex mutex_;
    std::map<std::string, std::string> map_;
};

// Portable decision policy mirroring IdentityTrustManager.kt.
enum class TrustDecision {
    Trusted,
    InviteMismatch,
    IdentityChanged,
    UnknownServer,
    NoCertificate,
};

struct TrustResult {
    TrustDecision decision = TrustDecision::UnknownServer;
    std::string observedFingerprint;
    std::string expectedFingerprint;
    std::string message;
};

struct IdentityTrustPolicy {
    static TrustResult verify(
        std::string_view host,
        int port,
        const std::optional<std::string>& pinned,
        const KnownHostStore& known,
        const std::vector<uint8_t>& leafCertDer,
        bool trustedByAuthority
    );
};

} // namespace morgana::protocol::tls
