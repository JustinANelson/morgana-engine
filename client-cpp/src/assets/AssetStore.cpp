#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "assets/AssetStore.hpp"
#include "render/WorldFx.hpp"

#include <filesystem>

namespace morgana::assets {

AssetStore::AssetStore(SDL_Renderer* renderer, PathResolver resolve)
    : renderer_(renderer), resolve_(std::move(resolve)) {}

AssetStore::~AssetStore() {
    clear();
}

void AssetStore::clear() {
    for (auto& [_, tex] : tilesets_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    for (auto& [_, glow] : tileGlows_) {
        if (glow.texture) SDL_DestroyTexture(glow.texture);
    }
    tileGlows_.clear();
    for (auto& [_, tex] : icons_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    for (auto& [_, tex] : animations_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    for (auto& [_, tex] : projectiles_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    for (auto& [_, tex] : pictures_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    tilesets_.clear();
    icons_.clear();
    animations_.clear();
    projectiles_.clear();
    pictures_.clear();
    paperdolls_.clear();
    paperdollVariants_.clear();
    sprites_.clear();
}

bool AssetStore::loadPngBuffer(const std::string& assetPath, render::RgbaBuffer& out) {
    const std::string path = resolve_(assetPath);
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) return false;
    int w = 0, h = 0, comp = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &comp, 4);
    if (!data || w <= 0 || h <= 0) {
        if (data) stbi_image_free(data);
        return false;
    }
    out = render::RgbaBuffer(w, h);
    const std::size_t total = static_cast<std::size_t>(w * h);
    for (std::size_t i = 0; i < total; ++i) {
        const std::uint32_t r = data[i * 4 + 0];
        const std::uint32_t g = data[i * 4 + 1];
        const std::uint32_t b = data[i * 4 + 2];
        const std::uint32_t a = data[i * 4 + 3];
        out.pixels[i] = (r << 24) | (g << 16) | (b << 8) | a;
    }
    stbi_image_free(data);
    return true;
}

SDL_Texture* AssetStore::createNearestTexture(const render::RgbaBuffer& buffer) {
    if (!renderer_ || buffer.width <= 0 || buffer.height <= 0) return nullptr;
    SDL_Texture* tex = SDL_CreateTexture(
        renderer_,
        SDL_PIXELFORMAT_RGBA8888,
        SDL_TEXTUREACCESS_STATIC,
        buffer.width,
        buffer.height
    );
    if (!tex) return nullptr;
    SDL_UpdateTexture(tex, nullptr, buffer.pixels.data(), buffer.width * 4);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    return tex;
}

SDL_Texture* AssetStore::getTileset(int tilesetId) {
    if (tilesetId <= 0) return nullptr;
    if (auto it = tilesets_.find(tilesetId); it != tilesets_.end()) return it->second;
    const std::string path = std::string("tilesets/") + std::to_string(tilesetId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    tilesets_[tilesetId] = tex;
    return tex;
}

const AssetStore::TileGlow* AssetStore::getTilesetGlow(int tilesetId, int tileSize) {
    if (tilesetId <= 0 || tileSize <= 0) return nullptr;
    auto it = tileGlows_.find(tilesetId);
    if (it == tileGlows_.end()) {
        TileGlow glow;
        render::RgbaBuffer buf;
        if (loadPngBuffer("tilesets/" + std::to_string(tilesetId) + "_glow.png", buf)) {
            glow.tiles = render::glowingTiles(buf.pixels.data(), buf.width, buf.height, tileSize);
            glow.columns = buf.width / tileSize;
            glow.texture = createNearestTexture(buf);
            if (glow.texture) SDL_SetTextureBlendMode(glow.texture, SDL_BLENDMODE_ADD);
        }
        it = tileGlows_.emplace(tilesetId, std::move(glow)).first;
    }
    return it->second.texture ? &it->second : nullptr;
}

SDL_Texture* AssetStore::getIcon(int iconId) {
    if (iconId <= 0) return nullptr;
    if (auto it = icons_.find(iconId); it != icons_.end()) return it->second;
    const std::string path = std::string("icons/") + std::to_string(iconId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    // Hi-res icons (64x64 drawn at about half size in slots, bars and tooltips) are filtered when scaled, so
    // dropping every other pixel does not shimmer; 32px and smaller icons stay crisp nearest-neighbour.
    if (tex && buf.width > HIRES_ICON_MIN) SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    icons_[iconId] = tex;
    return tex;
}

SDL_Texture* AssetStore::getAnimation(int spriteSheetId) {
    if (spriteSheetId <= 0) return nullptr;
    if (auto it = animations_.find(spriteSheetId); it != animations_.end()) return it->second;
    const std::string path = std::string("animations/") + std::to_string(spriteSheetId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    animations_[spriteSheetId] = tex;
    return tex;
}

SDL_Texture* AssetStore::getProjectile(int spriteId) {
    if (spriteId <= 0) return nullptr;
    if (auto it = projectiles_.find(spriteId); it != projectiles_.end()) return it->second;
    const std::string path = std::string("projectiles/") + std::to_string(spriteId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    projectiles_[spriteId] = tex;
    return tex;
}

SDL_Texture* AssetStore::getPicture(const std::string& pictureId) {
    if (pictureId.empty()) return nullptr;
    if (auto it = pictures_.find(pictureId); it != pictures_.end()) return it->second;
    const std::string fname = (pictureId.size() >= 4 && pictureId.substr(pictureId.size() - 4) == ".png")
        ? pictureId
        : (pictureId + ".png");
    const std::string path = std::string("pictures/") + fname;
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    pictures_[pictureId] = tex;
    return tex;
}

const render::RgbaBuffer* AssetStore::getPaperdollSheet(int spriteId, int bodySpriteId) {
    if (spriteId <= 0) return nullptr;
    if (bodySpriteId > 0) {
        const long long key = (static_cast<long long>(spriteId) << 32) | static_cast<unsigned int>(bodySpriteId);
        auto vit = paperdollVariants_.find(key);
        if (vit == paperdollVariants_.end()) {
            render::RgbaBuffer vbuf;
            loadPngBuffer("paperdolls/" + std::to_string(spriteId) + "_b" + std::to_string(bodySpriteId) + ".png", vbuf);
            vit = paperdollVariants_.emplace(key, std::move(vbuf)).first;
        }
        if (!vit->second.pixels.empty()) return &vit->second;
    }
    if (auto it = paperdolls_.find(spriteId); it != paperdolls_.end()) {
        return it->second.pixels.empty() ? nullptr : &it->second;
    }
    const std::string path = std::string("paperdolls/") + std::to_string(spriteId) + ".png";
    render::RgbaBuffer buf;
    loadPngBuffer(path, buf);
    auto [ins, _] = paperdolls_.emplace(spriteId, std::move(buf));
    return ins->second.pixels.empty() ? nullptr : &ins->second;
}

const render::RgbaBuffer* AssetStore::getSpriteSheet(int spriteId) {
    if (spriteId <= 0) return nullptr;
    if (auto it = sprites_.find(spriteId); it != sprites_.end()) {
        return it->second.pixels.empty() ? nullptr : &it->second;
    }
    const std::string path = std::string("sprites/") + std::to_string(spriteId) + ".png";
    render::RgbaBuffer buf;
    loadPngBuffer(path, buf);
    auto [ins, _] = sprites_.emplace(spriteId, std::move(buf));
    return ins->second.pixels.empty() ? nullptr : &ins->second;
}

} // namespace morgana::assets
