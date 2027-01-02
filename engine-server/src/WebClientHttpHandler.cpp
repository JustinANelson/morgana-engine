#include "morgana/server/WebClientHttpHandler.hpp"

#include <fstream>
#include <vector>

namespace morgana::server::web {

namespace {

namespace fs = std::filesystem;

std::optional<std::vector<uint8_t>> readAllBytes(const fs::path& file) {
    std::ifstream ifs(file, std::ios::binary | std::ios::ate);
    if (!ifs) return std::nullopt;
    const auto sz = ifs.tellg();
    if (sz < 0) return std::nullopt;
    std::vector<uint8_t> out(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(out.data()), sz)) return std::nullopt;
    return out;
}

bool startsWithPath(const fs::path& candidate, const fs::path& root) {
    auto ci = candidate.begin();
    auto ri = root.begin();
    for (; ri != root.end(); ++ri, ++ci) {
        if (ci == candidate.end()) return false;
        if (*ci != *ri) return false;
    }
    return true;
}

} // namespace

WebClientHttpHandler::WebClientHttpHandler(std::optional<fs::path> root, WikiSourceFn wiki)
    : wiki_(std::move(wiki)) {
    if (root.has_value() && !root->empty()) {
        std::error_code ec;
        root_ = fs::absolute(*root, ec).lexically_normal();
    }
}

bool WebClientHttpHandler::isWebSocketUpgrade(const std::map<std::string, std::string>& lowerHeaders) {
    auto it = lowerHeaders.find("upgrade");
    if (it == lowerHeaders.end()) return false;
    return http::equalsIgnoreCaseAscii(it->second, "websocket");
}

std::optional<http::HttpResponse> WebClientHttpHandler::tryHandle(
    std::string_view method,
    std::string_view uri,
    const std::map<std::string, std::string>& lowerHeaders
) const {
    if (isWebSocketUpgrade(lowerHeaders)) return std::nullopt;
    if (method != "GET" && method != "HEAD") {
        const std::string msg = "Method not allowed";
        return makeResponse(405, std::vector<uint8_t>(msg.begin(), msg.end()), "text/plain", msg.size());
    }
    if (wiki_) {
        if (auto wr = wikiResponse(method, uri); wr.has_value()) return wr;
    }
    const auto file = resolve(uri);
    if (!file.has_value()) {
        const std::string msg = "Not found";
        return makeResponse(404, std::vector<uint8_t>(msg.begin(), msg.end()), "text/plain", msg.size());
    }
    auto bytes = readAllBytes(*file);
    if (!bytes.has_value()) {
        const std::string msg = "Not found";
        return makeResponse(404, std::vector<uint8_t>(msg.begin(), msg.end()), "text/plain", msg.size());
    }
    const size_t len = bytes->size();
    const bool headOnly = (method == "HEAD");
    if (headOnly) bytes->clear();
    return makeResponse(200, std::move(*bytes), contentType(file->filename().string()), len, std::nullopt, headOnly);
}

std::optional<http::HttpResponse> WebClientHttpHandler::wikiResponse(
    std::string_view method,
    std::string_view uri
) const {
    const std::string path = http::stripQueryAndFragment(uri);
    if (path == "/wiki") {
        return makeResponse(301, {}, "text/plain", 0, "/wiki/");
    }
    if (path.size() < 6 || path.compare(0, 6, "/wiki/") != 0) {
        return std::nullopt;
    }
    const std::string name = path.size() == 6 ? "index.html" : path.substr(6);
    std::map<std::string, std::vector<uint8_t>> pages;
    try {
        pages = wiki_();
    } catch (...) {
        const std::string msg = "Not found";
        return makeResponse(404, std::vector<uint8_t>(msg.begin(), msg.end()), "text/plain", msg.size());
    }
    const auto it = pages.find(name);
    if (it == pages.end()) {
        const std::string msg = "Not found";
        return makeResponse(404, std::vector<uint8_t>(msg.begin(), msg.end()), "text/plain", msg.size());
    }
    const bool headOnly = (method == "HEAD");
    std::vector<uint8_t> body = headOnly ? std::vector<uint8_t>{} : it->second;
    return makeResponse(200, std::move(body), contentType(name), it->second.size(), std::nullopt, headOnly);
}

