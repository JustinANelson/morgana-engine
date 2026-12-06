#include "assets/AssetSync.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>

namespace morgana::assets {

namespace {

// The server's batch limits (RealmAssetSyncPipeline and AssetBundle on the Kotlin side).
constexpr std::int64_t kBatchFileBytes = 256 * 1024;
constexpr std::int64_t kBatchBytes = 1024 * 1024;
constexpr std::size_t kBatchFiles = 64;
constexpr std::size_t kBatchUrl = 3000;

std::string encodeQueryValue(const std::string& text) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : text) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~' || c == '/') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += kHex[c >> 4];
            out += kHex[c & 0xF];
        }
    }
    return out;
}

std::string withoutTrailingSlash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

/** A "MAB1" bundle of [expected] files; an absent element is one the server left out. Empty result if malformed. */
std::optional<std::vector<std::optional<std::string_view>>> decodeBundle(std::string_view bytes, std::size_t expected) {
    std::size_t at = 4;
    const auto readInt = [&](std::uint32_t& out) {
        if (bytes.size() - at < 4) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) out = (out << 8) | static_cast<unsigned char>(bytes[at++]);
        return true;
    };
    std::uint32_t count = 0;
    if (bytes.size() < 8 || bytes.substr(0, 4) != "MAB1" || !readInt(count) || count != expected) return std::nullopt;
    std::vector<std::optional<std::string_view>> files;
    for (std::size_t i = 0; i < expected; ++i) {
        std::uint32_t length = 0;
        if (!readInt(length)) return std::nullopt;
        if (length == 0xFFFFFFFFu) {
            files.emplace_back(std::nullopt);
            continue;
        }
        if (length > bytes.size() - at) return std::nullopt;
        files.emplace_back(bytes.substr(at, length));
        at += length;
    }
    return files;
}

} // namespace

std::string sha256Hex(std::string_view bytes) {
    static constexpr std::array<std::uint32_t, 64> k = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    std::array<std::uint32_t, 8> h = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string data(bytes);
    data += static_cast<char>(0x80);
    while (data.size() % 64 != 56) data += '\0';
    const std::uint64_t bits = static_cast<std::uint64_t>(bytes.size()) * 8;
    for (int shift = 56; shift >= 0; shift -= 8) data += static_cast<char>((bits >> shift) & 0xFF);

    const auto rotr = [](std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (std::size_t block = 0; block < data.size(); block += 64) {
        std::array<std::uint32_t, 64> w{};
        for (std::size_t i = 0; i < 16; ++i) {
            for (std::size_t b = 0; b < 4; ++b) {
                w[i] = (w[i] << 8) | static_cast<unsigned char>(data[block + i * 4 + b]);
            }
        }
        for (std::size_t i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        auto v = h;
        for (std::size_t i = 0; i < 64; ++i) {
            const std::uint32_t s1 = rotr(v[4], 6) ^ rotr(v[4], 11) ^ rotr(v[4], 25);
            const std::uint32_t choose = (v[4] & v[5]) ^ (~v[4] & v[6]);
            const std::uint32_t t1 = v[7] + s1 + choose + k[i] + w[i];
            const std::uint32_t s0 = rotr(v[0], 2) ^ rotr(v[0], 13) ^ rotr(v[0], 22);
            const std::uint32_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
            v = {t1 + s0 + majority, v[0], v[1], v[2], v[3] + t1, v[4], v[5], v[6]};
        }
        for (std::size_t i = 0; i < 8; ++i) h[i] += v[i];
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (const std::uint32_t word : h) {
        for (int shift = 28; shift >= 0; shift -= 4) out += kHex[(word >> shift) & 0xF];
    }
    return out;
}

std::optional<std::string> decodeBase64(std::string_view text) {
    std::string out;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const char c : text) {
        int value = 0;
        if (c >= 'A' && c <= 'Z') value = c - 'A';
        else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
        else if (c >= '0' && c <= '9') value = c - '0' + 52;
        else if (c == '+') value = 62;
        else if (c == '/') value = 63;
        else if (c == '=') break;
        else return std::nullopt;
        buffer = ((buffer << 6) | static_cast<std::uint32_t>(value)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((buffer >> bits) & 0xFF);
        }
    }
    return out;
}

std::vector<ManifestEntry> parseManifest(const nlohmann::json& manifest) {
    std::vector<ManifestEntry> out;
    if (!manifest.is_object() || !manifest.contains("assets") || !manifest["assets"].is_object()) return out;
    std::int64_t total = 0;
    for (const auto& [key, j] : manifest["assets"].items()) {
        if (!j.is_object() || !j.contains("sha256") || !j["sha256"].is_string()) continue;
        ManifestEntry entry;
        entry.path = j.contains("path") && j["path"].is_string() ? j["path"].get<std::string>() : key;
        entry.sha256 = j["sha256"].get<std::string>();
        entry.size = j.contains("sizeBytes") && j["sizeBytes"].is_number_integer() ? j["sizeBytes"].get<std::int64_t>() : -1;
        // The hash names a file on disk and the path goes into a URL: neither may be anything else.
        const bool hashOk = entry.sha256.size() == 64 &&
            std::all_of(entry.sha256.begin(), entry.sha256.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
        const bool pathOk = !entry.path.empty() && entry.path.front() != '/' && entry.path.find("..") == std::string::npos &&
            entry.path.find('\\') == std::string::npos;
        if (!hashOk || !pathOk || entry.size < 0 || entry.size > kMaxAssetBytes) continue;
        if (total + entry.size > kMaxManifestBytes) break;
        total += entry.size;
        out.push_back(std::move(entry));
    }
    std::sort(out.begin(), out.end(), [](const ManifestEntry& a, const ManifestEntry& b) { return a.path < b.path; });
    return out;
}

std::string resolveAssetBaseUrl(const std::string& base, const std::string& host, int port, bool tls) {
    const auto at = base.find("{host}");
    if (base.empty() || at == std::string::npos) return base;  // an operator's own download host
    const std::string name = host.find(':') != std::string::npos && host.front() != '[' ? "[" + host + "]" : host;
    const auto path = base.find('/', at);
    std::string out = (tls ? "https://" : "http://") + name;
    if (port != (tls ? 443 : 80)) out += ":" + std::to_string(port);
    return out + (path == std::string::npos ? "/assets" : base.substr(path));
}

void AssetLibrary::useLocal(const std::string& gameDir) {
    server_ = false;
    localDir_ = gameDir;
    manifest_.clear();
}

void AssetLibrary::useServer() {
    server_ = true;
    manifest_.clear();
}

void AssetLibrary::setManifest(const std::vector<ManifestEntry>& entries) {
    manifest_.clear();
    for (const auto& entry : entries) manifest_[entry.path] = entry;
}

std::string AssetLibrary::cacheFile(const ManifestEntry& entry) const {
    const auto dot = entry.path.rfind('.');
    std::string extension = dot == std::string::npos ? "" : entry.path.substr(dot + 1);
    const bool plain = !extension.empty() && extension.size() <= 5 &&
        std::all_of(extension.begin(), extension.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); });
    return cacheDir_ + "/" + entry.sha256 + "." + (plain ? extension : "bin");
}

bool AssetLibrary::isCached(const ManifestEntry& entry) const {
    std::error_code ec;
    const auto size = std::filesystem::file_size(cacheFile(entry), ec);
    return !ec && static_cast<std::int64_t>(size) == entry.size;
}

std::string AssetLibrary::resolve(const std::string& path) const {
    if (!server_) return localDir_.empty() ? "" : localDir_ + "/assets/" + path;
    const auto it = manifest_.find(path);
    if (it == manifest_.end() || !isCached(it->second)) return "";
    return cacheFile(it->second);
}

bool AssetLibrary::store(const ManifestEntry& entry, std::string_view bytes) const {
    if (cacheDir_.empty() || static_cast<std::int64_t>(bytes.size()) != entry.size || sha256Hex(bytes) != entry.sha256) return false;
    std::error_code ec;
    std::filesystem::create_directories(cacheDir_, ec);
    const std::string target = cacheFile(entry);
    const std::string partial = target + ".part";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) return false;
    }
    std::filesystem::rename(partial, target, ec);
    if (ec) {
        std::filesystem::remove(partial, ec);
        return isCached(entry);  // someone else wrote it first
    }
    return true;
}

