#pragma once

#include "morgana/persistence/TiledMapConverter.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <ostream>
#include <vector>

namespace morgana::server::tools {

// Exact port of server-app/.../tools/TiledCommands.kt.
std::map<int, persistence::TilesetGrid> tilesetGrids(
    const std::filesystem::path& gameDir,
    const std::optional<std::filesystem::path>& from = std::nullopt,
    int tileSize = 32
);

int tiledExportCommand(
    const std::filesystem::path& gameDir,
    const std::vector<int>& mapIds,
    const std::optional<std::filesystem::path>& outDir,
    std::ostream& out,
    std::ostream& err
);

int tiledImportCommand(
    const std::filesystem::path& gameDir,
    const std::filesystem::path& file,
    std::optional<int> mapIdOverride,
    bool force,
    std::ostream& out,
    std::ostream& err
);

} // namespace morgana::server::tools
