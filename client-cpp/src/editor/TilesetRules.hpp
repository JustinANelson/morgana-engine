#pragma once

#include "world/MapData.hpp"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace morgana::editor {

struct ResolvedTileProps {
    bool hasBlocks = false;
    bool blocks = false;
    bool hasFlat = false;
    bool flat = false;
    std::string material;
    int animationFrames = 0;
    int animationSpeedMs = 0;
    int animationFrameStep = 0;
    std::vector<std::string> tags;
};

struct TilePropRect {
    int x = 0;
    int y = 0;
    int width = 1;
    int height = 1;
    bool hasBlocks = false;
    bool blocks = false;
    bool hasFlat = false;
    bool flat = false;
    std::string material;
    int animationFrames = 0;
    int animationSpeedMs = 0;
    int animationFrameStep = 0;
    std::vector<std::string> tags;
};

struct AutotileDef {
    std::string name;
    bool cardinal16 = false;
    int x = 0;
    int y = 0;
    int columns = 0;
    bool edgesJoin = true;
    std::vector<std::string> joins;
    std::unordered_map<int, std::pair<int, int>> maskToXY;
    std::unordered_map<std::uint64_t, int> xyToMask;
};

struct TilesetRuleDoc {
    int id = 0;
    std::string defaultMaterial;
    std::vector<TilePropRect> tiles;
    std::vector<AutotileDef> autotiles;
};

/**
 * Pure headless mirror of core-domain's TilesetCatalog + Autotiler.
 * Zero SDL/ImGui dependencies: resolves per-tile blocking/animation/material/tags,
 * auto-blocks/unblocks cells in the map editor, and stitches BLOB_47 / CARDINAL_16 autotiles.
 */
class TilesetRules {
public:
    static int canonicalBlobMask(int rawMask);
    static const std::vector<int>& blob47Masks();
    static const std::vector<int>& cardinal16Masks();

    void load(const std::unordered_map<int, nlohmann::json>& tilesetDocs);
    void clear();

    ResolvedTileProps resolve(int tilesetId, int x, int y) const;
    bool hasAutotiles() const { return hasAutotiles_; }
    bool retileNeighborhood(world::MapDefinition& map, world::MapLayer layer, int cx, int cy) const;
    bool applyOnPaint(world::MapDefinition& map, world::MapLayer layer, int x, int y, bool brushAnimOverride) const;
    bool applyOnErase(world::MapDefinition& map, world::MapLayer layer, int x, int y) const;

private:
    struct FoundAutotile {
        int tilesetId = 0;
        const AutotileDef* def = nullptr;
    };
    FoundAutotile findAutotile(const world::TileRef& ref) const;
    int computeMask(const world::MapDefinition& map, world::MapLayer layer, int x, int y, const FoundAutotile& found) const;

    static std::uint64_t packXY(int x, int y) {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) |
               static_cast<std::uint32_t>(y);
    }

    std::unordered_map<int, TilesetRuleDoc> docs_;
    bool hasAutotiles_ = false;
};

} // namespace morgana::editor
