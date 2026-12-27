#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

MapRenderer::MapRenderer(assets::AssetStore& assets) : assets_(assets) {}

MapRenderer::~MapRenderer() {
    clearArtCache();
    if (shadowTexture_) {
        SDL_DestroyTexture(shadowTexture_);
        shadowTexture_ = nullptr;
    }
    if (targetReticleTexture_) {
        SDL_DestroyTexture(targetReticleTexture_);
        targetReticleTexture_ = nullptr;
    }
    if (tiltGround_) SDL_DestroyTexture(tiltGround_);
    if (tiltOverlay_) SDL_DestroyTexture(tiltOverlay_);
    if (cellCompose_) SDL_DestroyTexture(cellCompose_);
    cellCompose_ = nullptr;
    tiltGround_ = nullptr;
    tiltOverlay_ = nullptr;
    if (glowTexture_) {
        SDL_DestroyTexture(glowTexture_);
        glowTexture_ = nullptr;
    }
}

void MapRenderer::clearArtCache() {
    invalidateCharacterCache();
    for (auto& [_, tex] : plainSpriteTextures_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    plainSpriteTextures_.clear();
}

void MapRenderer::invalidateCharacterCache() {
    for (auto& [_, tex] : entityFrameCache_) {
        if (tex) SDL_DestroyTexture(tex);
    }
    entityFrameCache_.clear();
}

void MapRenderer::ensureShadowTexture(SDL_Renderer* renderer) {
    if (shadowTexture_) return;
    constexpr int W = 32;
    constexpr int H = 14;
    RgbaBuffer buf(W, H);
    const float cx = (W - 1) * 0.5f;
    const float cy = (H - 1) * 0.5f;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const float nx = (x - cx) / (W * 0.5f);
            const float ny = (y - cy) / (H * 0.5f);
            const float d = std::sqrt(nx * nx + ny * ny);
            if (d < 1.0f) {
                const float falloff = 1.0f - d;
                const std::uint32_t alpha = static_cast<std::uint32_t>(std::clamp(std::pow(falloff, 1.6f) * 175.0f, 0.0f, 175.0f));
                buf.pixels[static_cast<std::size_t>(y * W + x)] = (10u << 24) | (14u << 16) | (20u << 8) | alpha;
            }
        }
    }
    shadowTexture_ = assets_.createNearestTexture(buf);
    if (shadowTexture_) {
        SDL_SetTextureScaleMode(shadowTexture_, SDL_SCALEMODE_LINEAR);
    }
}

void MapRenderer::ensureTargetReticleTexture(SDL_Renderer* renderer) {
    if (targetReticleTexture_ || !renderer) return;
    constexpr int W = 64;
    constexpr int H = 32;
    RgbaBuffer buf(W, H);
    const float cx = (W - 1) * 0.5f;
    const float cy = (H - 1) * 0.5f;
    const float rx = 26.0f;
    const float ry = 11.5f;

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const float dx = (static_cast<float>(x) - cx) / rx;
            const float dy = (static_cast<float>(y) - cy) / ry;
            const float d = std::sqrt(dx * dx + dy * dy);

            float alphaF = 0.0f;
            Uint8 r = 255, g = 216, b = 96;

            // Outer golden ring (d ~ 1.0)
            const float outerDist = std::abs(d - 1.0f);
            if (outerDist < 0.14f) {
                alphaF = std::max(alphaF, 1.0f - (outerDist / 0.14f));
            }
            // Inner warm ring (d ~ 0.78)
            const float innerDist = std::abs(d - 0.78f);
            if (innerDist < 0.09f) {
                alphaF = std::max(alphaF, 0.55f * (1.0f - (innerDist / 0.09f)));
                r = 255; g = 238; b = 155;
            }
            // 4 cardinal pips along outer ring
            const bool horizPip = (std::abs(dy) < 0.16f && std::abs(std::abs(dx) - 1.02f) < 0.16f);
            const bool vertPip = (std::abs(dx) < 0.11f && std::abs(std::abs(dy) - 1.02f) < 0.22f);
            if (horizPip || vertPip) {
                alphaF = std::max(alphaF, 0.95f);
                r = 255; g = 242; b = 175;
            }

            if (alphaF > 0.02f) {
                const std::uint32_t a = static_cast<std::uint32_t>(std::clamp(alphaF * 255.0f, 0.0f, 255.0f));
                buf.pixels[static_cast<std::size_t>(y * W + x)] =
                    (static_cast<std::uint32_t>(r) << 24) |
                    (static_cast<std::uint32_t>(g) << 16) |
                    (static_cast<std::uint32_t>(b) << 8) | a;
            }
        }
    }
    targetReticleTexture_ = assets_.createNearestTexture(buf);
    if (targetReticleTexture_) {
        SDL_SetTextureScaleMode(targetReticleTexture_, SDL_SCALEMODE_LINEAR);
    }
}

