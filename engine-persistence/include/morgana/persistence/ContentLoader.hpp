#pragma once

#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <filesystem>
#include <vector>

namespace morgana::persistence {

struct ContentLoadResult {
    domain::validation::ContentCatalog catalog;
    std::vector<domain::validation::ContentIssue> fileIssues;

    domain::validation::ContentReport fullReport(
        const domain::game::GameDefinition& game = domain::game::BlankGame::definition()
    ) const;
};

// Exact port of server-persistence/.../ContentLoader.kt.
struct ContentLoader {
    static ContentLoadResult load(const std::filesystem::path& worldDir);
};

} // namespace morgana::persistence
