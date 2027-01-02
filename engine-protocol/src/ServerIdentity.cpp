#include "morgana/protocol/ServerIdentity.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace morgana::protocol::tls {

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string toUpperAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

std::string_view trimAscii(std::string_view s) noexcept {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool startsWithIgnoreCase(std::string_view s, std::string_view prefix) noexcept {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

int hexVal(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

std::string urlDecode(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = hexVal(s[i + 1]);
            const int lo = hexVal(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
            out.push_back(s[i]);
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::optional<int> parsePortStrict(std::string_view s) noexcept {
    if (s.empty()) return std::nullopt;
    int port = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), port);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return port;
}

} // namespace

std::string Fingerprint::ofDer(const uint8_t* der, size_t len) {
    return CryptoSha256::sha256Hex(der, len);
}

std::string Fingerprint::ofDer(const std::vector<uint8_t>& der) {
    return CryptoSha256::sha256Hex(der);
}

std::optional<std::string> Fingerprint::normalize(std::string_view text) {
    std::string clean;
    clean.reserve(text.size());
    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isspace(c) || ch == ':') continue;
        clean.push_back(static_cast<char>(std::tolower(c)));
    }
    if (clean.size() != 64) return std::nullopt;
    for (char ch : clean) {
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return std::nullopt;
    }
    return clean;
}

std::string Fingerprint::display(std::string_view fingerprint) {
    std::string out;
    out.reserve(fingerprint.size() + fingerprint.size() / 2);
    for (size_t i = 0; i < fingerprint.size(); ++i) {
        if (i > 0 && (i % 2) == 0) out.push_back(':');
        out.push_back(fingerprint[i]);
    }
    return toUpperAscii(out);
}

std::string InviteCode::format() const {
    const std::string shownHost = (host.find(':') != std::string::npos) ? ("[" + host + "]") : host;
    std::string out = std::string(kScheme) + shownHost + ":" + std::to_string(port);
    if (fingerprint.has_value()) {
        out += "#fp=" + *fingerprint;
    }
    return out;
}

bool InviteCode::hasExplicitPort(std::string_view text) {
    std::string_view rest = trimAscii(text);
    if (startsWithIgnoreCase(rest, kScheme)) rest.remove_prefix(kScheme.size());
    const size_t hash = rest.find('#');
    if (hash != std::string_view::npos) rest = rest.substr(0, hash);
    while (!rest.empty() && rest.back() == '/') rest.remove_suffix(1);
    if (!rest.empty() && rest.front() == '[') {
        return rest.find("]:") != std::string_view::npos;
    }
    int colons = 0;
    for (char c : rest) if (c == ':') ++colons;
    return colons == 1;
}

std::optional<InviteCode> InviteCode::parse(std::string_view text) {
    std::string_view rest = trimAscii(text);
    if (rest.empty()) return std::nullopt;
    if (startsWithIgnoreCase(rest, kScheme)) rest.remove_prefix(kScheme.size());

    std::optional<std::string> fingerprint;
    const size_t hash = rest.find('#');
    if (hash != std::string_view::npos) {
        const std::string_view fragment = rest.substr(hash + 1);
        rest = rest.substr(0, hash);
        std::string_view fpRaw;
        bool found = false;
        size_t pos = 0;
        while (pos <= fragment.size()) {
            const size_t amp = fragment.find('&', pos);
            const std::string_view part = (amp == std::string_view::npos)
                ? fragment.substr(pos)
                : fragment.substr(pos, amp - pos);
            if (part.starts_with("fp=")) {
                fpRaw = part.substr(3);
                found = true;
                break;
            }
            if (amp == std::string_view::npos) break;
            pos = amp + 1;
        }
        if (!found) return std::nullopt;
        fingerprint = Fingerprint::normalize(urlDecode(fpRaw));
        if (!fingerprint.has_value()) return std::nullopt;
    }

    while (!rest.empty() && rest.back() == '/') rest.remove_suffix(1);

    std::string host;
    int port = kDefaultPort;
    if (!rest.empty() && rest.front() == '[') {
        const size_t close = rest.find(']');
        if (close == std::string_view::npos) return std::nullopt;
        host = std::string(rest.substr(1, close - 1));
        std::string_view after = rest.substr(close + 1);
        if (!after.empty()) {
            if (after.front() == ':') after.remove_prefix(1);
            const auto parsed = parsePortStrict(after);
            if (!parsed.has_value()) return std::nullopt;
            port = *parsed;
        }
    } else {
        int colons = 0;
        for (char c : rest) if (c == ':') ++colons;
        const size_t colon = rest.rfind(':');
        if (colon != std::string_view::npos && colons == 1) {
            host = std::string(rest.substr(0, colon));
            const auto parsed = parsePortStrict(rest.substr(colon + 1));
            if (!parsed.has_value()) return std::nullopt;
            port = *parsed;
        } else {
            host = std::string(rest);
        }
    }

    if (trimAscii(host).empty() || port < 1 || port > 65535) return std::nullopt;
    for (char ch : host) {
        if (std::isspace(static_cast<unsigned char>(ch)) || ch == '/') return std::nullopt;
    }
    return InviteCode{std::move(host), port, std::move(fingerprint)};
}

