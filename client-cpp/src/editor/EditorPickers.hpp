#pragma once

#include "assets/AssetStore.hpp"
#include "editor/ContentFormSession.hpp"
#include "world/MapData.hpp"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace morgana::editor::pickers {

/**
 * Draws an integer input paired with an inline icon thumbnail and a popup grid picker
 * showing loaded icons (IDs 1..64 plus any IDs referenced in `catalog.items`).
 */
bool iconPickerField(
    const char* label,
    nlohmann::json& doc,
    const char* key,
    assets::AssetStore& assets,
    const world::ContentCatalog& catalog,
    int defaultVal = 1
);

/**
 * Draws an integer input paired with an idle-frame sprite thumbnail and a popup grid picker
 * backed by loaded sprite sheets (IDs 1..48 plus any IDs referenced in `catalog.npcs`).
 */
bool spritePickerField(
    const char* label,
    nlohmann::json& doc,
    const char* key,
    assets::AssetStore& assets,
    const world::ContentCatalog& catalog,
    int defaultVal = 1
);

/**
 * Draws an integer input paired with a searchable "#id Name" combo backed by
 * `catalog.rawByFolder[folderKey]`. Includes a "0 = None" option when `allowZero` is true.
 */
bool folderCatalogCombo(
    const char* label,
    nlohmann::json& doc,
    const char* key,
    const world::ContentCatalog& catalog,
    const char* folderKey,
    bool allowZero = true,
    int defaultVal = 0
);

/**
 * Draws typed integer fields for every key in `definedKeys` (e.g. from `game.json` attributes/vitals)
 * inside `doc[mapKey]`, preserving any unknown keys already present in the JSON object.
 * Returns true if the map was modified.
 */
bool dynamicIntMapEditor(
    const char* headerLabel,
    nlohmann::json& doc,
    const char* mapKey,
    const std::vector<std::pair<std::string, std::string>>& definedKeys,
    ContentFormSession& session
);

} // namespace morgana::editor::pickers
