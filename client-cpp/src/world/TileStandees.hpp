#pragma once

#include "world/MapData.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace morgana::world {

/** One upright picture on a tileset sheet: its size in tiles, and how far above its bottom edge the ground point is. */
struct TileStandee {
    int widthTiles = 1;
    int heightTiles = 1;
    int basePx = 0;
    /** The same thing from other sides (`standeeTurns`), at equal steps as the camera turns clockwise. */
    std::vector<TileRef> turns;

    /** The entry's animation: [frames] pictures side by side, [frameStep] tiles apart, each shown for [speedMs]. 1 frame: still. */
    int frames = 1;
    int speedMs = 250;
    int frameStep = 1;
    /** Each copy starts its loop at a moment of its own (`animationSpread`), so a row of mills does not turn as one. */
    bool spread = false;

    /** How far into its loop the copy on cell ([tileX], [tileY]) starts, in milliseconds; 0 without [spread]. */
    std::uint64_t startMs(int tileX, int tileY) const;
    /** [tile] with this entry's animation, unless it was placed with one of its own. */
    TileRef animated(TileRef tile) const;

    /** Which view faces a camera turned [yawRad] away from the game's opening angle: 0 this one, k > 0 `turns[k - 1]`. */
    int viewAt(float yawRad) const;
};

/**
 * The standees of a game's tilesets (tileset document entries with `standeeBasePx`): a rectangle of a sheet that is one
 * picture facing the camera. A map or a world object places only its top-left tile, and the whole picture stands on the
 * centre of that cell. Pure, no SDL, so it is unit-tested.
 */
class TileStandees {
public:
    /** Reads the raw tileset documents by id (ContentCatalog::rawByFolder["tilesets"]). */
    void load(const std::unordered_map<int, nlohmann::json>& tilesetDocs);

    /** The standee whose top-left tile [tile] shows, or null when it is an ordinary tile. */
    const TileStandee* find(const TileRef& tile) const {
        if (byTile_.empty()) return nullptr;
        const auto it = byTile_.find(key(tile.tilesetId, tile.srcTileX, tile.srcTileY));
        return it == byTile_.end() ? nullptr : &it->second;
    }
    /** The tile to draw for [tile] with the camera turned [yawRad] from the opening angle: itself, or one of its turns. */
    TileRef facing(const TileRef& tile, float yawRad) const;
    bool empty() const { return byTile_.empty(); }
    /** Changes with every [load], so what was worked out from the old ones can be dropped. */
    int version() const { return version_; }

    /** [map] without its standees, and with the cells they block open: what is left lies flat or stands by the old rules. */
    MapDefinition withoutStandees(const MapDefinition& map) const;

private:
    static std::uint64_t key(int tilesetId, int x, int y) {
        return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(tilesetId)) << 32) |
               (static_cast<std::uint64_t>(static_cast<std::uint16_t>(x)) << 16) | static_cast<std::uint16_t>(y);
    }
    std::unordered_map<std::uint64_t, TileStandee> byTile_;
    int version_ = 0;
};

} // namespace morgana::world
