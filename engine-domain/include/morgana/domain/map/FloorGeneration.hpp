#pragma once

#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/MapExtras.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace morgana::domain::map {

struct GeneratedFloor {
    MapDefinition map;
    int entryX = 0;
    int entryY = 0;
    int stairsX = 0;
    int stairsY = 0;
    std::vector<FloorRoom> rooms;
    int exitRoom = 0;
    std::vector<PlacedLoot> loot;
};

struct FloorGeneration {
    static constexpr int kMaxRooms = 40;
    static constexpr int kMinRoom = 3;
    static constexpr int kMaxRoom = 30;
    static constexpr int kMaxPerRoom = 20;
    static constexpr int kMaxThemes = 64;
    static constexpr int kMaxLoot = 100;
    static constexpr int kMaxItemLevel = 100;

    static int64_t mix(int64_t seed) noexcept;
    static int blobIndex(bool n, bool ne, bool e, bool se, bool s, bool sw, bool w, bool nw) noexcept;
    static GeneratedFloor generate(const MapDefinition& templateMap, int mapId, int64_t seed);
    static std::vector<std::pair<std::string, std::string>> problems(const FloorGenerator& g);
};

} // namespace morgana::domain::map
