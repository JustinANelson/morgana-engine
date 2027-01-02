#include "morgana/server/ContentTool.hpp"
#include "morgana/domain/game/GameDefinition.hpp"
#include "morgana/domain/game/GameHudAndUi.hpp"
#include "morgana/domain/map/MapPatch.hpp"
#include "morgana/domain/replay/ReplayDiff.hpp"
#include "morgana/domain/replay/ReplayEngine.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/WorldSimulation.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"
#include "morgana/persistence/ContentLoader.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/MorganaRepositories.hpp"
#include "morgana/persistence/ReplayLogCodec.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/StorageMigration.hpp"
#include "morgana/persistence/WorldPack.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/LuaPluginLoader.hpp"
#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/server/WorldLibrary.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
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

std::vector<std::string> splitCsv(const std::string& raw) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= raw.size()) {
        const size_t comma = raw.find(',', pos);
        const std::string tok = trim((comma == std::string::npos) ? raw.substr(pos) : raw.substr(pos, comma - pos));
        if (!tok.empty()) out.push_back(tok);
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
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

sim::WorldSimulation buildReplaySim(const fs::path& dataDir, int64_t seed) {
    MorganaDataStore store(dataDir, PlayerDataBackend::JSON, dataDir);
    auto g = GameDefinitionLoader::loadFor(store.gameDir(), store.rootDir());
    sim::WorldSimulation sim(std::make_unique<sim::SeededRandomSource>(seed), std::move(g));
    sim.modules = ServerConfig::load(dataDir).moduleFlags();
    store.world.loadIntoSimulation(sim);
    for (const auto& guild : store.social.guilds->findAll()) sim.guilds[guild.id] = guild;
    return sim;
}

} // namespace

int cmdReplay(const fs::path& dataDir, const std::string& file, std::ostream& out, std::ostream& err) {
    std::error_code ec;
    if (trim(file).empty() || !fs::is_regular_file(file, ec)) {
        err << "Missing or unreadable --file <replay log>\n";
        return 2;
    }
    const auto log = ReplayLogCodec::read(file);
    auto sim = buildReplaySim(dataDir, log.seed);
    if (!log.gaps.empty()) {
        out << "WARNING: log is incomplete (unrecorded: ";
        for (size_t i = 0; i < log.gaps.size(); ++i) { if (i > 0) out << ", "; out << log.gaps[i]; }
        out << "); a divergence may be expected.\n";
    }
    const auto result = replay::ReplayPlayer::replay(sim, log);
    out << "Replayed " << log.inputs.size() << " inputs to tick " << result.finalTick
        << "; content " << (result.contentMatches ? "matches" : "DIFFERS") << ".\n";
    for (const auto& d : result.divergences) {
        out << "DIVERGED at tick " << d.tick << ": expected " << d.expected << ", got " << d.actual << "\n";
    }
    if (result.ok()) out << "OK: final state hash " << result.finalHash << "\n";
    return result.ok() ? 0 : 1;
}

