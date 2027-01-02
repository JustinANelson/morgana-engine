#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GamePresentation.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/protocol/RealmsModels.hpp"
#include "morgana/server/RealmBlueprint.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../worlds/WorldLibrary.kt.
struct WorldMeta {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.worlds.WorldMeta"; }
    std::string name;
    std::string origin;
    int64_t createdAtMillis = 0;
    std::optional<int64_t> lastPlayedAtMillis = std::nullopt;
    bool operator==(const WorldMeta&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("name", &WorldMeta::name),
            domain::schema::field("origin", &WorldMeta::origin),
            domain::schema::field("createdAtMillis", &WorldMeta::createdAtMillis),
            domain::schema::field("lastPlayedAtMillis", &WorldMeta::lastPlayedAtMillis)
        );
    }
};

struct WorldInfo {
    std::string slug;
    std::string name;
    std::filesystem::path dataDir;
    std::string origin;
};

struct WorldSummary {
    std::string slug;
    std::string name;
    std::string origin;
    std::filesystem::path folder;
    std::optional<int64_t> createdAtMillis = std::nullopt;
    std::optional<int64_t> lastPlayedAtMillis = std::nullopt;
    int mapCount = 0;
    int classCount = 0;
    std::vector<std::string> disabledModules;

    bool isDefault() const noexcept;
};

class WorldLibrary {
public:
    static constexpr const char* kDefaultSlug = "default";
    static constexpr const char* kMetaFile = "world.meta.json";

    using SpriteRescaleFn = std::function<std::vector<uint8_t>(
        const std::vector<uint8_t>& pngBytes,
        const domain::game::SpriteProfile& target
    )>;

    explicit WorldLibrary(
        std::filesystem::path root = "worlds",
        std::filesystem::path legacyDefaultDir = "server-data",
        std::function<int64_t()> clock = {},
        std::optional<std::map<RealmTemplate, std::filesystem::path>> gameDirs = std::nullopt,
        SpriteRescaleFn spriteRescaleFn = {}
    );

    const std::filesystem::path& root() const noexcept { return root_; }

    std::vector<WorldInfo> list() const;
    std::optional<WorldInfo> find(std::string_view slug) const;
    WorldInfo create(std::string_view name, const std::optional<std::filesystem::path>& pack = std::nullopt);
    WorldInfo create(const RealmBlueprint& blueprint);

    std::vector<RealmTemplate> availableTemplates() const;
    std::set<domain::sim::OptionalModule> templateDefaults(const RealmTemplate& tmpl) const;
    std::optional<RealmTemplate> templateFromId(std::string_view id) const;
    std::vector<protocol::realms::RealmClassSummary> classesFor(std::string_view slug) const;

    std::optional<WorldSummary> summary(std::string_view slug) const;
    void markPlayed(std::string_view slug);
    WorldInfo rename(std::string_view slug, std::string_view newName);
    void remove(std::string_view slug);

    static std::optional<std::filesystem::path> findGame(std::string_view folder);
    static std::map<RealmTemplate, std::filesystem::path> findGameDirs(
        const std::optional<std::filesystem::path>& gamesRoot = std::nullopt
    );
    static std::set<domain::sim::OptionalModule> templateDisabledModules(const std::filesystem::path& gameDir);
    static std::string slugify(std::string_view name);

private:
    std::optional<std::filesystem::path> libraryDir(std::string_view slug) const;
    std::optional<WorldMeta> readMeta(const std::filesystem::path& dir) const;
    void writeMeta(const std::filesystem::path& dir, const WorldMeta& meta) const;
    std::string uniqueSlug(const std::string& base) const;
    static void copyGame(const std::filesystem::path& source, const std::filesystem::path& target);

    std::filesystem::path root_;
    std::filesystem::path legacyDefaultDir_;
    std::function<int64_t()> clock_;
    std::map<RealmTemplate, std::filesystem::path> gameDirs_;
    SpriteRescaleFn spriteRescaleFn_;
};

} // namespace morgana::server
