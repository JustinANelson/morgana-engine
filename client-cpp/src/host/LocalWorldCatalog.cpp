#include "host/LocalWorldCatalog.hpp"
#include "editor/ContentSubEditors.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace morgana::host {

namespace fs = std::filesystem;

namespace {

std::string trimAscii(const std::string& raw) {
    const std::size_t first = raw.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = raw.find_last_not_of(" \t\r\n");
    return raw.substr(first, last - first + 1);
}

bool readJsonFile(const fs::path& path, nlohmann::json& out) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    try {
        in >> out;
        return out.is_object();
    } catch (...) {
        return false;
    }
}

bool writeJsonFile(const fs::path& path, const nlohmann::json& doc) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << doc.dump(2) << "\n";
    return static_cast<bool>(out);
}

int countMapsInDir(const fs::path& root) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return 0;
    int count = 0;
    for (const auto& candidate : {root / "data" / "maps", root / "world" / "maps", root / "maps"}) {
        if (!fs::is_directory(candidate, ec)) continue;
        for (const auto& entry : fs::directory_iterator(candidate, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::string fn = entry.path().filename().string();
            if (fn.rfind("map_", 0) == 0 && fn.size() > 9 && fn.substr(fn.size() - 5) == ".json") {
                ++count;
            }
        }
        if (count > 0) break;
    }
    return count;
}

bool isSafeSlug(const std::string& slug) {
    if (slug.empty() || slug == "." || slug == ".." || slug == "default") return false;
    if (slug.find('/') != std::string::npos || slug.find('\\') != std::string::npos) return false;
    if (slug.find("..") != std::string::npos) return false;
    for (unsigned char ch : slug) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
        if (!ok) return false;
    }
    return true;
}

std::string uniqueSlugUnder(const fs::path& worldsDir, const std::string& baseSlug) {
    std::error_code ec;
    std::string candidate = baseSlug;
    int suffix = 2;
    while (fs::exists(worldsDir / candidate, ec) || candidate == "default") {
        candidate = baseSlug + "-" + std::to_string(suffix++);
    }
    return candidate;
}

bool copyDirectoryFiltered(const fs::path& src, const fs::path& dst, std::string& outError) {
    std::error_code ec;
    if (!fs::is_directory(src, ec)) return true;
    fs::create_directories(dst, ec);
    if (ec) {
        outError = "Failed to create directory: " + dst.string();
        return false;
    }
    for (const auto& item : fs::directory_iterator(src, ec)) {
        if (ec) {
            outError = "Failed reading directory: " + src.string();
            return false;
        }
        const std::string name = item.path().filename().string();
        if (name.empty() || name[0] == '.') continue;
        if (name.size() > 4 && name.substr(name.size() - 4) == ".tmp") continue;
        const fs::path target = dst / item.path().filename();
        if (item.is_directory(ec)) {
            if (!copyDirectoryFiltered(item.path(), target, outError)) return false;
        } else if (item.is_regular_file(ec)) {
            fs::copy_file(item.path(), target, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                outError = "Failed copying file: " + item.path().string();
                return false;
            }
        }
    }
    return true;
}

std::string quoteGradleArg(const std::string& arg) {
    const bool needsQuote = arg.empty() || arg.find_first_of(" \t\"") != std::string::npos;
    if (!needsQuote) return arg;
    std::string out = "\"";
    for (char ch : arg) {
        if (ch == '"' || ch == '\\') out.push_back('\\');
        out.push_back(ch);
    }
    out.push_back('"');
    return out;
}

bool isWorkspaceMarkerDir(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return false;
    return fs::is_directory(dir / "games", ec) ||
           fs::is_directory(dir / "worlds", ec) ||
           fs::is_regular_file(dir / "gradlew.bat", ec) ||
           fs::is_regular_file(dir / "gradlew", ec) ||
           fs::is_directory(dir / "server" / "bin", ec) ||
           fs::is_regular_file(dir / "morgana_server_app.exe", ec) ||
           fs::is_regular_file(dir / "morgana_server_app", ec);
}

