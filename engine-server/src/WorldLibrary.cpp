#include "morgana/server/WorldLibrary.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/DocumentStore.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/WorldPack.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <stdexcept>

namespace morgana::server {

namespace {

int64_t defaultClockMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
}

std::string trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

std::string trimDashes(std::string_view s) {
    while (!s.empty() && s.front() == '-') s.remove_prefix(1);
    while (!s.empty() && s.back() == '-') s.remove_suffix(1);
    return std::string(s);
}

std::vector<uint8_t> readBytes(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(ifs), std::istreambuf_iterator<char>());
}

void writeBytes(const std::filesystem::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::optional<std::filesystem::path> findContentDir(const std::filesystem::path& dataDir) {
    std::error_code ec;
    const auto d = dataDir / "data";
    if (std::filesystem::is_directory(d, ec)) return d;
    const auto w = dataDir / "world";
    if (std::filesystem::is_directory(w, ec)) return w;
    return std::nullopt;
}

} // namespace

bool WorldSummary::isDefault() const noexcept {
    return slug == WorldLibrary::kDefaultSlug;
}

WorldLibrary::WorldLibrary(
    std::filesystem::path root,
    std::filesystem::path legacyDefaultDir,
    std::function<int64_t()> clock,
    std::optional<std::map<RealmTemplate, std::filesystem::path>> gameDirs,
    SpriteRescaleFn spriteRescaleFn
) : root_(std::move(root)),
    legacyDefaultDir_(std::move(legacyDefaultDir)),
    clock_(clock ? std::move(clock) : std::function<int64_t()>(defaultClockMillis)),
    gameDirs_(gameDirs.has_value() ? std::move(*gameDirs) : findGameDirs()),
    spriteRescaleFn_(std::move(spriteRescaleFn)) {}

std::vector<WorldInfo> WorldLibrary::list() const {
    std::vector<WorldInfo> out;
    out.push_back(WorldInfo{kDefaultSlug, "Default World", legacyDefaultDir_, "server-data"});
    std::error_code ec;
    if (std::filesystem::is_directory(root_, ec)) {
        std::vector<std::filesystem::path> dirs;
        for (const auto& entry : std::filesystem::directory_iterator(root_, ec)) {
            if (entry.is_directory(ec)) dirs.push_back(entry.path());
        }
        std::sort(dirs.begin(), dirs.end());
        for (const auto& dir : dirs) {
            auto meta = readMeta(dir);
            if (!meta.has_value()) continue;
            out.push_back(WorldInfo{dir.filename().string(), meta->name, dir, meta->origin});
        }
    }
    return out;
}

std::optional<WorldInfo> WorldLibrary::find(std::string_view slug) const {
    for (auto& w : list()) {
        if (w.slug == slug) return w;
    }
    return std::nullopt;
}

WorldInfo WorldLibrary::create(std::string_view name, const std::optional<std::filesystem::path>& pack) {
    const std::string trimmed = trim(name).substr(0, RealmBlueprint::kMaxName);
    RealmBlueprint bp;
    bp.name = trimmed;
    bp.tmpl = pack.has_value() ? RealmTemplate::pack() : RealmTemplate::blank();
    bp.pack = pack;
    return create(bp);
}

std::vector<RealmTemplate> WorldLibrary::availableTemplates() const {
    std::vector<RealmTemplate> out;
    out.push_back(RealmTemplate::blank());
    for (const auto& [t, _] : gameDirs_) out.push_back(t);
    out.push_back(RealmTemplate::pack());
    return out;
}

std::set<domain::sim::OptionalModule> WorldLibrary::templateDefaults(const RealmTemplate& tmpl) const {
    auto it = gameDirs_.find(tmpl);
    if (it == gameDirs_.end()) return {};
    return templateDisabledModules(it->second);
}

std::optional<RealmTemplate> WorldLibrary::templateFromId(std::string_view id) const {
    std::vector<RealmTemplate> extra;
    extra.reserve(gameDirs_.size());
    for (const auto& [t, _] : gameDirs_) extra.push_back(t);
    return RealmTemplate::fromId(id, extra);
}

std::vector<protocol::realms::RealmClassSummary> WorldLibrary::classesFor(std::string_view slug) const {
    auto info = find(slug);
    if (!info.has_value()) return {};
    auto contentDir = findContentDir(info->dataDir);
    if (!contentDir.has_value()) return {};
    try {
        const auto loaded = persistence::ContentLoader::load(*contentDir);
        std::vector<protocol::realms::RealmClassSummary> out;
        out.reserve(loaded.catalog.classes.size());
        for (const auto& [_, cls] : loaded.catalog.classes) {
            protocol::realms::RealmClassSummary s;
            s.id = cls.id;
            s.name = cls.name;
            s.description = cls.description;
            s.spriteId = cls.spriteIds.empty() ? 1 : cls.spriteIds.front();
            out.push_back(std::move(s));
        }
        return out;
    } catch (...) {
        return {};
    }
}