int cmdReplayDiff(
    const fs::path& dataDir,
    const std::string& file,
    const std::optional<std::string>& other,
    bool jsonOut,
    std::ostream& out,
    std::ostream& err
) {
    std::error_code ec;
    if (trim(file).empty() || !fs::is_regular_file(file, ec)) {
        err << "Missing or unreadable --file <replay log>\n";
        return 2;
    }
    const auto logA = ReplayLogCodec::read(file);
    auto factory = [&]() { return buildReplaySim(dataDir, logA.seed); };
    replay::ReplayDiffReport report;
    if (other.has_value() && !trim(*other).empty()) {
        if (!fs::is_regular_file(*other, ec)) {
            err << "Missing or unreadable --other <replay log>\n";
            return 2;
        }
        const auto logB = ReplayLogCodec::read(*other);
        report = replay::ReplayDiff::compareLogs(logA, logB, factory);
    } else {
        report = replay::ReplayDiff::verifyAgainstCheckpoints(factory, logA);
    }
    if (jsonOut) {
        nlohmann::json diffs = nlohmann::json::array();
        for (const auto& d : report.fieldDiffs) {
            diffs.push_back({{"section", d.section}, {"expected", d.expected}, {"actual", d.actual}});
        }
        nlohmann::json j = {
            {"ok", report.ok},
            {"contentMatches", report.contentMatches},
            {"firstDivergentTick", report.firstDivergentTick.has_value() ? nlohmann::json(*report.firstDivergentTick) : nlohmann::json(nullptr)},
            {"expectedHash", report.expectedHash.has_value() ? nlohmann::json(*report.expectedHash) : nlohmann::json(nullptr)},
            {"actualHash", report.actualHash.has_value() ? nlohmann::json(*report.actualHash) : nlohmann::json(nullptr)},
            {"fieldDiffs", diffs}
        };
        out << j.dump() << "\n";
    } else if (report.ok) {
        out << "OK: replay matches (hash=" << report.actualHash.value_or("") << ")\n";
    } else {
        out << "DIVERGED at tick " << report.firstDivergentTick.value_or(-1)
            << ": expected=" << report.expectedHash.value_or("") << ", actual=" << report.actualHash.value_or("") << "\n";
        if (report.inputAtDivergence.has_value()) out << "  input: " << *report.inputAtDivergence << "\n";
        for (const auto& d : report.fieldDiffs) {
            out << "  [" << d.section << "] expected=" << d.expected.substr(0, 120) << " actual=" << d.actual.substr(0, 120) << "\n";
        }
    }
    return report.ok ? 0 : 1;
}

int cmdPackExport(
    const fs::path& worldDir,
    const std::string& outPath,
    const std::string& name,
    const std::string& description,
    const std::string& author,
    std::ostream& out,
    std::ostream& err
) {
    if (trim(outPath).empty() || trim(name).empty()) {
        err << "Usage: pack-export --out <pack.zip|folder> --name <name> [--dir <world dir>]\n";
        return 2;
    }
    try {
        const auto m = WorldPack::exportPack(worldDir, outPath, name, description, author);
        int total = 0;
        for (const auto& [_, c] : m.counts) total += c;
        out << "Exported '" << m.name << "' (" << total << " documents) to " << outPath << "\n";
        return 0;
    } catch (const WorldPackException& e) {
        err << e.what() << "\n";
        if (e.report().has_value()) {
            for (const auto& iss : e.report()->errors()) err << iss.pointer << " [" << iss.code << "] " << iss.message << "\n";
        }
        return 1;
    }
}

int cmdPackImport(
    const fs::path& worldDir,
    const std::string& file,
    const std::string& mode,
    std::ostream& out,
    std::ostream& err
) {
    PackImportMode importMode = PackImportMode::NEW_ONLY;
    const std::string lm = toLower(mode);
    if (lm == "new") importMode = PackImportMode::NEW_ONLY;
    else if (lm == "merge") importMode = PackImportMode::MERGE;
    else if (lm == "replace") importMode = PackImportMode::REPLACE;
    else {
        err << "Unknown --mode '" << mode << "' (use new, merge or replace)\n";
        return 2;
    }
    if (trim(file).empty()) {
        err << "Missing --file <pack>\n";
        return 2;
    }
    try {
        const auto r = WorldPack::importPack(file, worldDir, importMode);
        out << "Imported '" << r.manifest.name << "' (" << r.filesWritten << " files) into " << worldDir.string()
            << "; " << r.report.warnings().size() << " warning(s).\n";
        if (r.backup.has_value()) out << "Previous content kept at " << r.backup->string() << "\n";
        return 0;
    } catch (const WorldPackException& e) {
        err << e.what() << "\n";
        if (e.report().has_value()) {
            for (const auto& iss : e.report()->errors()) err << iss.pointer << " [" << iss.code << "] " << iss.message << "\n";
        }
        return 1;
    }
}

int cmdListWorlds(const fs::path& root, std::ostream& out) {
    WorldLibrary lib(root);
    for (const auto& w : lib.list()) {
        out << w.slug << "\t" << w.name << "\t" << w.origin << "\t" << w.dataDir.string() << "\n";
    }
    return 0;
}

