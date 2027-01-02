#include "assets/AssetSync.hpp"
#include "morgana/protocol/AssetBundle.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/CryptoSha256.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

namespace morgana::assets {

namespace {

// The server's batch limits (RealmAssetSyncPipeline and AssetBundle on the Kotlin side).
constexpr std::int64_t kBatchFileBytes = 256 * 1024;
constexpr std::int64_t kBatchBytes = 1024 * 1024;
constexpr std::size_t kBatchFiles = 64;
constexpr std::size_t kBatchUrl = 3000;

std::string withoutTrailingSlash(std::string s) {
    while (!s.empty() && s.back() == '/') s.pop_back();
    return s;
}

} // namespace

std::string sha256Hex(std::string_view bytes) {
    return morgana::protocol::CryptoSha256::sha256Hex(bytes);
}

std::optional<std::string> decodeBase64(std::string_view text) {
    const auto decoded = morgana::protocol::Base64Codec::decodeOrNull(text);
    if (!decoded.has_value()) return std::nullopt;
    return std::string(decoded->begin(), decoded->end());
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
    const std::string batchPrefix = base_ + "/" + std::string(morgana::protocol::realms::AssetBundle::kBatchPath) + "?";
    Job group{{}, batchPrefix, true};
    std::int64_t groupBytes = 0;
    std::unordered_map<std::string, bool> wanted;  // one download per hash, however many paths share it
    const auto close = [&] {
        if (group.entries.size() == 1) queue_.push_back(single(group.entries.front()));
        else if (!group.entries.empty()) queue_.push_back(group);
        group = Job{{}, batchPrefix, true};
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
        const std::string parameter = "p=" + morgana::protocol::realms::AssetBundle::encodeQueryValue(entry.path);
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
    std::optional<std::vector<std::optional<std::vector<uint8_t>>>> files;
    if (ok) {
        try {
            files = morgana::protocol::realms::AssetBundle::decode(
                reinterpret_cast<const uint8_t*>(body.data()), body.size(), job.entries.size()
            );
        } catch (const std::exception&) {
            files.reset();
        }
    }
    for (std::size_t i = 0; i < job.entries.size(); ++i) {
        if (files && (*files)[i].has_value()) {
            const auto& bytes = *(*files)[i];
            accept(library, job.entries[i], std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
        } else {
            queue_.push_back(single(job.entries[i]));
        }
    }
}

} // namespace morgana::assets
