#pragma once

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <tuple>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../ReloadStatusFile.kt.
struct ReloadStatus {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.ReloadStatus"; }
    int64_t atMillis = 0;
    bool applied = false;
    std::string summary;
    std::vector<std::string> changed;
    std::vector<domain::validation::RejectedDocument> rejected;
    std::vector<domain::validation::ContentIssue> warnings;
    std::vector<std::string> assetsUpdated;
    std::vector<std::string> assetErrors;
    bool restartRequired = false;
    bool operator==(const ReloadStatus&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("atMillis", &ReloadStatus::atMillis),
            domain::schema::field("applied", &ReloadStatus::applied),
            domain::schema::field("summary", &ReloadStatus::summary),
            domain::schema::field("changed", &ReloadStatus::changed),
            domain::schema::field("rejected", &ReloadStatus::rejected),
            domain::schema::field("warnings", &ReloadStatus::warnings),
            domain::schema::field("assetsUpdated", &ReloadStatus::assetsUpdated),
            domain::schema::field("assetErrors", &ReloadStatus::assetErrors),
            domain::schema::field("restartRequired", &ReloadStatus::restartRequired)
        );
    }
};

struct ReloadStatusFile {
    static constexpr const char* kName = ".reload-status.json";
    static void write(const std::filesystem::path& gameDir, const ReloadStatus& status);
};

} // namespace morgana::server
