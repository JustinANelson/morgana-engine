#pragma once

#include "morgana/domain/game/GamePresentation.hpp"
#include "morgana/protocol/RealmsModels.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../assets/GameAssets.kt (headless C++20; PNG IHDR + chunk validation).
class GameAssets {
public:
    static constexpr const char* kFolder = "assets";
    static constexpr int kTileSize = 32;
    static constexpr uintmax_t kMaxFileBytes = 4ULL * 1024 * 1024;
    static constexpr size_t kMaxUploadBytes = 1024 * 1024;
    static constexpr uintmax_t kMaxTotalBytes = 32ULL * 1024 * 1024;
    static constexpr uintmax_t kMaxFontBytes = 8ULL * 1024 * 1024;
    static constexpr int kMaxDimension = 4096;
    static constexpr int kMinSingle = 8;
    static constexpr int kMaxSingle = 256;
    static constexpr int kMaxAnimationFrames = 64;

    struct ImportAccepted {
        protocol::realms::AssetManifestEntry entry;
        std::shared_ptr<GameAssets> updated;
    };

    struct ImportRejected {
        std::string reason;
    };

    using ImportOutcome = std::variant<ImportAccepted, ImportRejected>;

    protocol::realms::AssetManifest manifest;
    std::vector<std::string> errors;

    bool isEmpty() const noexcept { return manifest.assets.empty(); }
    std::optional<std::filesystem::path> fileFor(const std::string& path) const;
    protocol::realms::AssetManifest manifestFor(bool artV2) const;

    static GameAssets empty();

    static GameAssets scan(
        const std::filesystem::path& gameDir,
        std::string_view gameId,
        std::string_view version = "1.0.0",
        const std::optional<domain::game::SpriteProfile>& sprites = std::nullopt,
        int tileArtSize = kTileSize
    );

    static std::optional<std::string> shapeProblem(
        protocol::realms::AssetKind kind,
        int width,
        int height,
        const std::optional<domain::game::SpriteProfile>& sprites = std::nullopt,
        int tileArtSize = kTileSize
    );

    static std::optional<std::pair<int, int>> pngSize(const std::vector<uint8_t>& bytes);
    static bool hasValidPngChunks(const std::vector<uint8_t>& bytes);
    static std::string sha256Hex(const std::vector<uint8_t>& bytes);

    static ImportOutcome importPng(
        const std::filesystem::path& gameDir,
        std::string_view gameId,
        protocol::realms::AssetKind kind,
        std::string_view assetId,
        const std::vector<uint8_t>& bytes,
        const std::optional<domain::game::SpriteProfile>& sprites = std::nullopt,
        int tileArtSize = kTileSize
    );

private:
    GameAssets(
        protocol::realms::AssetManifest m,
        std::map<std::string, std::filesystem::path> f,
        std::vector<std::string> e
    ) : manifest(std::move(m)), errors(std::move(e)), files_(std::move(f)) {}

    std::map<std::string, std::filesystem::path> files_;
};

} // namespace morgana::server
