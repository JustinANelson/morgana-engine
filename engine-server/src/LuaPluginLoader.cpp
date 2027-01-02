#include "morgana/server/LuaPluginLoader.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace morgana::server {

namespace {

bool isWithinDir(const std::filesystem::path& base, const std::filesystem::path& candidate) {
    std::error_code ec;
    const auto baseCanon = std::filesystem::weakly_canonical(base, ec);
    if (ec) return false;
    const auto candCanon = std::filesystem::weakly_canonical(candidate, ec);
    if (ec) return false;
    const auto rel = candCanon.lexically_relative(baseCanon);
    if (rel.empty()) return false;
    for (const auto& part : rel) {
        if (part == "..") return false;
    }
    return true;
}

} // namespace

LuaPluginDiscovery LuaPluginLoader::discover(const std::filesystem::path& pluginsDir) {
    LuaPluginDiscovery result;
    std::error_code ec;
    if (!std::filesystem::is_directory(pluginsDir, ec)) return result;

    std::vector<std::filesystem::path> dirs;
    for (const auto& entry : std::filesystem::directory_iterator(pluginsDir, ec)) {
        if (entry.is_directory(ec)) dirs.push_back(entry.path());
    }
    std::sort(dirs.begin(), dirs.end());

    std::map<std::string, DiscoveredLuaPlugin> byId;
    for (const auto& dir : dirs) {
        const auto manifestPath = dir / PluginManifest::kFileName;
        if (!std::filesystem::is_regular_file(manifestPath, ec)) continue;
        auto [manifest, problem] = PluginManifest::parse(persistence::detail::readAllText(manifestPath));
        if (!manifest.has_value()) {
            result.errors.push_back({dir.filename().string(), problem.value_or("Invalid manifest")});
            continue;
        }
        if (byId.contains(manifest->id)) {
            result.errors.push_back({manifest->id, "Duplicate plugin id '" + manifest->id + "'"});
            continue;
        }
        const auto entryPath = dir / manifest->main;
        if (!isWithinDir(dir, entryPath) || !std::filesystem::is_regular_file(entryPath, ec)) {
            result.errors.push_back({manifest->id, "Lua entry script '" + manifest->main + "' not found in plugin folder"});
            continue;
        }
        if (entryPath.extension() != ".lua") {
            result.errors.push_back({manifest->id, "Plugin '" + manifest->id + "' entry '" + manifest->main + "' must be a .lua script (JVM JAR plugins retired per ADR 0020)"});
            continue;
        }
        DiscoveredLuaPlugin plugin;
        plugin.manifest = std::move(*manifest);
        plugin.dir = dir;
        plugin.entryScript = entryPath;
        byId.emplace(plugin.manifest.id, std::move(plugin));
    }

    // 0 = unvisited, 1 = visiting, 2 = done, 3 = failed
    std::map<std::string, int> state;
    std::function<bool(const std::string&)> visit = [&](const std::string& id) -> bool {
        auto sIt = state.find(id);
        if (sIt != state.end()) {
            if (sIt->second == 2) return true;
            if (sIt->second == 3) return false;
            if (sIt->second == 1) {
                result.errors.push_back({id, "Circular plugin dependency involving '" + id + "'"});
                return false;
            }
        }
        const auto pIt = byId.find(id);
        if (pIt == byId.end()) return false;
        state[id] = 1;
        for (const auto& dep : pIt->second.manifest.depends) {
            if (!byId.contains(dep)) {
                result.errors.push_back({id, "Missing dependency '" + dep + "'"});
                state[id] = 3;
                return false;
            }
            if (!visit(dep)) {
                state[id] = 3;
                return false;
            }
        }
        state[id] = 2;
        result.ordered.push_back(pIt->second);
        return true;
    };

    for (const auto& [id, _] : byId) {
        if (!state.contains(id)) visit(id);
    }
    return result;
}

} // namespace morgana::server
