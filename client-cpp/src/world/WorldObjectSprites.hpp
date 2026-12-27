#pragma once

#include "protocol/Packets.hpp"
#include "world/MapData.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace morgana::world {

/**
 * The server's world tick (`effectiveWorldTick`) between the packets that carry it: the last tick heard, moved on at the server's
 * 20 ticks a second. Snapshots and pongs re-sync it.
 */
struct ServerTickEstimate {
    static constexpr std::uint64_t kMsPerTick = 50;
    long long tick = 0;
    std::uint64_t atMs = 0;
    bool known = false;

    void observe(long long serverTick, std::uint64_t nowMs) {
        tick = serverTick;
        atMs = nowMs;
        known = true;
    }

    long long at(std::uint64_t nowMs) const {
        if (!known) return 0;
        return tick + static_cast<long long>((nowMs >= atMs ? nowMs - atMs : 0) / kMsPerTick);
    }
};

/** What to draw for one world object: its tiles bottom first (soil, then the crop on it), whether it shows as watered, and whether it is ready to harvest/collect. */
struct WorldObjectLook {
    std::vector<TileRef> layers;
    bool watered = false;
    bool ready = false;
    int widthTiles = 1;
    int heightTiles = 1;
    bool blocksMovement = true;
};

/**
 * How world objects look, read from the game definition the server sends at login (`worldObjects.kinds` sprites and the
 * `farming` crops, ADR 0019). A kind draws its tileset sprite when `spriteTilesetId` is above 0. Soil holding a crop also
 * draws the crop's current stage, picked from the stage start ticks the server keeps in the object's data (`stages`,
 * `witherAt`), so a stage turning over needs no packet. Pure, no SDL, so it is unit-tested.
 */
class WorldObjectSprites {
public:
    void load(const nlohmann::json& gameDefinition);

    /**
     * Reads the animations of the tileset documents (ContentCatalog::rawByFolder["tilesets"]): an object whose sprite is an
     * animated tile moves without a setting of its own. Kept over [load].
     */
    void loadTilesets(const std::unordered_map<int, nlohmann::json>& tilesetDocs);

    /** The look of [obj] at world tick [tick] (the server's `effectiveWorldTick`); no layers means "draw the placeholder box". */
    WorldObjectLook lookOf(const protocol::WorldObject& obj, long long tick) const;

    /** The stage index of a crop whose data is [data] at [tick] (the last stage start at or before it). */
    static int stageAt(const std::map<std::string, std::string>& data, long long tick);

    /**
     * The look id an object with [data] shows at [tick] (the kind's `looks`): the `lookAt` entry (`"<tick>:<id>,..."`)
     * with the latest tick at or before [tick], else `look`, else blank (the kind's own sprite). Same rule as the server's
     * `WorldObjectKind.lookIdAt`.
     */
    static std::string lookIdAt(const std::map<std::string, std::string>& data, long long tick);

    /** Claim radius in tiles for [obj] if its kind is in `territory.claimKinds` (0 otherwise). */
    int claimRadiusOf(const protocol::WorldObject& obj) const;

private:
    /** [tile] with the animation its tileset document gives it. */
    TileRef animated(TileRef tile) const;

    /** A rectangle of a sheet with an animation, in document order: later ones win. */
    struct AnimatedRect {
        int x = 0, y = 0, width = 1, height = 1;
        int frames = 0, speedMs = 0, frameStep = 0; // 0: not set by this entry
    };
    std::unordered_map<int, std::vector<AnimatedRect>> animatedRects_;

    struct Crop {
        std::vector<std::optional<TileRef>> stages;
        std::optional<TileRef> withered;
    };
    std::unordered_map<std::string, TileRef> kindSprites_;
    /** Footprint sizes (widthTiles, heightTiles) per kind; defaults to (1, 1). */
    std::unordered_map<std::string, std::pair<int, int>> kindSizes_;
    /** Whether each kind blocks movement (and line-of-sight). Defaults to true when unknown. */
    std::unordered_map<std::string, bool> kindBlocks_;
    /** Per kind, its `looks` by id; an empty optional is a look with no sprite (the placeholder box). */
    std::unordered_map<std::string, std::unordered_map<std::string, std::optional<TileRef>>> kindLooks_;
    std::string soilKind_;
    std::unordered_map<std::string, Crop> crops_;
    std::unordered_map<std::string, std::vector<int>> claimRadii_;
};

} // namespace morgana::world
