#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// A server's art and audio: its manifest, the content-addressed cache and the download queue. No SDL and no
// networking here, so it is unit tested; the client feeds it HTTP responses.
namespace morgana::assets {

/** Largest single file and largest whole manifest accepted from a server (the engine's own limits are 4 and 32 MB). */
inline constexpr std::int64_t kMaxAssetBytes = 8 * 1024 * 1024;
inline constexpr std::int64_t kMaxManifestBytes = 64 * 1024 * 1024;

struct ManifestEntry {
    std::string path;  // "paperdolls/40.png"
    std::string sha256;
    std::int64_t size = 0;
    bool operator==(const ManifestEntry&) const = default;
};

std::string sha256Hex(std::string_view bytes);
std::optional<std::string> decodeBase64(std::string_view text);

/** The usable entries of an `AssetManifest`, sorted by path. Entries with a bad hash, path or size are left out. */
std::vector<ManifestEntry> parseManifest(const nlohmann::json& manifest);

/** The download base for this connection: `{host}` templates follow the host, port and scheme the WebSocket used. */
std::string resolveAssetBaseUrl(const std::string& base, const std::string& host, int port, bool tls);

/**
 * Where each art and audio file is read from. Offline it is a local game folder. Online it is only the cache, by the
 * hashes in the server's manifest, so one server's files are never shown for another.
 */
class AssetLibrary {
public:
    void setCacheDir(std::string dir) { cacheDir_ = std::move(dir); }
    const std::string& cacheDir() const { return cacheDir_; }
    void useLocal(const std::string& gameDir);
    void useServer();
    void setManifest(const std::vector<ManifestEntry>& entries);

    /** The file to read for a manifest path ("icons/3.png"), or empty when there is none. */
    std::string resolve(const std::string& path) const;
    std::string cacheFile(const ManifestEntry& entry) const;
    bool isCached(const ManifestEntry& entry) const;
    /** Checks [bytes] against the entry's hash and size and writes them to the cache; false if refused. */
    bool store(const ManifestEntry& entry, std::string_view bytes) const;

private:
    std::string cacheDir_;
    std::string localDir_;
    bool server_ = false;
    std::unordered_map<std::string, ManifestEntry> manifest_;
};

/**
 * Downloads what the cache is missing, one request at a time. Ask [nextUrl] for a request, answer it with [deliver].
 * Small files travel together when the server offers batching; a batch that fails is retried file by file.
 */
class AssetSync {
public:
    void start(const AssetLibrary& library, const std::vector<ManifestEntry>& entries, const std::string& baseUrl, bool batching);
    void cancel();

    std::optional<std::string> nextUrl();
    void deliver(const AssetLibrary& library, bool ok, std::string_view body);

    bool busy() const { return inFlight_.has_value() || !queue_.empty(); }
    int totalFiles() const { return total_; }
    int doneFiles() const { return done_; }
    int failedFiles() const { return failed_; }
    std::int64_t totalBytes() const { return totalBytes_; }
    std::int64_t doneBytes() const { return doneBytes_; }

private:
    struct Job {
        std::vector<ManifestEntry> entries;
        std::string url;
        bool batch = false;
    };

    Job single(const ManifestEntry& entry) const;
    void accept(const AssetLibrary& library, const ManifestEntry& entry, std::string_view bytes);

    std::string base_;
    std::deque<Job> queue_;
    std::optional<Job> inFlight_;
    int total_ = 0;
    int done_ = 0;
    int failed_ = 0;
    std::int64_t totalBytes_ = 0;
    std::int64_t doneBytes_ = 0;
};

} // namespace morgana::assets
