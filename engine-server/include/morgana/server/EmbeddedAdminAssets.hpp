#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace morgana::server::admin {

// Returns the compiled-in Admin Workbench static asset bytes by filename
// (e.g. "index.html", "app.js", "admin.css"), or std::nullopt if unknown.
std::optional<std::vector<uint8_t>> embeddedAdminAsset(std::string_view name);

// Returns the deterministically sorted list of embedded Admin Workbench asset filenames.
std::vector<std::string_view> embeddedAdminAssetNames();

} // namespace morgana::server::admin
