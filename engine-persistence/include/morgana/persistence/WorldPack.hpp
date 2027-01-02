#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>

namespace morgana::persistence {

// Exact port of server-persistence/.../WorldPack.kt.
struct WorldPackManifest {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.persistence.WorldPackManifest"; }
    int formatVersion = 1;
    std::string name;
    std::string description;
    std::string author;
    std::map<std::string, int> counts;
    bool operator==(const WorldPackManifest&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("formatVersion", &WorldPackManifest::formatVersion),
            domain::schema::field("name", &WorldPackManifest::name),
            domain::schema::field("description", &WorldPackManifest::description),
            domain::schema::field("author", &WorldPackManifest::author),
            domain::schema::field("counts", &WorldPackManifest::counts)
        );
    }
};

enum class PackImportMode { NEW_ONLY, MERGE, REPLACE };

class WorldPackException : public std::runtime_error {
public:
    explicit WorldPackException(const std::string& msg, std::optional<domain::validation::ContentReport> rep = std::nullopt)
        : std::runtime_error(msg), report_(std::move(rep)) {}
    const std::optional<domain::validation::ContentReport>& report() const noexcept { return report_; }

private:
    std::optional<domain::validation::ContentReport> report_;
};

struct PackImportResult {
    WorldPackManifest manifest;
    int filesWritten = 0;
    std::optional<std::filesystem::path> backup = std::nullopt;
    domain::validation::ContentReport report;
};

struct WorldPack {
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kManifest = "pack.json";
    static constexpr int64_t kMaxEntryBytes = 8LL * 1024 * 1024;
    static constexpr int kMaxEntries = 20'000;
    static constexpr int64_t kMaxTotalBytes = 256LL * 1024 * 1024;

    static WorldPackManifest exportPack(
        const std::filesystem::path& worldDir,
        const std::filesystem::path& out,
        std::string_view name,
        std::string_view description = "",
        std::string_view author = ""
    );

    static WorldPackManifest inspect(const std::filesystem::path& pack);

    static PackImportResult importPack(
        const std::filesystem::path& pack,
        const std::filesystem::path& targetWorldDir,
        PackImportMode mode = PackImportMode::NEW_ONLY
    );
};

} // namespace morgana::persistence