std::string pathArgString(const fs::path& p) {
    return p.lexically_normal().string();
}

} // namespace

std::string slugifyWorldName(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    bool lastDash = false;
    for (unsigned char ch : raw) {
        if (ch >= 'A' && ch <= 'Z') {
            out.push_back(static_cast<char>(ch - 'A' + 'a'));
            lastDash = false;
        } else if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            out.push_back(static_cast<char>(ch));
            lastDash = false;
        } else if (!out.empty() && !lastDash) {
            out.push_back('-');
            lastDash = true;
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.size() > 48) {
        out.resize(48);
        while (!out.empty() && out.back() == '-') out.pop_back();
    }
    if (out.empty()) out = "world";
    if (out == "default") out = "world";
    return out;
}

fs::path detectWorkspaceRoot(const fs::path& startDir) {
    std::error_code ec;
    fs::path cur = startDir.empty() ? fs::current_path(ec) : startDir;
    if (cur.empty()) return {};
    cur = fs::absolute(cur, ec);
    for (int depth = 0; depth <= 4; ++depth) {
        if (isWorkspaceMarkerDir(cur)) return cur;
        if (!cur.has_parent_path()) break;
        const fs::path parent = cur.parent_path();
        if (parent == cur) break;
        cur = parent;
    }
    return startDir.empty() ? fs::current_path(ec) : startDir;
}

std::vector<LocalWorldEntry> scanLocalWorlds(const fs::path& workspaceRoot) {
    std::vector<LocalWorldEntry> out;
    std::error_code ec;
    if (workspaceRoot.empty() || !fs::is_directory(workspaceRoot, ec)) return out;

    const fs::path serverData = workspaceRoot / "server-data";
    const fs::path blankGame = workspaceRoot / "games" / "blank";
    if (fs::is_directory(serverData, ec) || fs::is_directory(blankGame, ec)) {
        LocalWorldEntry def;
        def.id = "default";
        def.name = "Default World";
        def.origin = "server-data";
        def.description = "Legacy default server-data directory.";
        def.kind = LocalEntryKind::SAVED_WORLD;
        def.dataDir = serverData;
        def.isDefault = true;
        def.mapCount = countMapsInDir(fs::is_directory(serverData / "world", ec) || fs::is_directory(serverData / "data", ec)
                                          ? serverData
                                          : blankGame);
        nlohmann::json meta;
        if (readJsonFile(serverData / "world.meta.json", meta)) {
            if (meta.contains("lastPlayedAtMillis") && meta["lastPlayedAtMillis"].is_number_integer()) {
                def.lastPlayedAtMillis = meta["lastPlayedAtMillis"].get<std::int64_t>();
            }
        }
        out.push_back(std::move(def));
    }

    const fs::path worldsDir = workspaceRoot / "worlds";
    std::vector<LocalWorldEntry> saved;
    if (fs::is_directory(worldsDir, ec)) {
        for (const auto& item : fs::directory_iterator(worldsDir, ec)) {
            if (ec) break;
            if (!item.is_directory(ec)) continue;
            nlohmann::json meta;
            if (!readJsonFile(item.path() / "world.meta.json", meta)) continue;
            const std::string slug = item.path().filename().string();
            if (slug == "default" || slug.empty() || slug[0] == '.') continue;
            LocalWorldEntry entry;
            entry.id = slug;
            entry.name = meta.value("name", slug);
            if (entry.name.empty()) entry.name = slug;
            entry.origin = meta.value("origin", "blank");
            entry.kind = LocalEntryKind::SAVED_WORLD;
            entry.dataDir = item.path();
            entry.mapCount = countMapsInDir(item.path());
            if (meta.contains("lastPlayedAtMillis") && meta["lastPlayedAtMillis"].is_number_integer()) {
                entry.lastPlayedAtMillis = meta["lastPlayedAtMillis"].get<std::int64_t>();
            }
            saved.push_back(std::move(entry));
        }
    }
    std::sort(saved.begin(), saved.end(), [](const LocalWorldEntry& a, const LocalWorldEntry& b) {
        return a.name < b.name || (a.name == b.name && a.id < b.id);
    });
    for (auto& e : saved) out.push_back(std::move(e));

    const fs::path gamesDir = workspaceRoot / "games";
    std::vector<LocalWorldEntry> templates;
    if (fs::is_directory(gamesDir, ec)) {
        for (const auto& item : fs::directory_iterator(gamesDir, ec)) {
            if (ec) break;
            if (!item.is_directory(ec)) continue;
            nlohmann::json gdoc;
            if (!readJsonFile(item.path() / "game.json", gdoc)) continue;
            const std::string folder = item.path().filename().string();
            if (folder.empty() || folder[0] == '.') continue;
            LocalWorldEntry entry;
            entry.id = folder;
            entry.name = gdoc.value("name", folder);
            if (entry.name.empty()) entry.name = folder;
            entry.origin = "game:" + folder;
            entry.description = gdoc.value("description", "");
            entry.kind = LocalEntryKind::GAME_TEMPLATE;
            entry.gameDir = item.path();
            entry.dataDir = worldsDir / ("local-" + slugifyWorldName(folder));
            entry.mapCount = countMapsInDir(item.path());
            nlohmann::json meta;
            if (readJsonFile(entry.dataDir / "world.meta.json", meta) &&
                meta.contains("lastPlayedAtMillis") && meta["lastPlayedAtMillis"].is_number_integer()) {
                entry.lastPlayedAtMillis = meta["lastPlayedAtMillis"].get<std::int64_t>();
            }
            templates.push_back(std::move(entry));
        }
    }
    std::sort(templates.begin(), templates.end(), [](const LocalWorldEntry& a, const LocalWorldEntry& b) {
        return a.name < b.name || (a.name == b.name && a.id < b.id);
    });
    for (auto& e : templates) out.push_back(std::move(e));

    return out;
}

