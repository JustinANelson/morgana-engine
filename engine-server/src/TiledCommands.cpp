#include "morgana/server/TiledCommands.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/server/GameAssets.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace morgana::server::tools {

namespace {

using namespace morgana::domain;
namespace fs = std::filesystem;

std::optional<int> parseInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto* begin = s.data();
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(begin, end, v);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return v;
}

fs::path dataDirOf(const fs::path& gameDir) {
    std::error_code ec;
    for (const char* sub : {"data", "world"}) {
        if (fs::is_directory(gameDir / sub, ec)) return gameDir / sub;
    }
    return gameDir / "data";
}

game::GameDefinition gameDefFor(const fs::path& worldDir) {
    std::error_code ec;
    const fs::path abs = fs::absolute(worldDir, ec);
    for (const auto& dir : {abs.parent_path(), worldDir}) {
        if (!dir.empty() && fs::exists(persistence::GameDefinitionLoader::fileIn(dir), ec)) {
            return persistence::GameDefinitionLoader::load(dir).game.definition();
        }
    }
    return game::BlankGame::definition();
}

std::string readText(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::vector<uint8_t> readBytes(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs) return {};
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

std::string fmtMapFile(int id) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "map_%03d.tmj", id);
    return buf;
}

std::string fmtMapJsonFile(int id) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "map_%03d.json", id);
    return buf;
}

} // namespace

std::map<int, persistence::TilesetGrid> tilesetGrids(
    const fs::path& gameDir,
    const std::optional<fs::path>& from,
    int tileSize
) {
    const fs::path dir = gameDir / "assets" / "tilesets";
    std::error_code ec;
    if (!fs::is_directory(dir, ec) || tileSize <= 0) return {};

    std::map<int, persistence::TilesetGrid> out;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (entry.path().extension() != ".png") continue;
        const auto id = parseInt(entry.path().stem().string());
        if (!id.has_value()) continue;
        const auto dims = GameAssets::pngSize(readBytes(entry.path()));
        if (!dims.has_value() || dims->first < tileSize || dims->second < tileSize) continue;
        std::string image;
        if (from.has_value()) {
            std::error_code rec;
            const auto rel = fs::relative(fs::absolute(entry.path(), rec), fs::absolute(*from, rec), rec);
            image = (!rec && !rel.empty()) ? rel.generic_string() : fs::absolute(entry.path(), rec).generic_string();
        } else {
            image = fs::absolute(entry.path(), ec).generic_string();
        }
        out.emplace(*id, persistence::TilesetGrid{*id, dims->first / tileSize, dims->second / tileSize, std::move(image)});
    }
    return out;
}

