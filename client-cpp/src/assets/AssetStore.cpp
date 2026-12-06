#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "assets/AssetStore.hpp"

#include <filesystem>

namespace morgana::assets {

AssetStore::AssetStore(SDL_Renderer* renderer, std::string gameDir)
    : renderer_(renderer), gameDir_(std::move(gameDir)) {}

AssetStore::~AssetStore() {
    for (auto& [_, tex] : tilesets_) {
        if (tex) SDL_DestroyTexture(tex);
    }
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
}

bool AssetStore::loadPngBuffer(const std::string& path, render::RgbaBuffer& out) {
    if (!std::filesystem::exists(path)) return false;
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
    const std::string path = gameDir_ + "/assets/tilesets/" + std::to_string(tilesetId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    tilesets_[tilesetId] = tex;
    return tex;
}

SDL_Texture* AssetStore::getIcon(int iconId) {
    if (iconId <= 0) return nullptr;
    if (auto it = icons_.find(iconId); it != icons_.end()) return it->second;
    const std::string path = gameDir_ + "/assets/icons/" + std::to_string(iconId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    icons_[iconId] = tex;
    return tex;
}

SDL_Texture* AssetStore::getAnimation(int spriteSheetId) {
    if (spriteSheetId <= 0) return nullptr;
    if (auto it = animations_.find(spriteSheetId); it != animations_.end()) return it->second;
    const std::string path = gameDir_ + "/assets/animations/" + std::to_string(spriteSheetId) + ".png";
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    animations_[spriteSheetId] = tex;
    return tex;
}

SDL_Texture* AssetStore::getProjectile(int spriteId) {
    if (spriteId <= 0) return nullptr;
    if (auto it = projectiles_.find(spriteId); it != projectiles_.end()) return it->second;
    const std::string path = gameDir_ + "/assets/projectiles/" + std::to_string(spriteId) + ".png";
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
    const std::string path = gameDir_ + "/assets/pictures/" + fname;
    render::RgbaBuffer buf;
    SDL_Texture* tex = loadPngBuffer(path, buf) ? createNearestTexture(buf) : nullptr;
    pictures_[pictureId] = tex;
    return tex;
}

const render::RgbaBuffer* AssetStore::getPaperdollSheet(int spriteId) {
    if (spriteId <= 0) return nullptr;
    if (auto it = paperdolls_.find(spriteId); it != paperdolls_.end()) {
        return it->second.pixels.empty() ? nullptr : &it->second;
    }
    const std::string path = gameDir_ + "/assets/paperdolls/" + std::to_string(spriteId) + ".png";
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
    const std::string path = gameDir_ + "/assets/sprites/" + std::to_string(spriteId) + ".png";
    render::RgbaBuffer buf;
    loadPngBuffer(path, buf);
    auto [ins, _] = sprites_.emplace(spriteId, std::move(buf));
    return ins->second.pixels.empty() ? nullptr : &ins->second;
}

} // namespace morgana::assets
