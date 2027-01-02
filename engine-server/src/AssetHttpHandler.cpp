#include "morgana/server/AssetHttpHandler.hpp"
#include "morgana/protocol/AssetBundle.hpp"

#include <fstream>

namespace morgana::server::assets {

namespace {

std::optional<std::vector<uint8_t>> readAllBytes(const std::filesystem::path& file) {
    std::ifstream ifs(file, std::ios::binary | std::ios::ate);
    if (!ifs) return std::nullopt;
    const auto sz = ifs.tellg();
    if (sz < 0) return std::nullopt;
    std::vector<uint8_t> out(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(out.data()), sz)) return std::nullopt;
    return out;
}

} // namespace

AssetHttpHandler::AssetHttpHandler(AssetsProvider provider)
    : provider_(std::move(provider)) {}

AssetHttpHandler::AssetHttpHandler(std::shared_ptr<const GameAssets> assets)
    : provider_([a = std::move(assets)]() { return a; }) {}

std::string AssetHttpHandler::contentTypeFor(std::string_view relPath) {
    const size_t dot = relPath.rfind('.');
    if (dot == std::string_view::npos) return "image/png";
    const std::string ext = http::toLowerAscii(relPath.substr(dot + 1));
    if (ext == "json") return "application/json; charset=utf-8";
    if (ext == "ogg") return "audio/ogg";
    if (ext == "ttf") return "font/ttf";
    if (ext == "otf") return "font/otf";
    if (ext == "ttc") return "font/collection";
    return "image/png";
}

std::optional<http::HttpResponse> AssetHttpHandler::tryHandle(
    std::string_view method,
    std::string_view uri,
    const std::map<std::string, std::string>& lowerHeaders
) const {
    const size_t q = uri.find('?');
    const std::string_view path = (q == std::string_view::npos) ? uri : uri.substr(0, q);
    if (path.size() < kPrefix.size() || path.substr(0, kPrefix.size()) != kPrefix) {
        return std::nullopt;
    }
    const auto assets = provider_ ? provider_() : nullptr;
    if (!assets) return std::nullopt;

    const std::string rel(path.substr(kPrefix.size()));
    if (rel == protocol::realms::AssetBundle::kBatchPath) {
        return respondBatch(method, uri, *assets);
    }
    const auto file = assets->fileFor(rel);
    if (!file.has_value()) {
        // Not the game's art: let WebClientHttpHandler answer.
        return std::nullopt;
    }
    return respondSingle(method, lowerHeaders, rel, *assets, *file);
}

http::HttpResponse AssetHttpHandler::respondSingle(
    std::string_view method,
    const std::map<std::string, std::string>& lowerHeaders,
    const std::string& rel,
    const GameAssets& assets,
    const std::filesystem::path& file
) const {
    if (method != "GET" && method != "HEAD") {
        return makeResponse(405, {}, "text/plain", 0, std::nullopt, "no-cache");
    }
    const std::string type = contentTypeFor(rel);
    std::optional<std::string> etag;
    if (const auto it = assets.manifest.assets.find(rel); it != assets.manifest.assets.end()) {
        etag = "\"" + it->second.sha256 + "\"";
    }
    if (etag.has_value()) {
        if (const auto it = lowerHeaders.find("if-none-match"); it != lowerHeaders.end() && it->second == *etag) {
            return makeResponse(304, {}, type, 0, etag, "no-cache");
        }
    }
    auto bytes = readAllBytes(file);
    if (!bytes.has_value()) {
        const std::string nf = "Not found";
        return makeResponse(404, std::vector<uint8_t>(nf.begin(), nf.end()), "text/plain", nf.size(), std::nullopt, "no-cache");
    }
    const size_t len = bytes->size();
    const bool headOnly = (method == "HEAD");
    if (headOnly) bytes->clear();
    return makeResponse(200, std::move(*bytes), type, len, etag, "no-cache", headOnly);
}

http::HttpResponse AssetHttpHandler::respondBatch(
    std::string_view method,
    std::string_view uri,
    const GameAssets& assets
) const {
    if (method != "GET") {
        return makeResponse(405, {}, "text/plain", 0, std::nullopt, "no-cache");
    }
    std::vector<std::string> paths;
    for (const auto& [k, v] : http::parseQueryParams(uri)) {
        if (k == "p") {
            paths.push_back(v);
            if (paths.size() >= protocol::realms::AssetBundle::kMaxFiles) break;
        }
    }
    if (paths.empty()) {
        const std::string msg = "No files named";
        return makeResponse(400, std::vector<uint8_t>(msg.begin(), msg.end()), "text/plain", msg.size(), std::nullopt, "no-cache");
    }
    size_t total = 0;
    std::vector<std::optional<std::vector<uint8_t>>> files;
    files.reserve(paths.size());
    for (const auto& p : paths) {
        const auto file = assets.fileFor(p);
        if (!file.has_value()) {
            files.emplace_back(std::nullopt);
            continue;
        }
        auto bytes = readAllBytes(*file);
        if (!bytes.has_value() || total + bytes->size() > protocol::realms::AssetBundle::kMaxBytes) {
            files.emplace_back(std::nullopt);
            continue;
        }
        total += bytes->size();
        files.emplace_back(std::move(*bytes));
    }
    auto encoded = protocol::realms::AssetBundle::encode(files);
    const size_t len = encoded.size();
    return makeResponse(200, std::move(encoded), "application/octet-stream", len, std::nullopt, "no-store");
}

http::HttpResponse AssetHttpHandler::makeResponse(
    int status,
    std::vector<uint8_t> body,
    std::string type,
    size_t length,
    const std::optional<std::string>& etag,
    const std::string& cache,
    bool headOnly
) const {
    http::HttpResponse r;
    r.status = status;
    r.contentType = std::move(type);
    r.body = std::move(body);
    r.headOnly = headOnly;
    r.declaredLength = length;
    r.headers["Access-Control-Allow-Origin"] = "*";
    if (status == 200 || status == 304) {
        r.headers["Cache-Control"] = cache;
        if (etag.has_value()) r.headers["ETag"] = *etag;
    }
    return r;
}

} // namespace morgana::server::assets