int cmdNewWorld(
    const fs::path& root,
    const std::string& name,
    const std::optional<std::string>& pack,
    const std::string& templateId,
    const std::string& disableCsv,
    const std::string& enableCsv,
    const std::string& genre,
    std::ostream& out,
    std::ostream& err
) {
    if (trim(name).empty()) {
        err << "Missing --name <name>\n";
        return 2;
    }
    WorldLibrary lib(root);
    RealmTemplate chosen = RealmTemplate::blank();
    if (!trim(templateId).empty()) {
        const auto t = lib.templateFromId(templateId);
        if (!t.has_value()) { err << "Unknown template '" << templateId << "'\n"; return 2; }
        chosen = *t;
    } else if (pack.has_value()) {
        chosen = RealmTemplate::pack();
    }

    std::set<sim::OptionalModule> off, on;
    const std::string g = trim(genre);
    if (!g.empty()) {
        if (!sim::SystemTags::isGenre(g)) { err << "Unknown genre '" << g << "'\n"; return 2; }
        for (const auto& k : sim::SystemGroups::disabledKeysFor(g)) {
            if (auto m = sim::optionalModuleFromConfigKey(k); m.has_value()) off.insert(*m);
        }
    }
    for (const auto& k : splitCsv(enableCsv)) {
        auto m = sim::optionalModuleFromConfigKey(k);
        if (!m.has_value()) { err << "Unknown module '" << k << "'\n"; return 2; }
        on.insert(*m);
        off.erase(*m);
    }
    for (const auto& k : splitCsv(disableCsv)) {
        auto m = sim::optionalModuleFromConfigKey(k);
        if (!m.has_value()) { err << "Unknown module '" << k << "'\n"; return 2; }
        off.insert(*m);
    }

    std::optional<std::string> uiLayout;
    if (!g.empty()) {
        const std::string dl = game::UiLayout::defaultForGenre(g);
        if (dl != game::UiLayout::kClassic) uiLayout = dl;
    }

    try {
        RealmBlueprint bp;
        bp.name = name;
        bp.tmpl = chosen;
        bp.disabledModules = std::move(off);
        bp.enabledModules = std::move(on);
        if (pack.has_value()) bp.pack = fs::path(*pack);
        bp.uiLayout = std::move(uiLayout);
        const auto probs = bp.problems();
        if (!probs.empty()) { err << probs.front() << "\n"; return 2; }
        const auto w = lib.create(bp);
        out << "Created world '" << w.name << "' (" << w.origin << ") at " << w.dataDir.string() << "\n";
        return 0;
    } catch (const std::invalid_argument& e) {
        err << e.what() << "\n";
        return 2;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 1;
    }
}

int cmdModules(
    const fs::path& dataDir,
    const std::string& enableCsv,
    const std::string& disableCsv,
    std::ostream& out,
    std::ostream& err
) {
    try {
        auto config = ServerConfig::load(dataDir);
        if (!trim(enableCsv).empty() || !trim(disableCsv).empty()) {
            std::vector<sim::OptionalModule> on, off;
            std::set<sim::OptionalModule> onSet;
            for (const auto& k : splitCsv(enableCsv)) {
                auto m = sim::optionalModuleFromConfigKey(k);
                if (!m.has_value()) { err << "Unknown module '" << k << "'\n"; return 2; }
                on.push_back(*m);
                onSet.insert(*m);
            }
            for (const auto& k : splitCsv(disableCsv)) {
                auto m = sim::optionalModuleFromConfigKey(k);
                if (!m.has_value()) { err << "Unknown module '" << k << "'\n"; return 2; }
                if (onSet.contains(*m)) { err << "A module cannot be both enabled and disabled\n"; return 2; }
                off.push_back(*m);
            }
            config = config.withModules(on, off);
            ServerConfig::save(dataDir, config);
            out << "Saved " << ServerConfig::fileIn(dataDir).string() << " (restart the server to apply).\n";
        }
        const auto flags = config.moduleFlags();
        for (const auto& info : sim::allOptionalModules()) {
            out << info.configKey << "\t" << (flags.isEnabled(info.module) ? "on" : "OFF") << "\t" << info.displayName << "\n";
        }
        return 0;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 1;
    }
}

