#pragma once

#include "morgana/server/GameAssets.hpp"
#include "morgana/server/HttpCodec.hpp"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace morgana::server::assets {

// Exact port of server-app/.../assets/AssetHttpHandler.kt.
class AssetHttpHandler {
public:
    static constexpr std::string_view kPrefix = "/assets/";

    using AssetsProvider = std::function<std::shared_ptr<const GameAssets>()>;

    explicit AssetHttpHandler(AssetsProvider provider);
    explicit AssetHttpHandler(std::shared_ptr<const GameAssets> assets);

    std::optional<http::HttpResponse> tryHandle(
        std::string_view method,
        std::string_view uri,
        const std::map<std::string, std::string>& lowerHeaders
    ) const;

    static std::string contentTypeFor(std::string_view relPath);

private:
    http::HttpResponse respondSingle(
        std::string_view method,
        const std::map<std::string, std::string>& lowerHeaders,
        const std::string& rel,
        const GameAssets& assets,
        const std::filesystem::path& file
    ) const;

    http::HttpResponse respondBatch(
        std::string_view method,
        std::string_view uri,
        const GameAssets& assets
    ) const;

    http::HttpResponse makeResponse(
        int status,
        std::vector<uint8_t> body,
        std::string type,
        size_t length,
        const std::optional<std::string>& etag,
        const std::string& cache,
        bool headOnly = false
    ) const;

    AssetsProvider provider_;
};

} // namespace morgana::server::assets
