#include "morgana/server/PluginManifest.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::server {

namespace {

std::string firstLine(std::string_view s) {
    const size_t nl = s.find('\n');
    return std::string(nl == std::string_view::npos ? s : s.substr(0, nl));
}

bool isBlank(std::string_view s) noexcept {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

} // namespace

std::pair<std::optional<PluginManifest>, std::optional<std::string>> PluginManifest::parse(std::string_view text) {
    PluginManifest manifest;
    try {
        manifest = domain::schema::fromJson<PluginManifest>(nlohmann::json::parse(text));
    } catch (const std::exception& e) {
        return {std::nullopt, std::string(kFileName) + " is not valid: " + firstLine(e.what())};
    }

    if (!domain::sim::ModuleRegistry::isValidPluginId(manifest.id)) {
        return {std::nullopt, "id '" + manifest.id + "' must be 2-32 characters: lowercase letters, digits, '-' or '_', starting with a letter"};
    }
    if (manifest.apiVersion != kPluginApiVersion) {
        return {std::nullopt, "it was built for plugin API " + std::to_string(manifest.apiVersion) + ", this server offers " + std::to_string(kPluginApiVersion)};
    }
    if (isBlank(manifest.main)) {
        return {std::nullopt, "main (the plugin class) is missing"};
    }
    if (std::find(manifest.depends.begin(), manifest.depends.end(), manifest.id) != manifest.depends.end()) {
        return {std::nullopt, "a plugin cannot depend on itself"};
    }
    return {std::move(manifest), std::nullopt};
}

} // namespace morgana::server
