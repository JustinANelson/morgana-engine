#pragma once

#include "morgana/server/HttpCodec.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server::web {

// Exact port of server-app/.../web/WebClientHttpHandler.kt.
class WebClientHttpHandler {
public:
    using WikiSourceFn = std::function<std::map<std::string, std::vector<uint8_t>>()>;

    explicit WebClientHttpHandler(
        std::optional<std::filesystem::path> root = std::nullopt,
        WikiSourceFn wiki = {}
    );

    std::optional<http::HttpResponse> tryHandle(
        std::string_view method,
        std::string_view uri,
        const std::map<std::string, std::string>& lowerHeaders
    ) const;

    std::optional<std::filesystem::path> resolve(std::string_view uri) const;

    static std::string contentType(std::string_view name);
    static std::optional<std::filesystem::path> findBuilt(
        const std::filesystem::path& workingDir = std::filesystem::current_path()
    );
    static bool isWebSocketUpgrade(const std::map<std::string, std::string>& lowerHeaders);

private:
    std::optional<http::HttpResponse> wikiResponse(std::string_view method, std::string_view uri) const;
    static http::HttpResponse makeResponse(
        int status,
        std::vector<uint8_t> body,
        std::string type,
        size_t length,
        const std::optional<std::string>& location = std::nullopt,
        bool headOnly = false
    );

    std::optional<std::filesystem::path> root_;
    WikiSourceFn wiki_;
};

} // namespace morgana::server::web