int tiledExportCommand(
    const fs::path& gameDir,
    const std::vector<int>& mapIds,
    const std::optional<fs::path>& outDir,
    std::ostream& out,
    std::ostream& err
) {
    const fs::path dataDir = dataDirOf(gameDir);
    persistence::WorldContentRepository repo(dataDir);
    std::vector<map::MapDefinition> maps;
    if (mapIds.empty()) {
        maps = repo.maps.findAll();
        std::sort(maps.begin(), maps.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    } else {
        for (int id : mapIds) {
            auto m = repo.maps.findById(id);
            if (!m.has_value()) {
                err << "No map " << id << " in " << dataDir.string() << "\n";
                return 1;
            }
            maps.push_back(std::move(*m));
        }
    }
    if (maps.empty()) {
        err << "No maps in " << dataDir.string() << "\n";
        return 1;
    }

    const fs::path target = outDir.value_or(gameDir / "tiled");
    std::error_code ec;
    fs::create_directories(target, ec);
    const int artSize = gameDefFor(dataDir).tileArtSize;
    const auto grids = tilesetGrids(gameDir, target, artSize);

    for (const auto& m : maps) {
        const fs::path file = target / fmtMapFile(m.id);
        {
            std::ofstream ofs(file, std::ios::binary | std::ios::trunc);
            ofs << persistence::TiledMapConverter::exportToTiledJson(
                       m, persistence::TiledMapConverter::kDefaultTilesetCols, grids, artSize) << "\n";
        }
        std::set<int> missing;
        for (const auto& cell : m.cells) {
            for (const auto& [_, tp] : cell.layers) {
                if (!grids.contains(tp.tilesetId)) missing.insert(tp.tilesetId);
            }
        }
        out << "Wrote " << file.string();
        if (!missing.empty()) {
            out << "  (built-in tilesets [";
            bool first = true;
            for (int id : missing) { if (!first) out << ", "; first = false; out << id; }
            out << "] have no PNG in assets/tilesets; Tiled shows them without pictures)";
        }
        out << "\n";
    }
    return 0;
}

int tiledImportCommand(
    const fs::path& gameDir,
    const fs::path& file,
    std::optional<int> mapIdOverride,
    bool force,
    std::ostream& out,
    std::ostream& err
) {
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
        err << "No such file: " << file.string() << "\n";
        return 2;
    }
    const fs::path dataDir = dataDirOf(gameDir);
    persistence::TiledImportResult result;
    try {
        const int artSize = gameDefFor(dataDir).tileArtSize;
        const auto grids = tilesetGrids(gameDir, std::nullopt, artSize);
        result = persistence::TiledMapConverter::importFromTiledJsonDetailed(
            readText(file), persistence::TiledMapConverter::kDefaultTilesetCols, grids, artSize);
    } catch (const std::exception& e) {
        err << "Cannot read " << file.string() << ": " << e.what() << "\n";
        return 1;
    }
    for (const auto& w : result.warnings) out << "warning: " << w << "\n";

    map::MapDefinition m = result.map;
    if (mapIdOverride.has_value()) m.id = *mapIdOverride;

    const auto loaded = persistence::ContentLoader::load(dataDir);
    if (result.authoredInTiled) {
        std::vector<map::TilesetDefinition> tsets;
        for (const auto& [_, ts] : loaded.catalog.tilesets) tsets.push_back(ts);
        map::TilesetCatalog catalog(tsets);
        auto [blocked, count] = catalog.withTileCollision(m);
        m = std::move(blocked);
        if (count > 0) out << count << " cell(s) blocked by their tiles (tileset documents, `blocks: true`)\n";
    }

    persistence::WorldContentRepository repo(dataDir);
    if (const auto existing = repo.maps.findById(m.id); existing.has_value()) {
        if (existing->revision != result.map.revision && !force) {
            err << "Map " << m.id << " changed since this file was exported (revision "
                << existing->revision << " on disk, " << result.map.revision
                << " in the file). Export it again, or pass --force to replace it anyway.\n";
            return 1;
        }
        m.revision = std::max(existing->revision, m.revision) + 1;
        m.weatherIntensity = existing->weatherIntensity;
        m.zoneId = existing->zoneId;
        m.instanced = existing->instanced;
        m.instanceOwner = existing->instanceOwner;
        m.generator = existing->generator;
        m.scaling = existing->scaling;
        m.worldX = existing->worldX;
        m.worldY = existing->worldY;
    }

    auto cat = loaded.catalog;
    cat.maps[m.id] = m;
    const auto report = validation::ContentValidator::validate(cat, gameDefFor(dataDir));
    bool hasError = false;
    for (const auto& issue : report.issues) {
        if (issue.collection == validation::ContentCollection::MAPS && issue.id == m.id) {
            out << issue.pointer << " [" << issue.code << "] " << issue.message << "\n";
            if (issue.severity == validation::IssueSeverity::ERROR) hasError = true;
        }
    }
    if (hasError) {
        err << "Map " << m.id << " was not saved: fix the errors above.\n";
        return 1;
    }
    repo.maps.save(m.id, m);
    out << "Saved map " << m.id << " '" << m.name << "' (revision " << m.revision << ") to "
        << (dataDir / "maps" / fmtMapJsonFile(m.id)).string() << "\n";
    return 0;
}

} // namespace morgana::server::tools
