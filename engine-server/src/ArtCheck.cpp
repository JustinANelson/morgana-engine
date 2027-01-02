#include "morgana/server/ArtCheck.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/server/GameAssets.hpp"

namespace morgana::server {

namespace {

using protocol::realms::AssetKind;

std::optional<int> parseTrailingId(const std::string& path) {
    const size_t slash = path.find('/');
    std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
    if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".png") != 0) return std::nullopt;
    name.resize(name.size() - 4);
    try {
        size_t idx = 0;
        const int v = std::stoi(name, &idx);
        if (idx != name.size()) return std::nullopt;
        return v;
    } catch (...) {
        return std::nullopt;
    }
}

void mergeInto(std::set<int>& dst, const std::set<int>& src) {
    dst.insert(src.begin(), src.end());
}

} // namespace

ArtReport ArtCheck::check(const std::filesystem::path& gameDir, std::string_view gameId) {
    const std::string resolvedId = gameId.empty() ? gameDir.filename().string() : std::string(gameId);
    std::optional<domain::game::GameDefinition> def;
    try {
        const auto file = persistence::GameDefinitionLoader::fileIn(gameDir);
        if (std::filesystem::exists(file)) {
            def = persistence::GameDefinitionLoader::load(gameDir).game.definition();
        }
    } catch (...) {}

    const auto sprites = def ? def->sprites : std::nullopt;
    const int tileArtSize = def ? def->tileArtSize : GameAssets::kTileSize;
    const auto scanned = GameAssets::scan(gameDir, resolvedId, "1.0.0", sprites, tileArtSize);

    ArtReport report;
    report.errors = scanned.errors;
    for (const auto& [_, entry] : scanned.manifest.assets) {
        report.counts[entry.kind] += 1;
    }

    auto checkUnused = [&](AssetKind kind, const std::string& folder, const std::string& label, const std::set<int>& used) {
        for (const auto& [_, entry] : scanned.manifest.assets) {
            if (entry.kind != kind) continue;
            const auto id = parseTrailingId(entry.path);
            if (!id.has_value()) continue;
            if (!used.contains(*id)) {
                report.warnings.push_back("assets/" + entry.path + ": no " + label + " uses " + folder + " id " +
                                          std::to_string(*id) + ", so this file is never drawn");
            }
        }
    };

    static const std::regex kSpritePat(R"re("(?:spriteId|spriteSheetId)"\s*:\s*(\d+))re");
    static const std::regex kIconPat(R"re("iconId"\s*:\s*(\d+))re");
    static const std::regex kPaperdollPat(R"re("paperdoll(?:OffHand)?SpriteId"\s*:\s*(\d+))re");
    static const std::regex kProjPat(R"re("projectileSpriteId"\s*:\s*(\d+))re");
    static const std::regex kIdPat(R"re("id"\s*:\s*(\d+))re");

    checkUnused(AssetKind::SPRITE, "sprite", "NPC or class", usedIds(gameDir, kSpritePat));
    std::set<int> icons = usedIds(gameDir, kIconPat, "items");
    mergeInto(icons, usedIds(gameDir, kIconPat, "spells"));
    mergeInto(icons, usedIds(gameDir, kIconPat, "action_skills"));
    checkUnused(AssetKind::ICON, "icon", "item", icons);
    checkUnused(AssetKind::PAPERDOLL, "paperdoll", "item", usedIds(gameDir, kPaperdollPat, "items"));
    std::set<int> projs = usedIds(gameDir, kProjPat, "items");
    mergeInto(projs, usedIds(gameDir, kProjPat, "spells"));
    checkUnused(AssetKind::PROJECTILE, "projectile", "item", projs);
    checkUnused(AssetKind::ANIMATION, "animation", "animation", usedIds(gameDir, kIdPat, "animations"));
    return report;
}

std::set<int> ArtCheck::usedIds(
    const std::filesystem::path& gameDir,
    const std::regex& fieldPattern,
    const std::string& sub
) {
    const auto data = sub.empty() ? (gameDir / "data") : (gameDir / "data" / sub);
    std::error_code ec;
    if (!std::filesystem::is_directory(data, ec)) return {};

    std::set<int> ids;
    std::filesystem::recursive_directory_iterator it(
        data,
        std::filesystem::directory_options::skip_permission_denied,
        ec
    );
    std::filesystem::recursive_directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code fec;
        if (!it->is_regular_file(fec) || fec) continue;
        if (it->path().extension() != ".json") continue;
        const std::string text = persistence::detail::readAllText(it->path());
        std::sregex_iterator ri(text.begin(), text.end(), fieldPattern);
        std::sregex_iterator rend;
        for (; ri != rend; ++ri) {
            try {
                const int id = std::stoi((*ri)[1].str());
                if (id > 0) ids.insert(id);
            } catch (...) {}
        }
    }
    return ids;
}

} // namespace morgana::server