ServerLaunchPlan resolveServerLaunchPlan(
    const fs::path& workspaceRoot,
    const LocalWorldEntry& entry,
    int tcpPort,
    int wsPort,
    bool windows,
    const fs::path& clientExeDir
) {
    ServerLaunchPlan plan;
    plan.workingDir = workspaceRoot;
    plan.tcpPort = tcpPort;
    plan.wsPort = wsPort;
    plan.logFile = entry.dataDir / "local-server.log";

    std::vector<std::string> serverArgs = {
        "--port", std::to_string(tcpPort),
        "--ws-port", std::to_string(wsPort),
        "--data", pathArgString(entry.dataDir)
    };
    if (!entry.gameDir.empty()) {
        serverArgs.push_back("--game");
        serverArgs.push_back(pathArgString(entry.gameDir));
    }
    serverArgs.push_back("--exit-on-stdin-eof");

    const std::string nativeExe = windows ? "morgana_server_app.exe" : "morgana_server_app";
    std::vector<fs::path> nativeCandidates;
    if (!clientExeDir.empty()) {
        nativeCandidates.push_back(clientExeDir / nativeExe);
    }
    nativeCandidates.push_back(workspaceRoot / "bin" / nativeExe);
    nativeCandidates.push_back(workspaceRoot / "server" / nativeExe);
    nativeCandidates.push_back(workspaceRoot / "server" / "bin" / nativeExe);
    nativeCandidates.push_back(workspaceRoot / "build" / "cpp" / "engine-server" / nativeExe);
    nativeCandidates.push_back(workspaceRoot / "build" / "cpp" / "engine-server" / "Release" / nativeExe);
    nativeCandidates.push_back(workspaceRoot / "build" / "cpp" / "engine-server" / "RelWithDebInfo" / nativeExe);

    std::error_code ec;
    for (const auto& candidate : nativeCandidates) {
        if (fs::is_regular_file(candidate, ec)) {
            plan.valid = true;
            plan.executable = pathArgString(candidate);
            plan.args = std::move(serverArgs);
            plan.isGradleFallback = false;
            plan.isNativeServer = true;
            return plan;
        }
    }

    const std::string ext = windows ? ".bat" : "";
    const std::vector<fs::path> packagedCandidates = {
        workspaceRoot / "server" / "bin" / ("server-app" + ext),
        workspaceRoot / "server-app" / "build" / "install" / "server-app" / "bin" / ("server-app" + ext),
        workspaceRoot / "bin" / ("morgana-server" + ext)
    };

    for (const auto& candidate : packagedCandidates) {
        if (fs::is_regular_file(candidate, ec)) {
            plan.valid = true;
            plan.executable = pathArgString(candidate);
            plan.args = std::move(serverArgs);
            plan.isGradleFallback = false;
            plan.isNativeServer = false;
            return plan;
        }
    }

    const fs::path gradlew = workspaceRoot / (windows ? "gradlew.bat" : "gradlew");
    if (fs::is_regular_file(gradlew, ec)) {
        std::ostringstream joined;
        for (std::size_t i = 0; i < serverArgs.size(); ++i) {
            if (i > 0) joined << ' ';
            joined << quoteGradleArg(serverArgs[i]);
        }
        plan.valid = true;
        plan.executable = pathArgString(gradlew);
        plan.args = {
            ":server-app:run",
            "--console=plain",
            "--args=" + joined.str()
        };
        plan.isGradleFallback = true;
        plan.isNativeServer = false;
        return plan;
    }

    plan.valid = false;
    plan.error = "No server launcher found in " + workspaceRoot.string() +
                 " (expected morgana_server_app, server/bin/server-app, server-app/build/install/server-app/bin/server-app, or gradlew).";
    return plan;
}

