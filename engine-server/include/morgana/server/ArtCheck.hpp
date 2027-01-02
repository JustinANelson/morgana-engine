#pragma once

#include "morgana/protocol/RealmsModels.hpp"

#include <filesystem>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../assets/ArtCheck.kt.
struct ArtReport {
    std::map<protocol::realms::AssetKind, int> counts;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;

    bool isClean() const noexcept { return errors.empty(); }
};

struct ArtCheck {
    static ArtReport check(const std::filesystem::path& gameDir, std::string_view gameId = "");
    static std::set<int> usedIds(
        const std::filesystem::path& gameDir,
        const std::regex& fieldPattern,
        const std::string& sub = ""
    );
};

} // namespace morgana::server