std::optional<fs::path> WebClientHttpHandler::resolve(std::string_view uri) const {
    if (!root_.has_value()) return std::nullopt;
    const std::string raw = http::stripQueryAndFragment(uri);
    const std::string decoded = http::urlDecodeComponent(raw, false);
    if (decoded.find('\\') != std::string::npos || decoded.find('\0') != std::string::npos) {
        return std::nullopt;
    }
    size_t start = 0;
    while (start < decoded.size() && decoded[start] == '/') ++start;
    const std::string rel = (start == decoded.size()) ? "index.html" : decoded.substr(start);

    // Check every '/' segment for '..' or ':' (drive letters / ADS)
    size_t pos = 0;
    while (pos <= rel.size()) {
        const size_t slash = rel.find('/', pos);
        const std::string_view seg = (slash == std::string::npos)
            ? std::string_view(rel).substr(pos)
            : std::string_view(rel).substr(pos, slash - pos);
        if (seg == ".." || seg.find(':') != std::string_view::npos) {
            return std::nullopt;
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }

    const fs::path file = (*root_ / fs::path(rel)).lexically_normal();
    if (!startsWithPath(file, *root_)) return std::nullopt;
    std::error_code ec;
    const fs::path target = fs::is_directory(file, ec) ? (file / "index.html") : file;
    return fs::is_regular_file(target, ec) ? std::optional<fs::path>(target) : std::nullopt;
}

std::string WebClientHttpHandler::contentType(std::string_view name) {
    const size_t dot = name.rfind('.');
    if (dot == std::string_view::npos) return "application/octet-stream";
    const std::string ext = http::toLowerAscii(name.substr(dot + 1));
    if (ext == "html" || ext == "htm") return "text/html; charset=utf-8";
    if (ext == "js" || ext == "mjs") return "text/javascript; charset=utf-8";
    if (ext == "css") return "text/css; charset=utf-8";
    if (ext == "json" || ext == "map") return "application/json";
    if (ext == "webmanifest") return "application/manifest+json";
    if (ext == "wasm") return "application/wasm";
    if (ext == "png") return "image/png";
    if (ext == "jpg" || ext == "jpeg") return "image/jpeg";
    if (ext == "gif") return "image/gif";
    if (ext == "svg") return "image/svg+xml";
    if (ext == "ico") return "image/x-icon";
    if (ext == "ttf") return "font/ttf";
    if (ext == "woff") return "font/woff";
    if (ext == "woff2") return "font/woff2";
    if (ext == "ogg") return "audio/ogg";
    if (ext == "mp3") return "audio/mpeg";
    if (ext == "wav") return "audio/wav";
    if (ext == "txt" || ext == "fnt" || ext == "atlas") return "text/plain; charset=utf-8";
    return "application/octet-stream";
}

std::optional<fs::path> WebClientHttpHandler::findBuilt(const fs::path& workingDir) {
    static constexpr const char* kCandidates[] = {
        "web",
        "client-cpp/dist/itch",
        "../client-cpp/dist/itch",
        "client-web/build/dist/js/release/webapp",
        "client-web/build/dist/js/webapp",
        "../client-web/build/dist/js/release/webapp",
    };
    std::error_code ec;
    for (const char* rel : kCandidates) {
        const fs::path p = workingDir / rel;
        if (fs::is_regular_file(p / "index.html", ec)) return p;
    }
    return std::nullopt;
}

http::HttpResponse WebClientHttpHandler::makeResponse(
    int status,
    std::vector<uint8_t> body,
    std::string type,
    size_t length,
    const std::optional<std::string>& location,
    bool headOnly
) {
    http::HttpResponse r;
    r.status = status;
    r.contentType = std::move(type);
    r.body = std::move(body);
    r.headOnly = headOnly;
    r.declaredLength = length;
    if (status == 200) r.headers["Cache-Control"] = "no-cache";
    if (location.has_value()) r.headers["Location"] = *location;
    return r;
}

} // namespace morgana::server::web