std::string InMemoryKnownHosts::key(std::string_view host, int port) {
    return toLowerAscii(host) + ":" + std::to_string(port);
}

std::optional<std::string> InMemoryKnownHosts::fingerprintFor(std::string_view host, int port) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = map_.find(key(host, port));
    return it == map_.end() ? std::nullopt : std::optional<std::string>(it->second);
}

void InMemoryKnownHosts::remember(std::string_view host, int port, std::string_view fingerprint) {
    std::lock_guard<std::mutex> lock(mutex_);
    map_[key(host, port)] = std::string(fingerprint);
}

void InMemoryKnownHosts::forget(std::string_view host, int port) {
    std::lock_guard<std::mutex> lock(mutex_);
    map_.erase(key(host, port));
}

FileKnownHosts::FileKnownHosts(std::string filePath) : filePath_(std::move(filePath)) {
    const std::filesystem::path p(filePath_);
    if (std::filesystem::is_regular_file(p)) {
        std::ifstream ifs(p);
        std::string line;
        while (std::getline(ifs, line)) {
            std::istringstream iss(line);
            std::string hostKey, fp, extra;
            if ((iss >> hostKey >> fp) && !(iss >> extra)) {
                if (auto norm = Fingerprint::normalize(fp); norm.has_value()) {
                    map_[toLowerAscii(hostKey)] = *norm;
                }
            }
        }
    }
}

std::optional<std::string> FileKnownHosts::fingerprintFor(std::string_view host, int port) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = map_.find(InMemoryKnownHosts::key(host, port));
    return it == map_.end() ? std::nullopt : std::optional<std::string>(it->second);
}

void FileKnownHosts::remember(std::string_view host, int port, std::string_view fingerprint) {
    std::lock_guard<std::mutex> lock(mutex_);
    map_[InMemoryKnownHosts::key(host, port)] = std::string(fingerprint);
    saveLocked();
}

void FileKnownHosts::forget(std::string_view host, int port) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (map_.erase(InMemoryKnownHosts::key(host, port)) > 0) {
        saveLocked();
    }
}

void FileKnownHosts::saveLocked() const {
    const std::filesystem::path file(filePath_);
    const auto abs = std::filesystem::absolute(file);
    if (abs.has_parent_path()) {
        std::filesystem::create_directories(abs.parent_path());
    }
    const std::filesystem::path tmp = abs.parent_path() / (abs.filename().string() + ".tmp");
    {
        std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
        for (const auto& [k, v] : map_) {
            ofs << k << ' ' << v << '\n';
        }
    }
    std::filesystem::rename(tmp, abs);
}

TrustResult IdentityTrustPolicy::verify(
    std::string_view host,
    int port,
    const std::optional<std::string>& pinned,
    const KnownHostStore& known,
    const std::vector<uint8_t>& leafCertDer,
    bool trustedByAuthority
) {
    if (leafCertDer.empty()) {
        return TrustResult{TrustDecision::NoCertificate, "", "", "Server sent no certificate"};
    }
    const std::string actual = Fingerprint::ofDer(leafCertDer);

    if (pinned.has_value()) {
        if (*pinned == actual) {
            return TrustResult{TrustDecision::Trusted, actual, *pinned, ""};
        }
        return TrustResult{
            TrustDecision::InviteMismatch, actual, *pinned,
            "Server " + std::string(host) + ":" + std::to_string(port) + " does not match the invite code"
        };
    }

    if (auto expected = known.fingerprintFor(host, port); expected.has_value()) {
        if (*expected == actual) {
            return TrustResult{TrustDecision::Trusted, actual, *expected, ""};
        }
        return TrustResult{
            TrustDecision::IdentityChanged, actual, *expected,
            "The identity of " + std::string(host) + ":" + std::to_string(port) + " changed"
        };
    }

    if (trustedByAuthority) {
        return TrustResult{TrustDecision::Trusted, actual, "", ""};
    }

    return TrustResult{
        TrustDecision::UnknownServer, actual, "",
        "Unknown server " + std::string(host) + ":" + std::to_string(port) +
        " (certificate " + Fingerprint::display(actual) + ")"
    };
}

} // namespace morgana::protocol::tls