WorldInfo WorldLibrary::create(const RealmBlueprint& blueprint) {
    const auto probs = blueprint.problems();
    if (!probs.empty()) throw std::invalid_argument(probs.front());
    if (blueprint.tmpl.gameFolder.has_value() && !gameDirs_.contains(blueprint.tmpl)) {
        throw std::invalid_argument("The " + blueprint.tmpl.title + " game files were not found next to the application.");
    }
    const std::string clean = trim(blueprint.name);
    const std::string slug = uniqueSlug(slugify(clean));
    const auto dir = root_ / slug;
    std::filesystem::create_directories(dir);
    try {
        std::string origin;
        if (blueprint.tmpl.gameFolder.has_value()) {
            copyGame(gameDirs_.at(blueprint.tmpl), dir);
            origin = "game:" + *blueprint.tmpl.gameFolder;
        } else if (blueprint.tmpl == RealmTemplate::blank()) {
            persistence::GameScaffolder::scaffold(dir, clean);
            origin = "blank";
        } else if (blueprint.tmpl == RealmTemplate::pack()) {
            auto result = persistence::WorldPack::importPack(*blueprint.pack, dir / "world", persistence::PackImportMode::NEW_ONLY);
            origin = "pack:" + result.manifest.name;
        } else {
            throw std::invalid_argument("Unsupported template '" + blueprint.tmpl.id + "'");
        }

        std::set<domain::sim::OptionalModule> templateOff;
        if (blueprint.tmpl.gameFolder.has_value()) {
            templateOff = templateDisabledModules(gameDirs_.at(blueprint.tmpl));
        }
        std::set<domain::sim::OptionalModule> allOff;
        for (auto m : templateOff) {
            if (!blueprint.enabledModules.contains(m)) allOff.insert(m);
        }
        for (auto m : blueprint.disabledModules) allOff.insert(m);
        if (!allOff.empty()) {
            std::vector<domain::sim::OptionalModule> disableVec(allOff.begin(), allOff.end());
            auto cfg = persistence::ServerConfig::load(dir).withModules({}, disableVec);
            persistence::ServerConfig::save(dir, cfg);
        }

        if (blueprint.noCombat || blueprint.modernSprites || blueprint.uiLayout.has_value()) {
            const auto gameFile = persistence::GameDefinitionLoader::fileIn(dir);
            auto baseGame = std::filesystem::exists(gameFile)
                ? persistence::GameDefinitionLoader::load(dir).game.definition()
                : domain::game::BlankGame::definition();
            const bool hadSprites = baseGame.sprites.has_value();
            if (blueprint.modernSprites && !hadSprites) {
                baseGame.sprites = domain::game::SpriteProfile::modernTall();
            }
            if (blueprint.noCombat || blueprint.uiLayout.has_value()) {
                auto ui = baseGame.ui.value_or(domain::game::UiProfile{});
                if (blueprint.noCombat) {
                    ui.combat = false;
                    ui.spells = false;
                    baseGame.combat.module = "noop";
                }
                if (blueprint.uiLayout.has_value()) {
                    ui.layout = *blueprint.uiLayout;
                }
                baseGame.ui = std::move(ui);
            }
            persistence::detail::atomicWriteText(gameFile, persistence::GameDefinitionLoader::encode(baseGame));
            if (blueprint.modernSprites && baseGame.sprites.has_value() && !hadSprites && spriteRescaleFn_) {
                const auto spritesDir = dir / "assets" / "sprites";
                std::error_code ec;
                if (std::filesystem::is_directory(spritesDir, ec)) {
                    for (const auto& entry : std::filesystem::directory_iterator(spritesDir, ec)) {
                        if (entry.is_regular_file(ec) && entry.path().extension() == ".png") {
                            auto rescaled = spriteRescaleFn_(readBytes(entry.path()), *baseGame.sprites);
                            writeBytes(entry.path(), rescaled);
                        }
                    }
                }
            }
        }

        const auto contentDir = findContentDir(dir).value_or(dir / "world");
        const auto gameFile = persistence::GameDefinitionLoader::fileIn(dir);
        const auto game = std::filesystem::exists(gameFile)
            ? persistence::GameDefinitionLoader::load(dir).game.definition()
            : domain::game::BlankGame::definition();
        const auto report = persistence::ContentLoader::load(contentDir).fullReport(game);
        for (const auto& issue : report.issues) {
            if (issue.severity == domain::validation::IssueSeverity::ERROR) {
                throw std::runtime_error("The new realm's content has error(s): " + issue.message);
            }
        }
        writeMeta(dir, WorldMeta{clean, origin, clock_(), std::nullopt});
        return WorldInfo{slug, clean, dir, origin};
    } catch (...) {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        throw;
    }
}