CreateWorldResult createLocalWorldFromTemplate(
    const fs::path& workspaceRoot,
    const std::string& displayName,
    const fs::path& templateGameDir,
    std::int64_t nowMillis
) {
    CreateWorldResult res;
    const std::string cleanName = trimAscii(displayName);
    if (cleanName.empty()) {
        res.error = "World name cannot be empty.";
        return res;
    }
    if (cleanName.size() > 64) {
        res.error = "World name must be 64 characters or fewer.";
        return res;
    }
    std::error_code ec;
    if (!fs::is_regular_file(templateGameDir / "game.json", ec)) {
        res.error = "Template game.json not found in " + templateGameDir.string();
        return res;
    }

    const fs::path worldsDir = workspaceRoot / "worlds";
    fs::create_directories(worldsDir, ec);
    if (ec) {
        res.error = "Failed to create worlds directory.";
        return res;
    }

    const std::string slug = uniqueSlugUnder(worldsDir, slugifyWorldName(cleanName));
    const fs::path dstDir = worldsDir / slug;
    fs::create_directories(dstDir, ec);
    if (ec) {
        res.error = "Failed to create world directory.";
        return res;
    }

    auto rollback = [&]() {
        std::error_code remEc;
        fs::remove_all(dstDir, remEc);
    };

    for (const char* singleFile : {"game.json", "server.json"}) {
        const fs::path srcFile = templateGameDir / singleFile;
        if (fs::is_regular_file(srcFile, ec)) {
            fs::copy_file(srcFile, dstDir / singleFile, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                rollback();
                res.error = std::string("Failed to copy ") + singleFile;
                return res;
            }
        }
    }

    std::string copyErr;
    for (const char* subDir : {"data", "scripts", "assets"}) {
        if (!copyDirectoryFiltered(templateGameDir / subDir, dstDir / subDir, copyErr)) {
            rollback();
            res.error = copyErr;
            return res;
        }
    }

    const std::string originFolder = templateGameDir.filename().string();
    const std::string origin = "game:" + (originFolder.empty() ? "template" : originFolder);
    nlohmann::json meta{
        {"name", cleanName},
        {"origin", origin},
        {"createdAtMillis", nowMillis}
    };
    if (!writeJsonFile(dstDir / "world.meta.json", meta)) {
        rollback();
        res.error = "Failed to write world.meta.json.";
        return res;
    }

    res.ok = true;
    res.entry.id = slug;
    res.entry.name = cleanName;
    res.entry.origin = origin;
    res.entry.kind = LocalEntryKind::SAVED_WORLD;
    res.entry.dataDir = dstDir;
    res.entry.mapCount = countMapsInDir(dstDir);
    return res;
}

