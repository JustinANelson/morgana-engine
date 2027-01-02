#pragma once

#include "morgana/server/PluginManifest.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace morgana::server {

// ADR 0020 replacement for JVM JAR PluginManager: discovers Lua-only plugins under
// <pluginsDir>/<id>/morgana-plugin.json, validates manifests, and resolves load order
// topologically by `depends` while detecting missing dependencies and cycles.
struct DiscoveredLuaPlugin {
    PluginManifest manifest;
    std::filesystem::path dir;
    std::filesystem::path entryScript;
};

struct PluginLoadError {
    std::string pluginId;
    std::string reason;
};

struct LuaPluginDiscovery {
    std::vector<DiscoveredLuaPlugin> ordered;
    std::vector<PluginLoadError> errors;
};

class LuaPluginLoader {
public:
    static LuaPluginDiscovery discover(const std::filesystem::path& pluginsDir);
};

} // namespace morgana::server