AssetSync::Job AssetSync::single(const ManifestEntry& entry) const {
    return Job{{entry}, base_ + "/" + entry.path, false};
}

void AssetSync::start(const AssetLibrary& library, const std::vector<ManifestEntry>& entries, const std::string& baseUrl, bool batching) {
    cancel();
    base_ = withoutTrailingSlash(baseUrl);
    std::vector<ManifestEntry> large;
    Job group{{}, base_ + "/_batch?", true};
    std::int64_t groupBytes = 0;
    std::unordered_map<std::string, bool> wanted;  // one download per hash, however many paths share it
    const auto close = [&] {
        if (group.entries.size() == 1) queue_.push_back(single(group.entries.front()));
        else if (!group.entries.empty()) queue_.push_back(group);
        group = Job{{}, base_ + "/_batch?", true};
        groupBytes = 0;
    };
    for (const auto& entry : entries) {
        if (library.isCached(entry) || !wanted.emplace(entry.sha256, true).second) continue;
        ++total_;
        totalBytes_ += entry.size;
        if (!batching || entry.size > kBatchFileBytes) {
            large.push_back(entry);
            continue;
        }
        const std::string parameter = "p=" + encodeQueryValue(entry.path);
        if (!group.entries.empty() && (group.entries.size() >= kBatchFiles || groupBytes + entry.size > kBatchBytes ||
                                       group.url.size() + 1 + parameter.size() > kBatchUrl)) {
            close();
        }
        if (!group.entries.empty()) group.url += '&';
        group.url += parameter;
        group.entries.push_back(entry);
        groupBytes += entry.size;
    }
    close();
    for (const auto& entry : large) queue_.push_back(single(entry));
}

void AssetSync::cancel() {
    queue_.clear();
    inFlight_.reset();
    total_ = done_ = failed_ = 0;
    totalBytes_ = doneBytes_ = 0;
}

std::optional<std::string> AssetSync::nextUrl() {
    if (inFlight_ || queue_.empty()) return std::nullopt;
    inFlight_ = std::move(queue_.front());
    queue_.pop_front();
    return inFlight_->url;
}

void AssetSync::accept(const AssetLibrary& library, const ManifestEntry& entry, std::string_view bytes) {
    if (library.store(entry, bytes)) {
        ++done_;
        doneBytes_ += entry.size;
    } else {
        ++failed_;
    }
}

void AssetSync::deliver(const AssetLibrary& library, bool ok, std::string_view body) {
    if (!inFlight_) return;
    const Job job = std::move(*inFlight_);
    inFlight_.reset();
    if (!job.batch) {
        if (ok) accept(library, job.entries.front(), body);
        else ++failed_;
        return;
    }
    const auto files = ok ? decodeBundle(body, job.entries.size()) : std::nullopt;
    for (std::size_t i = 0; i < job.entries.size(); ++i) {
        if (files && (*files)[i]) accept(library, job.entries[i], *(*files)[i]);
        else queue_.push_back(single(job.entries[i]));
    }
}

} // namespace morgana::assets