bool deleteLocalWorld(const fs::path& workspaceRoot, const std::string& slug, std::string& outError) {
    if (!isSafeSlug(slug)) {
        outError = "Cannot delete this world identifier.";
        return false;
    }
    std::error_code ec;
    const fs::path worldsDir = workspaceRoot / "worlds";
    if (!fs::is_directory(worldsDir, ec)) {
        outError = "Worlds directory does not exist.";
        return false;
    }
    const fs::path target = worldsDir / slug;
    if (!fs::is_directory(target, ec) || fs::is_symlink(target, ec)) {
        outError = "World folder does not exist.";
        return false;
    }
    const fs::path canonWorlds = fs::weakly_canonical(worldsDir, ec);
    const fs::path canonTarget = fs::weakly_canonical(target, ec);
    if (ec || canonTarget.parent_path() != canonWorlds) {
        outError = "World path escapes the worlds directory.";
        return false;
    }
    if (!fs::is_regular_file(canonTarget / "world.meta.json", ec)) {
        outError = "Folder is missing world.meta.json.";
        return false;
    }
    fs::remove_all(canonTarget, ec);
    if (ec) {
        outError = "Failed to delete world folder.";
        return false;
    }
    return true;
}

bool touchWorldLastPlayed(const fs::path& dataDir, std::int64_t nowMillis) {
    const fs::path metaPath = dataDir / "world.meta.json";
    nlohmann::json meta;
    if (!readJsonFile(metaPath, meta)) return false;
    meta["lastPlayedAtMillis"] = nowMillis;
    return writeJsonFile(metaPath, meta);
}

bool applyGenreModulesToWorld(const fs::path& dataDir, const std::string& genreTag, std::string& outError) {
    if (genreTag.empty() || genreTag == "all") return true;
    std::error_code ec;
    fs::create_directories(dataDir, ec);
    const fs::path cfgPath = dataDir / "server.json";
    nlohmann::json cfg = nlohmann::json::object();
    if (fs::is_regular_file(cfgPath, ec)) {
        readJsonFile(cfgPath, cfg);
        if (!cfg.is_object()) cfg = nlohmann::json::object();
    }
    if (!cfg.contains("schemaVersion")) cfg["schemaVersion"] = 1;
    nlohmann::json modules = (cfg.contains("modules") && cfg["modules"].is_object())
        ? cfg["modules"]
        : nlohmann::json::object();
    for (const auto& info : editor::allModuleInfos()) {
        std::string_view csv(info.tagsCsv ? info.tagsCsv : "");
        bool tagged = false;
        std::size_t pos = 0;
        while (pos <= csv.size()) {
            const auto comma = csv.find(',', pos);
            const auto tok = (comma == std::string_view::npos) ? csv.substr(pos) : csv.substr(pos, comma - pos);
            if (tok == genreTag) { tagged = true; break; }
            if (comma == std::string_view::npos) break;
            pos = comma + 1;
        }
        modules[info.key] = tagged;
    }
    cfg["modules"] = std::move(modules);
    if (!writeJsonFile(cfgPath, cfg)) {
        outError = "Failed to write server.json.";
        return false;
    }
    return true;
}

bool renameLocalWorld(const fs::path& workspaceRoot, const std::string& slug, const std::string& newName, std::string& outError) {
    if (!isSafeSlug(slug)) {
        outError = "Cannot rename this world identifier.";
        return false;
    }
    if (newName.empty() || newName.size() > 48) {
        outError = "World name must be 1 to 48 characters.";
        return false;
    }
    const fs::path metaPath = workspaceRoot / "worlds" / slug / "world.meta.json";
    nlohmann::json meta;
    if (!readJsonFile(metaPath, meta)) {
        outError = "World metadata not found.";
        return false;
    }
    meta["name"] = newName;
    if (!writeJsonFile(metaPath, meta)) {
        outError = "Failed to save world metadata.";
        return false;
    }
    return true;
}

} // namespace morgana::host
