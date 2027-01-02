#include "morgana/server/ContentTool.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/ContentSchemaExporter.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/MapFileFormat.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/script/LuaScriptValidator.hpp"
#include "morgana/server/ArtCheck.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/GameWiki.hpp"
#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/server/TiledCommands.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace morgana::server::tools {

namespace {

using namespace morgana::domain;
using namespace morgana::persistence;
namespace fs = std::filesystem;

template <typename E>
std::string enumName(E v) {
    for (const auto& e : schema::EnumTraits<E>::entries()) {
        if (e.value == v) return e.name;
    }
    return "";
}

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string stripQuotes(std::string_view s) {
    std::string t = trim(s);
    if (t.size() >= 2 && ((t.front() == '\'' && t.back() == '\'') || (t.front() == '"' && t.back() == '"'))) {
        return trim(std::string_view(t).substr(1, t.size() - 2));
    }
    return t;
}

std::optional<int> parseInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

std::optional<int64_t> parseInt64(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int64_t v = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

std::string readText(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void writeText(const fs::path& p, std::string_view text) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
}

void writeBytes(const fs::path& p, const std::vector<uint8_t>& bytes) {
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

std::vector<int> parseIntCsv(const std::string& raw) {
    std::vector<int> out;
    size_t pos = 0;
    while (pos <= raw.size()) {
        const size_t comma = raw.find(',', pos);
        const std::string tok = trim((comma == std::string::npos) ? raw.substr(pos) : raw.substr(pos, comma - pos));
        if (auto n = parseInt(tok); n.has_value()) out.push_back(*n);
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    return out;
}

std::string optVal(const std::map<std::string, std::string>& opts, const std::string& key, const std::string& fallback = "") {
    auto it = opts.find(key);
    return (it == opts.end()) ? fallback : it->second;
}

std::optional<std::string> optMaybe(const std::map<std::string, std::string>& opts, const std::string& key) {
    auto it = opts.find(key);
    if (it == opts.end()) return std::nullopt;
    return it->second;
}

std::vector<fs::path> discoverGames(const std::optional<fs::path>& gameOpt) {
    if (gameOpt.has_value()) return {*gameOpt};
    std::vector<fs::path> out;
    std::error_code ec;
    if (!fs::is_directory("games", ec)) return out;
    for (const auto& entry : fs::directory_iterator("games", ec)) {
        if (entry.is_directory(ec) && fs::exists(entry.path() / "game.json", ec)) {
            out.push_back(entry.path());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

game::GameDefinition gameDefFor(const fs::path& worldDir) {
    std::error_code ec;
    const fs::path abs = fs::absolute(worldDir, ec);
    for (const auto& dir : {abs.parent_path(), worldDir}) {
        if (!dir.empty() && fs::exists(GameDefinitionLoader::fileIn(dir), ec)) {
            return GameDefinitionLoader::load(dir).game.definition();
        }
    }
    return game::BlankGame::definition();
}

std::string slugify(std::string_view input, char sep) {
    std::string out;
    bool prevSep = true;
    for (char raw : input) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::tolower(c)));
            prevSep = false;
        } else if (!prevSep) {
            out.push_back(sep);
            prevSep = true;
        }
    }
    while (!out.empty() && out.back() == sep) out.pop_back();
    return out;
}

} // namespace

std::map<std::string, std::string> parseOptions(const std::vector<std::string>& args) {
    std::map<std::string, std::string> out;
    size_t i = 0;
    while (i < args.size()) {
        const std::string& a = args[i];
        if (a.size() >= 2 && a[0] == '-' && a[1] == '-') {
            const std::string key = a.substr(2);
            if (i + 1 < args.size() && !(args[i + 1].size() >= 2 && args[i + 1][0] == '-' && args[i + 1][1] == '-')) {
                out[key] = args[i + 1];
                i += 2;
            } else {
                out[key] = "";
                i += 1;
            }
        } else {
            ++i;
        }
    }
    return out;
}

int runContentTool(
    const std::vector<std::string>& args,
    std::ostream& out,
    std::ostream& err,
    const TlsCommandFn& tlsHandler
) {
    if (args.empty()) {
        err << "Usage: migrate-maps | tiled-export | tiled-import | validate-art | validate | schema | seed | "
               "new-game | game-wiki | map-patch | playability | pack-export | pack-import | worlds | world-new | "
               "modules | plugins | storage | tls | replay | replay-diff | owner | dev-ticket | game | validate-scripts\n";
        return 2;
    }
    const std::string& cmd = args[0];
    std::vector<std::string> tail(args.begin() + 1, args.end());
    const auto opts = parseOptions(tail);
    const std::optional<fs::path> gameOpt = opts.contains("game") ? std::optional<fs::path>(opts.at("game")) : std::nullopt;
    std::error_code ec;

    auto resolveWorldDir = [&]() -> fs::path {
        if (opts.contains("dir")) return opts.at("dir");
        if (gameOpt.has_value()) {
            if (fs::is_directory(*gameOpt / "data", ec)) return *gameOpt / "data";
            if (fs::is_directory(*gameOpt / "world", ec)) return *gameOpt / "world";
            return *gameOpt / "data";
        }
        if (fs::is_directory("games/blank/data", ec)) return "games/blank/data";
        return "server-data/world";
    };

    auto resolveGameDir = [&]() -> fs::path {
        if (opts.contains("dir")) return opts.at("dir");
        if (gameOpt.has_value()) return *gameOpt;
        if (fs::exists("games/blank/game.json", ec) || fs::is_directory("games/blank/data", ec)) return "games/blank";
        return "server-data";
    };

    auto resolveScriptsDir = [&]() -> fs::path {
        if (opts.contains("dir")) return opts.at("dir");
        if (gameOpt.has_value()) return *gameOpt / "scripts";
        if (fs::is_directory("games/blank/scripts", ec)) return "games/blank/scripts";
        return "server-data/scripts";
    };

    if (cmd == "validate") return cmdValidate(resolveWorldDir(), opts.contains("json"), out, err);
    if (cmd == "schema") return cmdExportSchemas(optVal(opts, "out", "docs/schemas"), out);
    if (cmd == "seed") return cmdSeed(resolveGameDir(), out);
    if (cmd == "replay") return cmdReplay(optVal(opts, "dir", "server-data"), optVal(opts, "file"), out, err);
    if (cmd == "replay-diff") return cmdReplayDiff(resolveGameDir(), optVal(opts, "file"), optMaybe(opts, "other"), opts.contains("json"), out, err);
    if (cmd == "pack-export") return cmdPackExport(resolveWorldDir(), optVal(opts, "out"), optVal(opts, "name"), optVal(opts, "description"), optVal(opts, "author"), out, err);
    if (cmd == "pack-import") return cmdPackImport(resolveWorldDir(), optVal(opts, "file"), optVal(opts, "mode", "new"), out, err);
    if (cmd == "worlds") return cmdListWorlds(optVal(opts, "root", "worlds"), out);
    if (cmd == "world-new") {
        return cmdNewWorld(
            optVal(opts, "root", "worlds"), optVal(opts, "name"), optMaybe(opts, "pack"),
            optVal(opts, "template"), optVal(opts, "disable"), optVal(opts, "enable"), optVal(opts, "genre"),
            out, err
        );
    }
    if (cmd == "modules") return cmdModules(optVal(opts, "dir", "server-data"), optVal(opts, "enable"), optVal(opts, "disable"), out, err);
    if (cmd == "plugins") return cmdPlugins(fs::path(optVal(opts, "dir", "server-data")) / "plugins", out);
    if (cmd == "storage") return cmdStorage(optVal(opts, "dir", "server-data"), optVal(opts, "migrate"), out, err);
    if (cmd == "tls") {
        const fs::path dataDir = optVal(opts, "dir", "server-data");
        const std::string host = optVal(opts, "host");
        const int port = parseInt(optVal(opts, "port", "7001")).value_or(7001);
        if (tlsHandler) return tlsHandler(dataDir, host, port, out, err);
        const auto cfg = ServerConfig::load(dataDir);
        const std::string mode = cfg.tls.has_value() ? cfg.tls->mode : "off";
        out << "TLS mode: " << mode << (cfg.tls.has_value() ? "" : " (no tls section in server.json)") << "\n";
        out << "Note: certificate inspection requires the OpenSSL networking binary (Slice 4B).\n";
        return 0;
    }
    if (cmd == "dev-ticket") {
        const int64_t ttl = parseInt64(optVal(opts, "ttl")).value_or(DevTickets::kDefaultTtlSeconds);
        return cmdDevTicket(optVal(opts, "dir", "server-data"), optVal(opts, "user"), ttl, out, err);
    }
    if (cmd == "owner") return cmdGrantOwner(optVal(opts, "dir", "server-data"), optVal(opts, "user"), out, err);
    if (cmd == "game") return cmdGame(resolveGameDir(), opts.contains("write"), out, err);
    if (cmd == "new-game") return cmdNewGame(optVal(opts, "name"), optMaybe(opts, "dir"), optMaybe(opts, "id"), out, err);
    if (cmd == "game-wiki") return cmdGameWiki(resolveGameDir(), optMaybe(opts, "out"), out, err);
    if (cmd == "map-patch") return cmdMapPatch(resolveGameDir(), optVal(opts, "file"), opts.contains("apply"), optMaybe(opts, "undo-out"), out, err);
    if (cmd == "playability") return cmdPlayability(discoverGames(gameOpt), opts.contains("json"), opts.contains("info"), out, err);
    if (cmd == "tiled-export") {
        const std::optional<fs::path> outDir = opts.contains("out") ? std::optional<fs::path>(opts.at("out")) : std::nullopt;
        return tiledExportCommand(resolveGameDir(), parseIntCsv(optVal(opts, "map")), outDir, out, err);
    }
    if (cmd == "migrate-maps") return cmdMigrateMaps(resolveWorldDir(), opts.contains("dry-run"), out, err);
    if (cmd == "tiled-import") {
        const std::optional<int> mapOverride = opts.contains("map") ? parseInt(opts.at("map")) : std::nullopt;
        return tiledImportCommand(resolveGameDir(), optVal(opts, "file"), mapOverride, opts.contains("force"), out, err);
    }
    if (cmd == "validate-art") return cmdValidateArt(discoverGames(gameOpt), out);
    if (cmd == "validate-scripts") {
        if (opts.contains("dir") || gameOpt.has_value()) {
            return cmdValidateScripts(resolveScriptsDir(), out, err);
        }
        std::vector<fs::path> targets;
        for (const char* p : {"games/blank/scripts", "server-data/scripts"}) {
            if (fs::is_directory(p, ec)) targets.emplace_back(p);
        }
        if (targets.empty()) targets.emplace_back("server-data/scripts");
        int worst = 0;
        for (const auto& t : targets) if (cmdValidateScripts(t, out, err) != 0) worst = 1;
        return worst;
    }

    err << "Unknown command '" << cmd << "'.\n";
    return 2;
}

int cmdValidate(const fs::path& worldDir, bool asJson, std::ostream& out, std::ostream& err) {
    std::error_code ec;
    if (!fs::is_directory(worldDir, ec)) {
        err << "World directory '" << worldDir.string() << "' not found. Run the seed command or start the server once to create it.\n";
        return 2;
    }
    const auto loaded = ContentLoader::load(worldDir);
    const auto report = loaded.fullReport(gameDefFor(worldDir));
    if (asJson) {
        out << schema::toJson(report).dump(2) << "\n";
    } else {
        for (const auto& i : report.issues) {
            out << enumName(i.severity)
                << " " << validation::contentCollectionDirectory(i.collection) << " #" << i.id
                << " " << i.pointer << " [" << i.code << "] " << i.message << "\n";
        }
        out << report.errors().size() << " error(s), " << report.warnings().size() << " warning(s) in " << worldDir.string() << "\n";
    }
    return report.errors().empty() ? 0 : 1;
}

int cmdExportSchemas(const fs::path& outDir, std::ostream& out) {
    std::error_code ec;
    fs::create_directories(outDir, ec);
    for (const auto& e : schema::EnumTraits<validation::ContentCollection>::entries()) {
        const auto col = e.value;
        const fs::path file = outDir / (std::string(validation::contentCollectionDirectory(col)) + ".schema.json");
        writeText(file, ContentSchemaExporter::schemaFor(col).dump(2) + "\n");
        out << "Wrote " << file.string() << "\n";
    }
    const fs::path gameFile = outDir / "game.schema.json";
    writeText(gameFile, ContentSchemaExporter::gameDefinitionSchema().dump(2) + "\n");
    out << "Wrote " << gameFile.string() << "\n";
    return 0;
}

int cmdSeed(const fs::path& dataDir, std::ostream& out) {
    MorganaDataStore store(dataDir, PlayerDataBackend::JSON, dataDir);
    if (!store.world.isEmpty()) {
        out << "Data directory '" << dataDir.string() << "' already contains a world; nothing to do.\n";
        return 0;
    }
    GameScaffolder::seedIfEmpty(store.world);
    out << "Seeded the blank game's content into " << (dataDir / "world").string() << "\n";
    return 0;
}

int cmdMigrateMaps(const fs::path& worldDir, bool dryRun, std::ostream& out, std::ostream& err) {
    const fs::path mapsDir = worldDir / validation::contentCollectionDirectory(validation::ContentCollection::MAPS);
    std::error_code ec;
    if (!fs::is_directory(mapsDir, ec)) {
        err << "No maps folder at '" << mapsDir.string() << "'.\n";
        return 2;
    }
    const auto res = MapFileMigration::migrateDirectory(mapsDir, dryRun);
    for (const auto& f : res.migrated) out << (dryRun ? "would migrate: " : "migrated: ") << f.string() << "\n";
    for (const auto& [f, why] : res.failed) err << "FAILED " << f.string() << ": " << why << "\n";
    out << res.migrated.size() << " map(s) " << (dryRun ? "to migrate" : "migrated") << ", "
        << res.alreadyCompact.size() << " already compact, " << res.failed.size() << " failed.\n";
    return res.failed.empty() ? 0 : 1;
}

int cmdGame(const fs::path& dataDir, bool write, std::ostream& out, std::ostream& err) {
    if (write) {
        if (GameDefinitionLoader::writeBuiltInIfMissing(dataDir)) {
            out << "Wrote " << GameDefinitionLoader::fileIn(dataDir).string() << " (the built-in definition); edit it to change the game.\n";
        } else {
            out << GameDefinitionLoader::fileIn(dataDir).string() << " already exists; nothing to do.\n";
        }
    }
    try {
        const auto loaded = GameDefinitionLoader::load(dataDir);
        const auto& def = loaded.game.definition();
        out << "Game: " << def.name << " (" << def.id << "), from "
            << (loaded.source.has_value() ? loaded.source->string() : "the built-in definition (no game.json)") << "\n";
        out << "Attributes: ";
        if (def.attributes.empty()) out << "(none)";
        for (size_t i = 0; i < def.attributes.size(); ++i) {
            if (i > 0) out << ", ";
            out << def.attributes[i].id << (def.attributes[i].allocatable ? "+" : "");
        }
        out << "   (+ = allocatable)\nVitals: ";
        for (size_t i = 0; i < def.vitals.size(); ++i) {
            if (i > 0) out << ", ";
            out << def.vitals[i].id << (def.vitals[i].id == loaded.game.lifeVitalId() ? "*" : "");
        }
        out << "   (* = life)\nLevels: 1 to " << def.progression.maxLevel << "\n";
        out << "OK: every formula parsed and passed the trial evaluation.\n";
        return 0;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 1;
    }
}

int cmdNewGame(
    const std::string& name,
    const std::optional<std::string>& dirArg,
    const std::optional<std::string>& idArg,
    std::ostream& out,
    std::ostream& err
) {
    const std::string cleanName = stripQuotes(name);
    if (cleanName.empty()) {
        err << "Error: --name <name> is required for new-game.\n";
        return 2;
    }
    const std::string cleanDir = dirArg.has_value() ? stripQuotes(*dirArg) : "";
    const std::string cleanId = idArg.has_value() ? stripQuotes(*idArg) : "";
    std::string slug = slugify(cleanName, '-');
    if (slug.empty()) slug = "custom-game";
    std::string id = !cleanId.empty() ? cleanId : slugify(cleanName, '_');
    if (id.empty()) id = "custom_game";
    const fs::path targetDir = cleanDir.empty() ? (fs::path("games") / slug) : fs::path(cleanDir);
    try {
        GameScaffolder::scaffold(targetDir, cleanName, id);
        out << "Created new game '" << cleanName << "' (id: " << id << ") at " << targetDir.string() << "\n";
        return 0;
    } catch (const std::exception& e) {
        err << "Failed to scaffold game: " << e.what() << "\n";
        return 1;
    }
}

int cmdGameWiki(
    const fs::path& gameDir,
    const std::optional<std::string>& outDir,
    std::ostream& out,
    std::ostream& err
) {
    std::error_code ec;
    fs::path dataDir;
    for (const char* sub : {"data", "world"}) {
        if (fs::is_directory(gameDir / sub, ec)) { dataDir = gameDir / sub; break; }
    }
    if (dataDir.empty()) {
        err << "No data folder in " << gameDir.string() << ". Pass --game <folder>.\n";
        return 1;
    }
    try {
        const auto loadedGame = GameDefinitionLoader::load(gameDir);
        const auto loadedContent = ContentLoader::load(dataDir);
        const fs::path target = outDir.has_value() ? fs::path(*outDir) : (fs::path("build/game-wiki") / loadedGame.game.definition().id);
        wiki::GameWiki gw(loadedGame.game, loadedContent.catalog);
        const auto& pages = gw.pages();
        fs::create_directories(target, ec);
        for (const auto& [fname, bytes] : pages) writeBytes(target / fname, bytes);
        out << "Wrote " << pages.size() << " files for " << loadedGame.game.definition().name
            << " to " << fs::absolute(target, ec).string() << "\n";
        out << "Open " << fs::absolute(target / "index.html", ec).string() << " in a browser.\n";
        return 0;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 1;
    }
}

int cmdValidateArt(const std::vector<fs::path>& games, std::ostream& out) {
    if (games.empty()) {
        out << "No game projects found. Pass --game <folder>.\n";
        return 2;
    }
    bool failed = false;
    for (const auto& g : games) {
        const auto report = ArtCheck::check(g);
        std::string shipped;
        for (const auto& [k, cnt] : report.counts) {
            if (!shipped.empty()) shipped += ", ";
            shipped += std::to_string(cnt) + " " + toLower(enumName(k));
        }
        if (shipped.empty()) shipped = "no art of its own (the built-in art is used)";
        out << g.filename().string() << ": " << shipped << "\n";
        for (const auto& e : report.errors) out << "  ERROR   " << e << "\n";
        for (const auto& w : report.warnings) out << "  warning " << w << "\n";
        if (!report.isClean()) failed = true;
    }
    out << (failed ? "Art check: errors found.\n" : "Art check: ok.\n");
    return failed ? 1 : 0;
}

int cmdValidateScripts(const fs::path& scriptsDir, std::ostream& out, std::ostream& err) {
    std::error_code ec;
    if (!fs::is_directory(scriptsDir, ec)) {
        out << "Scripts directory '" << scriptsDir.string() << "' not present (no scripts to validate).\n";
        return 0;
    }
    int errors = 0;
    int count = 0;
    for (const auto& entry : fs::recursive_directory_iterator(scriptsDir, ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != ".lua") continue;
        ++count;
        const std::string src = readText(entry.path());
        const std::string rel = fs::relative(entry.path(), scriptsDir, ec).generic_string();
        const auto res = ::morgana::script::LuaScriptValidator::validate(rel, src);
        if (const auto* inv = std::get_if<::morgana::script::ScriptValidationInvalid>(&res)) {
            err << "ERROR " << rel << ":" << inv->line.value_or(1) << ": " << inv->message << "\n";
            ++errors;
        }
    }
    out << "Validated " << count << " script(s), " << errors << " error(s) in " << scriptsDir.string() << ".\n";
    return errors > 0 ? 1 : 0;
}

} // namespace morgana::server::tools
