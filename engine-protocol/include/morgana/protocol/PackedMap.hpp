#pragma once

#include "morgana/domain/map/MapDefinition.hpp"

#include <nlohmann/json.hpp>

namespace morgana::protocol {

// Exact port of shared-protocol/.../PackedMap.kt (PackedMapSerializer).
// Palette of distinct cells in first-appearance order plus flat RLE [count, paletteIndex, ...] runs.
struct PackedMap {
    static nlohmann::json pack(const domain::map::MapDefinition& map);
    static domain::map::MapDefinition unpack(const nlohmann::json& j);
};

} // namespace morgana::protocol
