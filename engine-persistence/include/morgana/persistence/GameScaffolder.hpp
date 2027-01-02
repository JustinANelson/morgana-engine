#pragma once

#include "morgana/persistence/MorganaRepositories.hpp"

#include <filesystem>
#include <string>
#include <string_view>

namespace morgana::persistence {

// Exact port of server-persistence/.../GameScaffolder.kt.
struct GameScaffolder {
    static constexpr const char* kDefaultName = "Blank Game";

    static std::filesystem::path scaffold(
        const std::filesystem::path& gameDir,
        std::string_view name,
        std::string_view id = ""
    );

    static void seedIfEmpty(WorldContentRepository& world, std::string_view name = kDefaultName);
};

} // namespace morgana::persistence
