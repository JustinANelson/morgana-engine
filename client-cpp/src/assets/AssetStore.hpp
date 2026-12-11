#pragma once

#include "render/PaperdollComposer.hpp"

#include <SDL3/SDL.h>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace morgana::assets {

/** Turns a manifest path ("icons/3.png") into the file to read, or an empty string when there is none. */
using PathResolver = std::function<std::string(const std::string&)>;

/**
 * Loads and caches PNG tilesets, sprites, and modular paperdolls,
 * providing nearest-neighbor SDL_Texture handles and RGBA8888 pixel buffers for CPU paperdoll compositing.
 */
class AssetStore {
public:
    AssetStore(SDL_Renderer* renderer, PathResolver resolve);
    ~AssetStore();

    AssetStore(const AssetStore&) = delete;
    AssetStore& operator=(const AssetStore&) = delete;

    /** Forgets everything loaded, including misses: the files behind the paths have changed. */
    void clear();

    SDL_Texture* getTileset(int tilesetId);

    /** A tileset's glow mask (`tilesets/<id>_glow.png`, drawn additively) and which of its tiles hold any glow. */
    struct TileGlow {
        SDL_Texture* texture = nullptr;
        int columns = 0;
        std::vector<std::uint8_t> tiles;
        bool glows(int tileX, int tileY) const {
            if (!texture || tileX < 0 || tileY < 0 || tileX >= columns) return false;
            const std::size_t i = static_cast<std::size_t>(tileY * columns + tileX);
            return i < tiles.size() && tiles[i] != 0;
        }
    };
    /** The glow of [tilesetId] cut in [tileSize] tiles, or null when the game ships no mask for it. */
    const TileGlow* getTilesetGlow(int tilesetId, int tileSize);
    SDL_Texture* getIcon(int iconId);
    SDL_Texture* getAnimation(int spriteSheetId);
    SDL_Texture* getProjectile(int spriteId);
    SDL_Texture* getPicture(const std::string& pictureId);
    /** A paperdoll sheet; with a body sprite id, `paperdolls/<id>_b<body>.png` wins over `paperdolls/<id>.png`. */
    const render::RgbaBuffer* getPaperdollSheet(int spriteId, int bodySpriteId = 0);
    /** Icons wider than this are drawn with linear filtering (64x64 icons shown at about half size). */
    static constexpr int HIRES_ICON_MIN = 48;
    const render::RgbaBuffer* getSpriteSheet(int spriteId);

    SDL_Texture* createNearestTexture(const render::RgbaBuffer& buffer);

    std::size_t loadedTilesetCount() const { return tilesets_.size(); }
    std::size_t loadedPaperdollCount() const { return paperdolls_.size(); }

private:
    bool loadPngBuffer(const std::string& assetPath, render::RgbaBuffer& out);

    SDL_Renderer* renderer_ = nullptr;
    PathResolver resolve_;
    std::unordered_map<int, SDL_Texture*> tilesets_;
    std::unordered_map<int, TileGlow> tileGlows_;
    std::unordered_map<int, SDL_Texture*> icons_;
    std::unordered_map<int, SDL_Texture*> animations_;
    std::unordered_map<int, SDL_Texture*> projectiles_;
    std::unordered_map<std::string, SDL_Texture*> pictures_;
    std::unordered_map<int, render::RgbaBuffer> paperdolls_;
    /** Per-body variants keyed by (paperdoll id << 32 | body sprite id); an empty buffer means "no variant". */
    std::unordered_map<long long, render::RgbaBuffer> paperdollVariants_;
    std::unordered_map<int, render::RgbaBuffer> sprites_;
};

} // namespace morgana::assets