int cmdPlugins(const fs::path& pluginsDir, std::ostream& out) {
    const auto found = LuaPluginLoader::discover(pluginsDir);
    if (found.ordered.empty() && found.errors.empty()) {
        out << "No Lua plugins in " << pluginsDir.string() << "\n";
        return 0;
    }
    for (const auto& p : found.ordered) {
        out << p.manifest.id << "\t" << p.manifest.version << "\tok (lua)\n";
    }
    for (const auto& e : found.errors) {
        out << e.pluginId << "\tNOT USABLE: " << e.reason << "\n";
    }
    return found.errors.empty() ? 0 : 1;
}

int cmdStorage(const fs::path& dataDir, const std::string& migrateTo, std::ostream& out, std::ostream& err) {
    try {
        if (!trim(migrateTo).empty()) {
            const auto target = playerDataBackendFromKey(toLower(migrateTo));
            if (!target.has_value()) { err << "Unknown backend '" << migrateTo << "'; valid: json, sqlite\n"; return 2; }
            const auto report = StorageMigration::migrate(dataDir, *target);
            out << "Migrated player data " << playerDataBackendKey(report.from) << " -> " << playerDataBackendKey(report.to) << ": ";
            bool first = true;
            for (const auto& [k, v] : report.counts) { if (!first) out << ", "; first = false; out << k << "=" << v; }
            out << "\n";
        }
        out << "Player data backend: " << playerDataBackendKey(ServerConfig::load(dataDir).playerDataBackend()) << "\n";
        return 0;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 1;
    }
}

int cmdDevTicket(
    const fs::path& dataDir,
    const std::string& username,
    int64_t ttlSeconds,
    std::ostream& out,
    std::ostream& err
) {
    if (trim(username).empty()) { err << "Missing --user <name>\n"; return 2; }
    MorganaDataStore store(dataDir, PlayerDataBackend::JSON, dataDir);
    if (!store.accounts.findByUsername(trim(username)).has_value()) {
        err << "No account named '" << username << "' in " << dataDir.string() << ". Register it once in the client first.\n";
        return 2;
    }
    try {
        const std::string ticket = DevTickets(dataDir).mint(username, ttlSeconds);
        err << "Ticket for '" << username << "' (single use, expires in " << ttlSeconds << " s):\n";
        out << ticket << "\n";
        return 0;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 2;
    }
}

int cmdGrantOwner(const fs::path& dataDir, const std::string& username, std::ostream& out, std::ostream& err) {
    if (trim(username).empty()) { err << "Missing --user <name>\n"; return 2; }
    try {
        const bool added = OwnerPolicy::grant(dataDir, username);
        out << (added ? ("Added '" + username + "' to " + (dataDir / OwnerPolicy::kOwnersFile).string())
                      : ("'" + username + "' is already listed as an owner.")) << "\n";
        return 0;
    } catch (const std::exception& e) {
        err << e.what() << "\n";
        return 2;
    }
}