std::optional<WorldSummary> WorldLibrary::summary(std::string_view slug) const {
    auto info = find(slug);
    if (!info.has_value()) return std::nullopt;
    std::optional<WorldMeta> meta;
    if (slug != kDefaultSlug) meta = readMeta(info->dataDir);
    int mapCount = 0;
    int classCount = 0;
    if (auto contentDir = findContentDir(info->dataDir); contentDir.has_value()) {
        try {
            const auto loaded = persistence::ContentLoader::load(*contentDir);
            mapCount = static_cast<int>(loaded.catalog.maps.size());
            classCount = static_cast<int>(loaded.catalog.classes.size());
        } catch (...) {}
    }
    std::vector<std::string> disabled;
    try {
        const auto cfg = persistence::ServerConfig::load(info->dataDir);
        for (const auto& [k, enabled] : cfg.modules) {
            if (!enabled) disabled.push_back(k);
        }
    } catch (...) {}
    WorldSummary s;
    s.slug = info->slug;
    s.name = info->name;
    s.origin = info->origin;
    s.folder = info->dataDir;
    s.createdAtMillis = meta ? std::optional<int64_t>(meta->createdAtMillis) : std::nullopt;
    s.lastPlayedAtMillis = meta ? meta->lastPlayedAtMillis : std::nullopt;
    s.mapCount = mapCount;
    s.classCount = classCount;
    s.disabledModules = std::move(disabled);
    return s;
}

void WorldLibrary::markPlayed(std::string_view slug) {
    if (slug == kDefaultSlug) return;
    auto dir = libraryDir(slug);
    if (!dir.has_value()) return;
    auto meta = readMeta(*dir);
    if (!meta.has_value()) return;
    meta->lastPlayedAtMillis = clock_();
    writeMeta(*dir, *meta);
}

WorldInfo WorldLibrary::rename(std::string_view slug, std::string_view newName) {
    if (slug == kDefaultSlug) throw std::invalid_argument("The default world cannot be renamed.");
    const std::string clean = trim(newName);
    if (clean.empty()) throw std::invalid_argument("Give the realm a name.");
    if (clean.size() > RealmBlueprint::kMaxName) {
        throw std::invalid_argument("Keep the name to " + std::to_string(RealmBlueprint::kMaxName) + " characters or fewer.");
    }
    auto dir = libraryDir(slug);
    if (!dir.has_value()) throw std::invalid_argument("No such world '" + std::string(slug) + "'.");
    auto meta = readMeta(*dir);
    if (!meta.has_value()) throw std::invalid_argument("No such world '" + std::string(slug) + "'.");
    meta->name = clean;
    writeMeta(*dir, *meta);
    return WorldInfo{std::string(slug), clean, *dir, meta->origin};
}

void WorldLibrary::remove(std::string_view slug) {
    if (slug == kDefaultSlug) throw std::invalid_argument("The default world cannot be deleted.");
    auto dir = libraryDir(slug);
    if (!dir.has_value()) throw std::invalid_argument("No such world '" + std::string(slug) + "'.");
    if (!readMeta(*dir).has_value()) {
        throw std::runtime_error("'" + std::string(slug) + "' is not a world made by this library.");
    }
    std::error_code ec;
    std::filesystem::remove_all(*dir, ec);
}

std::optional<std::filesystem::path> WorldLibrary::libraryDir(std::string_view slug) const {
    if (slug.empty() || slug.find('/') != std::string_view::npos ||
        slug.find('\\') != std::string_view::npos || slug == "." || slug == "..") {
        return std::nullopt;
    }
    const auto dir = root_ / std::string(slug);
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return std::nullopt;
    const auto dirParent = std::filesystem::weakly_canonical(dir.parent_path(), ec);
    const auto rootCanon = std::filesystem::weakly_canonical(root_, ec);
    if (dirParent != rootCanon) return std::nullopt;
    return dir;
}

std::optional<WorldMeta> WorldLibrary::readMeta(const std::filesystem::path& dir) const {
    const auto file = dir / kMetaFile;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) return std::nullopt;
    try {
        return domain::schema::fromJson<WorldMeta>(
            nlohmann::json::parse(persistence::detail::readAllText(file))
        );
    } catch (...) {
        return std::nullopt;
    }
}

void WorldLibrary::writeMeta(const std::filesystem::path& dir, const WorldMeta& meta) const {
    persistence::detail::atomicWriteText(
        dir / kMetaFile,
        domain::schema::toJson(meta).dump(2) + "\n"
    );
}

