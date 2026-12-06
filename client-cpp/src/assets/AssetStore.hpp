#pragma once

#include "render/PaperdollComposer.hpp"

#include <SDL3/SDL.h>
#include <string>
#include <unordered_map>

namespace morgana::assets {

/**
 * Loads and caches PNG tilesets, sprites, and modular paperdolls from a Morgana game directory,
 * providing nearest-neighbor SDL_Texture handles and RGBA8888 pixel buffers for CPU paperdoll compositing.
 */
class AssetStore {
public:
    AssetStore(SDL_Renderer* renderer, std::string gameDir);
    ~AssetStore();

    AssetStore(const AssetStore&) = delete;
    AssetStore& operator=(const AssetStore&) = delete;

    SDL_Texture* getTileset(int tilesetId);
    SDL_Texture* getIcon(int iconId);
    SDL_Texture* getAnimation(int spriteSheetId);
    SDL_Texture* getProjectile(int spriteId);
    SDL_Texture* getPicture(const std::string& pictureId);
    const render::RgbaBuffer* getPaperdollSheet(int spriteId);
    const render::RgbaBuffer* getSpriteSheet(int spriteId);

    SDL_Texture* createNearestTexture(const render::RgbaBuffer& buffer);

    std::size_t loadedTilesetCount() const { return tilesets_.size(); }
    std::size_t loadedPaperdollCount() const { return paperdolls_.size(); }

private:
    bool loadPngBuffer(const std::string& path, render::RgbaBuffer& out);

    SDL_Renderer* renderer_ = nullptr;
    std::string gameDir_;
    std::unordered_map<int, SDL_Texture*> tilesets_;
    std::unordered_map<int, SDL_Texture*> icons_;
    std::unordered_map<int, SDL_Texture*> animations_;
    std::unordered_map<int, SDL_Texture*> projectiles_;
    std::unordered_map<std::string, SDL_Texture*> pictures_;
    std::unordered_map<int, render::RgbaBuffer> paperdolls_;
    std::unordered_map<int, render::RgbaBuffer> sprites_;
};

} // namespace morgana::assets