void MapRenderer::ensureGlowTexture(SDL_Renderer* renderer) {
    if (glowTexture_ || !renderer) return;
    constexpr int W = 64;
    constexpr int H = 64;
    RgbaBuffer buf(W, H);
    const float cx = (W - 1) * 0.5f;
    const float cy = (H - 1) * 0.5f;
    const float radius = W * 0.5f;
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            const float d = std::sqrt(dx * dx + dy * dy) / radius;
            if (d < 1.0f) {
                const float falloff = std::pow(1.0f - d, 2.2f);
                const std::uint32_t a = static_cast<std::uint32_t>(std::clamp(falloff * 255.0f, 0.0f, 255.0f));
                buf.pixels[static_cast<std::size_t>(y * W + x)] = 0xFFFFFF00u | a;
            }
        }
    }
    glowTexture_ = assets_.createNearestTexture(buf);
    if (glowTexture_) {
        SDL_SetTextureBlendMode(glowTexture_, SDL_BLENDMODE_ADD);
        SDL_SetTextureScaleMode(glowTexture_, SDL_SCALEMODE_LINEAR);
    }
}

void MapRenderer::drawLayerPass(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    world::MapLayer layer,
    int x0,
    int x1,
    int y0,
    int y1,
    float camX,
    float camY,
    float scale,
    std::uint64_t nowMs,
    bool fadeNearFocus,
    float focusTileX,
    float focusTileY
) {
    const float ts = static_cast<float>(map.tileSize);
    const int layerIdx = static_cast<int>(layer);
    // With the camera tilted, tiles that stand up are drawn upright among the characters instead (drawStandingCards).
    std::uint8_t skipBit = 0;
    if (standingMap_ == &map) {
        if (layer == world::MapLayer::MASK_1) {
            skipBit = StandingProps::kMaskStands;
        } else if (layer == world::MapLayer::MASK_2) {
            skipBit = StandingProps::kMaskStands | StandingProps::kElevatedProp;
        } else if (layer == world::MapLayer::FRINGE_1) {
            skipBit = StandingProps::kFringeStands | StandingProps::kElevatedDeck;
        } else if (layer == world::MapLayer::FRINGE_2) {
            skipBit = StandingProps::kFringeStands | StandingProps::kElevatedCanopy | StandingProps::kElevatedProp;
        }
    }
    for (int ty = y0; ty <= y1; ++ty) {
        for (int tx = x0; tx <= x1; ++tx) {
            const auto* cell = map.cellAt(tx, ty);
            if (!cell) continue;
            const auto& opt = cell->layers[layerIdx];
            if (!opt.has_value()) continue;
            if (skipBit && (standing_.flagsAt(tx, ty) & skipBit)) continue;
            SDL_FRect src{};
            SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
            if (!tex) continue;

            const bool faded = fadeNearFocus &&
                std::abs(static_cast<float>(tx) - focusTileX) <= 1.25f &&
                (static_cast<float>(ty) - focusTileY) >= -1.75f &&
                (static_cast<float>(ty) - focusTileY) <= 0.45f;
            if (faded) SDL_SetTextureAlphaMod(tex, 115);

            SDL_FRect dst{
                std::round((tx * ts - camX) * scale),
                std::round((ty * ts - camY) * scale),
                ts * scale,
                ts * scale
            };
            SDL_RenderTexture(renderer, tex, &src, &dst);
            if (faded) SDL_SetTextureAlphaMod(tex, 255);
            if (layer == world::MapLayer::GROUND && (opt->animationFrames > 1 || isAnimatedWaterCell(map, tx, ty))) {
                const float tSec = static_cast<float>(nowMs) * 0.001f;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                // Subtle per-tile specular water glint to break up repeating animated water tiles
                const unsigned h = static_cast<unsigned>(tx * 73856093) ^ static_cast<unsigned>(ty * 19349663);
                if ((h % 4u) == 0u) {
                    const float gp = 0.5f + 0.5f * std::sin(tSec * 2.1f + static_cast<float>(h % 31u));
                    const float gx = dst.x + (0.18f + 0.54f * (static_cast<float>((h >> 4) & 7u) / 7.0f)) * dst.w;
                    const float gy = dst.y + (0.22f + 0.50f * (static_cast<float>((h >> 8) & 7u) / 7.0f)) * dst.h;
                    const bool warmWater = isWarmGrade(map);
                    if (warmWater) {
                        SDL_SetRenderDrawColor(renderer, 255, 224, 165, static_cast<Uint8>(26.0f + 42.0f * gp));
                    } else {
                        SDL_SetRenderDrawColor(renderer, 165, 240, 255, static_cast<Uint8>(26.0f + 42.0f * gp));
                    }
                    SDL_FRect glint{gx, gy, std::max(2.0f, scale * (3.5f + 1.5f * gp)), std::max(1.0f, scale)};
                    SDL_RenderFillRect(renderer, &glint);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            }
            drawTileGlow(renderer, *opt, src, dst, ts, nowMs, tx, ty, faded ? 0.45f : 1.0f);
        }
    }
}

void MapRenderer::drawTileGlow(SDL_Renderer* renderer, const world::TileRef& tile, const SDL_FRect& src, const SDL_FRect& dst,
                               float ts, std::uint64_t nowMs, int wx, int wy, float alpha) {
    const auto* glow = assets_.getTilesetGlow(tile.tilesetId, static_cast<int>(ts));
    if (!glow || !glow->glows(static_cast<int>(src.x / ts), static_cast<int>(src.y / ts))) return;
    const float a = std::clamp(tileGlowPulse(nowMs, wx, wy) * alpha, 0.0f, 1.0f);
    if (tileGlowHalo_) {
        // A soft one-pixel halo first (in screen pixels, at least the size of one art pixel), then the pixels themselves.
        const float o = std::max(1.0f, dst.w / ts);
        SDL_SetTextureAlphaModFloat(glow->texture, a * 0.3f);
        const float off[4][2] = {{-o, 0.0f}, {o, 0.0f}, {0.0f, -o}, {0.0f, o}};
        for (const auto& d : off) {
            const SDL_FRect h{dst.x + d[0], dst.y + d[1], dst.w, dst.h};
            SDL_RenderTexture(renderer, glow->texture, &src, &h);
        }
    }
    SDL_SetTextureAlphaModFloat(glow->texture, a * 0.85f);
    SDL_RenderTexture(renderer, glow->texture, &src, &dst);
    SDL_SetTextureAlphaModFloat(glow->texture, 1.0f);
}

SDL_Texture* MapRenderer::tileSource(const world::TileRef& tile, float ts, std::uint64_t nowMs, SDL_FRect& src) {
    return standees_ && standees_->find(tile) ? nullptr : sheetSource(tile, ts, nowMs, src);
}

SDL_Texture* MapRenderer::sheetSource(const world::TileRef& tile, float ts, std::uint64_t nowMs, SDL_FRect& src) {
    SDL_Texture* tex = assets_.getTileset(tile.tilesetId);
    if (!tex) return nullptr;
    int srcX = tile.srcTileX;
    if (tile.animationFrames > 1) {
        const std::uint64_t frame = (nowMs / static_cast<std::uint64_t>(std::max(1, tile.animationSpeedMs))) %
            static_cast<std::uint64_t>(tile.animationFrames);
        srcX += static_cast<int>(frame) * tile.animationFrameStep;
    }
    src = SDL_FRect{srcX * ts, tile.srcTileY * ts, ts, ts};
    return tex;
}


SDL_Texture* MapRenderer::getOrComposeEntityFrame(
    const world::SpriteProfile& profile,
    const RenderEntity& entity,
    int column,
    protocol::Direction cardinalDir
) {
    if (entity.paperdollLayers.empty()) {
        if (auto it = plainSpriteTextures_.find(entity.spriteId); it != plainSpriteTextures_.end()) {
            return it->second;
        }
        const auto* sheet = assets_.getSpriteSheet(entity.spriteId);
        SDL_Texture* tex = sheet ? assets_.createNearestTexture(*sheet) : nullptr;
        plainSpriteTextures_[entity.spriteId] = tex;
        return tex;
    }

    const std::string key = makeEntityCacheKey(entity, column, cardinalDir);
    if (auto it = entityFrameCache_.find(key); it != entityFrameCache_.end()) {
        return it->second;
    }

    const auto composed = PaperdollComposer::composeLayers(entity.paperdollLayers, cardinalDir);
    const RgbaBuffer result = PaperdollComposer::composeCell(
        composed, cardinalDir, profile.cellWidth, profile.cellHeight, column, static_cast<int>(cardinalDir),
        [this, &entity](int id) { return assets_.getPaperdollSheet(id, entity.spriteId); }, assets_.getSpriteSheet(entity.spriteId)
    );
    SDL_Texture* tex = assets_.createNearestTexture(result);
    if (entityFrameCache_.size() > 512) invalidateCharacterCache();
    entityFrameCache_[key] = tex;
    return tex;
}

} // namespace morgana::render