std::string WorldLibrary::uniqueSlug(const std::string& base) const {
    std::set<std::string> taken;
    for (const auto& w : list()) taken.insert(w.slug);
    std::error_code ec;
    if (std::filesystem::is_directory(root_, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(root_, ec)) {
            taken.insert(entry.path().filename().string());
        }
    }
    if (!taken.contains(base)) return base;
    int n = 2;
    while (taken.contains(base + "-" + std::to_string(n))) ++n;
    return base + "-" + std::to_string(n);
}

std::optional<std::filesystem::path> WorldLibrary::findGame(std::string_view folder) {
    const std::string f(folder);
    for (const auto& base : {std::filesystem::path("games"), std::filesystem::path("../games")}) {
        const auto p = base / f;
        std::error_code ec;
        if (std::filesystem::exists(p / "game.json", ec) && std::filesystem::is_directory(p / "data", ec)) {
            return p;
        }
    }
    return std::nullopt;
}

std::map<RealmTemplate, std::filesystem::path> WorldLibrary::findGameDirs(
    const std::optional<std::filesystem::path>& gamesRoot
) {
    std::map<RealmTemplate, std::filesystem::path> out;
    std::optional<std::filesystem::path> rootDir = gamesRoot;
    if (!rootDir.has_value()) {
        std::error_code ec;
        for (const auto& candidate : {std::filesystem::path("games"), std::filesystem::path("../games")}) {
            if (std::filesystem::is_directory(candidate, ec)) {
                rootDir = candidate;
                break;
            }
        }
    }
    std::error_code ec;
    if (!rootDir.has_value() || !std::filesystem::is_directory(*rootDir, ec)) return out;
    std::vector<std::filesystem::path> subDirs;
    for (const auto& entry : std::filesystem::directory_iterator(*rootDir, ec)) {
        if (entry.is_directory(ec)) subDirs.push_back(entry.path());
    }
    std::sort(subDirs.begin(), subDirs.end());
    for (const auto& dir : subDirs) {
        if (!std::filesystem::exists(dir / "game.json", ec) || !std::filesystem::is_directory(dir / "data", ec)) {
            continue;
        }
        const std::string folder = dir.filename().string();
        std::optional<domain::game::GameDefinition> def;
        try {
            def = persistence::GameDefinitionLoader::load(dir).game.definition();
        } catch (...) {}
        const std::string id = (def && !def->id.empty()) ? def->id : folder;
        bool isBuiltIn = false;
        for (const auto& e : RealmTemplate::entries()) {
            if (e.id == id) { isBuiltIn = true; break; }
        }
        if (isBuiltIn) continue;
        RealmTemplate t;
        t.id = id;
        t.title = (def && !def->name.empty()) ? def->name : folder;
        t.description = (def && !def->description.empty()) ? def->description : ("Custom game template in games/" + folder + ".");
        t.gameFolder = folder;
        out.try_emplace(std::move(t), dir);
    }
    return out;
}

std::set<domain::sim::OptionalModule> WorldLibrary::templateDisabledModules(const std::filesystem::path& gameDir) {
    std::set<domain::sim::OptionalModule> out;
    try {
        const auto cfg = persistence::ServerConfig::load(gameDir);
        for (const auto& [k, enabled] : cfg.modules) {
            if (enabled) continue;
            if (auto m = domain::sim::optionalModuleFromConfigKey(k); m.has_value()) {
                out.insert(*m);
            }
        }
    } catch (...) {}
    return out;
}

void WorldLibrary::copyGame(const std::filesystem::path& source, const std::filesystem::path& target) {
    for (const char* name : {"game.json", "data", "scripts", "assets"}) {
        const auto from = source / name;
        std::error_code ec;
        if (!std::filesystem::exists(from, ec)) continue;
        if (std::filesystem::is_regular_file(from, ec)) {
            std::filesystem::create_directories(target);
            std::filesystem::copy_file(from, target / name, std::filesystem::copy_options::overwrite_existing);
            continue;
        }
        std::filesystem::copy(
            from,
            target / name,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing
        );
    }
}

std::string WorldLibrary::slugify(std::string_view name) {
    std::string out;
    bool prevDash = false;
    for (unsigned char ch : name) {
        const char lower = static_cast<char>(std::tolower(ch));
        if ((lower >= 'a' && lower <= 'z') || (lower >= '0' && lower <= '9')) {
            out.push_back(lower);
            prevDash = false;
        } else if (!prevDash && !out.empty()) {
            out.push_back('-');
            prevDash = true;
        }
    }
    out = trimDashes(out);
    if (out.size() > 40) out = trimDashes(std::string_view(out).substr(0, 40));
    if (out.empty()) return "world";
    if (out == kDefaultSlug) return "world-default";
    return out;
}

} // namespace morgana::server
