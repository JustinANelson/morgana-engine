#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../plugins/PluginManifest.kt (+ PLUGIN_API_VERSION).
inline constexpr int kPluginApiVersion = 1;

struct PluginManifest {
    static constexpr const char* kFileName = "morgana-plugin.json";
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.server.plugins.PluginManifest"; }

    std::string id;
    std::string name;
    std::string version = "0.0.0";
    int apiVersion = 0;
    std::string main;
    std::string description;
    std::vector<std::string> depends;

    std::string displayName() const { return name.empty() ? id : name; }

    static std::pair<std::optional<PluginManifest>, std::optional<std::string>> parse(std::string_view text);

    bool operator==(const PluginManifest&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginManifest::id),
            domain::schema::field("name", &PluginManifest::name),
            domain::schema::field("version", &PluginManifest::version),
            domain::schema::field("apiVersion", &PluginManifest::apiVersion),
            domain::schema::field("main", &PluginManifest::main),
            domain::schema::field("description", &PluginManifest::description),
            domain::schema::field("depends", &PluginManifest::depends)
        );
    }
};

} // namespace morgana::server