int cmdMapPatch(
    const fs::path& gameDir,
    const fs::path& patchFile,
    bool apply,
    const std::optional<std::string>& undoOut,
    std::ostream& out,
    std::ostream& err
) {
    std::error_code ec;
    fs::path dataDir;
    for (const char* sub : {"data", "world"}) {
        if (fs::is_directory(gameDir / sub, ec)) { dataDir = gameDir / sub; break; }
    }
    if (dataDir.empty()) { err << "No data folder in " << gameDir.string() << ". Pass --game <folder>.\n"; return 2; }
    if (!fs::is_regular_file(patchFile, ec)) { err << "Patch file '" << patchFile.string() << "' not found. Pass --file <patch.json>.\n"; return 2; }

    map::MapPatch patch;
    try {
        patch = schema::fromJson<map::MapPatch>(nlohmann::json::parse(readText(patchFile)));
    } catch (const std::exception& e) {
        err << "Not a valid map patch: " << e.what() << "\n";
        return 2;
    }
    const auto catalog = ContentLoader::load(dataDir).catalog;
    const auto result = map::MapPatcher::apply(catalog.maps, patch);
    for (const auto& p : result.problems) out << "  problem " << p << "\n";
    if (!result.ok()) { out << "Nothing changed.\n"; return 1; }

    auto after = catalog;
    for (const auto& [id, m] : result.changed) after.maps[id] = m;
    int errCount = 0;
    for (const auto& i : validation::ContentValidator::validate(after, gameDefFor(dataDir)).issues) {
        if (i.severity == validation::IssueSeverity::ERROR && i.collection == validation::ContentCollection::MAPS && result.changed.contains(i.id)) {
            out << "  ERROR   map " << i.id << " " << i.pointer << " [" << i.code << "] " << i.message << "\n";
            ++errCount;
        }
    }
    std::set<std::pair<std::string, std::string>> beforeKeys;
    for (const auto& i : validation::PlayabilityLint::lint(catalog).issues) beforeKeys.emplace(i.code, i.message);
    for (const auto& i : validation::PlayabilityLint::lint(after).issues) {
        if (!beforeKeys.contains({i.code, i.message}) && i.severity != validation::PlayabilitySeverity::INFO) {
            out << "  " << enumName(i.severity)
                << " new " << i.code << ": " << i.message << "\n";
            if (i.severity == validation::PlayabilitySeverity::ERROR) ++errCount;
        }
    }
    for (const auto& b : result.bounds) {
        out << "map " << b.mapId << ": " << b.changedTiles << " tile(s) in x " << b.minX << ".." << b.maxX
            << ", y " << b.minY << ".." << b.maxY << "\n";
    }
    if (errCount > 0) { out << "Nothing changed: fix the errors above.\n"; return 1; }
    if (!apply) { out << "Preview only. Run again with --apply to save " << result.changed.size() << " map(s).\n"; return 0; }

    WorldContentRepository repo(dataDir);
    for (const auto& [id, m] : result.changed) {
        auto copy = m;
        auto it = catalog.maps.find(id);
        copy.revision = std::max(copy.revision, (it != catalog.maps.end() ? it->second.revision : 0) + 1);
        repo.maps.save(id, copy);
    }
    std::string undoStr = undoOut.value_or("");
    if (undoStr.empty()) {
        undoStr = patchFile.string();
        if (undoStr.size() >= 5 && undoStr.compare(undoStr.size() - 5, 5, ".json") == 0) undoStr.resize(undoStr.size() - 5);
        undoStr += ".undo.json";
    }
    writeText(undoStr, schema::toJson(result.undo).dump(2) + "\n");
    out << "Saved " << result.changed.size() << " map(s). Undo with: --file " << undoStr << " --apply\n";
    return 0;
}

int cmdPlayability(
    const std::vector<fs::path>& games,
    bool asJson,
    bool showInfo,
    std::ostream& out,
    std::ostream& /*err*/
) {
    if (games.empty()) { out << "No game projects found. Pass --game <folder>.\n"; return 2; }
    bool failed = false;
    std::error_code ec;
    for (const auto& g : games) {
        fs::path dataDir;
        for (const char* sub : {"data", "world"}) {
            if (fs::is_directory(g / sub, ec)) { dataDir = g / sub; break; }
        }
        if (dataDir.empty()) continue;
        const auto report = validation::PlayabilityLint::lint(ContentLoader::load(dataDir).catalog);
        if (!report.ok) failed = true;
        if (asJson) { out << schema::toJson(report).dump(2) << "\n"; continue; }
        const auto& s = report.stats;
        out << g.filename().string() << ": " << s.reachableMaps << "/" << s.maps << " maps reachable, "
            << s.reachableTiles << "/" << s.walkableTiles << " open tiles reached, "
            << s.obtainableItems << " obtainable items, " << s.chokePoints << " choke points\n";
        for (const auto& i : report.issues) {
            if (showInfo || i.severity != validation::PlayabilitySeverity::INFO) {
                out << "  " << enumName(i.severity)
                    << " " << i.code << ": " << i.message << "\n";
            }
        }
    }
    if (!asJson) out << (failed ? "Playability: errors found.\n" : "Playability: ok.\n");
    return failed ? 1 : 0;
}

} // namespace morgana::server::tools
