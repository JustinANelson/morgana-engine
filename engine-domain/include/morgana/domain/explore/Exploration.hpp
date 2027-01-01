#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

namespace morgana::domain::explore {

struct ExploredMap {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.explore.ExploredMap"; }

    std::vector<int64_t> chunkBits;

    bool operator==(const ExploredMap&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("chunkBits", &ExploredMap::chunkBits)
        );
    }
};

// Pure rules for exploration / fog-of-war matching Exploration.kt.
struct Exploration {
    static constexpr int kChunk = 4;
    static constexpr int kVisionRadius = 7;

    static int chunksAcross(int tiles) noexcept;
    static int chunkCount(int width, int height) noexcept;

    static bool isChunkExplored(const ExploredMap* map, int width, int chunkX, int chunkY) noexcept;
    static bool isTileExplored(const ExploredMap* map, int width, int tileX, int tileY) noexcept;

    static std::optional<ExploredMap> reveal(const ExploredMap* existing,
                                             int width,
                                             int height,
                                             int tileX,
                                             int tileY,
                                             int radius = kVisionRadius);

    static std::optional<ExploredMap> revealRect(const ExploredMap* existing,
                                                 int width,
                                                 int height,
                                                 int x,
                                                 int y,
                                                 int rectWidth,
                                                 int rectHeight);

    static int exploredChunks(const ExploredMap* map) noexcept;
    static int percent(const ExploredMap* map, int width, int height) noexcept;
};

} // namespace morgana::domain::explore
