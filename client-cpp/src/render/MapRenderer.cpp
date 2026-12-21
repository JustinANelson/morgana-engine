#include "render/MapRenderer.hpp"
#include "render/Atmosphere.hpp"
#include "render/UiSkin.hpp"
#include "render/WorldFxDraw.hpp"
#include "core/WorldZoom.hpp"
#include "ui/NameLabels.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace morgana::render {

/** A standing prop card (footprint, canopy, warp or elevated prop), as opposed to a wall or a bridge deck. */
static bool isStandingPropCell(std::uint8_t f) {
    if (f & StandingProps::kElevatedProp) return true;
    if (f & (StandingProps::kElevatedDeck | StandingProps::kWallTop | StandingProps::kWallFace)) return false;
    return (f & (StandingProps::kMaskStands | StandingProps::kFringeStands)) != 0;
}

/** Whether ([nx], [ny]) is canal water (animated ground, or ground beside the same animated tileset). */
static bool isWaterCellForProp(const world::MapDefinition& map, int nx, int ny) {
    const auto* nc = map.cellAt(nx, ny);
    if (!nc) return false;
    const auto& ng = nc->layers[static_cast<int>(world::MapLayer::GROUND)];
    if (!ng.has_value()) return false;
    if (ng->animationFrames > 1) return true;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const auto* ac = map.cellAt(nx + dx, ny + dy);
            if (!ac) continue;
            const auto& ag = ac->layers[static_cast<int>(world::MapLayer::GROUND)];
            if (ag.has_value() && ag->animationFrames > 1 && ag->tilesetId == ng->tilesetId) return true;
        }
    }
    return false;
}

/** Whether ([nx], [ny]) is canal water (animated ground, or non-ramp ground beside the same animated tileset). */
static bool isCanalWaterCell(const world::MapDefinition& map, int nx, int ny) {
    const auto* nc = map.cellAt(nx, ny);
    if (!nc) return false;
    const auto& ng = nc->layers[static_cast<int>(world::MapLayer::GROUND)];
    if (!ng.has_value()) return false;
    if (ng->animationFrames > 1) return true;
    if (nc->isZGateway && nc->zGatewayTarget >= 1) return false;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const auto* ac = map.cellAt(nx + dx, ny + dy);
            if (!ac) continue;
            const auto& ag = ac->layers[static_cast<int>(world::MapLayer::GROUND)];
            if (ag.has_value() && ag->animationFrames > 1 && ag->tilesetId == ng->tilesetId) return true;
        }
    }
    return false;
}

/** Whether a standing card is an open overpass deck (walkable underneath at z=0, not a solid wall or stair ramp). */
static bool isOpenOverpassDeck(const world::MapDefinition& map, int x, int y, std::uint8_t flags) {
    if ((flags & StandingProps::kElevatedProp) != 0 || (flags & StandingProps::kElevatedDeck) == 0) return false;
    const auto* cell = map.cellAt(x, y);
    return cell != nullptr && !cell->isBlockedAtZ(0) && !(cell->isZGateway && cell->zGatewayTarget >= 1);
}

/** Back-to-front camera-space Y sort key for a standing card (wall prisms use their tile center so all 360° yaws sort symmetrically). */
static float standingCardSortCamY(
    const world::MapDefinition& map,
    const TiltProjection& proj,
    int x,
    int y,
    int anchor,
    std::uint8_t flags,
    float camX,
    float camY,
    float scale
) {
    const float ts = static_cast<float>(map.tileSize);
    const float flatX = ((static_cast<float>(x) + 0.5f) * ts - camX) * scale;
    const float worldY = (flags & (StandingProps::kWallTop | StandingProps::kWallFace))
        ? ((static_cast<float>(y) + 0.5f) * ts)
        : ((static_cast<float>(anchor + 1) + (isOpenOverpassDeck(map, x, y, flags) ? 0.45f : 0.0f)) * ts);
    return proj.cameraYAt(flatX, (worldY - camY) * scale);
}

void parseHexRgb(const std::string& hex, Uint8& r, Uint8& g, Uint8& b);

static bool isWarmGrade(const world::MapDefinition& map) {
    if (!map.grade) return true;
    Uint8 r = 255, g = 217, b = 160;
    parseHexRgb(map.gradeKeyHex, r, g, b);
    return r >= b;
}

static float measureMapText(const FontRenderer* font, const std::string& text, float scale = 1.0f) {
    return font ? font->measureWidth(text, scale) : (static_cast<float>(text.size()) * 8.0f * scale);
}

static void drawMapText(
    SDL_Renderer* renderer,
    const FontRenderer* font,
    float x,
    float y,
    const std::string& text,
    Uint8 r,
    Uint8 g,
    Uint8 b,
    Uint8 a = 255
) {
    if (font && font->isLoaded()) {
        font->drawText(renderer, x, y, text, r, g, b, a);
    } else {
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        SDL_RenderDebugText(renderer, x, y, text.c_str());
    }
}

static void drawOutlinedMapText(
    SDL_Renderer* renderer,
    const FontRenderer* font,
    float x,
    float y,
    const std::string& text,
    Uint8 r,
    Uint8 g,
    Uint8 b,
    Uint8 a = 255,
    float scale = 1.0f
) {
    if (font && font->isLoaded()) {
        font->drawOutlinedText(renderer, x, y, text, r, g, b, a, scale);
    } else {
        SDL_SetRenderDrawColor(renderer, 8, 10, 16, static_cast<Uint8>((static_cast<int>(a) * 3) / 4));
        SDL_RenderDebugText(renderer, x + 1.0f, y + 1.0f, text.c_str());
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        SDL_RenderDebugText(renderer, x, y, text.c_str());
    }
}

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
            if (layer == world::MapLayer::GROUND && (opt->animationFrames > 1 || isCanalWaterCell(map, tx, ty))) {
                const float tSec = static_cast<float>(nowMs) * 0.001f;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                // Subtle per-tile specular water glint to break up repeating water/canal tiles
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

bool MapRenderer::standingCardRect(
    const world::MapDefinition& map, const TiltProjection& proj, const StandingCard& c,
    float camX, float camY, float scale, SDL_FRect& out
) const {
    const float ts = static_cast<float>(map.tileSize);
    const bool isElevatedProp = (c.flags & StandingProps::kElevatedProp) != 0;
    const bool isStandingWarp = !isElevatedProp && (c.flags & StandingProps::kWarpStands) != 0;
    const float groundWorld = static_cast<float>(c.anchor + 1) * ts;
    const bool isCanalBridgeProp = isElevatedProp && isWaterCellForProp(map, c.x, c.y);
    const float elevOffset = isElevatedProp ? ((isCanalBridgeProp ? 0.32f : kZLevelLiftTiles) * ts * scale) : 0.0f;
    const float bottom = elevOffset + static_cast<float>(c.anchor - c.y) * ts * scale;
    const float cardH = isStandingWarp ? (ts * scale * 1.9f) : (ts * scale);
    const float xPad = isStandingWarp ? (ts * 0.35f) : 0.0f;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    const bool rotated = std::abs(proj.sinY) > 0.0001f || proj.cosY < 0.9999f;
    if (rotated && !(c.flags & StandingProps::kWallFace)) {
        float centerTileX = static_cast<float>(c.x) + 0.5f;
        if (c.x >= 0 && c.y >= 0 && c.x < standing_.width && c.y < standing_.height && !propId_.empty()) {
            const int pid = propId_[static_cast<std::size_t>(c.y * standing_.width + c.x)];
            if (pid >= 0 && pid < static_cast<int>(propCenterX_.size())) {
                centerTileX = propCenterX_[static_cast<std::size_t>(pid)];
            }
        }
        proj.billboardRect(
            (centerTileX * ts - camX) * scale,
            (groundWorld - camY) * scale,
            ((c.x * ts - xPad) - centerTileX * ts) * scale,
            (((c.x + 1) * ts + xPad) - centerTileX * ts) * scale,
            bottom,
            bottom + cardH,
            x, y, w, h
        );
    } else {
        proj.uprightRect(((c.x * ts - xPad) - camX) * scale, (((c.x + 1) * ts + xPad) - camX) * scale, (groundWorld - camY) * scale,
                         bottom, bottom + cardH, x, y, w, h);
    }
    // Snap both edges, so neighbouring cards meet without a seam.
    const float l = std::round(x), r = std::round(x + w), t = std::round(y), b = std::round(y + h);
    if (r <= l || b <= t) return false;
    out = SDL_FRect{l, t, r - l, b - t};
    return true;
}

float MapRenderer::propAlphaAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= standing_.width || y >= standing_.height || propId_.empty()) return 1.0f;
    const auto cellIdx = static_cast<std::size_t>(y * standing_.width + x);
    const int id = propId_[cellIdx];
    if (id < 0) return 1.0f;
    if (id < static_cast<int>(propIsLarge_.size()) && propIsLarge_[static_cast<std::size_t>(id)]) {
        const auto it = cellFade_.find(static_cast<int>(cellIdx));
        return it == cellFade_.end() ? 1.0f : it->second;
    }
    const auto it = propFade_.find(id);
    return it == propFade_.end() ? 1.0f : it->second;
}

bool MapRenderer::isWideStandingProp(int x, int y) const {
    if (x < 0 || y < 0 || x >= standing_.width || y >= standing_.height || propId_.empty()) return false;
    const int id = propId_[static_cast<std::size_t>(y * standing_.width + x)];
    if (id < 0 || id >= static_cast<int>(propSpanX_.size())) return false;
    return propSpanX_[static_cast<std::size_t>(id)] >= 3;
}

float MapRenderer::surfaceLiftTiles(const world::MapDefinition& map, float fx, float fy, int zLevel) const {
    if (standingMap_ != &map) {
        return zLevel > 0 ? static_cast<float>(zLevel) * kZLevelLiftTiles : 0.0f;
    }
    const int tx = static_cast<int>(std::floor(fx));
    const int ty = static_cast<int>(std::floor(fy));
    const auto* c = map.cellAt(tx, ty);
    if (!c) {
        return zLevel > 0 ? static_cast<float>(zLevel) * kZLevelLiftTiles : 0.0f;
    }
    const bool onDeck = (standing_.flagsAt(tx, ty) & StandingProps::kElevatedDeck) != 0;
    if (!onDeck) {
        return zLevel >= 2 ? static_cast<float>(zLevel) * kZLevelLiftTiles : 0.0f;
    }
    const bool isRamp = c->isZGateway && c->zGatewayTarget >= 1;
    const bool isSolidOrWater = c->isBlockedAtZ(0);
    if (!isRamp && !isSolidOrWater && zLevel <= 0) {
        return 0.0f;
    }
    if (zLevel >= 2) {
        return static_cast<float>(zLevel) * kZLevelLiftTiles;
    }
    const bool isCanalBridge = isCanalWaterCell(map, tx, ty) || (isRamp && (
        isCanalWaterCell(map, tx - 1, ty) || isCanalWaterCell(map, tx + 1, ty) ||
        isCanalWaterCell(map, tx, ty - 1) || isCanalWaterCell(map, tx, ty + 1)));
    const float deckLift = isCanalBridge ? 0.32f : kZLevelLiftTiles;
    if (!isRamp) {
        return deckLift;
    }
    const auto isLowEntry = [&](int nx, int ny) {
        const auto* nc = map.cellAt(nx, ny);
        if (!nc) return false;
        if (nc->isZGateway && nc->zGatewayTarget == 0) return true;
        return !(standing_.flagsAt(nx, ny) & StandingProps::kElevatedDeck) && !nc->blocked;
    };
    const float u = std::clamp(fx - static_cast<float>(tx), 0.0f, 1.0f);
    const float v = std::clamp(fy - static_cast<float>(ty), 0.0f, 1.0f);
    if (isLowEntry(tx, ty + 1)) return (1.0f - v) * deckLift;
    if (isLowEntry(tx, ty - 1)) return v * deckLift;
    if (isLowEntry(tx - 1, ty)) return u * deckLift;
    if (isLowEntry(tx + 1, ty)) return (1.0f - u) * deckLift;
    return 0.5f * deckLift;
}

void MapRenderer::updatePropFades(
    const world::MapDefinition& map, const TiltProjection& proj, int x0, int x1, int y0, int y1,
    float camX, float camY, float scale, std::uint64_t nowMs, const RenderWorldExtras& extras
) {
    const float ts = static_cast<float>(map.tileSize);
    std::vector<int> hiding;
    std::unordered_map<int, float> cellTargets;
    if (extras.hasFocusEntity && !propId_.empty()) {
        // The focus character's sprite on screen; its feet are at the centre of its tile box.
        const float fwX = ((extras.focusTileX + 0.5f) * ts - camX) * scale;
        const float fwY = ((extras.focusTileY + 0.5f) * ts - camY) * scale;
        float pfx = 0.0f, pfy = 0.0f;
        proj.project(fwX, fwY, pfx, pfy);
        const float pk = proj.scaleAt(fwX, fwY) * scale;
        const float focusLift = surfaceLiftTiles(map, extras.focusTileX + 0.5f, extras.focusTileY + 0.5f, extras.focusZLevel);
        if (focusLift > 0.0001f) pfy -= focusLift * ts * pk;
        const float focusL = pfx - 14.0f * pk, focusR = pfx + 14.0f * pk;
        const float focusT = pfy - 52.0f * pk, focusB = pfy;
        const float focusCamY = proj.cameraYAt(fwX, fwY);
        const int cy1 = std::min(map.height - 1, y1 + 10);
        for (int ty = std::max(0, y0); ty <= cy1; ++ty) {
            for (int tx = std::max(0, x0); tx <= std::min(map.width - 1, x1); ++tx) {
                const int id = propId_[static_cast<std::size_t>(ty * standing_.width + tx)];
                if (id < 0) continue;
                const bool isLarge = id < static_cast<int>(propIsLarge_.size()) && propIsLarge_[static_cast<std::size_t>(id)];
                if (!isLarge && std::find(hiding.begin(), hiding.end(), id) != hiding.end()) continue;
                const std::uint8_t f = standing_.flagsAt(tx, ty);
                const bool elevated = (f & StandingProps::kElevatedProp) != 0;
                // A raised character is drawn over every ground prop, and only raised props can cover them.
                if (elevated != (extras.focusZLevel >= 1)) continue;
                const StandingCard c{tx, ty, standing_.anchorAt(tx, ty), f};
                // Only a prop standing in front of the character (so drawn after it) can hide it.
                const float cardCamY = proj.cameraYAt(((static_cast<float>(tx) + 0.5f) * ts - camX) * scale,
                                                      (static_cast<float>(c.anchor + 1) * ts - camY) * scale);
                if (focusCamY >= cardCamY) continue;
                SDL_FRect dst{};
                if (!standingCardRect(map, proj, c, camX, camY, scale, dst)) continue;
                if (!isLarge) {
                    if (dst.x < focusR && dst.x + dst.w > focusL && dst.y < focusB && dst.y + dst.h > focusT) hiding.push_back(id);
                } else {
                    const float dx = std::max({0.0f, focusL - (dst.x + dst.w), dst.x - focusR});
                    const float dy = std::max({0.0f, focusT - (dst.y + dst.h), dst.y - focusB});
                    const float distPx = std::hypot(dx, dy);
                    const float featherPx = std::max(1.0f, dst.w * 1.15f);
                    if (distPx < featherPx) {
                        const float t = distPx / featherPx;
                        const float s = t * t * (3.0f - 2.0f * t);
                        const float target = kPropFadeAlpha + (1.0f - kPropFadeAlpha) * s;
                        const int cellKey = ty * standing_.width + tx;
                        auto [it, inserted] = cellTargets.emplace(cellKey, target);
                        if (!inserted) it->second = std::min(it->second, target);
                    }
                }
            }
        }
    }
    const float dt = propFadeMs_ == 0 || nowMs < propFadeMs_
        ? 0.0f : static_cast<float>(std::min<std::uint64_t>(nowMs - propFadeMs_, 100));
    propFadeMs_ = nowMs;
    const float step = (1.0f - kPropFadeAlpha) * dt / kPropFadeMs;
    for (const int id : hiding) {
        auto it = propFade_.emplace(id, 1.0f).first;
        it->second = std::max(kPropFadeAlpha, it->second - step);
    }
    for (auto it = propFade_.begin(); it != propFade_.end();) {
        if (std::find(hiding.begin(), hiding.end(), it->first) != hiding.end()) { ++it; continue; }
        it->second += step;
        if (it->second >= 1.0f) it = propFade_.erase(it);
        else ++it;
    }
    for (const auto& [cellKey, target] : cellTargets) {
        auto it = cellFade_.emplace(cellKey, 1.0f).first;
        if (it->second > target) it->second = std::max(target, it->second - step);
        else it->second = std::min(target, it->second + step);
    }
    for (auto it = cellFade_.begin(); it != cellFade_.end();) {
        if (cellTargets.find(it->first) != cellTargets.end()) { ++it; continue; }
        it->second += step;
        if (it->second >= 1.0f) it = cellFade_.erase(it);
        else ++it;
    }
}

namespace {
std::uint64_t tallGrassTileKey(int tx, int ty) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(tx)) << 32) |
           static_cast<std::uint32_t>(ty);
}
std::uint32_t tallGrassHash(int tx, int ty, int blade) {
    std::uint32_t h = static_cast<std::uint32_t>(tx) * 374761393u +
                      static_cast<std::uint32_t>(ty) * 668265263u +
                      static_cast<std::uint32_t>(blade) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
} // namespace

void MapRenderer::updateTallGrassRustle(
    const world::MapDefinition& map,
    const std::vector<RenderEntity>& entities,
    std::uint64_t nowMs
) {
    if (grassMapId_ != map.id) {
        grassMapId_ = map.id;
        entityLastTile_.clear();
        grassRustleMs_.clear();
        waterRippleMs_.clear();
    }
    for (const auto& e : entities) {
        const int etx = static_cast<int>(std::floor(e.tileX + 0.5f));
        const int ety = static_cast<int>(std::floor(e.tileY + 0.5f));
        auto it = entityLastTile_.find(e.id);
        const bool enteredNewTile = (it == entityLastTile_.end()) || it->second.first != etx || it->second.second != ety;
        const auto* cell = map.cellAt(etx, ety);
        if (cell && cell->isTallGrass) {
            const std::uint64_t key = tallGrassTileKey(etx, ety);
            auto rit = grassRustleMs_.find(key);
            const bool cooledDown = (rit == grassRustleMs_.end()) || (nowMs >= rit->second && (nowMs - rit->second) > 260u);
            if (enteredNewTile || (e.moving && cooledDown)) {
                grassRustleMs_[key] = nowMs;
            }
        }
        if (cell && cell->isShallowWater) {
            const std::uint64_t key = tallGrassTileKey(etx, ety);
            auto wit = waterRippleMs_.find(key);
            const bool cooledDown = (wit == waterRippleMs_.end()) || (nowMs >= wit->second && (nowMs - wit->second) > 260u);
            if (enteredNewTile || (e.moving && cooledDown)) {
                waterRippleMs_[key] = nowMs;
            }
        }
        entityLastTile_[e.id] = {etx, ety};
    }
    // Prune finished rustle and ripple impulses.
    if (grassRustleMs_.size() > 64) {
        for (auto it = grassRustleMs_.begin(); it != grassRustleMs_.end();) {
            if (nowMs >= it->second && (nowMs - it->second) > 600u) it = grassRustleMs_.erase(it);
            else ++it;
        }
    }
    if (waterRippleMs_.size() > 64) {
        for (auto it = waterRippleMs_.begin(); it != waterRippleMs_.end();) {
            if (nowMs >= it->second && (nowMs - it->second) > 800u) it = waterRippleMs_.erase(it);
            else ++it;
        }
    }
}

float MapRenderer::computeTallGrassSwayPx(
    int tx, int ty, float swayStrength, std::uint64_t nowMs, bool reducedMotion
) const {
    if (reducedMotion) return 0.0f;
    const float t = static_cast<float>(nowMs) * 0.0022f;
    float sway = std::sin(t + static_cast<float>(tx) * 0.85f + static_cast<float>(ty) * 0.55f) * 1.9f * swayStrength;
    if (auto it = grassRustleMs_.find(tallGrassTileKey(tx, ty)); it != grassRustleMs_.end() && nowMs >= it->second) {
        const float ageSec = static_cast<float>(nowMs - it->second) * 0.001f;
        if (ageSec < 0.45f) {
            sway += std::sin(ageSec * 42.0f) * std::exp(-ageSec * 6.5f) * 4.2f;
        }
    }
    return sway;
}

void MapRenderer::drawTallGrassBlades(
    SDL_Renderer* renderer, const world::MapCell& cell, int tx, int ty, int rowPart,
    float camX, float camY, float scale, float ts, std::uint64_t nowMs,
    bool reducedMotion, const TiltProjection* proj
) const {
    if (!cell.isTallGrass) return;
    Uint8 br = 62, bg = 142, bb = 65;
    Uint8 tr = 116, tg = 195, tb = 101;
    parseHexRgb(cell.tallGrassColorHex, br, bg, bb);
    parseHexRgb(cell.tallGrassTipColorHex, tr, tg, tb);
    const SDL_FColor rootCol{
        static_cast<float>(br) * 0.55f / 255.0f,
        static_cast<float>(bg) * 0.55f / 255.0f,
        static_cast<float>(bb) * 0.55f / 255.0f,
        0.96f
    };
    const SDL_FColor tipCol{
        static_cast<float>(tr) / 255.0f,
        static_cast<float>(tg) / 255.0f,
        static_cast<float>(tb) / 255.0f,
        0.98f
    };
    const SDL_FColor midCol{
        static_cast<float>(br) / 255.0f,
        static_cast<float>(bg) / 255.0f,
        static_cast<float>(bb) / 255.0f,
        0.96f
    };

    const float baseFracY = (rowPart == 0) ? 0.44f : 0.88f;
    const float baseHMin = (rowPart == 0) ? 0.30f : 0.38f;
    const float baseHVar = (rowPart == 0) ? 0.16f : 0.16f;
    const float swayBasePx = computeTallGrassSwayPx(tx, ty, cell.tallGrassSway, nowMs, reducedMotion);
    constexpr int kBlades = 6;
    constexpr int kQuadIdx[6] = {0, 1, 2, 0, 2, 3};

    // Each blade is a tapered quad (base -> tip) batched in SDL_Vertex per tile for cheap rendering.
    std::vector<SDL_Vertex> verts;
    std::vector<int> indices;
    verts.reserve(kBlades * 4);
    indices.reserve(kBlades * 6);

    // Slight grounding shadow strip along the blade row base.
    const float tileLeftW = static_cast<float>(tx) * ts - camX;
    const float tileBaseY = (static_cast<float>(ty) + baseFracY) * ts - camY;
    if (!proj) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 16, 36, 18, rowPart == 0 ? 52 : 68);
        SDL_FRect shadowBar{
            tileLeftW * scale,
            (tileBaseY - 1.5f) * scale,
            ts * scale,
            3.5f * scale
        };
        SDL_RenderFillRect(renderer, &shadowBar);
    }

    for (int i = 0; i < kBlades; ++i) {
        const std::uint32_t h1 = tallGrassHash(tx, ty, i + rowPart * 17);
        const std::uint32_t h2 = tallGrassHash(tx, ty, i + rowPart * 31 + 101);
        const float jitterX = (static_cast<float>(h1 & 0xFFu) / 255.0f - 0.5f) * 0.10f;
        const float jitterY = (static_cast<float>((h1 >> 8) & 0xFFu) / 255.0f - 0.5f) * 0.08f;
        const float fracX = (static_cast<float>(i) + 0.5f) / static_cast<float>(kBlades) + jitterX;
        const float fracH = baseHMin + (static_cast<float>(h2 & 0xFFu) / 255.0f) * baseHVar;
        const float lean = (static_cast<float>((h2 >> 8) & 0xFFu) / 255.0f - 0.5f) * 3.6f;
        const float bladeHalfW = (1.6f + (static_cast<float>((h1 >> 16) & 0xFFu) / 255.0f) * 0.9f);
        const float bladeSway = swayBasePx * (0.85f + (static_cast<float>((h2 >> 16) & 0xFFu) / 255.0f) * 0.35f) + lean;

        const float bx = tileLeftW + fracX * ts;
        const float by = tileBaseY + jitterY * ts;
        const float heightWorld = fracH * ts;

        float sx0 = bx * scale, sy0 = by * scale;
        float k = 1.0f;
        if (proj) {
            proj->project(bx * scale, by * scale, sx0, sy0);
            k = proj->scaleAt(bx * scale, by * scale);
        }
        const float halfW = bladeHalfW * scale * k;
        const float tipHalfW = std::max(0.5f, 0.55f * scale * k);
        const float tipX = sx0 + bladeSway * scale * k;
        const float tipY = sy0 - heightWorld * scale * k;
        const bool brightBlade = (h2 & 0x1000000u) != 0;
        const SDL_FColor topCol = brightBlade ? tipCol : midCol;

        const int baseIdx = static_cast<int>(verts.size());
        verts.push_back(SDL_Vertex{SDL_FPoint{sx0 - halfW, sy0}, rootCol, SDL_FPoint{0.0f, 0.0f}});
        verts.push_back(SDL_Vertex{SDL_FPoint{sx0 + halfW, sy0}, rootCol, SDL_FPoint{0.0f, 0.0f}});
        verts.push_back(SDL_Vertex{SDL_FPoint{tipX + tipHalfW, tipY}, topCol, SDL_FPoint{0.0f, 0.0f}});
        verts.push_back(SDL_Vertex{SDL_FPoint{tipX - tipHalfW, tipY}, topCol, SDL_FPoint{0.0f, 0.0f}});
        for (int q : kQuadIdx) indices.push_back(baseIdx + q);
    }
    if (!verts.empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()),
                           indices.data(), static_cast<int>(indices.size()));
    }
}

void MapRenderer::drawShallowWaterSurface(
    SDL_Renderer* renderer, const world::MapCell& cell, int tx, int ty, int pass,
    float camX, float camY, float scale, float ts, std::uint64_t nowMs,
    bool reducedMotion, const TiltProjection* proj
) const {
    if (!cell.isShallowWater) return;
    Uint8 wr = 58, wg = 142, wb = 194;
    Uint8 fr = 188, fg = 232, fb = 255;
    parseHexRgb(cell.shallowWaterColorHex, wr, wg, wb);
    parseHexRgb(cell.shallowWaterFoamColorHex, fr, fg, fb);

    const float tileLeftW = static_cast<float>(tx) * ts - camX;
    const float tileTopW = static_cast<float>(ty) * ts - camY;
    const float t = reducedMotion ? 0.0f : static_cast<float>(nowMs) * 0.0024f;
    const float phase = static_cast<float>(tx) * 0.9f + static_cast<float>(ty) * 0.7f;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    if (pass == 0) {
        // Ground stage: translucent water tint + gently drifting shimmer highlights behind entities.
        SDL_SetRenderDrawColor(renderer, wr, wg, wb, 86);
        SDL_FRect tileRect{tileLeftW * scale, tileTopW * scale, ts * scale, ts * scale};
        SDL_RenderFillRect(renderer, &tileRect);

        const float shimOff0 = std::sin(t + phase) * 3.0f;
        const float shimOff1 = std::sin(t * 0.85f + phase + 2.3f) * 3.2f;
        const Uint8 shimAlpha = static_cast<Uint8>(80.0f + 35.0f * (0.5f + 0.5f * std::sin(t * 1.4f + phase)));
        SDL_SetRenderDrawColor(renderer, fr, fg, fb, shimAlpha);
        SDL_FRect s0{
            (tileLeftW + 4.0f + shimOff0) * scale,
            (tileTopW + ts * 0.28f) * scale,
            (ts * 0.42f) * scale,
            std::max(1.0f, 1.8f * scale)
        };
        SDL_FRect s1{
            (tileLeftW + ts * 0.36f - shimOff1) * scale,
            (tileTopW + ts * 0.62f) * scale,
            (ts * 0.44f) * scale,
            std::max(1.0f, 1.8f * scale)
        };
        SDL_RenderFillRect(renderer, &s0);
        SDL_RenderFillRect(renderer, &s1);
        return;
    }

    // Pass 1: foreground wading band over lower legs + undulating foam crest + expanding step ripples.
    const float bandTopFrac = 0.74f;
    const float bandBotFrac = 1.00f;
    const float topY = tileTopW + ts * bandTopFrac;
    const float botY = tileTopW + ts * bandBotFrac;
    const float rightW = tileLeftW + ts;

    auto projectPt = [&](float wx, float wy, float& sx, float& sy) {
        if (proj) proj->project(wx * scale, wy * scale, sx, sy);
        else { sx = wx * scale; sy = wy * scale; }
    };

    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f, x3 = 0.0f, y3 = 0.0f;
    projectPt(tileLeftW, topY, x0, y0);
    projectPt(rightW, topY, x1, y1);
    projectPt(rightW, botY, x2, y2);
    projectPt(tileLeftW, botY, x3, y3);

    const SDL_FColor topCol{
        static_cast<float>(wr) / 255.0f,
        static_cast<float>(wg) / 255.0f,
        static_cast<float>(wb) / 255.0f,
        0.18f
    };
    const SDL_FColor botCol{
        static_cast<float>(wr) * 0.85f / 255.0f,
        static_cast<float>(wg) * 0.88f / 255.0f,
        static_cast<float>(wb) / 255.0f,
        0.54f
    };
    constexpr int kQuadIdx[6] = {0, 1, 2, 0, 2, 3};
    SDL_Vertex bandVerts[4] = {
        SDL_Vertex{SDL_FPoint{x0, y0}, topCol, SDL_FPoint{0.0f, 0.0f}},
        SDL_Vertex{SDL_FPoint{x1, y1}, topCol, SDL_FPoint{0.0f, 0.0f}},
        SDL_Vertex{SDL_FPoint{x2, y2}, botCol, SDL_FPoint{0.0f, 0.0f}},
        SDL_Vertex{SDL_FPoint{x3, y3}, botCol, SDL_FPoint{0.0f, 0.0f}}
    };
    SDL_RenderGeometry(renderer, nullptr, bandVerts, 4, kQuadIdx, 6);

    // Crisp undulating foam crest along the wading meniscus line.
    const float waveAmp = reducedMotion ? 0.0f : 1.15f * cell.shallowWaterRipple;
    constexpr int kSegs = 6;
    SDL_SetRenderDrawColor(renderer, fr, fg, fb, 148);
    float prevX = 0.0f, prevY = 0.0f;
    for (int i = 0; i <= kSegs; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(kSegs);
        const float wy = topY + std::sin(t * 2.1f + phase + u * 6.2831853f) * waveAmp;
        float sx = 0.0f, sy = 0.0f;
        projectPt(tileLeftW + u * ts, wy, sx, sy);
        if (i > 0) SDL_RenderLine(renderer, prevX, prevY, sx, sy);
        prevX = sx;
        prevY = sy;
    }

    // Expanding concentric elliptical ripple rings when an entity steps into/through this tile.
    if (!reducedMotion && cell.shallowWaterRipple > 0.0f) {
        auto it = waterRippleMs_.find(tallGrassTileKey(tx, ty));
        if (it != waterRippleMs_.end() && nowMs >= it->second) {
            const float ageSec = static_cast<float>(nowMs - it->second) * 0.001f;
            if (ageSec < 0.65f) {
                const float maxR = ts * 0.48f * std::min(1.5f, cell.shallowWaterRipple);
                const float cx = tileLeftW + ts * 0.5f;
                const float cy = tileTopW + ts * 0.62f;
                constexpr int kRingSegs = 16;
                for (int ring = 0; ring < 2; ++ring) {
                    const float ringAge = ageSec - static_cast<float>(ring) * 0.14f;
                    if (ringAge <= 0.0f || ringAge >= 0.55f) continue;
                    const float p = ringAge / 0.55f;
                    const float rx = (0.14f + 0.86f * p) * maxR;
                    const float ry = rx * 0.46f;
                    const Uint8 alpha = static_cast<Uint8>(std::clamp((1.0f - p) * 210.0f, 0.0f, 255.0f));
                    SDL_SetRenderDrawColor(renderer, fr, fg, fb, alpha);
                    float rpx = 0.0f, rpy = 0.0f;
                    for (int s = 0; s <= kRingSegs; ++s) {
                        const float ang = static_cast<float>(s) * (6.2831853f / static_cast<float>(kRingSegs));
                        float sx = 0.0f, sy = 0.0f;
                        projectPt(cx + std::cos(ang) * rx, cy + std::sin(ang) * ry, sx, sy);
                        if (s > 0) SDL_RenderLine(renderer, rpx, rpy, sx, sy);
                        rpx = sx;
                        rpy = sy;
                    }
                }
            }
        }
    }
}

void MapRenderer::drawStandingCards(
    SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj,
    const std::vector<StandingCard>& cards, std::size_t& next, float untilCamY,
    float camX, float camY, float scale, std::uint64_t nowMs, const RenderWorldExtras& extras
) {
    const float ts = static_cast<float>(map.tileSize);
    static constexpr world::MapLayer kMaskLayers[] = {world::MapLayer::MASK_1, world::MapLayer::MASK_2};
    static constexpr world::MapLayer kFringeLayers[] = {world::MapLayer::FRINGE_1, world::MapLayer::FRINGE_2};
    float focusL = 0.0f, focusR = 0.0f, focusT = 0.0f, focusB = 0.0f;
    float focusCamY = 0.0f;
    if (extras.hasFocusEntity) {
        const float fwX = ((extras.focusTileX + 0.5f) * ts - camX) * scale;
        const float fwY = ((extras.focusTileY + 0.5f) * ts - camY) * scale;
        float pfx = 0.0f, pfy = 0.0f;
        proj.project(fwX, fwY, pfx, pfy);
        const float pk = proj.scaleAt(fwX, fwY) * scale;
        focusCamY = proj.cameraYAt(fwX, fwY);
        const float focusLift = surfaceLiftTiles(map, extras.focusTileX + 0.5f, extras.focusTileY + 0.5f, extras.focusZLevel);
        if (focusLift > 0.0001f) pfy -= focusLift * ts * pk;
        focusL = pfx - 14.0f * pk;
        focusR = pfx + 14.0f * pk;
        focusT = pfy - 52.0f * pk;
        focusB = pfy;
    }
    const auto isWallAt = [&](int wx, int wy) -> bool {
        return (standing_.flagsAt(wx, wy) & (StandingProps::kWallTop | StandingProps::kWallFace)) != 0;
    };
    const auto isWallOrOob = [&](int wx, int wy) -> bool {
        if (wx < 0 || wy < 0 || wx >= map.width || wy >= map.height) return true;
        return isWallAt(wx, wy);
    };
    const auto isFaceTexturedWall = [&](int wx, int wy) -> bool {
        const std::uint8_t wf = standing_.flagsAt(wx, wy);
        if (wf & StandingProps::kWallFace) return true;
        if (!(wf & StandingProps::kWallTop)) return false;
        if (!standingWallFaceTile_.has_value() || !standingWallTopTile_.has_value()) return false;
        if (standingWallFaceTile_->tilesetId == standingWallTopTile_->tilesetId) return false;
        const auto* wc = map.cellAt(wx, wy);
        if (!wc) return false;
        const auto& wg = wc->layers[static_cast<int>(world::MapLayer::GROUND)];
        return wg.has_value() && wg->tilesetId == standingWallFaceTile_->tilesetId;
    };
    for (; next < cards.size(); ++next) {
        const StandingCard& c = cards[next];
        const auto* cell = map.cellAt(c.x, c.y);
        if (!cell) continue;
        const bool isElevatedProp = (c.flags & StandingProps::kElevatedProp) != 0;
        const bool isElevatedDeck = !isElevatedProp && (c.flags & StandingProps::kElevatedDeck) != 0;
        const float cardCamY = standingCardSortCamY(map, proj, c.x, c.y, c.anchor, c.flags, camX, camY, scale);
        if (cardCamY > untilCamY) break;
        if (c.flags & (StandingProps::kWallTop | StandingProps::kWallFace)) {
            // Every dungeon wall cell (c.x, c.y) is extruded at its own physical tile footprint to full height F,
            // with exposed vertical masonry faces on all 4 cardinal sides and a lifted roof lid on top.
            const int faceRows = std::max(1, standing_.wallFaceRows);
            const float lift = static_cast<float>(faceRows) * ts * scale;
            const float fl = (c.x * ts - camX) * scale;
            const float fr = ((c.x + 1) * ts - camX) * scale;
            const float ft = (c.y * ts - camY) * scale;
            const float fb = ((c.y + 1) * ts - camY) * scale;

            // Project ground and roof corners once to compute screen bounds for focus see-through fading.
            const float cfx[4] = {fl, fr, fr, fl};
            const float cfy[4] = {ft, ft, fb, fb};
            float gpx[4]{}, gpy[4]{}, rpx[4]{}, rpy[4]{};
            float minPx = std::numeric_limits<float>::max(), minPy = std::numeric_limits<float>::max();
            float maxPx = std::numeric_limits<float>::lowest(), maxPy = std::numeric_limits<float>::lowest();
            for (int k = 0; k < 4; ++k) {
                proj.project(cfx[k], cfy[k], gpx[k], gpy[k]);
                const float sc = proj.scaleAt(cfx[k], cfy[k]);
                rpx[k] = gpx[k];
                rpy[k] = gpy[k] - lift * sc;
                minPx = std::min({minPx, gpx[k], rpx[k]});
                maxPx = std::max({maxPx, gpx[k], rpx[k]});
                minPy = std::min({minPy, gpy[k], rpy[k]});
                maxPy = std::max({maxPy, gpy[k], rpy[k]});
            }
            const bool faded = extras.hasFocusEntity &&
                focusCamY < cardCamY - 0.01f &&
                maxPx > focusL - 6.0f && minPx < focusR + 6.0f &&
                maxPy > focusT - 6.0f && minPy < focusB + 4.0f;
            const float a = faded ? 0.45f : 1.0f;
            const int quad[6] = {0, 1, 2, 0, 2, 3};

            const auto& ownGround = cell->layers[static_cast<int>(world::MapLayer::GROUND)];

            // 1. Vertical faces on all 4 cardinal sides (0=West, 1=East, 2=North, 3=South) where adjacent cell is not wall.
            struct WallSideSpec {
                int nx, ny;
                float wnx, wny;
                float mx, my;
                float x0, y0, x1, y1;
                float sr, sg, sb;
            };
            const WallSideSpec sides[4] = {
                {c.x - 1, c.y,     -1.0f,  0.0f, fl, (ft + fb) * 0.5f, fl, ft, fl, fb, 0.72f, 0.72f, 0.78f},
                {c.x + 1, c.y,      1.0f,  0.0f, fr, (ft + fb) * 0.5f, fr, fb, fr, ft, 0.62f, 0.62f, 0.68f},
                {c.x,     c.y - 1,  0.0f, -1.0f, (fl + fr) * 0.5f, ft, fr, ft, fl, ft, 0.58f, 0.58f, 0.66f},
                {c.x,     c.y + 1,  0.0f,  1.0f, (fl + fr) * 0.5f, fb, fl, fb, fr, fb, 1.00f, 1.00f, 1.00f},
            };
            for (int side = 0; side < 4; ++side) {
                const WallSideSpec& s = sides[side];
                if (isWallAt(s.nx, s.ny)) continue;
                if (!proj.faceVisible(s.mx, s.my, s.wnx, s.wny)) continue;
                const float sc0 = proj.scaleAt(s.x0, s.y0);
                const float sc1 = proj.scaleAt(s.x1, s.y1);
                float bx0 = 0.0f, by0 = 0.0f, bx1 = 0.0f, by1 = 0.0f;
                proj.project(s.x0, s.y0, bx0, by0);
                proj.project(s.x1, s.y1, bx1, by1);
                for (int tier = 0; tier < faceRows; ++tier) {
                    const float botH = static_cast<float>(tier) * ts * scale;
                    const float topH = static_cast<float>(tier + 1) * ts * scale;
                    std::optional<world::TileRef> tierTile;
                    if (side == 3) {
                        bool unbrokenWallCol = true;
                        for (int k = 0; k <= tier; ++k) {
                            if (!isWallAt(c.x, c.y - k)) { unbrokenWallCol = false; break; }
                        }
                        if (unbrokenWallCol && isFaceTexturedWall(c.x, c.y - tier)) {
                            if (const auto* tc = map.cellAt(c.x, c.y - tier)) {
                                tierTile = tc->layers[static_cast<int>(world::MapLayer::GROUND)];
                            }
                        }
                    }
                    if (!tierTile.has_value()) {
                        if (tier == 0 && standingWallFaceBaseTile_.has_value()) tierTile = standingWallFaceBaseTile_;
                        else if (standingWallFaceTile_.has_value()) tierTile = standingWallFaceTile_;
                        else if (standingWallFaceBaseTile_.has_value()) tierTile = standingWallFaceBaseTile_;
                        else if (standingWallTopTile_.has_value()) tierTile = standingWallTopTile_;
                        else tierTile = ownGround;
                    }
                    SDL_FRect fSrc{};
                    SDL_Texture* fTex = tierTile.has_value() ? tileSource(*tierTile, ts, nowMs, fSrc) : nullptr;
                    float ftw = 1.0f, fth = 1.0f;
                    if (fTex) SDL_GetTextureSize(fTex, &ftw, &fth);
                    SDL_Vertex sv[4]{};
                    sv[0].position = {std::round(bx0), std::round(by0 - topH * sc0)};
                    sv[1].position = {std::round(bx1), std::round(by1 - topH * sc1)};
                    sv[2].position = {std::round(bx1), std::round(by1 - botH * sc1)};
                    sv[3].position = {std::round(bx0), std::round(by0 - botH * sc0)};
                    const SDL_FColor fCol = fTex
                        ? SDL_FColor{s.sr, s.sg, s.sb, a}
                        : SDL_FColor{0.16f * s.sr, 0.13f * s.sg, 0.12f * s.sb, a};
                    for (int k = 0; k < 4; ++k) sv[k].color = fCol;
                    if (fTex) {
                        const float u0 = fSrc.x / ftw, u1 = (fSrc.x + fSrc.w) / ftw;
                        const float v0 = fSrc.y / fth, v1 = (fSrc.y + fSrc.h) / fth;
                        sv[0].tex_coord = {u0, v0};
                        sv[1].tex_coord = {u1, v0};
                        sv[2].tex_coord = {u1, v1};
                        sv[3].tex_coord = {u0, v1};
                    }
                    SDL_RenderGeometry(renderer, fTex, sv, 4, quad, 6);
                    if (fTex && tierTile.has_value()) {
                        const float gMinX = std::min({sv[0].position.x, sv[1].position.x, sv[2].position.x, sv[3].position.x});
                        const float gMaxX = std::max({sv[0].position.x, sv[1].position.x, sv[2].position.x, sv[3].position.x});
                        const float gMinY = std::min({sv[0].position.y, sv[1].position.y, sv[2].position.y, sv[3].position.y});
                        const float gMaxY = std::max({sv[0].position.y, sv[1].position.y, sv[2].position.y, sv[3].position.y});
                        if (gMaxX > gMinX && gMaxY > gMinY) {
                            drawTileGlow(renderer, *tierTile, fSrc, SDL_FRect{gMinX, gMinY, gMaxX - gMinX, gMaxY - gMinY}, ts, nowMs, c.x, c.y, a);
                        }
                    }
                }
            }

            // 2. Lifted roof lid at z = lift over [c.x, c.x+1] x [c.y, c.y+1].
            std::optional<world::TileRef> lidTile;
            if (isFaceTexturedWall(c.x, c.y)) {
                if (!isWallAt(c.x, c.y + 1)) {
                    const int srcY = c.y - faceRows;
                    bool unbroken = srcY >= 0 && !isFaceTexturedWall(c.x, srcY) && (srcY == 0 || isWallAt(c.x, srcY - 1));
                    for (int k = srcY; unbroken && k <= c.y; ++k) {
                        if (!isWallAt(c.x, k)) unbroken = false;
                    }
                    if (unbroken) {
                        if (const auto* scCell = map.cellAt(c.x, srcY)) {
                            lidTile = scCell->layers[static_cast<int>(world::MapLayer::GROUND)];
                        }
                    }
                }
                if (!lidTile.has_value()) lidTile = standingWallTopTile_;
            } else {
                const bool cardAllWalls = isWallOrOob(c.x - 1, c.y) && isWallOrOob(c.x + 1, c.y) &&
                    isWallOrOob(c.x, c.y - 1) && isWallOrOob(c.x, c.y + 1);
                bool nearFace = false;
                if (cardAllWalls) {
                    for (int dy = -1; dy <= 1 && !nearFace; ++dy) {
                        for (int dx = -1; dx <= 1 && !nearFace; ++dx) {
                            if ((dx != 0 || dy != 0) && isFaceTexturedWall(c.x + dx, c.y + dy)) nearFace = true;
                        }
                    }
                }
                lidTile = (cardAllWalls && nearFace && standingWallTopTile_.has_value())
                    ? standingWallTopTile_
                    : ownGround;
            }
            SDL_FRect lidSrc{};
            SDL_Texture* lidTex = lidTile.has_value() ? tileSource(*lidTile, ts, nowMs, lidSrc) : nullptr;
            float ltw = 1.0f, lth = 1.0f;
            if (lidTex) SDL_GetTextureSize(lidTex, &ltw, &lth);
            SDL_Vertex lv[4]{};
            const float lu[4] = {lidSrc.x, lidSrc.x + lidSrc.w, lidSrc.x + lidSrc.w, lidSrc.x};
            const float lw[4] = {lidSrc.y, lidSrc.y, lidSrc.y + lidSrc.h, lidSrc.y + lidSrc.h};
            for (int k = 0; k < 4; ++k) {
                lv[k].position.x = std::round(rpx[k]);
                lv[k].position.y = std::round(rpy[k]);
                lv[k].color = lidTex
                    ? SDL_FColor{1.0f, 1.0f, 1.0f, a}
                    : SDL_FColor{0.21f, 0.17f, 0.15f, a};
                lv[k].tex_coord = lidTex ? SDL_FPoint{lu[k] / ltw, lw[k] / lth} : SDL_FPoint{0.0f, 0.0f};
            }
            SDL_RenderGeometry(renderer, lidTex, lv, 4, quad, 6);
            continue;
        }
        const bool isOpenOverpass = isElevatedDeck && !cell->isBlockedAtZ(0) && !(cell->isZGateway && cell->zGatewayTarget >= 1);
        if (isElevatedDeck) {
            const auto& opt = cell->layers[static_cast<int>(world::MapLayer::FRINGE_1)];
            if (!opt.has_value()) continue;
            SDL_FRect src{};
            SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
            if (!tex) continue;
            float tw = 1.0f, th = 1.0f;
            SDL_GetTextureSize(tex, &tw, &th);
            const float lift = kZLevelLiftTiles * ts * scale;
            const float fl = (c.x * ts - camX) * scale;
            const float fr = ((c.x + 1) * ts - camX) * scale;
            const float ft = (c.y * ts - camY) * scale;
            const float fb = ((c.y + 1) * ts - camY) * scale;
            const bool faded = isOpenOverpass && extras.hasFocusEntity && extras.focusZLevel == 0 &&
                std::abs(static_cast<float>(c.x) - extras.focusTileX) <= 1.25f &&
                extras.focusTileY >= static_cast<float>(c.y) - 1.25f &&
                extras.focusTileY <= static_cast<float>(c.y) + 0.45f;
            const float a = faded ? 0.45f : 1.0f;
            const int quad[6] = {0, 1, 2, 0, 2, 3};
            const bool isRamp = cell->isZGateway && cell->zGatewayTarget >= 1;
            const auto isCanalWaterCell = [&](int nx, int ny) {
                const auto* nc = map.cellAt(nx, ny);
                if (!nc) return false;
                const auto& ng = nc->layers[static_cast<int>(world::MapLayer::GROUND)];
                if (!ng.has_value()) return false;
                if (ng->animationFrames > 1) return true;
                if (nc->isZGateway && nc->zGatewayTarget >= 1) return false;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        const auto* ac = map.cellAt(nx + dx, ny + dy);
                        if (!ac) continue;
                        const auto& ag = ac->layers[static_cast<int>(world::MapLayer::GROUND)];
                        if (ag.has_value() && ag->animationFrames > 1 && ag->tilesetId == ng->tilesetId) return true;
                    }
                }
                return false;
            };
            const bool isWaterUnder = isCanalWaterCell(c.x, c.y);
            const bool isCanalBridge = isWaterUnder || (isRamp && (
                isCanalWaterCell(c.x - 1, c.y) || isCanalWaterCell(c.x + 1, c.y) ||
                isCanalWaterCell(c.x, c.y - 1) || isCanalWaterCell(c.x, c.y + 1)));
            const float effectiveLift = isCanalBridge ? (0.32f * ts * scale) : lift;
            const bool isSolidSupport = !isRamp && cell->isBlockedAtZ(0) && !isWaterUnder;
            const auto isSolidDeckAt = [&](int nx, int ny) {
                if (!(standing_.flagsAt(nx, ny) & StandingProps::kElevatedDeck)) return false;
                const auto* nc = map.cellAt(nx, ny);
                if (!nc || !nc->isBlockedAtZ(0) || (nc->isZGateway && nc->zGatewayTarget >= 1)) return false;
                return !isCanalWaterCell(nx, ny);
            };
            const auto isLowEntry = [&](int nx, int ny) {
                const auto* nc = map.cellAt(nx, ny);
                if (!nc) return false;
                if (nc->isZGateway && nc->zGatewayTarget == 0) return true;
                return !(standing_.flagsAt(nx, ny) & StandingProps::kElevatedDeck) && !nc->blocked;
            };

            // Corner heights [NW, NE, SE, SW] in pixels
            float ch[4] = {effectiveLift, effectiveLift, effectiveLift, effectiveLift};
            if (isRamp) {
                if (isLowEntry(c.x, c.y + 1)) {
                    ch[2] = 0.0f; ch[3] = 0.0f;
                } else if (isLowEntry(c.x, c.y - 1)) {
                    ch[0] = 0.0f; ch[1] = 0.0f;
                } else if (isLowEntry(c.x - 1, c.y)) {
                    ch[0] = 0.0f; ch[3] = 0.0f;
                } else if (isLowEntry(c.x + 1, c.y)) {
                    ch[1] = 0.0f; ch[2] = 0.0f;
                }
            }

            if (isRamp) {
                // Carved stone side cheek walls along exposed edges of a sloped ramp
                for (int side = 0; side < 2; ++side) {
                    const int nx = side == 0 ? c.x - 1 : c.x + 1;
                    if (standing_.flagsAt(nx, c.y) & StandingProps::kElevatedDeck) continue;
                    const float ex = side == 0 ? fl : fr;
                    if (!proj.faceVisible(ex, (ft + fb) * 0.5f, side == 0 ? -1.0f : 1.0f, 0.0f)) continue;
                    const float topN = side == 0 ? ch[0] : ch[1];
                    const float topS = side == 0 ? ch[3] : ch[2];
                    if (topN <= 0.1f && topS <= 0.1f) continue;
                    SDL_Vertex sv[4]{};
                    const float sy[4] = {ft, fb, fb, ft};
                    const float sh[4] = {0.0f, 0.0f, topS, topN};
                    for (int k = 0; k < 4; ++k) {
                        proj.project(ex, sy[k], sv[k].position.x, sv[k].position.y);
                        sv[k].position.y -= sh[k] * proj.scaleAt(ex, sy[k]);
                        sv[k].color = SDL_FColor{0.62f, 0.58f, 0.52f, a};
                        sv[k].tex_coord = SDL_FPoint{(src.x + src.w * (k >= 2 ? 0.0f : 1.0f)) / tw,
                                                     (src.y + src.h * (k == 1 || k == 2 ? 1.0f : 0.0f)) / th};
                    }
                    SDL_RenderGeometry(renderer, tex, sv, 4, quad, 6);
                }
                // South front cheek if west/east ramp has height along south edge
                if ((ch[3] > 0.1f || ch[2] > 0.1f) && !(standing_.flagsAt(c.x, c.y + 1) & StandingProps::kElevatedDeck) &&
                    proj.faceVisible((fl + fr) * 0.5f, fb, 0.0f, 1.0f)) {
                    SDL_Vertex fv[4]{};
                    const float fxEdge[4] = {fl, fr, fr, fl};
                    const float fhEdge[4] = {ch[3], ch[2], 0.0f, 0.0f};
                    const float fuEdge[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
                    const float fvEdge[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
                    for (int k = 0; k < 4; ++k) {
                        proj.project(fxEdge[k], fb, fv[k].position.x, fv[k].position.y);
                        fv[k].position.y -= fhEdge[k] * proj.scaleAt(fxEdge[k], fb);
                        fv[k].color = SDL_FColor{0.70f, 0.66f, 0.60f, a};
                        fv[k].tex_coord = SDL_FPoint{fuEdge[k] / tw, fvEdge[k] / th};
                    }
                    SDL_RenderGeometry(renderer, tex, fv, 4, quad, 6);
                }
                // North back cheek when rotated to view from the north
                if ((ch[0] > 0.1f || ch[1] > 0.1f) && !(standing_.flagsAt(c.x, c.y - 1) & StandingProps::kElevatedDeck) &&
                    proj.faceVisible((fl + fr) * 0.5f, ft, 0.0f, -1.0f)) {
                    SDL_Vertex fv[4]{};
                    const float fxEdge[4] = {fl, fr, fr, fl};
                    const float fhEdge[4] = {ch[0], ch[1], 0.0f, 0.0f};
                    const float fuEdge[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
                    const float fvEdge[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
                    for (int k = 0; k < 4; ++k) {
                        proj.project(fxEdge[k], ft, fv[k].position.x, fv[k].position.y);
                        fv[k].position.y -= fhEdge[k] * proj.scaleAt(fxEdge[k], ft);
                        fv[k].color = SDL_FColor{0.64f, 0.60f, 0.54f, a};
                        fv[k].tex_coord = SDL_FPoint{fuEdge[k] / tw, fvEdge[k] / th};
                    }
                    SDL_RenderGeometry(renderer, tex, fv, 4, quad, 6);
                }
            } else if (isSolidSupport) {
                // Full-height 3D stone side walls where the pier/dais meets open air or an open underpass span.
                for (int side = 0; side < 3; ++side) {
                    const int nx = (side == 0) ? (c.x - 1) : ((side == 1) ? (c.x + 1) : c.x);
                    const int ny = (side == 2) ? (c.y - 1) : c.y;
                    if (isSolidDeckAt(nx, ny)) continue;
                    const float wnx = (side == 0) ? -1.0f : ((side == 1) ? 1.0f : 0.0f);
                    const float wny = (side == 2) ? -1.0f : 0.0f;
                    const float mx = (side == 0) ? fl : ((side == 1) ? fr : (fl + fr) * 0.5f);
                    const float my = (side == 2) ? ft : (ft + fb) * 0.5f;
                    if (!proj.faceVisible(mx, my, wnx, wny)) continue;
                    SDL_Vertex sv[4]{};
                    const float sx[4] = {
                        (side == 0) ? fl : ((side == 1) ? fr : fl),
                        (side == 0) ? fl : ((side == 1) ? fr : fr),
                        (side == 0) ? fl : ((side == 1) ? fr : fr),
                        (side == 0) ? fl : ((side == 1) ? fr : fl)
                    };
                    const float sy[4] = {
                        (side == 2) ? ft : ft,
                        (side == 2) ? ft : fb,
                        (side == 2) ? ft : fb,
                        (side == 2) ? ft : ft
                    };
                    const float sh[4] = {0.0f, 0.0f, 1.0f, 1.0f};
                    for (int k = 0; k < 4; ++k) {
                        proj.project(sx[k], sy[k], sv[k].position.x, sv[k].position.y);
                        sv[k].position.y -= lift * proj.scaleAt(sx[k], sy[k]) * sh[k];
                        const bool isTop = (sh[k] > 0.5f);
                        sv[k].color = isTop ? SDL_FColor{0.68f, 0.72f, 0.80f, a} : SDL_FColor{0.28f, 0.30f, 0.38f, a};
                        sv[k].tex_coord = SDL_FPoint{(src.x + src.w * (isTop ? 0.0f : 1.0f)) / tw,
                                                     (src.y + src.h * (k == 1 || k == 2 ? 1.0f : 0.0f)) / th};
                    }
                    SDL_RenderGeometry(renderer, tex, sv, 4, quad, 6);
                }
                // Full-height 3D stone front face when the south edge drops to ground level.
                if ((c.y + 1 >= map.height || !(standing_.flagsAt(c.x, c.y + 1) & StandingProps::kElevatedDeck)) &&
                    proj.faceVisible((fl + fr) * 0.5f, fb, 0.0f, 1.0f)) {
                    SDL_Vertex fv[4]{};
                    const float fxEdge[4] = {fl, fr, fr, fl};
                    const float fhEdge[4] = {lift, lift, 0.0f, 0.0f};
                    const float fuEdge[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
                    const float fvEdge[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
                    const float kEdge = proj.scaleAt((fl + fr) * 0.5f, fb);
                    for (int k = 0; k < 4; ++k) {
                        proj.project(fxEdge[k], fb, fv[k].position.x, fv[k].position.y);
                        fv[k].position.y -= fhEdge[k] * proj.scaleAt(fxEdge[k], fb);
                        fv[k].color = (k < 2) ? SDL_FColor{0.82f, 0.86f, 0.94f, a} : SDL_FColor{0.34f, 0.36f, 0.44f, a};
                        fv[k].tex_coord = SDL_FPoint{fuEdge[k] / tw, fvEdge[k] / th};
                    }
                    SDL_RenderGeometry(renderer, tex, fv, 4, quad, 6);

                    // Lit stone coping lip along the top edge & dark recessed base trim along the ground line
                    const float faceL = fv[0].position.x;
                    const float faceR = fv[1].position.x;
                    const float faceTop = fv[0].position.y;
                    const float faceBot = fv[2].position.y;
                    const float faceW = faceR - faceL;
                    const float faceH = faceBot - faceTop;
                    if (faceW > 1.0f && faceH > 4.0f) {
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 215, 224, 236, static_cast<Uint8>(155.0f * a));
                        SDL_FRect coping{faceL, faceTop, faceW, std::max(2.0f, 2.5f * kEdge)};
                        SDL_RenderFillRect(renderer, &coping);
                        const float baseTrimH = std::max(2.5f, 3.5f * kEdge);
                        SDL_SetRenderDrawColor(renderer, 14, 18, 28, static_cast<Uint8>(150.0f * a));
                        SDL_FRect baseTrim{faceL, faceBot - baseTrimH, faceW, baseTrimH};
                        SDL_RenderFillRect(renderer, &baseTrim);

                        // Subtle deterministic column variants (crack, moss vine drip, or recessed drain slit)
                        const unsigned colHash = static_cast<unsigned>(c.x * 73856093) ^ static_cast<unsigned>(c.y * 19349663);
                        const unsigned variant = colHash % 8u;
                        if (variant == 1u) {
                            SDL_SetRenderDrawColor(renderer, 16, 20, 30, static_cast<Uint8>(165.0f * a));
                            const float cxOff = faceL + faceW * 0.35f;
                            SDL_RenderLine(renderer, cxOff, faceTop + faceH * 0.2f, cxOff + faceW * 0.14f, faceTop + faceH * 0.55f);
                            SDL_RenderLine(renderer, cxOff + faceW * 0.14f, faceTop + faceH * 0.55f, cxOff + faceW * 0.08f, faceTop + faceH * 0.85f);
                        } else if (variant == 3u) {
                            SDL_SetRenderDrawColor(renderer, 46, 102, 58, static_cast<Uint8>(165.0f * a));
                            SDL_FRect vine1{faceL + faceW * 0.22f, faceTop + 2.0f, std::max(2.0f, faceW * 0.16f), faceH * 0.38f};
                            SDL_FRect vine2{faceL + faceW * 0.56f, faceTop + 2.0f, std::max(2.0f, faceW * 0.12f), faceH * 0.26f};
                            SDL_RenderFillRect(renderer, &vine1);
                            SDL_RenderFillRect(renderer, &vine2);
                        } else if (variant == 5u) {
                            SDL_SetRenderDrawColor(renderer, 10, 14, 22, static_cast<Uint8>(185.0f * a));
                            SDL_FRect drain{faceL + faceW * 0.38f, faceBot - baseTrimH - std::max(3.0f, faceH * 0.18f), std::max(3.0f, faceW * 0.24f), std::max(3.0f, faceH * 0.18f)};
                            SDL_RenderFillRect(renderer, &drain);
                        }
                    }
                }
            } else if (isWaterUnder) {
                // Custom arched stone bridge art sits cleanly on FRINGE_1; add a soft arch shadow + subtle animated water-foam shimmer underneath.
                const bool openS = c.y + 1 >= map.height || !(standing_.flagsAt(c.x, c.y + 1) & StandingProps::kElevatedDeck);
                if (openS) {
                    const float kEdge = proj.scaleAt((fl + fr) * 0.5f, fb);
                    SDL_FPoint pL{}, pR{};
                    proj.project(fl, fb, pL.x, pL.y);
                    proj.project(fr, fb, pR.x, pR.y);
                    const float spanW = std::max(2.0f, std::abs(pR.x - pL.x));
                    const float minPx = std::min(pL.x, pR.x);
                    const float midPy = (pL.y + pR.y) * 0.5f;
                    const float wave = 0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.0042f + c.x * 1.7f);
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    SDL_SetRenderDrawColor(renderer, 8, 14, 24, static_cast<Uint8>(115.0f * a));
                    SDL_FRect archShadow{minPx, midPy - std::max(3.0f, 6.0f * kEdge), spanW, std::max(3.0f, 6.0f * kEdge)};
                    SDL_RenderFillRect(renderer, &archShadow);
                    SDL_SetRenderDrawColor(renderer, 215, 246, 255, static_cast<Uint8>((100.0f + 70.0f * wave) * a));
                    SDL_FRect foam{minPx + spanW * 0.16f, midPy - std::max(1.5f, 2.5f * kEdge), spanW * (0.45f + 0.25f * wave), std::max(1.5f, 2.0f * kEdge)};
                    SDL_RenderFillRect(renderer, &foam);
                }
            } else if ((c.y + 1 >= map.height || !(standing_.flagsAt(c.x, c.y + 1) & StandingProps::kElevatedDeck)) &&
                       proj.faceVisible((fl + fr) * 0.5f, fb, 0.0f, 1.0f)) {
                // Open walk-under span: thin 3D slab lip so the underpass stays bright and open.
                const float thickness = 5.0f * scale;
                const float lipH[4] = {lift, lift, std::max(0.0f, lift - thickness), std::max(0.0f, lift - thickness)};
                const float lipX[4] = {fl, fr, fr, fl};
                const float lipV[4] = {src.y + src.h - 2.0f, src.y + src.h - 2.0f, src.y + src.h, src.y + src.h};
                const float lipU[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
                SDL_Vertex lv[4]{};
                for (int k = 0; k < 4; ++k) {
                    proj.project(lipX[k], fb, lv[k].position.x, lv[k].position.y);
                    lv[k].position.y -= lipH[k] * proj.scaleAt(lipX[k], fb);
                    lv[k].color = SDL_FColor{0.42f, 0.44f, 0.52f, a};
                    lv[k].tex_coord = SDL_FPoint{lipU[k] / tw, lipV[k] / th};
                }
                SDL_RenderGeometry(renderer, tex, lv, 4, quad, 6);
            }

            SDL_Vertex v[4]{};
            const float fx[4] = {fl, fr, fr, fl};
            const float fy[4] = {ft, ft, fb, fb};
            const float u[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
            const float wv[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
            float minX = std::numeric_limits<float>::max(), minY = std::numeric_limits<float>::max();
            float maxX = std::numeric_limits<float>::lowest(), maxY = std::numeric_limits<float>::lowest();
            for (int k = 0; k < 4; ++k) {
                proj.project(fx[k], fy[k], v[k].position.x, v[k].position.y);
                v[k].position.y -= ch[k] * proj.scaleAt(fx[k], fy[k]);
                if (isRamp) {
                    const float hFrac = std::clamp(ch[k] / std::max(1.0f, lift), 0.0f, 1.0f);
                    const float rShade = 0.80f + 0.20f * hFrac;
                    v[k].color = SDL_FColor{rShade, rShade, std::min(1.0f, rShade * 1.02f), a};
                } else {
                    v[k].color = SDL_FColor{1.0f, 1.0f, 1.0f, a};
                }
                v[k].tex_coord = SDL_FPoint{u[k] / tw, wv[k] / th};
                minX = std::min(minX, v[k].position.x);
                minY = std::min(minY, v[k].position.y);
                maxX = std::max(maxX, v[k].position.x);
                maxY = std::max(maxY, v[k].position.y);
            }
            SDL_RenderGeometry(renderer, tex, v, 4, quad, 6);
            if (maxX > minX && maxY > minY) {
                drawTileGlow(renderer, *opt, src, SDL_FRect{minX, minY, maxX - minX, maxY - minY}, ts, nowMs, c.x, c.y, a);
            }
            continue;
        }
        SDL_FRect dst{};
        if (!standingCardRect(map, proj, c, camX, camY, scale, dst)) continue;
        // See-through: a prop (every card of it, its front row too) fades as a whole while it hides your character (updatePropFades).
        const bool isRotatedWide = (std::abs(proj.sinY) > 0.0001f || proj.cosY < 0.9999f) && isWideStandingProp(c.x, c.y);
        const float alpha = propAlphaAt(c.x, c.y);
        auto drawWorldAlignedQuad = [&](SDL_Texture* tex, const SDL_FRect& srcRect, float qAlpha) {
            float tw = 1.0f, th = 1.0f;
            SDL_GetTextureSize(tex, &tw, &th);
            const bool isCanalBr = isElevatedProp && isWaterCellForProp(map, c.x, c.y);
            const float eOff = isElevatedProp ? ((isCanalBr ? 0.32f : kZLevelLiftTiles) * ts * scale) : 0.0f;
            const float botH = eOff + static_cast<float>(c.anchor - c.y) * ts * scale;
            const float topH = botH + ts * scale;
            const float fl = (c.x * ts - camX) * scale;
            const float fr = ((c.x + 1) * ts - camX) * scale;
            const float fb = ((c.anchor + 1) * ts - camY) * scale;
            const float fx[4] = {fl, fr, fr, fl};
            const float fh[4] = {topH, topH, botH, botH};
            const float u[4] = {srcRect.x, srcRect.x + srcRect.w, srcRect.x + srcRect.w, srcRect.x};
            const float wv[4] = {srcRect.y, srcRect.y, srcRect.y + srcRect.h, srcRect.y + srcRect.h};
            const int qIdx[6] = {0, 1, 2, 0, 2, 3};
            SDL_Vertex v[4]{};
            for (int k = 0; k < 4; ++k) {
                proj.project(fx[k], fb, v[k].position.x, v[k].position.y);
                v[k].position.y -= fh[k] * proj.scaleAt(fx[k], fb);
                v[k].color = SDL_FColor{1.0f, 1.0f, 1.0f, qAlpha};
                v[k].tex_coord = SDL_FPoint{u[k] / tw, wv[k] / th};
            }
            SDL_RenderGeometry(renderer, tex, v, 4, qIdx, 6);
        };
        auto drawLayers = [&](const world::MapLayer* layers, int count) {
            struct Piece { const world::TileRef* tile; SDL_Texture* tex; SDL_FRect src; };
            Piece pieces[4];
            int n = 0;
            for (int i = 0; i < count && n < 4; ++i) {
                const auto& opt = cell->layers[static_cast<int>(layers[i])];
                if (!opt.has_value()) continue;
                SDL_FRect src{};
                SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
                if (!tex) continue;
                pieces[n++] = Piece{&*opt, tex, src};
            }
            if (n == 0) return;
            const auto alphaMod = static_cast<Uint8>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
            const int tilePx = std::max(1, map.tileSize);
            if (isRotatedWide) {
                for (int i = 0; i < n; ++i) {
                    drawWorldAlignedQuad(pieces[i].tex, pieces[i].src, alpha);
                    drawTileGlow(renderer, *pieces[i].tile, pieces[i].src, dst, ts, nowMs, c.x, c.y, alpha);
                }
                return;
            }
            if (alpha < 0.999f && n > 1) {
                // Stack the layers in a tile-sized picture first, so overlapping layers do not show through each other.
                if (!cellCompose_ || cellComposeSize_ != tilePx) {
                    if (cellCompose_) SDL_DestroyTexture(cellCompose_);
                    cellCompose_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, tilePx, tilePx);
                    cellComposeSize_ = tilePx;
                    if (cellCompose_) {
                        SDL_SetTextureBlendMode(cellCompose_, SDL_BLENDMODE_BLEND);
                        SDL_SetTextureScaleMode(cellCompose_, SDL_SCALEMODE_NEAREST);
                    }
                }
                if (cellCompose_) {
                    SDL_Texture* prevTarget = SDL_GetRenderTarget(renderer);
                    float psx = 1.0f, psy = 1.0f;
                    SDL_GetRenderScale(renderer, &psx, &psy);
                    SDL_Rect prevViewport{}, prevClip{};
                    SDL_GetRenderViewport(renderer, &prevViewport);
                    const bool hadClip = SDL_RenderClipEnabled(renderer);
                    if (hadClip) SDL_GetRenderClipRect(renderer, &prevClip);
                    Uint8 dr = 0, dg = 0, db = 0, da = 0;
                    SDL_GetRenderDrawColor(renderer, &dr, &dg, &db, &da);
                    SDL_SetRenderTarget(renderer, cellCompose_);
                    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
                    SDL_SetRenderViewport(renderer, nullptr);
                    SDL_SetRenderClipRect(renderer, nullptr);
                    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
                    SDL_RenderClear(renderer);
                    const SDL_FRect whole{0.0f, 0.0f, static_cast<float>(tilePx), static_cast<float>(tilePx)};
                    for (int i = 0; i < n; ++i) SDL_RenderTexture(renderer, pieces[i].tex, &pieces[i].src, &whole);
                    SDL_SetRenderTarget(renderer, prevTarget);
                    SDL_SetRenderViewport(renderer, &prevViewport);
                    SDL_SetRenderScale(renderer, psx, psy);
                    SDL_SetRenderClipRect(renderer, hadClip ? &prevClip : nullptr);
                    SDL_SetRenderDrawColor(renderer, dr, dg, db, da);
                    SDL_SetTextureAlphaMod(cellCompose_, alphaMod);
                    SDL_RenderTexture(renderer, cellCompose_, nullptr, &dst);
                    for (int i = 0; i < n; ++i) {
                        drawTileGlow(renderer, *pieces[i].tile, pieces[i].src, dst, ts, nowMs, c.x, c.y, alpha);
                    }
                    return;
                }
            }
            for (int i = 0; i < n; ++i) {
                if (alphaMod != 255) SDL_SetTextureAlphaMod(pieces[i].tex, alphaMod);
                SDL_RenderTexture(renderer, pieces[i].tex, &pieces[i].src, &dst);
                if (alphaMod != 255) SDL_SetTextureAlphaMod(pieces[i].tex, 255);
                drawTileGlow(renderer, *pieces[i].tile, pieces[i].src, dst, ts, nowMs, c.x, c.y, alpha);
            }
        };
        if (isElevatedProp) {
            static constexpr world::MapLayer kElevLayers[] = {world::MapLayer::MASK_2, world::MapLayer::FRINGE_2};
            drawLayers(kElevLayers, 2);
            continue;
        }
        {
            world::MapLayer both[4];
            int n = 0;
            if (c.flags & StandingProps::kMaskStands) { both[n++] = kMaskLayers[0]; both[n++] = kMaskLayers[1]; }
            if (c.flags & StandingProps::kFringeStands) { both[n++] = kFringeLayers[0]; both[n++] = kFringeLayers[1]; }
            drawLayers(both, n);
        }
    }
}

void MapRenderer::drawElevatedCanopy(
    SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj,
    int x0, int x1, int y0, int y1, float camX, float camY, float scale,
    std::uint64_t nowMs, const RenderWorldExtras& extras
) {
    const float ts = static_cast<float>(map.tileSize);
    const float lift = 2.0f * kZLevelLiftTiles * ts * scale;
    const int quad[6] = {0, 1, 2, 0, 2, 3};
    const int cy1 = std::min(map.height - 1, y1 + 10);
    for (int ty = std::max(0, y0 - 2); ty <= cy1; ++ty) {
        for (int tx = x0; tx <= x1; ++tx) {
            const std::uint8_t f = standing_.flagsAt(tx, ty);
            if (!(f & StandingProps::kElevatedCanopy) || (f & StandingProps::kElevatedProp)) continue;
            const auto* cell = map.cellAt(tx, ty);
            if (!cell) continue;
            const auto& opt = cell->layers[static_cast<int>(world::MapLayer::FRINGE_2)];
            if (!opt.has_value()) continue;
            SDL_FRect src{};
            SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
            if (!tex) continue;
            float tw = 1.0f, th = 1.0f;
            SDL_GetTextureSize(tex, &tw, &th);
            const float fl = (tx * ts - camX) * scale;
            const float fr = ((tx + 1) * ts - camX) * scale;
            const float ft = (ty * ts - camY) * scale;
            const float fb = ((ty + 1) * ts - camY) * scale;
            const bool faded = extras.hasFocusEntity &&
                std::abs(static_cast<float>(tx) - extras.focusTileX) <= 1.25f &&
                extras.focusTileY >= static_cast<float>(ty) - 1.5f &&
                extras.focusTileY <= static_cast<float>(ty) + 0.5f;
            const float a = faded ? 0.45f : 1.0f;
            SDL_Vertex v[4]{};
            const float fx[4] = {fl, fr, fr, fl};
            const float fy[4] = {ft, ft, fb, fb};
            const float u[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
            const float wv[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
            float minX = std::numeric_limits<float>::max(), minY = std::numeric_limits<float>::max();
            float maxX = std::numeric_limits<float>::lowest(), maxY = std::numeric_limits<float>::lowest();
            for (int k = 0; k < 4; ++k) {
                proj.project(fx[k], fy[k], v[k].position.x, v[k].position.y);
                v[k].position.y -= lift * proj.scaleAt(fx[k], fy[k]);
                v[k].color = SDL_FColor{1.0f, 1.0f, 1.0f, a};
                v[k].tex_coord = SDL_FPoint{u[k] / tw, wv[k] / th};
                minX = std::min(minX, v[k].position.x);
                minY = std::min(minY, v[k].position.y);
                maxX = std::max(maxX, v[k].position.x);
                maxY = std::max(maxY, v[k].position.y);
            }
            SDL_RenderGeometry(renderer, tex, v, 4, quad, 6);
            if (maxX > minX && maxY > minY) {
                drawTileGlow(renderer, *opt, src, SDL_FRect{minX, minY, maxX - minX, maxY - minY}, ts, nowMs, tx, ty, a);
            }
        }
    }
}

static void drawReadyBubbles(
    SDL_Renderer* renderer, const world::MapDefinition& map, const RenderWorldExtras& extras,
    std::uint64_t nowMs,
    const std::function<void(float worldX, float worldY, float& sx, float& sy, float& k)>& toScreen
) {
    if (!extras.worldObjects || extras.worldObjects->empty() || !extras.objectSprites) return;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float t = static_cast<float>(nowMs) * 0.005f;
    for (const auto& [_, wo] : *extras.worldObjects) {
        const auto look = extras.objectSprites->lookOf(wo, extras.worldTick);
        if (!look.ready) continue;
        float sx = 0.0f, sy = 0.0f, k = 1.0f;
        toScreen((static_cast<float>(wo.tileX) + 0.5f) * ts, (static_cast<float>(wo.tileY) + 0.5f) * ts, sx, sy, k);
        if (k <= 0.1f) continue;
        const float bob = std::sin(t + static_cast<float>(wo.tileX) * 0.7f + static_cast<float>(wo.tileY) * 1.1f) * 3.0f * std::min(k, 1.5f);
        const float radius = std::clamp(8.5f * k, 5.5f, 15.0f);
        const float bx = sx;
        const float by = sy - 20.0f * k + bob;
        // Soft drop shadow + glossy golden harvest bubble + crisp exclamation mark.
        ui::drawDisc(renderer, bx, by + 2.0f, radius, 24, 14, 6, 95);
        ui::drawDisc(renderer, bx, by, radius, 255, 224, 96, 238);
        ui::drawRing(renderer, bx, by, radius, std::max(1.2f, radius * 0.18f), 255, 250, 220, 245);
        const float barW = std::max(2.0f, radius * 0.28f);
        const float barH = std::max(3.5f, radius * 0.62f);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 96, 56, 12, 245);
        SDL_FRect stem{bx - barW * 0.5f, by - barH * 0.72f, barW, barH};
        SDL_RenderFillRect(renderer, &stem);
        SDL_FRect dot{bx - barW * 0.5f, by + barH * 0.42f, barW, barW};
        SDL_RenderFillRect(renderer, &dot);
    }
}

void MapRenderer::drawFloatingTexts(
    SDL_Renderer* renderer, const world::MapDefinition& map, const world::SpriteProfile& spriteProfile,
    const RenderWorldExtras& extras,
    const std::function<void(float worldX, float worldY, float& sx, float& sy, float& k)>& toScreen
) {
    if (!extras.floatingTexts) return;
    const float ts = static_cast<float>(map.tileSize);
    for (const auto& ft : *extras.floatingTexts) {
        const float progress = std::clamp(ft.ageSec / std::max(0.1f, ft.durationSec), 0.0f, 1.0f);
        const float alphaF = (progress > 0.65f) ? (1.0f - (progress - 0.65f) / 0.35f) : 1.0f;
        const Uint8 alpha = static_cast<Uint8>(std::clamp(alphaF, 0.0f, 1.0f) * 255.0f);
        Uint8 r = 255, g = 90, b = 90;
        parseHexRgb(ft.colorHex, r, g, b);
        const float pop = (progress < 0.18f) ? (1.0f - progress / 0.18f) : 0.0f;
        const float textScale = ft.isCrit ? (1.22f + 0.38f * pop) : (1.0f + 0.20f * pop);
        const float arcHop = std::sin(std::min(1.0f, progress * 1.4f) * 3.14159f) * 10.0f;
        const float textW = measureMapText(extras.font, ft.text, textScale);
        float sx = 0.0f, sy = 0.0f, k = 1.0f;
        toScreen((ft.tileX + ft.vx * ft.ageSec + 0.5f) * ts, (ft.tileY + 0.5f) * ts, sx, sy, k);
        // Starts above the name line over a character's head (see the name pass), so the two never overlap.
        const float headTop = sy - static_cast<float>(spriteProfile.cellHeight) * k;
        const float fx = std::round(sx - textW * 0.5f);
        const float fy = std::round(headTop - 34.0f - ft.ageSec * 28.0f - arcHop);
        drawOutlinedMapText(renderer, extras.font, fx, fy, ft.text, r, g, b, alpha, textScale);
    }
}

void MapRenderer::drawWarpMarkers(
    SDL_Renderer* renderer, const world::MapDefinition& map, const RenderWorldExtras& extras,
    float focusPx, float focusPy, float ts, std::uint64_t nowMs,
    const std::function<void(float worldX, float worldY, float& sx, float& sy)>& toScreen
) {
    if (map.moral.empty() || map.moral == "SAFE_ZONE") return;
    const float maxDistSq = 11.5f * 11.5f;
    const float focusTx = focusPx / ts;
    const float focusTy = focusPy / ts;
    const float pulse = extras.reducedMotion ? 0.65f : (0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.005f));
    const Uint8 ringAlpha = static_cast<Uint8>(130.0f + pulse * 95.0f);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    for (int wy = 0; wy < map.height; ++wy) {
        const float dy = (static_cast<float>(wy) + 0.5f) - focusTy;
        if (dy * dy > maxDistSq) continue;
        for (int wx = 0; wx < map.width; ++wx) {
            const float dx = (static_cast<float>(wx) + 0.5f) - focusTx;
            if (dx * dx + dy * dy > maxDistSq) continue;
            const auto* cell = map.cellAt(wx, wy);
            if (!cell || !cell->isWarp) continue;

            const bool isExit = world::isReturnExitWarp(*cell, map.id, extras.safeZoneMapIds);
            float sx = 0.0f, sy = 0.0f;
            toScreen((static_cast<float>(wx) + 0.5f) * ts, (static_cast<float>(wy) + 0.5f) * ts, sx, sy);
            const float cx = std::round(sx);
            const float cy = std::round(sy);

            const Uint8 br = isExit ? 56 : 251;
            const Uint8 bg = isExit ? 189 : 191;
            const Uint8 bb = isExit ? 248 : 36;
            const Uint8 fr = isExit ? 12 : 34;
            const Uint8 fg = isExit ? 30 : 22;
            const Uint8 fb = isExit ? 52 : 10;
            const Uint8 tr = isExit ? 125 : 254;
            const Uint8 tg = isExit ? 240 : 240;
            const Uint8 tb = isExit ? 255 : 138;

            // Gentle pulsing beacon ring on the tile center.
            const float r = 10.0f + pulse * 3.0f;
            SDL_FRect ring{cx - r, cy - r * 0.65f, r * 2.0f, r * 1.3f};
            SDL_SetRenderDrawColor(renderer, br, bg, bb, ringAlpha);
            SDL_RenderRect(renderer, &ring);

            // Upright floating pill directly above the stair/portal tile.
            const char* label = isExit ? "^ EXIT" : "v DEEPER";
            const float pillScale = 0.78f;
            const float tw = measureMapText(extras.font, label, pillScale);
            const float pw = tw + 12.0f;
            const float ph = 15.0f;
            const float bob = extras.reducedMotion ? 0.0f : (pulse * 2.5f);
            const SDL_FRect pill{cx - pw * 0.5f, cy - 26.0f - bob, pw, ph};
            SDL_SetRenderDrawColor(renderer, fr, fg, fb, 224);
            SDL_RenderFillRect(renderer, &pill);
            SDL_SetRenderDrawColor(renderer, br, bg, bb, 245);
            SDL_RenderRect(renderer, &pill);
            if (extras.font && extras.font->isLoaded()) {
                extras.font->drawText(renderer, pill.x + 6.0f, pill.y + 3.0f, label, tr, tg, tb, 255, pillScale);
            } else {
                SDL_SetRenderDrawColor(renderer, tr, tg, tb, 255);
                SDL_RenderDebugText(renderer, pill.x + 6.0f, pill.y + 3.0f, label);
            }
        }
    }
}

void MapRenderer::drawQuestGuides(
    SDL_Renderer* renderer, const world::MapDefinition& map, const RenderWorldExtras& extras,
    float screenW, float screenH, float playerPx, float playerPy, float ts, std::uint64_t nowMs,
    const std::function<void(float worldX, float worldY, float& sx, float& sy)>& toScreen
) {
    if (!extras.questGuides) return;
    {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.006f);
        const Uint8 alpha = static_cast<Uint8>(175.0f + pulse * 80.0f);
        const float margin = 52.0f;
        for (const auto& qg : *extras.questGuides) {
            if (qg.mapId != 0 && qg.mapId != map.id) continue;
            const bool isTurnIn = (qg.kind == "TURN_IN");
            const char* sym = isTurnIn ? "?" : "!";
            const std::string& lbl = !qg.label.empty() ? qg.label : qg.targetMapName;
            const float worldX = (qg.tileX + 0.5f) * ts;
            const float worldY = (qg.tileY + 0.25f) * ts;
            float qsx = 0.0f, qsy = 0.0f;
            toScreen(worldX, worldY, qsx, qsy);
            const float qx = std::round(qsx);
            const float qy = std::round(qsy);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

            const bool onScreen = (qx >= margin && qx <= screenW - margin &&
                                   qy >= margin && qy <= screenH - margin);
            if (onScreen) {
                SDL_FRect marker{qx - 8.0f, qy - 8.0f, 16.0f, 16.0f};
                SDL_SetRenderDrawColor(renderer, 14, 18, 28, 220);
                SDL_FRect border{marker.x - 1.5f, marker.y - 1.5f, marker.w + 3.0f, marker.h + 3.0f};
                SDL_RenderFillRect(renderer, &border);
                SDL_SetRenderDrawColor(renderer, isTurnIn ? 255 : 245, isTurnIn ? 215 : 195, isTurnIn ? 75 : 60, alpha);
                SDL_RenderFillRect(renderer, &marker);
                drawMapText(renderer, extras.font, qx - 3.5f, qy - 6.0f, sym, 20, 24, 34, 255);
                if (!lbl.empty()) {
                    drawOutlinedMapText(renderer, extras.font, qx + 12.0f, qy - 6.0f, lbl.substr(0, 28), 255, 232, 130, alpha);
                }
            } else {
                const float cxScreen = screenW * 0.5f;
                const float cyScreen = screenH * 0.5f;
                const float dx = qx - cxScreen;
                const float dy = qy - cyScreen;
                const float len = std::max(1.0f, std::hypot(dx, dy));
                const float ux = dx / len;
                const float uy = dy / len;
                const float halfW = std::max(40.0f, cxScreen - margin);
                const float halfH = std::max(40.0f, cyScreen - margin);
                const float tx = (std::abs(ux) > 1e-4f) ? (halfW / std::abs(ux)) : 1e9f;
                const float ty = (std::abs(uy) > 1e-4f) ? (halfH / std::abs(uy)) : 1e9f;
                const float tEdge = std::min(tx, ty);
                const float ex = std::round(cxScreen + ux * tEdge);
                const float ey = std::round(cyScreen + uy * tEdge);
                const int tilesDist = std::max(1, static_cast<int>(std::round(std::hypot(worldX - playerPx, worldY - playerPy) / ts)));

                // Edge directional badge + arrow tip
                SDL_FRect pill{ex - 11.0f, ey - 11.0f, 22.0f, 22.0f};
                SDL_SetRenderDrawColor(renderer, 14, 18, 28, 225);
                SDL_FRect border{pill.x - 1.5f, pill.y - 1.5f, pill.w + 3.0f, pill.h + 3.0f};
                SDL_RenderFillRect(renderer, &border);
                SDL_SetRenderDrawColor(renderer, isTurnIn ? 255 : 245, isTurnIn ? 215 : 195, isTurnIn ? 75 : 60, alpha);
                SDL_RenderFillRect(renderer, &pill);
                drawMapText(renderer, extras.font, ex - 3.5f, ey - 6.5f, sym, 18, 22, 32, 255);

                const float tipX = ex + ux * 16.0f;
                const float tipY = ey + uy * 16.0f;
                const float pxN = -uy * 5.0f;
                const float pyN = ux * 5.0f;
                SDL_SetRenderDrawColor(renderer, 255, 232, 130, alpha);
                SDL_RenderLine(renderer, ex + ux * 9.0f + pxN, ey + uy * 9.0f + pyN, tipX, tipY);
                SDL_RenderLine(renderer, ex + ux * 9.0f - pxN, ey + uy * 9.0f - pyN, tipX, tipY);

                const std::string tag = (lbl.empty() ? "" : (lbl.substr(0, 18) + " ")) + std::to_string(tilesDist) + "t";
                const float tagW = measureMapText(extras.font, tag);
                const float txLbl = std::clamp(ex - tagW * 0.5f, 12.0f, std::max(12.0f, screenW - tagW - 12.0f));
                const float tyLbl = (ey > cyScreen) ? (ey - 27.0f) : (ey + 16.0f);
                drawOutlinedMapText(renderer, extras.font, txLbl, tyLbl, tag, 255, 232, 130, alpha);
            }
        }
    }
}

static protocol::Direction cameraRelativeCardinal(protocol::Direction dir, const TiltProjection* proj) {
    if (!proj || (std::abs(proj->sinY) <= 0.0001f && proj->cosY > 0.9999f)) {
        return protocol::primaryCardinal(dir);
    }
    float vx = 0.0f, vy = 0.0f;
    switch (dir) {
        case protocol::Direction::UP:         vx =  0.0f; vy = -1.0f; break;
        case protocol::Direction::DOWN:       vx =  0.0f; vy =  1.0f; break;
        case protocol::Direction::LEFT:       vx = -1.0f; vy =  0.0f; break;
        case protocol::Direction::RIGHT:      vx =  1.0f; vy =  0.0f; break;
        case protocol::Direction::UP_LEFT:    vx = -0.7071f; vy = -0.7071f; break;
        case protocol::Direction::UP_RIGHT:   vx =  0.7071f; vy = -0.7071f; break;
        case protocol::Direction::DOWN_LEFT:  vx = -0.7071f; vy =  0.7071f; break;
        case protocol::Direction::DOWN_RIGHT: vx =  0.7071f; vy =  0.7071f; break;
    }
    const float rx = vx * proj->cosY + vy * proj->sinY;
    const float ry = -vx * proj->sinY + vy * proj->cosY;
    if (std::abs(rx) > std::abs(ry)) {
        return (rx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
    }
    return (ry < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
}

static std::string makeEntityCacheKey(const RenderEntity& e, int column, protocol::Direction cardinalDir) {
    std::ostringstream ss;
    ss << e.id << '|' << e.spriteId << '|' << static_cast<int>(cardinalDir) << '|' << column << '|';
    for (const auto& l : e.paperdollLayers) {
        ss << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
    }
    return ss.str();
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

void parseHexRgb(const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
    r = 255; g = 90; b = 90;
    if (hex.size() == 7 && hex[0] == '#') {
        unsigned int val = 0;
        std::istringstream ss(hex.substr(1));
        ss >> std::hex >> val;
        if (!ss.fail()) {
            r = static_cast<Uint8>((val >> 16) & 0xFFu);
            g = static_cast<Uint8>((val >> 8) & 0xFFu);
            b = static_cast<Uint8>(val & 0xFFu);
        }
    }
}

void MapRenderer::render(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    const world::SpriteProfile& spriteProfile,
    float camCenterTileX,
    float camCenterTileY,
    const std::vector<RenderEntity>& entities,
    int screenWidth,
    int screenHeight,
    float zoomScale,
    std::uint64_t nowMs,
    float daylight,
    const RenderWorldExtras& extras
) {
    const float tilt = std::clamp(extras.tilt, 0.0f, 1.0f);
    tileGlowHalo_ = !extras.lowQuality;
    lastTilted_ = false;
    if (tilt <= 0.001f || screenWidth <= 0 || screenHeight <= 0) {
        renderFlat(renderer, map, spriteProfile, camCenterTileX, camCenterTileY, entities, screenWidth, screenHeight, zoomScale,
                   nowMs, daylight, extras, kStageAll, nullptr, true, nullptr, nullptr);
        return;
    }
    // The tilted camera: draw a flat picture big enough to fill the screen once leaned back, warp the ground and the
    // overlay onto the leaning plane, and draw the characters upright in between, each placed and scaled by depth.
    const float W = static_cast<float>(screenWidth);
    const float H = static_cast<float>(screenHeight);
    TiltProjection proj;
    proj.t = 0.85f * tilt;
    proj.c = 1.0f - 0.30f * tilt;
    proj.screenH = H;
    proj.screenPivotX = W * 0.5f;
    proj.screenPivotY = H * (0.5f + 0.10f * tilt);
    proj.setYaw(extras.cameraYawRad);
    // How far up and down the flat picture must reach for the screen's top and bottom edges.
    const float denomTop = proj.c - proj.t * proj.screenPivotY / H;
    const float uTop = std::min((extras.lowQuality ? 2.0f : 3.0f) * H, proj.screenPivotY / std::max(0.08f, denomTop));
    const float down = H - proj.screenPivotY;
    const float uBottom = -down / (proj.c + proj.t * down / H);
    const float kTop = 1.0f / (1.0f + proj.t * uTop / H);
    const int maxSide = extras.lowQuality ? 2048 : 4096;
    const bool rotated = std::abs(proj.sinY) > 0.0001f || proj.cosY < 0.9999f;
    const float scale = std::clamp(zoomScale, core::WorldZoom::MIN_SCALE, static_cast<float>(core::WorldZoom::MAX));
    const float tilePx = static_cast<float>(std::max(1, map.tileSize)) * scale;
    const float clampedCamTileX = camCenterTileX;
    int fw = 0, fh = 0;
    float ccx = clampedCamTileX;
    float ccy = camCenterTileY;
    if (!rotated) {
        fw = std::min(maxSide, static_cast<int>(std::ceil(W / kTop)) + 64);
        fh = std::min(maxSide, static_cast<int>(std::ceil(uTop - uBottom)) + 64);
        // Centre the flat picture so that the camera's focus sits uTop (+ margin) from its top.
        const float wantPivotY = std::min(static_cast<float>(fh) - 32.0f, uTop + 32.0f);
        ccy = camCenterTileY + (static_cast<float>(fh) * 0.5f - wantPivotY) / tilePx;
    } else {
        const float halfW = (W * 0.5f) / kTop;
        const float halfBack = -uBottom;
        const float maxR = std::max({uTop, halfBack, std::hypot(halfW, uTop), std::hypot(halfW, halfBack)});
        const int rawSide = static_cast<int>(std::ceil(maxR * 1.45f)) + 128;
        const int rotSide = std::min(maxSide, ((rawSide + 63) / 64) * 64);
        fw = rotSide;
        fh = rotSide;
        const float maxForward = std::max(0.0f, static_cast<float>(rotSide) * 0.5f - std::max(64.0f, -uBottom + 32.0f));
        const float forwardShift = std::min(maxForward, 0.5f * (uTop + uBottom));
        ccx = clampedCamTileX + (proj.sinY * forwardShift) / tilePx;
        ccy = camCenterTileY + (-proj.cosY * forwardShift) / tilePx;
    }

    // Which tiles stand up; recomputed when the map, its revision or its cell storage changes.
    if (standingMapId_ != map.id || standingRevision_ != map.revision || standingCells_ != map.cells.data() ||
        standing_.width != map.width || standing_.height != map.height) {
        standing_ = StandingProps::compute(map);
        standingWallTopTile_.reset();
        standingWallFaceTile_.reset();
        standingWallFaceBaseTile_.reset();
        if (standing_.wallFaceRows > 0) {
            std::optional<world::TileRef> fallbackTop;
            std::optional<world::TileRef> cardInteriorTop;
            for (int wy = 0; wy < map.height && !standingWallTopTile_.has_value(); ++wy) {
                for (int wx = 0; wx < map.width; ++wx) {
                    if (!(standing_.flagsAt(wx, wy) & StandingProps::kWallTop)) continue;
                    const auto* wc = map.cellAt(wx, wy);
                    if (!wc) continue;
                    const auto& g = wc->layers[static_cast<int>(world::MapLayer::GROUND)];
                    if (!g.has_value()) continue;
                    if (!fallbackTop.has_value()) fallbackTop = g;
                    const bool cardInterior = wx > 0 && wy > 0 && wx + 1 < map.width && wy + 1 < map.height &&
                        (standing_.flagsAt(wx - 1, wy) & StandingProps::kWallTop) &&
                        (standing_.flagsAt(wx + 1, wy) & StandingProps::kWallTop) &&
                        (standing_.flagsAt(wx, wy - 1) & StandingProps::kWallTop) &&
                        (standing_.flagsAt(wx, wy + 1) & StandingProps::kWallTop);
                    if (cardInterior) {
                        if (!cardInteriorTop.has_value()) cardInteriorTop = g;
                        const bool fullInterior =
                            (standing_.flagsAt(wx - 1, wy - 1) & StandingProps::kWallTop) &&
                            (standing_.flagsAt(wx + 1, wy - 1) & StandingProps::kWallTop) &&
                            (standing_.flagsAt(wx - 1, wy + 1) & StandingProps::kWallTop) &&
                            (standing_.flagsAt(wx + 1, wy + 1) & StandingProps::kWallTop);
                        if (fullInterior) { standingWallTopTile_ = g; break; }
                    }
                }
            }
            if (!standingWallTopTile_.has_value()) {
                standingWallTopTile_ = cardInteriorTop.has_value() ? cardInteriorTop : fallbackTop;
            }

            std::optional<world::TileRef> fallbackFace;
            std::optional<world::TileRef> interiorFace;
            std::optional<world::TileRef> fallbackBaseFace;
            for (int wy = 0; wy < map.height && (!standingWallFaceTile_.has_value() || !standingWallFaceBaseTile_.has_value()); ++wy) {
                for (int wx = 0; wx < map.width; ++wx) {
                    if (!(standing_.flagsAt(wx, wy) & StandingProps::kWallFace)) continue;
                    const auto* wc = map.cellAt(wx, wy);
                    if (!wc) continue;
                    const auto& g = wc->layers[static_cast<int>(world::MapLayer::GROUND)];
                    if (!g.has_value()) continue;
                    if (!fallbackFace.has_value()) fallbackFace = g;
                    const bool isBase = standing_.anchorAt(wx, wy) == wy;
                    if (isBase && !fallbackBaseFace.has_value()) fallbackBaseFace = g;
                    const bool hasSides = wx > 0 && wx + 1 < map.width &&
                        (standing_.flagsAt(wx - 1, wy) & StandingProps::kWallFace) &&
                        (standing_.flagsAt(wx + 1, wy) & StandingProps::kWallFace);
                    if (hasSides) {
                        if (!interiorFace.has_value()) interiorFace = g;
                        if (isBase && !standingWallFaceBaseTile_.has_value()) {
                            standingWallFaceBaseTile_ = g;
                        } else if (!isBase && !standingWallFaceTile_.has_value()) {
                            standingWallFaceTile_ = g;
                        }
                    }
                }
            }
            if (!standingWallFaceTile_.has_value()) {
                standingWallFaceTile_ = interiorFace.has_value() ? interiorFace : fallbackFace;
            }
            if (!standingWallFaceBaseTile_.has_value()) {
                standingWallFaceBaseTile_ = fallbackBaseFace.has_value() ? fallbackBaseFace : standingWallFaceTile_;
            }
        }
        // Props: standing prop cards that touch and stand on the same row (one house, one tree) fade together.
        propId_.assign(static_cast<std::size_t>(standing_.width) * static_cast<std::size_t>(standing_.height), -1);
        propIsLarge_.clear();
        propSpanX_.clear();
        propCenterX_.clear();
        propFade_.clear();
        cellFade_.clear();
        {
            int nextId = 0;
            std::vector<std::pair<int, int>> stack;
            for (int py = 0; py < standing_.height; ++py) {
                for (int px = 0; px < standing_.width; ++px) {
                    const auto pi = static_cast<std::size_t>(py * standing_.width + px);
                    if (propId_[pi] >= 0 || !isStandingPropCell(standing_.flagsAt(px, py))) continue;
                    const int anchor = standing_.anchorAt(px, py);
                    const bool elevated = (standing_.flagsAt(px, py) & StandingProps::kElevatedProp) != 0;
                    int minX = px, maxX = px, minY = py, maxY = py;
                    double sumX = static_cast<double>(px) + 0.5;
                    int countX = 1;
                    propId_[pi] = nextId;
                    stack.assign(1, {px, py});
                    while (!stack.empty()) {
                        const auto [cx, cy] = stack.back();
                        stack.pop_back();
                        static constexpr int kNx[4] = {-1, 1, 0, 0};
                        static constexpr int kNy[4] = {0, 0, -1, 1};
                        for (int d = 0; d < 4; ++d) {
                            const int nx = cx + kNx[d], ny = cy + kNy[d];
                            if (nx < 0 || ny < 0 || nx >= standing_.width || ny >= standing_.height) continue;
                            const auto ni = static_cast<std::size_t>(ny * standing_.width + nx);
                            const std::uint8_t nf = standing_.flagsAt(nx, ny);
                            if (propId_[ni] >= 0 || !isStandingPropCell(nf) || standing_.anchorAt(nx, ny) != anchor ||
                                ((nf & StandingProps::kElevatedProp) != 0) != elevated) continue;
                            propId_[ni] = nextId;
                            minX = std::min(minX, nx);
                            maxX = std::max(maxX, nx);
                            minY = std::min(minY, ny);
                            maxY = std::max(maxY, ny);
                            sumX += static_cast<double>(nx) + 0.5;
                            ++countX;
                            stack.emplace_back(nx, ny);
                        }
                    }
                    propIsLarge_.push_back((maxX - minX + 1) >= 4 || (maxY - minY + 1) >= 4);
                    propSpanX_.push_back(maxX - minX + 1);
                    propCenterX_.push_back(static_cast<float>(sumX / static_cast<double>(countX)));
                    ++nextId;
                }
            }
        }
        standingMapId_ = map.id;
        standingRevision_ = map.revision;
        standingCells_ = map.cells.data();
    }
    standingMap_ = &map;

    SDL_Texture* prev = SDL_GetRenderTarget(renderer);
    float camX = 0.0f, camY = 0.0f;
    if (ensureTarget(renderer, tiltGround_, fw, fh)) {
        SDL_SetRenderTarget(renderer, tiltGround_);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        renderFlat(renderer, map, spriteProfile, ccx, ccy, entities, fw, fh, zoomScale, nowMs, daylight, extras,
                   kStageGround, nullptr, false, &camX, &camY);
        SDL_SetRenderTarget(renderer, prev);
    }
    const float ts = static_cast<float>(map.tileSize);
    proj.flatPivotX = ((clampedCamTileX + 0.5f) * ts - camX) * scale;
    proj.flatPivotY = ((camCenterTileY + 0.5f) * ts - camY) * scale;
    lastTilted_ = true;
    lastProj_ = proj;
    lastCamX_ = camX;
    lastCamY_ = camY;
    lastScale_ = scale;

    // The sky (or a dungeon's void) behind the far edge, the haze over distant ground and how much darker far ground is
    // drawn, all from the map's own setting (see Atmosphere).
    // A floating island always has open sky round it, even on a generated floor (which counts as indoors).
    const Atmosphere atmo = atmosphereFor(map.weather, map.indoors && !map.island, map.ambientLightHex, daylight);
    const float tilePxFlat = ts * scale;
    auto fcol = [](const Rgb& c, float a) { return SDL_FColor{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, a}; };
    auto gradient = [&](float y0, float y1, SDL_FColor top, SDL_FColor bottom) {
        if (y1 <= y0) return;
        SDL_Vertex v[4]{};
        v[0].position = SDL_FPoint{0.0f, y0}; v[0].color = top;
        v[1].position = SDL_FPoint{W, y0};    v[1].color = top;
        v[2].position = SDL_FPoint{W, y1};    v[2].color = bottom;
        v[3].position = SDL_FPoint{0.0f, y1}; v[3].color = bottom;
        const int quad[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(renderer, nullptr, v, 4, quad, 6);
    };
    float skyBottom = 0.0f, ignoredX = 0.0f;
    proj.projectCamera(0.0f, -uTop, ignoredX, skyBottom);
    if (skyBottom > 0.0f) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        gradient(0.0f, skyBottom + 1.0f, fcol(atmo.skyTop, 1.0f), fcol(atmo.skyHorizon, 1.0f));
    }
    if (map.island) {
        // Open sky below the horizon as well (the island floats), deepening downward, and islets drifting far off.
        const Rgb below{(atmo.skyHorizon.r + atmo.skyTop.r) * 0.5f, (atmo.skyHorizon.g + atmo.skyTop.g) * 0.5f,
                        (atmo.skyHorizon.b + atmo.skyTop.b) * 0.5f};
        gradient(std::max(0.0f, skyBottom), H, fcol(atmo.skyHorizon, 1.0f), fcol(below, 1.0f));
        // Islets fill the open sky down to the map's far (north) edge where it shows, which near that edge is far below
        // the horizon (the flat picture reaches on past the map).
        float edgeY = skyBottom, ignoredEX = 0.0f;
        proj.project(proj.flatPivotX, -camY * scale, ignoredEX, edgeY);
        const float bandBottom = std::clamp(std::max(skyBottom, edgeY), 0.0f, H);
        const float bandTop = bandBottom * 0.12f;
        std::vector<Islet> islets;
        isletLayout(6, W, bandTop, bandBottom, nowMs, islets);
        Uint8 sr = 107, sg = 74, sb = 46, rr = 74, rg = 68, rb = 88;
        parseHexRgb(map.islandSoilHex, sr, sg, sb);
        parseHexRgb(map.islandRockHex, rr, rg, rb);
        auto hazed = [&](float r, float g, float b, float k) {
            return SDL_FColor{(r + (atmo.fog.r - r) * k) / 255.0f, (g + (atmo.fog.g - g) * k) / 255.0f, (b + (atmo.fog.b - b) * k) / 255.0f, 1.0f};
        };
        for (Islet& is : islets) {
            const float span = W + is.w * 2.0f;
            float shifted = std::fmod(is.cx + is.w - proj.yawRad * (W * 0.45f), span);
            if (shifted < 0.0f) shifted += span;
            is.cx = shifted - is.w;
            const float far = std::clamp((is.cy - bandTop) / std::max(1.0f, bandBottom - bandTop), 0.0f, 1.0f);
            const float k = 0.15f + 0.45f * far;
            const SDL_FColor rock = hazed(rr, rg, rb, k);
            const SDL_FColor rockDeep = hazed(rr * 0.6f, rg * 0.6f, rb * 0.6f, k);
            const SDL_FColor grass = hazed(94, 140, 74, k);
            SDL_Vertex v[5]{};
            v[0].position = SDL_FPoint{is.cx - is.w * 0.5f, is.cy}; v[0].color = rock;
            v[1].position = SDL_FPoint{is.cx + is.w * 0.5f, is.cy}; v[1].color = rock;
            v[2].position = SDL_FPoint{is.cx + is.w * 0.2f, is.cy + is.h * 0.55f}; v[2].color = rockDeep;
            v[3].position = SDL_FPoint{is.cx + is.w * 0.04f, is.cy + is.h}; v[3].color = rockDeep;
            v[4].position = SDL_FPoint{is.cx - is.w * 0.22f, is.cy + is.h * 0.5f}; v[4].color = rockDeep;
            const int tri[9] = {0, 1, 2, 0, 2, 3, 0, 3, 4};
            SDL_RenderGeometry(renderer, nullptr, v, 5, tri, 9);
            // The grassy top: a flat ellipse.
            SDL_Vertex cap[14]{};
            int capIdx[36]{};
            cap[0].position = SDL_FPoint{is.cx, is.cy}; cap[0].color = grass;
            for (int q = 0; q < 12; ++q) {
                const float a = 6.2831853f * static_cast<float>(q) / 12.0f;
                cap[q + 1].position = SDL_FPoint{is.cx + std::cos(a) * is.w * 0.52f, is.cy + std::sin(a) * is.w * 0.12f};
                cap[q + 1].color = grass;
                capIdx[q * 3] = 0;
                capIdx[q * 3 + 1] = q + 1;
                capIdx[q * 3 + 2] = (q + 1) % 12 + 1;
            }
            SDL_RenderGeometry(renderer, nullptr, cap, 13, capIdx, 36);
            // Distant floating ruins silhouette on larger sky islets.
            if (is.w >= 26.0f) {
                const SDL_FColor ruinCol = hazed(rr * 0.88f, rg * 0.88f, rb * 0.94f, std::min(1.0f, k + 0.1f));
                SDL_SetRenderDrawColor(renderer,
                                       static_cast<Uint8>(std::clamp(ruinCol.r * 255.0f, 0.0f, 255.0f)),
                                       static_cast<Uint8>(std::clamp(ruinCol.g * 255.0f, 0.0f, 255.0f)),
                                       static_cast<Uint8>(std::clamp(ruinCol.b * 255.0f, 0.0f, 255.0f)),
                                       255);
                const float pw = std::max(2.0f, is.w * 0.08f);
                const float ph = std::max(5.0f, is.w * 0.24f);
                const float p1x = is.cx - is.w * 0.22f;
                const float p2x = is.cx + is.w * 0.12f;
                SDL_FRect p1{p1x, is.cy - ph, pw, ph};
                SDL_FRect p2{p2x, is.cy - ph * 0.78f, pw, ph * 0.78f};
                SDL_RenderFillRect(renderer, &p1);
                SDL_RenderFillRect(renderer, &p2);
                if (static_cast<int>(is.w) % 2 == 0) {
                    SDL_FRect lintel{p1x - 1.0f, is.cy - ph, (p2x - p1x) + pw * 0.6f, std::max(2.0f, pw * 0.7f)};
                    SDL_RenderFillRect(renderer, &lintel);
                }
            }
        }
        (void)sr; (void)sg; (void)sb;
    }
    if (tiltGround_) {
        drawWarped(renderer, tiltGround_, static_cast<float>(fw), static_cast<float>(fh), proj,
                   atmo.farShade, atmo.fogFullTiles * tilePxFlat);
    }

    drawCastShadows(renderer, map, proj, camX, camY, scale, fw, fh, nowMs);

    renderFlat(renderer, map, spriteProfile, ccx, ccy, entities, fw, fh, zoomScale, nowMs, daylight, extras,
               kStageEntities, &proj, false, nullptr, nullptr);

    if (ensureTarget(renderer, tiltOverlay_, fw, fh)) {
        SDL_SetRenderTarget(renderer, tiltOverlay_);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 0);
        SDL_RenderClear(renderer);
        renderFlat(renderer, map, spriteProfile, ccx, ccy, entities, fw, fh, zoomScale, nowMs, daylight, extras,
                   kStageOverlay, nullptr, false, nullptr, nullptr);
        SDL_SetRenderTarget(renderer, prev);
        drawWarped(renderer, tiltOverlay_, static_cast<float>(fw), static_cast<float>(fh), proj);
    }

    // Additive light pools projected directly onto the tilted main target (tiltOverlay_ is cleared to alpha=0,
    // so SDL_BLENDMODE_ADD lights drawn inside it would vanish when composited with SDL_BLENDMODE_BLEND).
    if (glowTexture_) {
        Uint8 ambR = 255, ambG = 255, ambB = 255;
        parseHexRgb(map.ambientLightHex, ambR, ambG, ambB);
        const float night = std::clamp(1.0f - daylight, 0.0f, 1.0f);
        const bool darkEnv = (night > 0.08f || ambR < 245 || ambG < 245 || ambB < 245);
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const float envBoost = darkEnv ? 1.0f : 0.72f;
        auto drawTiltedLight = [&](const world::MapLight& ml, float offX, float offY) {
            const float wx = (ml.tileX + offX + 0.5f) * ts;
            const float wy = (ml.tileY + offY + 0.5f) * ts;
            const float fx = (wx - camX) * scale;
            const float fy = (wy - camY) * scale;
            float sx = 0.0f, sy = 0.0f;
            proj.project(fx, fy, sx, sy);
            const float k = proj.scaleAt(fx, fy);
            if (offX == 0.0f && offY == 0.0f && (standing_.flagsAt(ml.tileX, ml.tileY) & StandingProps::kElevatedDeck)) {
                sy -= kZLevelLiftTiles * ts * scale * k;
            }
            const float flk = ml.flicker ? (0.90f + 0.10f * std::sin(tSec * 6.5f + ml.tileX * 1.7f + ml.tileY)) : 1.0f;
            const float rx = ml.radiusTiles * ts * scale * flk * k;
            const float ry = rx * 0.62f;
            if (sx + rx < 0.0f || sx - rx > W || sy + ry < 0.0f || sy - ry > H) return;
            Uint8 lr = 255, lg = 204, lb = 119;
            parseHexRgb(ml.colorHex, lr, lg, lb);
            const Uint8 la = static_cast<Uint8>(std::clamp(ml.intensity * envBoost * 165.0f, 0.0f, 230.0f));
            if (la <= 2) return;
            SDL_SetTextureColorMod(glowTexture_, lr, lg, lb);
            SDL_SetTextureAlphaMod(glowTexture_, la);
            SDL_FRect dst{sx - rx, sy - ry, rx * 2.0f, ry * 2.0f};
            SDL_RenderTexture(renderer, glowTexture_, nullptr, &dst);
        };
        for (const auto& ml : map.lights) {
            drawTiltedLight(ml, 0.0f, 0.0f);
        }
        if (extras.neighborMaps) {
            for (const auto& nb : *extras.neighborMaps) {
                if (!nb.map || (nb.dx == 0 && nb.dy == 0)) continue;
                for (const auto& ml : nb.map->lights) {
                    drawTiltedLight(ml, static_cast<float>(nb.dx), static_cast<float>(nb.dy));
                }
            }
        }
        SDL_SetTextureColorMod(glowTexture_, 255, 255, 255);
        SDL_SetTextureAlphaMod(glowTexture_, 255);
    }

    // Distance haze: strips from the horizon down to where it begins, each edge as strong as the ground there.
    {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const int strips = 10;
        float prevY = 0.0f, prevA = 0.0f;
        const float farTiles = uTop / std::max(1.0f, tilePxFlat);
        for (int i = 0; i <= strips; ++i) {
            // From the far edge of the flat picture (top) to the haze's start, in tiles ahead of the focus.
            const float tiles = farTiles + (atmo.fogStartTiles - farTiles) * static_cast<float>(i) / strips;
            float sx = 0.0f, sy = 0.0f;
            proj.projectCamera(0.0f, -tiles * tilePxFlat, sx, sy);
            const float a = fogAlphaAt(atmo, tiles);
            if (i == 0) {
                // Above the far edge (where the sky ends) the haze is as strong as at the edge.
                gradient(0.0f, sy, fcol(atmo.fog, 0.0f), fcol(atmo.fog, a));
            } else {
                gradient(prevY, sy, fcol(atmo.fog, prevA), fcol(atmo.fog, a));
            }
            prevY = sy;
            prevA = a;
        }
    }

    drawMapMotes(renderer, map, W, H, nowMs, scale);
    drawSunbeams(renderer, map, W, H, nowMs, daylight, extras.reducedMotion);
    drawForegroundParallaxMotes(renderer, map, camX, camY, W, H, nowMs, daylight, extras.reducedMotion);
    drawDioramaFocus(renderer, map, W, H);
    drawGrade(renderer, gradeStyleFrom(map.grade, map.gradeKeyHex, map.gradeShadowHex, map.gradeStrength, map.gradeLightFrom,
                                       map.gradeVignette), W, H);

    // Text and markers stand upright over the tilted world instead of lying on it.
    const float pScale = scale;
    const float pCamX = camX, pCamY = camY;
    drawFloatingTexts(renderer, map, spriteProfile, extras, [&](float wx, float wy, float& sx, float& sy, float& k) {
        const float fx = (wx - pCamX) * pScale;
        const float fy = (wy - pCamY) * pScale;
        proj.project(fx, fy, sx, sy);
        k = proj.scaleAt(fx, fy) * pScale;
    });
    drawReadyBubbles(renderer, map, extras, nowMs, [&](float wx, float wy, float& sx, float& sy, float& k) {
        const float fx = (wx - pCamX) * pScale;
        const float fy = (wy - pCamY) * pScale;
        proj.project(fx, fy, sx, sy);
        k = proj.scaleAt(fx, fy) * pScale;
    });
    if (extras.questGuides && !extras.questGuides->empty()) {
        const float playerPx = extras.hasFocusEntity ? (extras.focusTileX + 0.5f) * ts : (camCenterTileX + 0.5f) * ts;
        const float playerPy = extras.hasFocusEntity ? (extras.focusTileY + 0.5f) * ts : (camCenterTileY + 0.5f) * ts;
        drawQuestGuides(renderer, map, extras, W, H, playerPx, playerPy, ts, nowMs, [&](float wx, float wy, float& sx, float& sy) {
            proj.project((wx - pCamX) * pScale, (wy - pCamY) * pScale, sx, sy);
        });
    }
    if (!map.moral.empty() && map.moral != "SAFE_ZONE") {
        const float focusPx = extras.hasFocusEntity ? (extras.focusTileX + 0.5f) * ts : (camCenterTileX + 0.5f) * ts;
        const float focusPy = extras.hasFocusEntity ? (extras.focusTileY + 0.5f) * ts : (camCenterTileY + 0.5f) * ts;
        drawWarpMarkers(renderer, map, extras, focusPx, focusPy, ts, nowMs, [&](float wx, float wy, float& sx, float& sy) {
            proj.project((wx - pCamX) * pScale, (wy - pCamY) * pScale, sx, sy);
        });
    }
    standingMap_ = nullptr;
}

bool MapRenderer::tiltedScreenToWorld(float sx, float sy, float& worldX, float& worldY) const {
    if (!lastTilted_) return false;
    float fx = 0.0f, fy = 0.0f;
    if (!lastProj_.unproject(sx, sy, fx, fy)) return false;
    worldX = fx / lastScale_ + lastCamX_;
    worldY = fy / lastScale_ + lastCamY_;
    return true;
}

bool MapRenderer::worldToScreen(float worldX, float worldY, float& outSx, float& outSy, float& outScale) const {
    if (lastTilted_) {
        const float fx = (worldX - lastCamX_) * lastScale_;
        const float fy = (worldY - lastCamY_) * lastScale_;
        lastProj_.project(fx, fy, outSx, outSy);
        outScale = lastProj_.scaleAt(fx, fy) * lastScale_;
        return outScale > 0.05f;
    }
    outSx = (worldX - lastFlatCamX_) * lastFlatScale_;
    outSy = (worldY - lastFlatCamY_) * lastFlatScale_;
    outScale = lastFlatScale_;
    return outScale > 0.05f;
}

SDL_Texture* MapRenderer::ensureTarget(SDL_Renderer* renderer, SDL_Texture*& tex, int w, int h) {
    if (tex) {
        float tw = 0.0f, th = 0.0f;
        SDL_GetTextureSize(tex, &tw, &th);
        if (static_cast<int>(tw) == w && static_cast<int>(th) == h) return tex;
        SDL_DestroyTexture(tex);
        tex = nullptr;
    }
    tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (tex) {
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
    }
    return tex;
}

void MapRenderer::drawCastShadows(SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj,
                                  float camX, float camY, float scale, int fw, int fh, std::uint64_t nowMs) {
    const bool hasGradeShadows = map.grade && map.gradeShadows > 0.0f;
    const GradeStyle g = gradeStyleFrom(true, map.gradeKeyHex, map.gradeShadowHex, map.gradeStrength, map.gradeLightFrom,
                                        map.gradeVignette);
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    // Cells of the flat picture, with a margin for shadows reaching in from just outside it.
    const int reach = 1 + static_cast<int>(std::ceil(map.gradeShadowLength * 3.0f));
    const int x0 = std::max(0, static_cast<int>(std::floor(camX / ts)) - reach);
    const int y0 = std::max(0, static_cast<int>(std::floor(camY / ts)) - reach);
    const int x1 = std::min(map.width - 1, static_cast<int>(std::ceil((camX + fw / scale) / ts)) + reach);
    const int y1 = std::min(map.height - 1, static_cast<int>(std::ceil((camY + fh / scale) / ts)) + reach);
    const float alpha = hasGradeShadows ? (0.14f + 0.42f * map.gradeShadows) : 0.36f;
    const float shR = (static_cast<float>(g.sr) / 255.0f) * 0.22f;
    const float shG = (static_cast<float>(g.sg) / 255.0f) * 0.22f;
    const float shB = (static_cast<float>(g.sb) / 255.0f) * 0.28f;
    const int quad[6] = {0, 1, 2, 0, 2, 3};
    auto toScreen = [&](float wx, float wy, SDL_FPoint& out) { proj.project((wx - camX) * scale, (wy - camY) * scale, out.x, out.y); };
    static constexpr world::MapLayer kMask[] = {world::MapLayer::MASK_1, world::MapLayer::MASK_2};
    static constexpr world::MapLayer kFringe[] = {world::MapLayer::FRINGE_1, world::MapLayer::FRINGE_2};
    static constexpr world::MapLayer kGround[] = {world::MapLayer::GROUND};
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const std::uint8_t f = standing_.flagsAt(x, y);
            if (!(f & (StandingProps::kMaskStands | StandingProps::kFringeStands | StandingProps::kWallFace | StandingProps::kElevatedDeck))) continue;
            const int anchor = standing_.anchorAt(x, y);
            if (anchor < 0) continue;
            const auto* cell = map.cellAt(x, y);
            if (!cell) continue;
            if (hasGradeShadows && (f & StandingProps::kElevatedDeck)) {
                const auto& opt = cell->layers[static_cast<int>(world::MapLayer::FRINGE_1)];
                if (opt.has_value()) {
                    SDL_FRect src{};
                    SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
                    if (tex) {
                        float tw = 1.0f, th = 1.0f;
                        SDL_GetTextureSize(tex, &tw, &th);
                        const float offX = -g.lx * ts * 0.35f;
                        const float offY = -g.ly * ts * 0.35f;
                        const float wx0 = x * ts + offX, wx1 = (x + 1) * ts + offX;
                        const float wy0 = y * ts + offY, wy1 = (y + 1) * ts + offY;
                        const float qx[4] = {wx0, wx1, wx1, wx0};
                        const float qy[4] = {wy0, wy0, wy1, wy1};
                        const float us[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
                        const float vs[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
                        SDL_Vertex dv[4]{};
                        for (int k = 0; k < 4; ++k) {
                            toScreen(qx[k], qy[k], dv[k].position);
                            dv[k].color = SDL_FColor{shR, shG, shB, alpha * 0.55f};
                            dv[k].tex_coord = SDL_FPoint{us[k] / tw, vs[k] / th};
                        }
                        SDL_RenderGeometry(renderer, tex, dv, 4, quad, 6);
                    }
                }
            }
            // Ground contact shadow strip along the south base of raised solid platform walls
            if ((f & StandingProps::kElevatedDeck) && !(cell->isZGateway && cell->zGatewayTarget >= 1) && cell->isBlockedAtZ(0)) {
                const auto& gTile = cell->layers[static_cast<int>(world::MapLayer::GROUND)];
                const bool isWaterUnder = gTile.has_value() && gTile->animationFrames > 1;
                if (!isWaterUnder && (y + 1 >= map.height || !(standing_.flagsAt(x, y + 1) & StandingProps::kElevatedDeck))) {
                    SDL_FPoint pL{}, pR{};
                    toScreen(x * ts, (y + 1) * ts, pL);
                    toScreen((x + 1) * ts, (y + 1) * ts, pR);
                    const float k = proj.scaleAt(((x + 0.5f) * ts - camX) * scale, ((y + 1) * ts - camY) * scale) * scale;
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    SDL_SetRenderDrawColor(renderer, 10, 14, 22, static_cast<Uint8>(std::clamp(alpha * 0.95f, 0.0f, 1.0f) * 255.0f));
                    SDL_FRect strip{pL.x, pL.y - 1.5f * k, std::max(1.0f, pR.x - pL.x), 7.5f * k};
                    SDL_RenderFillRect(renderer, &strip);
                } else if (isWaterUnder) {
                    // Arch-shaped water shadow beneath elevated canal bridges to sell vertical clearance for boats
                    SDL_FPoint p0{}, p1{}, p2{}, p3{};
                    toScreen(x * ts, y * ts, p0);
                    toScreen((x + 1) * ts, y * ts, p1);
                    toScreen((x + 1) * ts, (y + 1) * ts, p2);
                    toScreen(x * ts, (y + 1) * ts, p3);
                    const float shA = std::clamp(alpha * 0.52f, 0.0f, 0.65f);
                    const SDL_FColor cDark{0.03f, 0.06f, 0.12f, shA};
                    SDL_Vertex sv[4]{
                        {p0, cDark, {0.0f, 0.0f}},
                        {p1, cDark, {0.0f, 0.0f}},
                        {p2, cDark, {0.0f, 0.0f}},
                        {p3, cDark, {0.0f, 0.0f}},
                    };
                    SDL_RenderGeometry(renderer, nullptr, sv, 4, quad, 6);
                    if (y + 1 >= map.height || !(standing_.flagsAt(x, y + 1) & StandingProps::kElevatedDeck)) {
                        const float k = proj.scaleAt(((x + 0.5f) * ts - camX) * scale, ((y + 1) * ts - camY) * scale) * scale;
                        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                        SDL_SetRenderDrawColor(renderer, 8, 16, 30, static_cast<Uint8>(shA * 255.0f));
                        SDL_FRect archDrop{p3.x, p3.y - 1.0f * k, std::max(1.0f, p2.x - p3.x), 6.0f * k};
                        SDL_RenderFillRect(renderer, &archDrop);
                    }
                }
            }
            if (!(f & (StandingProps::kMaskStands | StandingProps::kFringeStands | StandingProps::kWallFace))) continue;
            const float groundY = static_cast<float>(anchor + 1) * ts;
            if (hasGradeShadows) {
                const float bottom = static_cast<float>(anchor - y) * ts;
                const ShadowQuad q = castShadowQuad(g, map.gradeShadowLength, x * ts, (x + 1) * ts, groundY, bottom, bottom + ts);
                SDL_Vertex v[4]{};
                for (int k = 0; k < 4; ++k) toScreen(q.x[k], q.y[k], v[k].position);
                auto shade = [&](const world::MapLayer* layers, int count, float alphaScale = 1.0f) {
                    for (int i = 0; i < count; ++i) {
                        const auto& opt = cell->layers[static_cast<int>(layers[i])];
                        if (!opt.has_value()) continue;
                        SDL_FRect src{};
                        SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
                        if (!tex) continue;
                        float tw = 1.0f, th = 1.0f;
                        SDL_GetTextureSize(tex, &tw, &th);
                        const float us[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
                        const float vs[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
                        for (int k = 0; k < 4; ++k) {
                            v[k].color = SDL_FColor{shR, shG, shB, alpha * alphaScale};
                            v[k].tex_coord = SDL_FPoint{us[k] / tw, vs[k] / th};
                        }
                        SDL_RenderGeometry(renderer, tex, v, 4, quad, 6);
                    }
                };
                if ((f & StandingProps::kWallFace) && !(f & StandingProps::kFringeStands)) shade(kGround, 1, 0.75f);
                if (f & StandingProps::kMaskStands) shade(kMask, 2);
                if (f & StandingProps::kFringeStands) shade(kFringe, 2);
            }
            // A soft contact shadow where a prop meets the ground.
            if ((f & StandingProps::kMaskStands) && anchor == y && shadowTexture_) {
                SDL_FPoint c{};
                toScreen((x + 0.5f) * ts, groundY - ts * 0.12f, c);
                const float k = proj.scaleAt(((x + 0.5f) * ts - camX) * scale, (groundY - camY) * scale) * scale;
                const SDL_FRect dst{c.x - ts * 0.62f * k, c.y - ts * 0.2f * k, ts * 1.24f * k, ts * 0.4f * k};
                SDL_SetTextureAlphaMod(shadowTexture_, static_cast<Uint8>(std::clamp(alpha * 1.4f, 0.0f, 1.0f) * 255.0f));
                SDL_RenderTexture(renderer, shadowTexture_, nullptr, &dst);
                SDL_SetTextureAlphaMod(shadowTexture_, 255);
            }
        }
    }
}

void MapRenderer::drawSunbeams(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    float w,
    float h,
    std::uint64_t nowMs,
    float daylight,
    bool reducedMotion
) const {
    if (w <= 0.0f || h <= 0.0f) return;
    const float tSec = reducedMotion ? 0.0f : static_cast<float>(nowMs) * 0.001f;
    const bool warm = isWarmGrade(map);
    const float rCol = warm ? 1.0f : 0.36f;
    const float gCol = warm ? 0.84f : 0.86f;
    const float bCol = warm ? 0.55f : 1.0f;
    const float dir = (map.gradeLightFrom.find("east") != std::string::npos || map.gradeLightFrom == "right") ? -1.0f : 1.0f;
    const float nightScale = 0.55f + 0.45f * std::clamp(daylight, 0.0f, 1.0f);
    const float baseAlpha = (warm ? 0.048f : 0.036f) * nightScale;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    static constexpr int kQuad[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 5; ++i) {
        const float fi = static_cast<float>(i);
        const float pulse = 0.72f + 0.28f * std::sin(tSec * 0.45f + fi * 1.4f);
        const float a = baseAlpha * pulse;
        const float topX = w * (0.08f + fi * 0.21f) + std::sin(tSec * 0.18f + fi) * 14.0f;
        const float topW = w * (0.06f + 0.025f * (i % 2));
        const float slant = h * 0.32f * dir;
        const float botW = topW * 1.65f;
        const SDL_FColor topC{rCol, gCol, bCol, a};
        const SDL_FColor botC{rCol, gCol, bCol, 0.0f};
        SDL_Vertex v[4]{};
        v[0].position = {topX, -8.0f};
        v[0].color = topC;
        v[1].position = {topX + topW, -8.0f};
        v[1].color = topC;
        v[2].position = {topX + slant + botW, h * 0.86f};
        v[2].color = botC;
        v[3].position = {topX + slant, h * 0.86f};
        v[3].color = botC;
        SDL_RenderGeometry(renderer, nullptr, v, 4, kQuad, 6);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
}

void MapRenderer::drawDioramaFocus(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    float w,
    float h
) const {
    if (w <= 0.0f || h <= 0.0f) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    static constexpr int kQuad[6] = {0, 1, 2, 0, 2, 3};
    const bool warm = isWarmGrade(map);
    const float vr = warm ? 0.06f : 0.03f;
    const float vg = warm ? 0.05f : 0.05f;
    const float vb = warm ? 0.10f : 0.11f;

    // Subtle near-foreground bottom tilt-shift veil (keeps center razor-sharp)
    const float bandTop = h * 0.86f;
    const SDL_FColor clearC{vr, vg, vb, 0.0f};
    const SDL_FColor edgeC{vr, vg, vb, 0.24f};
    SDL_Vertex bv[4]{};
    bv[0].position = {0.0f, bandTop};
    bv[0].color = clearC;
    bv[1].position = {w, bandTop};
    bv[1].color = clearC;
    bv[2].position = {w, h};
    bv[2].color = edgeC;
    bv[3].position = {0.0f, h};
    bv[3].color = edgeC;
    SDL_RenderGeometry(renderer, nullptr, bv, 4, kQuad, 6);

    // Soft top edge framing veil
    const SDL_FColor topEdgeC{vr, vg, vb, 0.16f};
    SDL_Vertex tv[4]{};
    tv[0].position = {0.0f, 0.0f};
    tv[0].color = topEdgeC;
    tv[1].position = {w, 0.0f};
    tv[1].color = topEdgeC;
    tv[2].position = {w, h * 0.08f};
    tv[2].color = clearC;
    tv[3].position = {0.0f, h * 0.08f};
    tv[3].color = clearC;
    SDL_RenderGeometry(renderer, nullptr, tv, 4, kQuad, 6);
}

void MapRenderer::drawForegroundParallaxMotes(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    float camX,
    float camY,
    float w,
    float h,
    std::uint64_t nowMs,
    float daylight,
    bool reducedMotion
) const {
    if (w <= 0.0f || h <= 0.0f) return;
    const float tSec = reducedMotion ? 0.0f : static_cast<float>(nowMs) * 0.001f;
    const bool warm = isWarmGrade(map);
    const Uint8 mr = warm ? 255 : 105;
    const Uint8 mg = warm ? 218 : 235;
    const Uint8 mb = warm ? 142 : 255;

    if (glowTexture_) {
        SDL_SetTextureColorMod(glowTexture_, mr, mg, mb);
        SDL_SetTextureBlendMode(glowTexture_, SDL_BLENDMODE_ADD);
    } else {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    }

    const float spanX = w + 120.0f;
    const float spanY = h + 120.0f;
    for (int i = 0; i < 18; ++i) {
        const unsigned seed = static_cast<unsigned>(i * 2654435761u);
        const float baseX = static_cast<float>(seed % 1000u) * 0.001f * spanX;
        const float baseY = static_cast<float>((seed >> 10) % 1000u) * 0.001f * spanY;
        const float speed = 7.0f + static_cast<float>(i % 5) * 2.5f;
        const float px = std::fmod(baseX - camX * 1.18f + tSec * speed + spanX * 4.0f, spanX) - 60.0f;
        const float py = std::fmod(baseY - camY * 1.18f - tSec * (speed * 0.55f) + spanY * 4.0f, spanY) - 60.0f;
        const float pulse = 0.55f + 0.45f * std::sin(tSec * 1.8f + static_cast<float>(i));
        const float sz = (6.0f + static_cast<float>(i % 4) * 3.0f);
        const Uint8 a = static_cast<Uint8>(std::clamp((0.06f + 0.08f * daylight) * pulse * 255.0f, 8.0f, 44.0f));
        SDL_FRect dst{px - sz * 0.5f, py - sz * 0.5f, sz, sz};
        if (glowTexture_) {
            SDL_SetTextureAlphaMod(glowTexture_, a);
            SDL_RenderTexture(renderer, glowTexture_, nullptr, &dst);
        } else {
            SDL_SetRenderDrawColor(renderer, mr, mg, mb, a);
            SDL_RenderFillRect(renderer, &dst);
        }
    }
    if (glowTexture_) {
        SDL_SetTextureAlphaMod(glowTexture_, 255);
        SDL_SetTextureColorMod(glowTexture_, 255, 255, 255);
    } else {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    }
}

bool MapRenderer::drawMapMotes(SDL_Renderer* renderer, const world::MapDefinition& map, float w, float h, std::uint64_t nowMs,
                               float px) {
    const MoteStyle style = moteStyleFrom(map.motesStyle, map.motesColorHex, map.motesDensity);
    if (style.kind == MoteStyle::DEFAULT) return false;
    std::vector<MoteRect> motes;
    moteRects(style, w, h, nowMs, px, motes);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    for (const MoteRect& m : motes) {
        SDL_SetRenderDrawColor(renderer, style.r, style.g, style.b, static_cast<Uint8>(m.alpha * 255.0f));
        SDL_FRect r{std::round(m.x), std::round(m.y), m.w, m.h};
        SDL_RenderFillRect(renderer, &r);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    return true;
}

void MapRenderer::drawWarped(SDL_Renderer* renderer, SDL_Texture* texture, float w, float h, const TiltProjection& proj,
                             float farShade, float farDepth) {
    // Strips are dense where the plane is far (it changes fastest there); a homography is not affine, so many rows.
    const bool rotated = std::abs(proj.sinY) > 0.0001f || proj.cosY < 0.9999f;
    const int rows = rotated ? 48 : 64;
    const int cols = rotated ? 48 : 8;
    std::vector<SDL_Vertex> verts;
    verts.reserve(static_cast<std::size_t>((rows + 1) * (cols + 1)));
    for (int r = 0; r <= rows; ++r) {
        const float fy = h * static_cast<float>(r) / rows;
        for (int c = 0; c <= cols; ++c) {
            const float fx = w * static_cast<float>(c) / cols;
            SDL_Vertex v{};
            proj.project(fx, fy, v.position.x, v.position.y);
            const float depth = std::clamp(proj.depthAt(fx, fy) / std::max(1.0f, farDepth), 0.0f, 1.0f);
            const float shade = 1.0f - farShade * depth;
            v.color = SDL_FColor{shade, shade, shade, 1.0f};
            v.tex_coord = SDL_FPoint{fx / w, fy / h};
            verts.push_back(v);
        }
    }
    std::vector<int> idx;
    idx.reserve(static_cast<std::size_t>(rows * cols * 6));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            const int a = r * (cols + 1) + c;
            const int b = a + 1;
            const int d = a + (cols + 1);
            const int e = d + 1;
            idx.insert(idx.end(), {a, b, d, b, e, d});
        }
    }
    SDL_RenderGeometry(renderer, texture, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
}

void MapRenderer::renderFlat(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    const world::SpriteProfile& spriteProfile,
    float camCenterTileX,
    float camCenterTileY,
    const std::vector<RenderEntity>& entities,
    int screenWidth,
    int screenHeight,
    float zoomScale,
    std::uint64_t nowMs,
    float daylight,
    const RenderWorldExtras& extras,
    unsigned stages,
    const TiltProjection* proj,
    bool clampCamera,
    float* outCamX,
    float* outCamY
) {
    ensureShadowTexture(renderer);
    ensureTargetReticleTexture(renderer);
    ensureGlowTexture(renderer);
    const float scale = std::clamp(zoomScale, core::WorldZoom::MIN_SCALE, static_cast<float>(core::WorldZoom::MAX));
    const float ts = static_cast<float>(map.tileSize);
    const float viewWorldW = static_cast<float>(screenWidth) / scale;
    const float viewWorldH = static_cast<float>(screenHeight) / scale;

    float camX = (camCenterTileX + 0.5f) * ts - viewWorldW * 0.5f;
    float camY = (camCenterTileY + 0.5f) * ts - viewWorldH * 0.5f;
    const float padX = viewWorldW * 0.30f;
    const float padY = viewWorldH * 0.30f;
    float minCamX = -padX;
    float minCamY = -padY;
    float maxCamX = map.width * ts - viewWorldW + padX;
    float maxCamY = map.height * ts - viewWorldH + padY;
    if (extras.neighborMaps) {
        for (const auto& nb : *extras.neighborMaps) {
            if (!nb.map || nb.map->width <= 0 || nb.map->height <= 0) continue;
            if (nb.dx == 0 && nb.dy == 0) continue;
            if (nb.dx < 0) minCamX = std::min(minCamX, static_cast<float>(nb.dx) * ts - padX);
            if (nb.dx > 0) maxCamX = std::max(maxCamX, static_cast<float>(nb.dx + nb.map->width) * ts - viewWorldW + padX);
            if (nb.dy < 0) minCamY = std::min(minCamY, static_cast<float>(nb.dy) * ts - padY);
            if (nb.dy > 0) maxCamY = std::max(maxCamY, static_cast<float>(nb.dy + nb.map->height) * ts - viewWorldH + padY);
        }
    }
    if (clampCamera) {
        if (minCamX >= maxCamX) {
            camX = (map.width * ts - viewWorldW) * 0.5f;
        } else {
            camX = std::clamp(camX, minCamX, maxCamX);
        }
        if (minCamY >= maxCamY) {
            camY = (map.height * ts - viewWorldH) * 0.5f;
        } else {
            camY = std::clamp(camY, minCamY, maxCamY);
        }
    }
    camX = core::WorldZoom::snap(camX, scale);
    camY = core::WorldZoom::snap(camY, scale);
    if (!proj) {
        lastFlatCamX_ = camX;
        lastFlatCamY_ = camY;
        lastFlatScale_ = scale;
    }
    if (outCamX) *outCamX = camX;
    if (outCamY) *outCamY = camY;

    const int x0 = std::max(0, static_cast<int>(std::floor(camX / ts)) - 1);
    const int y0 = std::max(0, static_cast<int>(std::floor(camY / ts)) - 1);
    const int x1 = std::min(map.width - 1, static_cast<int>(std::ceil((camX + viewWorldW) / ts)) + 1);
    const int y1 = std::min(map.height - 1, static_cast<int>(std::ceil((camY + viewWorldH) / ts)) + 1);
    if (stages & kStageEntities) {
        updateTallGrassRustle(map, entities, nowMs);
    }

    // FRINGE_1 and FRINGE_2, this map's and its neighbours'. Flat: FRINGE_1 sits between zLevel==0 (under bridge)
    // and zLevel>=1 (over bridge), and FRINGE_2 sits over everyone. Tilted: standing props draw upright with characters.
    auto drawFringeLayer = [&](world::MapLayer fl) {
        const bool fade = extras.hasFocusEntity && standingMap_ == nullptr &&
            (fl != world::MapLayer::FRINGE_1 || extras.focusZLevel == 0);
        drawLayerPass(renderer, map, fl, x0, x1, y0, y1, camX, camY, scale, nowMs,
                      fade, extras.focusTileX, extras.focusTileY);

        if (extras.neighborMaps) {
            for (const auto& nb : *extras.neighborMaps) {
                if (!nb.map || nb.map->width <= 0 || nb.map->height <= 0) continue;
                if (nb.dx == 0 && nb.dy == 0) continue;
                const float nts = static_cast<float>(std::max(1, nb.map->tileSize));
                const float nbCamX = camX - static_cast<float>(nb.dx) * ts;
                const float nbCamY = camY - static_cast<float>(nb.dy) * ts;
                const int nx0 = std::max(0, static_cast<int>(std::floor(nbCamX / nts)) - 1);
                const int ny0 = std::max(0, static_cast<int>(std::floor(nbCamY / nts)) - 1);
                const int nx1 = std::min(nb.map->width - 1, static_cast<int>(std::ceil((nbCamX + viewWorldW) / nts)) + 1);
                const int ny1 = std::min(nb.map->height - 1, static_cast<int>(std::ceil((nbCamY + viewWorldH) / nts)) + 1);
                if (nx0 <= nx1 && ny0 <= ny1) {
                    drawLayerPass(renderer, *nb.map, fl, nx0, nx1, ny0, ny1, nbCamX, nbCamY, scale, nowMs);
                }
            }
        }
    };
    auto drawFringe = [&]() {
        drawFringeLayer(world::MapLayer::FRINGE_1);
        drawFringeLayer(world::MapLayer::FRINGE_2);
    };

    if (stages & kStageGround) {
    if (extras.neighborMaps) {
        for (const auto& nb : *extras.neighborMaps) {
            if (!nb.map || nb.map->width <= 0 || nb.map->height <= 0) continue;
            if (nb.dx == 0 && nb.dy == 0) continue;
            const float nts = static_cast<float>(std::max(1, nb.map->tileSize));
            const float nbCamX = camX - static_cast<float>(nb.dx) * ts;
            const float nbCamY = camY - static_cast<float>(nb.dy) * ts;
            const int nx0 = std::max(0, static_cast<int>(std::floor(nbCamX / nts)) - 1);
            const int ny0 = std::max(0, static_cast<int>(std::floor(nbCamY / nts)) - 1);
            const int nx1 = std::min(nb.map->width - 1, static_cast<int>(std::ceil((nbCamX + viewWorldW) / nts)) + 1);
            const int ny1 = std::min(nb.map->height - 1, static_cast<int>(std::ceil((nbCamY + viewWorldH) / nts)) + 1);
            if (nx0 <= nx1 && ny0 <= ny1) {
                drawLayerPass(renderer, *nb.map, world::MapLayer::GROUND, nx0, nx1, ny0, ny1, nbCamX, nbCamY, scale, nowMs);
                drawLayerPass(renderer, *nb.map, world::MapLayer::MASK_1, nx0, nx1, ny0, ny1, nbCamX, nbCamY, scale, nowMs);
                drawLayerPass(renderer, *nb.map, world::MapLayer::MASK_2, nx0, nx1, ny0, ny1, nbCamX, nbCamY, scale, nowMs);
            }
        }
    }

    drawLayerPass(renderer, map, world::MapLayer::GROUND, x0, x1, y0, y1, camX, camY, scale, nowMs);
    drawLayerPass(renderer, map, world::MapLayer::MASK_1, x0, x1, y0, y1, camX, camY, scale, nowMs);
    drawLayerPass(renderer, map, world::MapLayer::MASK_2, x0, x1, y0, y1, camX, camY, scale, nowMs);
    // Back row of tall grass blades and shallow water ground shimmer (behind characters' feet).
    for (int gy = y0; gy <= y1; ++gy) {
        for (int gx = x0; gx <= x1; ++gx) {
            if (const auto* cell = map.cellAt(gx, gy)) {
                if (cell->isShallowWater) {
                    drawShallowWaterSurface(renderer, *cell, gx, gy, 0, camX, camY, scale, ts, nowMs, extras.reducedMotion, nullptr);
                }
                if (cell->isTallGrass) {
                    drawTallGrassBlades(renderer, *cell, gx, gy, 0, camX, camY, scale, ts, nowMs, extras.reducedMotion, nullptr);
                }
            }
        }
    }
    if (standingMap_ == &map) drawFringeLayer(world::MapLayer::FRINGE_1);

    // A floating island's underside, hanging below its near (south) edge when tilted: soil over rock, narrowing to a
    // ragged point, darker toward the bottom.
    if (map.island && standingMap_ == &map) {
        Uint8 sr = 107, sg = 74, sb = 46, rr = 74, rg = 68, rb = 88;
        parseHexRgb(map.islandSoilHex, sr, sg, sb);
        parseHexRgb(map.islandRockHex, rr, rg, rb);
        const float edgeY = static_cast<float>(map.height) * ts;
        const float maxDepth = static_cast<float>(map.islandDepthTiles) * ts;
        const float colW = 8.0f;
        const int cols = std::max(1, static_cast<int>(std::ceil(static_cast<float>(map.width) * ts / colW)));
        auto c = [](float r, float g, float b, float k) { return SDL_FColor{r * k / 255.0f, g * k / 255.0f, b * k / 255.0f, 1.0f}; };
        std::vector<SDL_Vertex> verts;
        std::vector<int> idx;
        verts.reserve(static_cast<std::size_t>(cols) * 8);
        idx.reserve(static_cast<std::size_t>(cols) * 12);
        auto quad = [&](float x0, float x1, float y0l, float y0r, float y1l, float y1r, SDL_FColor top, SDL_FColor bottom) {
            const int b = static_cast<int>(verts.size());
            verts.push_back(SDL_Vertex{SDL_FPoint{(x0 - camX) * scale, (y0l - camY) * scale}, top, SDL_FPoint{0, 0}});
            verts.push_back(SDL_Vertex{SDL_FPoint{(x1 - camX) * scale, (y0r - camY) * scale}, top, SDL_FPoint{0, 0}});
            verts.push_back(SDL_Vertex{SDL_FPoint{(x1 - camX) * scale, (y1r - camY) * scale}, bottom, SDL_FPoint{0, 0}});
            verts.push_back(SDL_Vertex{SDL_FPoint{(x0 - camX) * scale, (y1l - camY) * scale}, bottom, SDL_FPoint{0, 0}});
            for (int q : {0, 1, 2, 0, 2, 3}) idx.push_back(b + q);
        };
        for (int col = 0; col < cols; ++col) {
            const float x0 = static_cast<float>(col) * colW;
            const float x1 = std::min(static_cast<float>(map.width) * ts, x0 + colW);
            if (x1 < camX - colW || x0 > camX + viewWorldW + colW) continue;
            const float dl = islandDepthAt(col, cols, maxDepth);
            const float dr = islandDepthAt(col + 1, cols, maxDepth);
            const float sl = std::min(dl, ts * 0.6f), sr2 = std::min(dr, ts * 0.6f); // the soil band
            quad(x0, x1, edgeY, edgeY, edgeY + sl, edgeY + sr2, c(sr, sg, sb, 0.95f), c(sr, sg, sb, 0.7f));
            quad(x0, x1, edgeY + sl, edgeY + sr2, edgeY + dl, edgeY + dr, c(rr, rg, rb, 0.9f), c(rr, rg, rb, 0.4f));
        }
        if (!verts.empty()) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
        }
    }

    // Auras: glyph rings and halos on the ground under landmark NPCs (they lean back with the ground when tilted).
    {
        ensureGlowTexture(renderer);
        std::vector<AuraSegment> segs;
        for (const RenderEntity& e : entities) {
            if (e.aura.kind == AuraStyle::NONE) continue;
            const float cx = (e.tileX + 0.5f) * ts, cy = (e.tileY + 0.75f) * ts;
            if (cx + e.aura.radius < camX || cx - e.aura.radius > camX + viewWorldW ||
                cy + e.aura.radius < camY || cy - e.aura.radius > camY + viewWorldH) continue;
            if (glowTexture_ && (e.aura.kind == AuraStyle::GLYPH_RINGS || e.aura.kind == AuraStyle::PORTAL_GATE)) {
                const float pulse = 0.85f + 0.15f * std::sin(static_cast<float>(nowMs) * 0.003f);
                const float rad = e.aura.radius * (e.aura.kind == AuraStyle::PORTAL_GATE ? 2.1f : 1.45f) * scale * pulse;
                const float gx = (cx - camX) * scale;
                const float gy = (cy - camY) * scale;
                SDL_SetTextureColorMod(glowTexture_, e.aura.r, e.aura.g, e.aura.b);
                SDL_SetTextureAlphaMod(glowTexture_, e.aura.kind == AuraStyle::PORTAL_GATE ? 130 : 80);
                SDL_FRect gDst{gx - rad, gy - rad * 0.75f, rad * 2.0f, rad * 1.5f};
                SDL_RenderTexture(renderer, glowTexture_, nullptr, &gDst);
                SDL_SetTextureColorMod(glowTexture_, 255, 255, 255);
                SDL_SetTextureAlphaMod(glowTexture_, 255);
            }
            if (e.aura.kind == AuraStyle::PORTAL_GATE) {
                AuraStyle groundHalo = e.aura;
                groundHalo.kind = AuraStyle::HALO;
                segs.clear();
                auraSegments(groundHalo, cx, cy, nowMs, segs);
                drawAuraSegments(renderer, groundHalo, segs, camX, camY, scale, std::max(1.0f, scale * 0.9f));
                continue;
            }
            segs.clear();
            auraSegments(e.aura, cx, cy, nowMs, segs);
            drawAuraSegments(renderer, e.aura, segs, camX, camY, scale, std::max(1.0f, scale * 0.9f));
        }
    }

    // Boss telegraphs (terminal-style circular danger zones with scanline fill, expanding inner ring & corner brackets)
    if (extras.bossTelegraphs && !extras.bossTelegraphs->empty()) {
        for (const auto& bt : *extras.bossTelegraphs) {
            const float progress = std::clamp(bt.ageSec / std::max(0.05f, bt.durationSec), 0.0f, 1.0f);
            const float cx = ((static_cast<float>(bt.centerX) + 0.5f) * ts - camX) * scale;
            const float cy = ((static_cast<float>(bt.centerY) + 0.5f) * ts - camY) * scale;
            const float outerR = (static_cast<float>(bt.radius) + 0.5f) * ts * scale;
            const bool imminent = progress >= 0.85f;
            const float flash = imminent ? (0.5f + 0.5f * std::sin(progress * 60.0f)) : 0.0f;

            constexpr int kSegs = 24;
            std::vector<SDL_Vertex> fVerts;
            std::vector<int> fIdx;
            fVerts.reserve(kSegs + 2);
            fIdx.reserve(kSegs * 3);
            const SDL_FColor centerC = extras.colorblindPalette
                ? SDL_FColor{0.95f, 0.56f, 0.08f, 0.16f + 0.10f * flash}
                : SDL_FColor{0.92f, 0.15f + 0.3f * flash, 0.15f + 0.3f * flash, 0.14f + 0.10f * flash};
            const SDL_FColor edgeC = extras.colorblindPalette
                ? SDL_FColor{1.0f, 0.65f, 0.12f, 0.30f + 0.18f * flash}
                : SDL_FColor{0.96f, 0.22f + 0.35f * flash, 0.20f + 0.35f * flash, 0.28f + 0.18f * flash};
            fVerts.push_back(SDL_Vertex{{cx, cy}, centerC, {0, 0}});
            for (int i = 0; i <= kSegs; ++i) {
                const float a = static_cast<float>(i) * 6.2831853f / kSegs;
                fVerts.push_back(SDL_Vertex{{cx + std::cos(a) * outerR, cy + std::sin(a) * outerR}, edgeC, {0, 0}});
                if (i > 0) fIdx.insert(fIdx.end(), {0, i, i + 1});
            }
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_RenderGeometry(renderer, nullptr, fVerts.data(), static_cast<int>(fVerts.size()), fIdx.data(), static_cast<int>(fIdx.size()));

            // Expanding inner charge ring + outer rim (additive)
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            auto drawRingQuads = [&](float r, float halfW, const SDL_FColor& col) {
                if (r <= 1.0f) return;
                std::vector<SDL_Vertex> rVerts;
                std::vector<int> rIdx;
                rVerts.reserve((kSegs + 1) * 2);
                rIdx.reserve(kSegs * 6);
                const float rIn = std::max(0.5f, r - halfW);
                const float rOut = r + halfW;
                for (int i = 0; i <= kSegs; ++i) {
                    const float a = static_cast<float>(i) * 6.2831853f / kSegs;
                    const float ca = std::cos(a), sa = std::sin(a);
                    rVerts.push_back(SDL_Vertex{{cx + ca * rOut, cy + sa * rOut}, col, {0, 0}});
                    rVerts.push_back(SDL_Vertex{{cx + ca * rIn, cy + sa * rIn}, col, {0, 0}});
                    if (i > 0) {
                        const int b = (i - 1) * 2;
                        rIdx.insert(rIdx.end(), {b, b + 2, b + 3, b, b + 3, b + 1});
                    }
                }
                SDL_RenderGeometry(renderer, nullptr, rVerts.data(), static_cast<int>(rVerts.size()), rIdx.data(), static_cast<int>(rIdx.size()));
            };
            const SDL_FColor outerRingC = extras.colorblindPalette
                ? SDL_FColor{1.0f, 0.72f, 0.18f, 0.85f}
                : SDL_FColor{1.0f, 0.35f + 0.5f * flash, 0.3f + 0.5f * flash, 0.78f};
            const SDL_FColor innerRingC = extras.colorblindPalette
                ? SDL_FColor{1.0f, 0.84f, 0.32f, 0.90f}
                : SDL_FColor{1.0f, 0.55f + 0.45f * flash, 0.45f + 0.55f * flash, 0.85f};
            drawRingQuads(outerR, 1.5f * scale, outerRingC);
            drawRingQuads(outerR * progress, 2.0f * scale, innerRingC);
            if (extras.colorblindPalette) {
                const float diag = outerR * 0.7071f;
                SDL_SetRenderDrawColor(renderer, 255, 215, 95, static_cast<Uint8>(175.0f + 65.0f * flash));
                SDL_RenderLine(renderer, cx - diag, cy - diag, cx + diag, cy + diag);
                SDL_RenderLine(renderer, cx - diag, cy + diag, cx + diag, cy - diag);
            }

            // Terminal corner brackets around the danger bounding box
            const float bx = cx - outerR, by = cy - outerR, side = outerR * 2.0f;
            const float arm = std::min(12.0f * scale, outerR * 0.35f);
            const float thk = std::max(1.5f, 1.5f * scale);
            SDL_SetRenderDrawColor(renderer, 255, static_cast<Uint8>(110 + 135 * flash), static_cast<Uint8>(95 + 145 * flash), 210);
            SDL_FRect br[8] = {
                {bx, by, arm, thk}, {bx, by, thk, arm},
                {bx + side - arm, by, arm, thk}, {bx + side - thk, by, thk, arm},
                {bx, by + side - thk, arm, thk}, {bx, by + side - arm, thk, arm},
                {bx + side - arm, by + side - thk, arm, thk}, {bx + side - thk, by + side - arm, thk, arm}
            };
            SDL_RenderFillRects(renderer, br, 8);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

            if (!bt.label.empty()) {
                drawMapText(renderer, extras.font, cx - outerR * 0.5f, cy - outerR + 6.0f * scale, bt.label, 255, 225, 215, 255);
            }
        }
    }

    // Resource nodes (subtle gatherable markers, including seamless neighbor maps)
    if (extras.resources && !extras.resources->empty()) {
        const int rx0 = static_cast<int>(std::floor(camX / ts)) - 1;
        const int ry0 = static_cast<int>(std::floor(camY / ts)) - 1;
        const int rx1 = static_cast<int>(std::ceil((camX + viewWorldW) / ts)) + 1;
        const int ry1 = static_cast<int>(std::ceil((camY + viewWorldH) / ts)) + 1;
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (const auto& [_, res] : *extras.resources) {
            if (res.tileX < rx0 || res.tileX > rx1 || res.tileY < ry0 || res.tileY > ry1) continue;
            const float rx = std::round((static_cast<float>(res.tileX) * ts - camX) * scale);
            const float ry = std::round((static_cast<float>(res.tileY) * ts - camY) * scale);
            const float rsz = ts * scale;
            SDL_FRect tileRect{rx + 2.0f, ry + 2.0f, rsz - 4.0f, rsz - 4.0f};
            if (res.depleted) {
                SDL_SetRenderDrawColor(renderer, 65, 70, 82, 110);
                SDL_RenderRect(renderer, &tileRect);
            } else {
                if (shadowTexture_) {
                    SDL_FRect rSh{rx + rsz * 0.14f, ry + rsz * 0.68f, rsz * 0.72f, rsz * 0.28f};
                    SDL_RenderTexture(renderer, shadowTexture_, nullptr, &rSh);
                }
                SDL_SetRenderDrawColor(renderer, 95, 225, 130, 145);
                SDL_RenderRect(renderer, &tileRect);
                SDL_FRect pip{rx + rsz * 0.5f - 3.0f * scale, ry + 2.0f * scale, 6.0f * scale, 3.0f * scale};
                SDL_SetRenderDrawColor(renderer, 145, 250, 165, 220);
                SDL_RenderFillRect(renderer, &pip);
            }
        }
    }

    // World objects (walls, chests, totems)
    if (extras.worldObjects && !extras.worldObjects->empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (extras.objectSprites) {
            for (const auto& [_, wo] : *extras.worldObjects) {
                const int rad = extras.objectSprites->claimRadiusOf(wo);
                if (rad <= 0) continue;
                if (wo.tileX + rad < x0 || wo.tileX - rad > x1 || wo.tileY + rad < y0 || wo.tileY - rad > y1) continue;
                const float rx = std::round((static_cast<float>(wo.tileX - rad) * ts - camX) * scale);
                const float ry = std::round((static_cast<float>(wo.tileY - rad) * ts - camY) * scale);
                const float rsz = static_cast<float>(rad * 2 + 1) * ts * scale;
                const SDL_FRect claimRect{rx, ry, rsz, rsz};
                SDL_SetRenderDrawColor(renderer, 250, 204, 21, 18);
                SDL_RenderFillRect(renderer, &claimRect);
                SDL_SetRenderDrawColor(renderer, 250, 204, 21, 140);
                SDL_RenderRect(renderer, &claimRect);
            }
        }
        for (const auto& [_, wo] : *extras.worldObjects) {
            if (wo.tileX < x0 || wo.tileX > x1 || wo.tileY < y0 || wo.tileY > y1) continue;
            const float wx = std::round((static_cast<float>(wo.tileX) * ts - camX) * scale);
            const float wy = std::round((static_cast<float>(wo.tileY) * ts - camY) * scale);
            const float wsz = ts * scale;
            // The kind's sprite and, on farm soil, the crop's current stage on top; the soil darkens while watered.
            bool drawn = false;
            if (extras.objectSprites) {
                const auto look = extras.objectSprites->lookOf(wo, extras.worldTick);
                const SDL_FRect baseDst{wx, wy, wsz, wsz};
                for (size_t li = 0; li < look.layers.size(); ++li) {
                    SDL_FRect src{};
                    SDL_Texture* tex = tileSource(look.layers[li], ts, nowMs, src);
                    if (!tex) continue;
                    SDL_FRect dst = baseDst;
                    if (li > 0 && !extras.reducedMotion) {
                        const float amp = (look.ready ? 1.5f : 1.15f) * scale;
                        dst.x += std::sin(static_cast<float>(nowMs) * 0.0028f +
                                          static_cast<float>(wo.tileX) * 0.9f +
                                          static_cast<float>(wo.tileY) * 0.6f) * amp;
                    }
                    const bool tint = li == 0 && look.watered;
                    if (tint) SDL_SetTextureColorMod(tex, 150, 128, 112);
                    SDL_RenderTexture(renderer, tex, &src, &dst);
                    if (tint) SDL_SetTextureColorMod(tex, 255, 255, 255);
                    drawn = true;
                }
            }
            if (drawn) continue;
            SDL_FRect box{wx + 3.0f, wy + 3.0f, wsz - 6.0f, wsz - 6.0f};
            SDL_SetRenderDrawColor(renderer, 74, 58, 42, 220);
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, 188, 152, 102, 240);
            SDL_RenderRect(renderer, &box);
            if (!wo.kind.empty()) {
                drawMapText(renderer, extras.font, wx + 6.0f, wy + 8.0f, wo.kind.substr(0, 4), 240, 230, 210, 255);
            }
        }
    }

    // Ground target tile highlight (warps cleanly with the ground plane under flat and tilted+yawed cameras).
    if (extras.showTileCursor && extras.cursorTileX >= x0 && extras.cursorTileX <= x1 &&
        extras.cursorTileY >= y0 && extras.cursorTileY <= y1) {
        const float cx = std::round((static_cast<float>(extras.cursorTileX) * ts - camX) * scale);
        const float cy = std::round((static_cast<float>(extras.cursorTileY) * ts - camY) * scale);
        const float csz = ts * scale;
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(nowMs) * 0.0065f);
        Uint8 cr = 74, cg = 222, cb = 128; // 0 = ready to till/plant (green)
        if (extras.cursorTone == 1) { cr = 96; cg = 165; cb = 250; }      // needs water (blue)
        else if (extras.cursorTone == 2) { cr = 250; cg = 204; cb = 21; } // ready / interactable (gold)
        else if (extras.cursorTone == 3) { cr = 248; cg = 113; cb = 113; }// blocked (coral)
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const SDL_FRect fill{cx + 1.0f, cy + 1.0f, std::max(1.0f, csz - 2.0f), std::max(1.0f, csz - 2.0f)};
        SDL_SetRenderDrawColor(renderer, cr, cg, cb, static_cast<Uint8>(38.0f + 26.0f * pulse));
        SDL_RenderFillRect(renderer, &fill);
        SDL_SetRenderDrawColor(renderer, cr, cg, cb, static_cast<Uint8>(195.0f + 50.0f * pulse));
        SDL_RenderRect(renderer, &fill);
        const SDL_FRect inner{cx + 2.0f, cy + 2.0f, std::max(1.0f, csz - 4.0f), std::max(1.0f, csz - 4.0f)};
        SDL_RenderRect(renderer, &inner);
        const float bl = std::max(4.0f, csz * 0.24f);
        SDL_SetRenderDrawColor(renderer, 255, 252, 235, 235);
        SDL_RenderLine(renderer, cx + 1.0f, cy + 1.0f, cx + bl, cy + 1.0f);
        SDL_RenderLine(renderer, cx + 1.0f, cy + 1.0f, cx + 1.0f, cy + bl);
        SDL_RenderLine(renderer, cx + csz - bl, cy + 1.0f, cx + csz - 1.0f, cy + 1.0f);
        SDL_RenderLine(renderer, cx + csz - 1.0f, cy + 1.0f, cx + csz - 1.0f, cy + bl);
        SDL_RenderLine(renderer, cx + 1.0f, cy + csz - 1.0f, cx + bl, cy + csz - 1.0f);
        SDL_RenderLine(renderer, cx + 1.0f, cy + csz - bl, cx + 1.0f, cy + csz - 1.0f);
        SDL_RenderLine(renderer, cx + csz - bl, cy + csz - 1.0f, cx + csz - 1.0f, cy + csz - 1.0f);
        SDL_RenderLine(renderer, cx + csz - 1.0f, cy + csz - bl, cx + csz - 1.0f, cy + csz - 1.0f);
    }

    } // ground stage

    auto drawEntitiesStage = [&](int minZ, int maxZ, bool includeCards) {
    float baseScaleX = 1.0f, baseScaleY = 1.0f;
    SDL_GetRenderScale(renderer, &baseScaleX, &baseScaleY);
    auto effectiveZ = [&](const RenderEntity& e) -> int {
        if (standingMap_ == &map) {
            const int tx = static_cast<int>(std::floor(e.tileX + 0.5f));
            const int ty = static_cast<int>(std::floor(e.tileY + 0.5f));
            const bool onDeck = (standing_.flagsAt(tx, ty) & StandingProps::kElevatedDeck) != 0;
            if (const auto* c = map.cellAt(tx, ty)) {
                if (onDeck && (c->isBlockedAtZ(0) || (c->isZGateway && c->zGatewayTarget >= 1))) {
                    return std::max(1, e.zLevel);
                }
                if (!onDeck && c->isZGateway && c->zGatewayTarget == 0) {
                    return 0;
                }
            }
        }
        return e.zLevel;
    };
    // Y-sort entities back-to-front by effective zLevel then tileY
    struct SortedEnt { const RenderEntity* e; int z; };
    std::vector<SortedEnt> sorted;
    sorted.reserve(entities.size());
    for (const auto& e : entities) {
        const int ez = effectiveZ(e);
        if (ez >= minZ && ez <= maxZ) sorted.push_back(SortedEnt{&e, ez});
    }
    const bool withCards = includeCards && proj && standingMap_ == &map;
    if (sorted.empty() && !withCards && minZ != 0) return;
    std::stable_sort(sorted.begin(), sorted.end(), [&](const SortedEnt& a, const SortedEnt& b) {
        if (a.z != b.z) return a.z < b.z;
        if (proj) {
            const float ay = proj->cameraYAt(((a.e->tileX + 0.5f) * ts - camX) * scale, ((a.e->tileY + 0.5f) * ts - camY) * scale);
            const float by = proj->cameraYAt(((b.e->tileX + 0.5f) * ts - camX) * scale, ((b.e->tileY + 0.5f) * ts - camY) * scale);
            return ay < by;
        }
        return a.e->tileY < b.e->tileY;
    });

    const float cw = static_cast<float>(spriteProfile.cellWidth);
    const float ch = static_cast<float>(spriteProfile.cellHeight);
    // Names and entity UI overlays (HP/cast bars, nameplates, quest badges, speech bubbles) are drawn after every
    // character and standing prop, in strict back-to-front order, so they never clip behind sprites or walls.
    struct PendingName { const RenderEntity* e; float cx; float y; float w; bool target; float fade; };
    struct PendingOverlay {
        const RenderEntity* e;
        float cx;
        float hpY;
        float castY;
        float questY;
        float bubbleY;
        float depthK;
        bool hasHp;
        bool hasCast;
        int nameIdx;
    };
    std::vector<PendingName> names;
    std::vector<PendingOverlay> overlays;
    // Tilted: the standing tiles in view (and some rows below it, since a tall prop rooted off screen still shows),
    // back to front, drawn between the characters by their ground line.
    std::vector<StandingCard> cards;
    std::size_t nextCard = 0;
    struct GrassCard { int tx; int ty; float camY; };
    std::vector<GrassCard> grassCards;
    std::size_t nextGrassCard = 0;
    int nextFlatGrassRow = y0;
    if (minZ == 0 && withCards) {
        for (int ty = y0; ty <= std::min(map.height - 1, y1 + 2); ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                if (const auto* cell = map.cellAt(tx, ty); cell && (cell->isTallGrass || cell->isShallowWater)) {
                    const float gCamY = proj->cameraYAt(((static_cast<float>(tx) + 0.5f) * ts - camX) * scale,
                                                        ((static_cast<float>(ty) + 0.80f) * ts - camY) * scale);
                    grassCards.push_back(GrassCard{tx, ty, gCamY});
                }
            }
        }
        std::stable_sort(grassCards.begin(), grassCards.end(), [](const GrassCard& a, const GrassCard& b) {
            return a.camY < b.camY;
        });
    }
    auto flushFlatGrassUntil = [&](int exclusiveRow) {
        while (nextFlatGrassRow < exclusiveRow && nextFlatGrassRow <= y1) {
            for (int gx = x0; gx <= x1; ++gx) {
                if (const auto* cell = map.cellAt(gx, nextFlatGrassRow)) {
                    if (cell->isShallowWater) {
                        drawShallowWaterSurface(renderer, *cell, gx, nextFlatGrassRow, 1, camX, camY, scale, ts, nowMs, extras.reducedMotion, nullptr);
                    }
                    if (cell->isTallGrass) {
                        drawTallGrassBlades(renderer, *cell, gx, nextFlatGrassRow, 1, camX, camY, scale, ts, nowMs, extras.reducedMotion, nullptr);
                    }
                }
            }
            ++nextFlatGrassRow;
        }
    };
    auto flushTiltedGrassUntil = [&](float untilCamY) {
        while (nextGrassCard < grassCards.size() && grassCards[nextGrassCard].camY <= untilCamY) {
            const auto& gc = grassCards[nextGrassCard++];
            if (const auto* cell = map.cellAt(gc.tx, gc.ty)) {
                if (cell->isShallowWater) {
                    drawShallowWaterSurface(renderer, *cell, gc.tx, gc.ty, 1, camX, camY, scale, ts, nowMs, extras.reducedMotion, proj);
                }
                if (cell->isTallGrass) {
                    drawTallGrassBlades(renderer, *cell, gc.tx, gc.ty, 1, camX, camY, scale, ts, nowMs, extras.reducedMotion, proj);
                }
            }
        }
    };
    if (withCards) {
        const int cy1 = std::min(map.height - 1, y1 + 10);
        for (int ty = std::max(0, y0 - standing_.wallFaceRows); ty <= cy1; ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                std::uint8_t f = 0;
                if (minZ >= 1) {
                    f = standing_.flagsAt(tx, ty) & StandingProps::kElevatedProp;
                } else {
                    f = standing_.flagsAt(tx, ty) & ~(StandingProps::kElevatedCanopy | StandingProps::kElevatedProp);
                }
                const std::uint8_t wallFlags = f & (StandingProps::kWallFace | StandingProps::kWallTop);
                const std::uint8_t propFlags = f & ~(StandingProps::kWallFace | StandingProps::kWallTop);
                if (wallFlags) cards.push_back(StandingCard{tx, ty, ty, wallFlags});
                if (propFlags) cards.push_back(StandingCard{tx, ty, standing_.anchorAt(tx, ty), propFlags});
            }
        }
        std::stable_sort(cards.begin(), cards.end(), [&](const StandingCard& a, const StandingCard& b) {
            const float camYA = standingCardSortCamY(map, *proj, a.x, a.y, a.anchor, a.flags, camX, camY, scale);
            const float camYB = standingCardSortCamY(map, *proj, b.x, b.y, b.anchor, b.flags, camX, camY, scale);
            const long long keyA = std::llround(static_cast<double>(camYA) * 1000.0);
            const long long keyB = std::llround(static_cast<double>(camYB) * 1000.0);
            if (keyA != keyB) return keyA < keyB;
            const float ax = ((static_cast<float>(a.x) + 0.5f) * ts - camX) * scale - proj->flatPivotX;
            const float ay = ((static_cast<float>(a.y) + 0.5f) * ts - camY) * scale - proj->flatPivotY;
            const float bx = ((static_cast<float>(b.x) + 0.5f) * ts - camX) * scale - proj->flatPivotX;
            const float by = ((static_cast<float>(b.y) + 0.5f) * ts - camY) * scale - proj->flatPivotY;
            const float camXA = std::abs(ax * proj->cosY + ay * proj->sinY);
            const float camXB = std::abs(bx * proj->cosY + by * proj->sinY);
            return camXA > camXB;
        });
    }
    for (const SortedEnt& se : sorted) {
        const RenderEntity* e = se.e;
        if (withCards) {
            SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
            const float entCamY = proj->cameraYAt(((e->tileX + 0.5f) * ts - camX) * scale, ((e->tileY + 0.5f) * ts - camY) * scale);
            drawStandingCards(renderer, map, *proj, cards, nextCard, entCamY, camX, camY, scale, nowMs, extras);
            if (minZ == 0) flushTiltedGrassUntil(entCamY);
        } else if (minZ == 0) {
            SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
            flushFlatGrassUntil(static_cast<int>(std::floor(e->tileY + 0.5f)));
        }
        float footX = (e->tileX + 0.5f) * ts - camX;
        float footY = (e->tileY + 0.5f) * ts - camY;
        float depthK = 1.0f; // the tilted camera's scale at this entity (1 when flat)
        if (proj) {
            // Upright on the tilted ground: place the feet where the plane puts them and scale by depth. With the
            // render scale set to k, drawing at footX * scale lands at k * footX * scale, so divide that back out.
            float sx = 0.0f, sy = 0.0f;
            proj->project(footX * scale, footY * scale, sx, sy);
            const float k = proj->scaleAt(footX * scale, footY * scale);
            const float liftTiles = surfaceLiftTiles(map, e->tileX + 0.5f, e->tileY + 0.5f, se.z);
            if (liftTiles > 0.0001f) {
                sy -= liftTiles * ts * scale * k;
            }
            depthK = k;
            SDL_SetRenderScale(renderer, baseScaleX * k, baseScaleY * k);
            footX = sx / (k * scale);
            footY = sy / (k * scale);
        }

        const bool isPortalGate = (e->aura.kind == AuraStyle::PORTAL_GATE);
        if (!isPortalGate) {
            // Directional grounded cast shadow slanted away from map light direction
            const float lightSign = (map.gradeLightFrom.find("east") != std::string::npos || map.gradeLightFrom == "right") ? -1.0f : 1.0f;
            const float baseHalfW = 11.0f * scale;
            const float tipShiftX = lightSign * 13.0f * scale;
            const float tipShiftY = 7.5f * scale;
            const float fy = footY * scale;
            const float fx = footX * scale;
            const SDL_FColor rootCol{0.03f, 0.04f, 0.09f, 0.22f};
            const SDL_FColor tipCol{0.03f, 0.04f, 0.09f, 0.0f};
            SDL_Vertex sv[4]{};
            sv[0].position = {fx - baseHalfW, fy};
            sv[0].color = rootCol;
            sv[1].position = {fx + baseHalfW, fy};
            sv[1].color = rootCol;
            sv[2].position = {fx + baseHalfW * 0.7f + tipShiftX, fy + tipShiftY};
            sv[2].color = tipCol;
            sv[3].position = {fx - baseHalfW * 0.7f + tipShiftX, fy + tipShiftY};
            sv[3].color = tipCol;
            static constexpr int kQuad[6] = {0, 1, 2, 0, 2, 3};
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_RenderGeometry(renderer, nullptr, sv, 4, kQuad, 6);
        }
        if (shadowTexture_ && !isPortalGate) {
            const bool hasAura = (e->aura.kind != AuraStyle::NONE);
            const float shW = (hasAura ? 36.0f : 30.0f) * scale;
            const float shH = (hasAura ? 15.0f : 12.5f) * scale;
            SDL_FRect shDst{
                std::round(footX * scale - shW * 0.5f),
                std::round(footY * scale - shH * 0.58f),
                shW,
                shH
            };
            SDL_RenderTexture(renderer, shadowTexture_, nullptr, &shDst);
        }

        if (!extras.selectedTargetId.empty() && e->id == extras.selectedTargetId) {
            const float pulse = 1.0f + 0.06f * std::sin(static_cast<float>(nowMs) * 0.007f);
            const Uint8 retAlpha = static_cast<Uint8>(215.0f + 30.0f * std::sin(static_cast<float>(nowMs) * 0.007f));
            const float rw = 44.0f * pulse * scale;
            const float rh = 22.0f * pulse * scale;
            SDL_FRect ring{
                std::round(footX * scale - rw * 0.5f),
                std::round((footY - 2.0f) * scale - rh * 0.5f),
                rw,
                rh
            };
            if (targetReticleTexture_) {
                SDL_SetTextureAlphaMod(targetReticleTexture_, retAlpha);
                SDL_RenderTexture(renderer, targetReticleTexture_, nullptr, &ring);
                SDL_SetTextureAlphaMod(targetReticleTexture_, 255);
            } else {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 255, 220, 75, retAlpha);
                SDL_RenderRect(renderer, &ring);
            }
            if (ui::skinMode() == ui::SkinMode::Terminal) {
                const float bx0 = std::round((footX - cw * 0.42f * pulse) * scale);
                const float bx1 = std::round((footX + cw * 0.42f * pulse) * scale);
                const float by0 = std::round((footY - ch * 0.92f * pulse) * scale);
                const float by1 = std::round((footY - 2.0f) * scale);
                const float bLen = std::max(5.0f, 8.0f * scale);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 56, 238, 255, retAlpha);
                SDL_RenderLine(renderer, bx0, by0, bx0 + bLen, by0);
                SDL_RenderLine(renderer, bx0, by0, bx0, by0 + bLen);
                SDL_RenderLine(renderer, bx1, by0, bx1 - bLen, by0);
                SDL_RenderLine(renderer, bx1, by0, bx1, by0 + bLen);
                SDL_SetRenderDrawColor(renderer, 245, 184, 65, retAlpha);
                SDL_RenderLine(renderer, bx0, by1, bx0 + bLen, by1);
                SDL_RenderLine(renderer, bx0, by1, bx0, by1 - bLen);
                SDL_RenderLine(renderer, bx1, by1, bx1 - bLen, by1);
                SDL_RenderLine(renderer, bx1, by1, bx1, by1 - bLen);
            }
        }

        int col = 0;
        if (e->attacking) {
            const std::uint64_t elapsed = (nowMs >= e->attackStartMs) ? (nowMs - e->attackStartMs) : 0ULL;
            const int atkIdx = std::clamp(static_cast<int>(elapsed / 85ULL), 0, std::max(1, spriteProfile.attackFrames) - 1);
            col = spriteProfile.idleFrames + spriteProfile.walkFrames + atkIdx;
        } else if (e->pickingUp && spriteProfile.pickupFrames > 0) {
            const std::uint64_t elapsed = (nowMs >= e->pickupStartMs) ? (nowMs - e->pickupStartMs) : 0ULL;
            const int pickOffset = spriteProfile.idleFrames + spriteProfile.walkFrames + spriteProfile.attackFrames +
                spriteProfile.castFrames + spriteProfile.harvestFrames + spriteProfile.jumpFrames + spriteProfile.hurtFrames;
            const int pickIdx = std::clamp(static_cast<int>(elapsed / 85ULL), 0, spriteProfile.pickupFrames - 1);
            col = pickOffset + pickIdx;
        } else if (e->moving) {
            col = spriteProfile.idleFrames +
                static_cast<int>((nowMs / 135) % static_cast<std::uint64_t>(std::max(1, spriteProfile.walkFrames)));
        } else {
            col = static_cast<int>((nowMs / 260) % static_cast<std::uint64_t>(std::max(1, spriteProfile.idleFrames)));
        }
        if (const auto* baseSheet = assets_.getSpriteSheet(e->spriteId);
            baseSheet && (col + 1) * spriteProfile.cellWidth > baseSheet->width) {
            col = 0;
        }

        const protocol::Direction visDir = cameraRelativeCardinal(e->direction, proj);
        if (isPortalGate) {
            drawPortalGateVortex(
                renderer, e->aura,
                footX * scale,
                (footY - e->aura.radius * 1.35f) * scale,
                e->aura.radius * 0.82f * scale,
                e->aura.radius * 1.05f * scale,
                nowMs, scale
            );
        } else if (SDL_Texture* tex = getOrComposeEntityFrame(spriteProfile, *e, col, visDir)) {
            if (e->isGhost) SDL_SetTextureAlphaMod(tex, 125);
            SDL_FRect dst{
                std::round((footX - cw * 0.5f + e->hitRecoilX) * scale),
                std::round((footY - ch + e->hitRecoilY) * scale),
                cw * scale,
                ch * scale
            };
            if (e->hitFlash > 0.01f && !extras.reducedMotion) {
                const float fNorm = std::clamp(e->hitFlash / 0.14f, 0.0f, 1.0f);
                const float wGrow = dst.w * (0.09f * fNorm);
                const float hSquash = dst.h * (0.07f * fNorm);
                dst.x -= wGrow * 0.5f;
                dst.w += wGrow;
                dst.y += hSquash;
                dst.h -= hSquash;
            }
            auto drawEntityFrame = [&](const SDL_FRect* srcRect, const SDL_FRect& dstRect) {
                if (e->corrupted && !e->isGhost) {
                    const unsigned eh = fxHash(static_cast<unsigned>(e->spriteId),
                                               static_cast<unsigned>(e->id.size()));
                    const std::uint64_t cycle = (nowMs + (eh % 1100u)) % 1400ULL;
                    const bool glitchBurst = cycle < 160ULL;
                    const float jitter = glitchBurst ? 3.0f : 1.5f;
                    // Subtle cyan/magenta chromatic ghost behind corrupted entities.
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD);
                    SDL_SetTextureAlphaMod(tex, glitchBurst ? 115 : 65);
                    SDL_SetTextureColorMod(tex, 56, 238, 255);
                    SDL_FRect cDst{dstRect.x - jitter, dstRect.y, dstRect.w, dstRect.h};
                    SDL_RenderTexture(renderer, tex, srcRect, &cDst);
                    SDL_SetTextureColorMod(tex, 232, 72, 245);
                    SDL_FRect mDst{dstRect.x + jitter, dstRect.y, dstRect.w, dstRect.h};
                    SDL_RenderTexture(renderer, tex, srcRect, &mDst);
                    SDL_SetTextureColorMod(tex, 255, 255, 255);
                    SDL_SetTextureAlphaMod(tex, 255);
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);

                    if (glitchBurst) {
                        // Slipping horizontal scanline slices.
                        const float sliceH = dstRect.h / 3.0f;
                        const float srcBaseX = srcRect ? srcRect->x : 0.0f;
                        const float srcBaseY = srcRect ? srcRect->y : 0.0f;
                        const float srcW = srcRect ? srcRect->w : cw;
                        const float srcSliceH = (srcRect ? srcRect->h : ch) / 3.0f;
                        for (int sIdx = 0; sIdx < 3; ++sIdx) {
                            const unsigned sh = fxHash(eh + static_cast<unsigned>(sIdx),
                                                       static_cast<unsigned>(nowMs / 45ULL));
                            const float dx = (static_cast<float>(sh % 7) - 3.0f) * 1.4f;
                            SDL_FRect sSrc{srcBaseX, srcBaseY + srcSliceH * static_cast<float>(sIdx), srcW, srcSliceH};
                            SDL_FRect sDst{dstRect.x + dx, dstRect.y + sliceH * static_cast<float>(sIdx), dstRect.w, sliceH};
                            SDL_RenderTexture(renderer, tex, &sSrc, &sDst);
                        }
                        return;
                    }
                }
                SDL_RenderTexture(renderer, tex, srcRect, &dstRect);
            };
            if (e->paperdollLayers.empty()) {
                const int dirRow = static_cast<int>(visDir);
                SDL_FRect src{col * cw, dirRow * ch, cw, ch};
                drawEntityFrame(&src, dst);
                if (e->hitFlash > 0.01f) {
                    const Uint8 flashA = static_cast<Uint8>(std::clamp(e->hitFlash / 0.14f, 0.0f, 1.0f) * 220.0f);
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD);
                    SDL_SetTextureAlphaMod(tex, flashA);
                    SDL_RenderTexture(renderer, tex, &src, &dst);
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                    SDL_SetTextureAlphaMod(tex, 255);
                }
            } else {
                drawEntityFrame(nullptr, dst);
                if (e->hitFlash > 0.01f) {
                    const Uint8 flashA = static_cast<Uint8>(std::clamp(e->hitFlash / 0.14f, 0.0f, 1.0f) * 220.0f);
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD);
                    SDL_SetTextureAlphaMod(tex, flashA);
                    SDL_RenderTexture(renderer, tex, nullptr, &dst);
                    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
                    SDL_SetTextureAlphaMod(tex, 255);
                }
            }
            if (e->isGhost) SDL_SetTextureAlphaMod(tex, 255);

            // Lock-on indicator on weakened corrupted monsters (<= 35% HP) when the game defines a rewrite action.
            if (e->corrupted && !extras.rewriteCallout.empty() && !e->isGhost && e->maxHp > 0 && (e->hp * 100 <= e->maxHp * 35)) {
                const float pulse = 0.55f + 0.45f * std::sin(static_cast<float>(nowMs) * 0.011f);
                const float expand = (1.0f - pulse) * 3.0f * scale;
                const float bx0 = dst.x + dst.w * 0.14f - expand;
                const float by0 = dst.y + dst.h * 0.18f - expand;
                const float bx1 = dst.x + dst.w * 0.86f + expand;
                const float by1 = dst.y + dst.h * 0.94f + expand;
                const float arm = 6.0f * scale;
                const float thk = (extras.highContrast || extras.colorblindPalette)
                    ? std::max(2.5f, 2.5f * scale)
                    : std::max(1.5f, 1.5f * scale);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                SDL_SetRenderDrawColor(renderer, 34, 211, 238, static_cast<Uint8>(175.0f + 75.0f * pulse));
                SDL_FRect brackets[8] = {
                    {bx0, by0, arm, thk}, {bx0, by0, thk, arm},
                    {bx1 - arm, by0, arm, thk}, {bx1 - thk, by0, thk, arm},
                    {bx0, by1 - thk, arm, thk}, {bx0, by1 - arm, thk, arm},
                    {bx1 - arm, by1 - thk, arm, thk}, {bx1 - thk, by1 - arm, thk, arm}
                };
                SDL_RenderFillRects(renderer, brackets, 8);
                // Pulsing cyan diamond pip above the sprite
                const float dx = (bx0 + bx1) * 0.5f;
                const float dy = by0 - 5.0f * scale;
                const float dr = 3.5f * scale * (0.85f + 0.25f * pulse);
                if (extras.highContrast || extras.colorblindPalette) {
                    const float odr = dr + 1.5f * scale;
                    const SDL_FColor oc{0.02f, 0.04f, 0.08f, 0.92f};
                    SDL_Vertex oVerts[4] = {
                        {{dx, dy - odr}, oc, {0, 0}},
                        {{dx + odr, dy}, oc, {0, 0}},
                        {{dx, dy + odr}, oc, {0, 0}},
                        {{dx - odr, dy}, oc, {0, 0}}
                    };
                    const int oIdx[6] = {0, 1, 2, 0, 2, 3};
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    SDL_RenderGeometry(renderer, nullptr, oVerts, 4, oIdx, 6);
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                }
                const SDL_FColor dc{0.13f, 0.83f, 0.93f, 0.75f + 0.25f * pulse};
                SDL_Vertex dVerts[4] = {
                    {{dx, dy - dr}, dc, {0, 0}},
                    {{dx + dr, dy}, dc, {0, 0}},
                    {{dx, dy + dr}, dc, {0, 0}},
                    {{dx - dr, dy}, dc, {0, 0}}
                };
                const int dIdx[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(renderer, nullptr, dVerts, 4, dIdx, 6);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

                // Diegetic callout pill above weakened corrupted monsters
                const float pillPulse = extras.reducedMotion ? 0.85f : pulse;
                const std::string& rwLabel = extras.rewriteCallout;
                const float rwScale = 0.78f;
                const float rwW = measureMapText(extras.font, rwLabel, rwScale) + 10.0f;
                const float rwH = 14.0f;
                const SDL_FRect rwPill{dx - rwW * 0.5f, dy - dr - rwH - 4.0f, rwW, rwH};
                SDL_SetRenderDrawColor(renderer, 8, 18, 34, 224);
                SDL_RenderFillRect(renderer, &rwPill);
                SDL_SetRenderDrawColor(renderer, 56, 232, 255, static_cast<Uint8>(175.0f + 75.0f * pillPulse));
                SDL_RenderRect(renderer, &rwPill);
                drawOutlinedMapText(renderer, extras.font, rwPill.x + 5.0f, rwPill.y + 2.0f, rwLabel, 103, 232, 249, 255, rwScale);
            }
        }

        if (e->attacking) {
            const std::uint64_t elapsed = (nowMs >= e->attackStartMs) ? (nowMs - e->attackStartMs) : 0ULL;
            const float prog = std::clamp(static_cast<float>(elapsed) / 260.0f, 0.0f, 1.0f);
            if (prog < 1.0f) {
                float baseAng = 0.0f;
                switch (protocol::primaryCardinal(e->direction)) {
                    case protocol::Direction::RIGHT: baseAng = 0.0f; break;
                    case protocol::Direction::DOWN:  baseAng = 1.5707963f; break;
                    case protocol::Direction::LEFT:  baseAng = 3.1415926f; break;
                    case protocol::Direction::UP:    baseAng = -1.5707963f; break;
                    default: break;
                }
                const float eased = 1.0f - (1.0f - prog) * (1.0f - prog);
                const float fade = (1.0f - prog * prog);
                const bool isInvokerCaster = (e->spriteId == 3 || e->spriteId == 121 || e->spriteId == 122 || e->spriteId == 124 || e->spriteId == 272 || e->spriteId == 274);
                if (isInvokerCaster) {
                    const float castX = (footX + std::cos(baseAng) * 14.0f) * scale;
                    const float castY = (footY - 26.0f + std::sin(baseAng) * 10.0f) * scale;
                    const float ringR = (4.0f + eased * 11.0f) * scale;
                    const float halfW = 1.4f * scale * (1.0f - prog * 0.4f);
                    constexpr int kRingSegs = 12;
                    std::vector<SDL_Vertex> rVerts;
                    std::vector<int> rIdx;
                    rVerts.reserve((kRingSegs + 1) * 2);
                    rIdx.reserve(kRingSegs * 6);
                    const SDL_FColor rc{0.26f, 0.90f, 1.0f, 0.72f * fade};
                    for (int i = 0; i <= kRingSegs; ++i) {
                        const float a = static_cast<float>(i) * (6.2831853f / kRingSegs);
                        const float ca = std::cos(a), sa = std::sin(a);
                        rVerts.push_back(SDL_Vertex{{castX + ca * (ringR + halfW), castY + sa * (ringR + halfW)}, rc, {0, 0}});
                        rVerts.push_back(SDL_Vertex{{castX + ca * std::max(0.5f, ringR - halfW), castY + sa * std::max(0.5f, ringR - halfW)}, rc, {0, 0}});
                        if (i > 0) {
                            const int b = (i - 1) * 2;
                            rIdx.insert(rIdx.end(), {b, b + 2, b + 3, b, b + 3, b + 1});
                        }
                    }
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                    SDL_RenderGeometry(renderer, nullptr, rVerts.data(), static_cast<int>(rVerts.size()), rIdx.data(), static_cast<int>(rIdx.size()));

                    const float dr = 6.5f * (1.0f - prog * 0.65f) * scale;
                    const SDL_FColor gc{0.86f, 0.99f, 1.0f, 0.92f * fade};
                    SDL_Vertex gVerts[4] = {
                        {{castX, castY - dr}, gc, {0, 0}},
                        {{castX + dr, castY}, gc, {0, 0}},
                        {{castX, castY + dr}, gc, {0, 0}},
                        {{castX - dr, castY}, gc, {0, 0}}
                    };
                    const int gIdx[6] = {0, 1, 2, 0, 2, 3};
                    SDL_RenderGeometry(renderer, nullptr, gVerts, 4, gIdx, 6);

                    const float fl = dr * 1.65f;
                    const float fw = 1.1f * scale * (1.0f - prog * 0.5f);
                    SDL_Vertex hFlare[4] = {
                        {{castX - fl, castY - fw}, gc, {0, 0}},
                        {{castX + fl, castY - fw}, gc, {0, 0}},
                        {{castX + fl, castY + fw}, gc, {0, 0}},
                        {{castX - fl, castY + fw}, gc, {0, 0}}
                    };
                    SDL_Vertex vFlare[4] = {
                        {{castX - fw, castY - fl}, gc, {0, 0}},
                        {{castX + fw, castY - fl}, gc, {0, 0}},
                        {{castX + fw, castY + fl}, gc, {0, 0}},
                        {{castX - fw, castY + fl}, gc, {0, 0}}
                    };
                    SDL_RenderGeometry(renderer, nullptr, hFlare, 4, gIdx, 6);
                    SDL_RenderGeometry(renderer, nullptr, vFlare, 4, gIdx, 6);
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                } else {
                const float cx = (footX + std::cos(baseAng) * 10.0f) * scale;
                const float cy = (footY - 22.0f + std::sin(baseAng) * 8.0f) * scale;
                const float rOuter = (22.0f + eased * 10.0f) * scale;
                const float sweep = 2.05f;
                const float minAng = baseAng - sweep * 0.5f;
                const float headAng = minAng + sweep * eased;
                const float tailAng = std::max(minAng, headAng - 1.25f * (1.0f - prog * 0.25f));

                SDL_FColor outerCol{1.0f, 0.86f, 0.35f, 0.86f};
                SDL_FColor coreCol{1.0f, 0.98f, 0.85f, 0.95f};
                if (e->spriteId == 2 || e->spriteId == 271 || e->spriteId == 275) {
                    outerCol = SDL_FColor{0.98f, 0.78f, 0.28f, 0.86f};
                    coreCol = SDL_FColor{1.0f, 0.96f, 0.78f, 0.95f};
                } else if (e->spriteId == 3 || e->spriteId == 272 || e->spriteId == 274) {
                    outerCol = SDL_FColor{0.72f, 0.45f, 1.0f, 0.84f};
                    coreCol = SDL_FColor{0.94f, 0.86f, 1.0f, 0.95f};
                } else if (e->spriteId == 4 || e->spriteId == 273 || e->spriteId == 276) {
                    outerCol = SDL_FColor{1.0f, 0.36f, 0.38f, 0.86f};
                    coreCol = SDL_FColor{1.0f, 0.86f, 0.82f, 0.95f};
                }

                auto drawCrescent = [&](float radius, float maxThick, float aStart, float aEnd,
                                        const SDL_FColor& oCol, const SDL_FColor& cCol, float alphaScale) {
                    constexpr int kSegs = 12;
                    std::vector<SDL_Vertex> sVerts;
                    std::vector<int> sIdx;
                    sVerts.reserve((kSegs + 1) * 4);
                    sIdx.reserve(kSegs * 12);
                    for (int i = 0; i <= kSegs; ++i) {
                        const float t = static_cast<float>(i) / kSegs;
                        const float ang = aStart + (aEnd - aStart) * t;
                        const float thick = (1.2f + maxThick * std::sin(t * 3.14159f * 0.72f)) * scale;
                        const float coreThick = thick * 0.38f;
                        const float ca = std::cos(ang), sa = std::sin(ang);
                        const float a = alphaScale * (0.15f + 0.85f * t);
                        const SDL_FColor oc{oCol.r, oCol.g, oCol.b, oCol.a * a};
                        const SDL_FColor cc{cCol.r, cCol.g, cCol.b, cCol.a * a};
                        sVerts.push_back(SDL_Vertex{SDL_FPoint{cx + ca * radius, cy + sa * radius}, oc, SDL_FPoint{0, 0}});
                        sVerts.push_back(SDL_Vertex{SDL_FPoint{cx + ca * (radius - thick), cy + sa * (radius - thick)}, oc, SDL_FPoint{0, 0}});
                        sVerts.push_back(SDL_Vertex{SDL_FPoint{cx + ca * radius, cy + sa * radius}, cc, SDL_FPoint{0, 0}});
                        sVerts.push_back(SDL_Vertex{SDL_FPoint{cx + ca * (radius - coreThick), cy + sa * (radius - coreThick)}, cc, SDL_FPoint{0, 0}});
                        if (i > 0) {
                            const int b = (i - 1) * 4;
                            sIdx.insert(sIdx.end(), {b, b + 4, b + 5, b, b + 5, b + 1});
                            sIdx.insert(sIdx.end(), {b + 2, b + 6, b + 7, b + 2, b + 7, b + 3});
                        }
                    }
                    SDL_RenderGeometry(renderer, nullptr, sVerts.data(), static_cast<int>(sVerts.size()), sIdx.data(), static_cast<int>(sIdx.size()));
                };

                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                drawCrescent(rOuter, 5.8f * (1.0f - prog * 0.35f), tailAng, headAng, outerCol, coreCol, fade);

                // Staggered second twin-blade counter-slash in electric cyan for Duelist
                if ((e->spriteId == 1 || e->spriteId == 270) && prog > 0.18f) {
                    const float prog2 = std::clamp((prog - 0.18f) / 0.82f, 0.0f, 1.0f);
                    const float eased2 = 1.0f - (1.0f - prog2) * (1.0f - prog2);
                    const float maxAng2 = baseAng + sweep * 0.5f;
                    const float head2 = maxAng2 - sweep * eased2;
                    const float tail2 = std::min(maxAng2, head2 + 1.15f * (1.0f - prog2 * 0.25f));
                    const float fade2 = (1.0f - prog2 * prog2);
                    drawCrescent(rOuter * 0.84f, 4.6f * (1.0f - prog2 * 0.35f), tail2, head2,
                                 SDL_FColor{0.26f, 0.90f, 1.0f, 0.85f},
                                 SDL_FColor{0.92f, 1.0f, 1.0f, 0.95f}, fade2);
                }

                // Leading-edge diamond glint and speed-streak sparks during peak swing
                if (prog > 0.10f && prog < 0.78f) {
                    const float tipX = cx + std::cos(headAng) * (rOuter - 1.5f * scale);
                    const float tipY = cy + std::sin(headAng) * (rOuter - 1.5f * scale);
                    const float sparkAlpha = fade * 0.9f;
                    const float dr = 4.2f * scale * (1.0f - prog * 0.5f);
                    const SDL_FColor gc{coreCol.r, coreCol.g, coreCol.b, sparkAlpha};
                    SDL_Vertex gVerts[4] = {
                        {{tipX, tipY - dr}, gc, {0, 0}},
                        {{tipX + dr, tipY}, gc, {0, 0}},
                        {{tipX, tipY + dr}, gc, {0, 0}},
                        {{tipX - dr, tipY}, gc, {0, 0}}
                    };
                    const int gIdx[6] = {0, 1, 2, 0, 2, 3};
                    SDL_RenderGeometry(renderer, nullptr, gVerts, 4, gIdx, 6);

                    for (int sp = 0; sp < 3; ++sp) {
                        const float spAng = headAng - 0.18f * static_cast<float>(sp);
                        const float ca = std::cos(spAng), sa = std::sin(spAng);
                        const float nx = -sa * 0.9f * scale, ny = ca * 0.9f * scale;
                        const float r0 = rOuter + 1.0f * scale;
                        const float r1 = r0 + (7.5f - sp * 1.5f) * scale * (0.4f + 0.6f * eased);
                        const SDL_FColor scHead{outerCol.r, outerCol.g, outerCol.b, sparkAlpha * 0.85f};
                        const SDL_FColor scTail{coreCol.r, coreCol.g, coreCol.b, 0.0f};
                        SDL_Vertex spVerts[4] = {
                            {{cx + ca * r0 + nx, cy + sa * r0 + ny}, scHead, {0, 0}},
                            {{cx + ca * r0 - nx, cy + sa * r0 - ny}, scHead, {0, 0}},
                            {{cx + ca * r1, cy + sa * r1}, scTail, {0, 0}},
                            {{cx + ca * r1, cy + sa * r1}, scTail, {0, 0}}
                        };
                        SDL_RenderGeometry(renderer, nullptr, spVerts, 4, gIdx, 6);
                    }
                }

                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                }
            }
        }

        const bool isTarget = !extras.selectedTargetId.empty() && e->id == extras.selectedTargetId;
        // Names of others far from the player fade out (game.json `ui.nameRangeTiles`), so a crowd is not a wall of text.
        const bool alwaysNamed = isTarget || e->nameKind == NameKind::SELF || e->nameKind == NameKind::PARTY;
        const float nameFade = extras.hasFocusEntity
            ? morgana::ui::nameLabelFade(std::hypot(e->tileX - extras.focusTileX, e->tileY - extras.focusTileY), extras.nameRangeTiles, alwaysNamed)
            : 1.0f;

        const float visH = spriteProfile.uiHeightFor(e->spriteId);
        const float headX = footX * scale * depthK;
        const float headY = (footY - visH) * scale * depthK;
        float cursorY = headY - 4.0f * depthK;

        const bool hasHp = (e->maxHp > 0 && e->hp < e->maxHp);
        const bool hasCast = (e->castProgress >= 0.0f);
        float hpY = 0.0f;
        float castY = 0.0f;
        if (hasHp) {
            const float barH = 4.0f * scale * depthK;
            hpY = cursorY - barH;
            cursorY -= (barH + 3.0f * depthK);
        }
        if (hasCast) {
            const float cBarH = 4.0f * scale * depthK;
            castY = cursorY - cBarH;
            cursorY -= (cBarH + 3.0f * depthK);
        }

        int nameIdx = -1;
        if ((!e->name.empty() || isTarget) && nameFade > 0.0f) {
            nameIdx = static_cast<int>(names.size());
            names.push_back(PendingName{
                e, headX, cursorY - 14.0f,
                e->name.empty() ? 0.0f : measureMapText(extras.font, e->name), isTarget, nameFade
            });
        }

        if (hasHp || hasCast || !e->questMarker.empty() || !e->speechBubble.empty()) {
            overlays.push_back(PendingOverlay{
                e, headX, hpY, castY, cursorY - 14.0f * depthK, cursorY - 34.0f * depthK, depthK, hasHp, hasCast, nameIdx
            });
        }
    }

    // Ground items & health orbs (standing upright when the world is tilted).
    if ((extras.groundItems && !extras.groundItems->empty()) || (extras.healthOrbs && !extras.healthOrbs->empty())) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (extras.groundItems) {
            const float bob = std::sin(static_cast<float>(nowMs) * 0.005f) * 2.0f;
            for (const auto& gi : *extras.groundItems) {
                float footX = (gi.tileX + 0.5f) * ts - camX;
                float footY = (gi.tileY + 0.80f) * ts - camY;
                if (proj) {
                    float sx = 0.0f, sy = 0.0f;
                    proj->project(footX * scale, footY * scale, sx, sy);
                    const float k = proj->scaleAt(footX * scale, footY * scale);
                    SDL_SetRenderScale(renderer, baseScaleX * k, baseScaleY * k);
                    footX = sx / (k * scale);
                    footY = sy / (k * scale);
                } else {
                    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
                }
                const float gx = std::round(footX * scale);
                const float shY = std::round(footY * scale);
                const float gy = std::round((footY - 0.35f * ts + bob) * scale);
                if (shadowTexture_) {
                    const float shW = 16.0f * scale;
                    const float shH = 7.0f * scale;
                    SDL_FRect gSh{gx - shW * 0.5f, shY - shH * 0.5f, shW, shH};
                    SDL_RenderTexture(renderer, shadowTexture_, nullptr, &gSh);
                }
                SDL_Texture* iconTex = nullptr;
                if (extras.itemCatalog) {
                    if (auto iit = extras.itemCatalog->find(gi.itemId); iit != extras.itemCatalog->end() && iit->second.iconId > 0) {
                        iconTex = assets_.getIcon(iit->second.iconId);
                    }
                }
                if (iconTex) {
                    const float bgSz = 18.0f * scale;
                    const float icSz = 20.0f * scale;
                    SDL_SetRenderDrawColor(renderer, 12, 16, 24, 150);
                    SDL_FRect bgR{gx - bgSz * 0.5f, gy - bgSz * 0.5f, bgSz, bgSz};
                    SDL_RenderFillRect(renderer, &bgR);
                    SDL_FRect icR{gx - icSz * 0.5f, gy - icSz * 0.5f, icSz, icSz};
                    SDL_RenderTexture(renderer, iconTex, nullptr, &icR);
                } else {
                    const float sz = 10.0f * scale;
                    SDL_SetRenderDrawColor(renderer, 14, 16, 22, 220);
                    SDL_FRect outer{gx - sz * 0.5f - 1.0f, gy - sz * 0.5f - 1.0f, sz + 2.0f, sz + 2.0f};
                    SDL_RenderFillRect(renderer, &outer);
                    SDL_SetRenderDrawColor(renderer, 248, 200, 72, 255);
                    SDL_FRect inner{gx - sz * 0.5f, gy - sz * 0.5f, sz, sz};
                    SDL_RenderFillRect(renderer, &inner);
                }
                if (gi.quantity > 1) {
                    const std::string qty = std::to_string(gi.quantity);
                    drawMapText(renderer, extras.font, gx + 7.0f * scale, gy - 8.0f * scale, qty, 255, 255, 255, 255);
                }
            }
        }
        if (extras.healthOrbs && !extras.healthOrbs->empty()) {
            const float bob = std::sin(static_cast<float>(nowMs) * 0.006f) * 2.5f;
            for (const auto& orb : *extras.healthOrbs) {
                float footX = (orb.x + 0.5f) * ts - camX;
                float footY = (orb.y + 0.78f) * ts - camY;
                if (proj) {
                    float sx = 0.0f, sy = 0.0f;
                    proj->project(footX * scale, footY * scale, sx, sy);
                    const float k = proj->scaleAt(footX * scale, footY * scale);
                    SDL_SetRenderScale(renderer, baseScaleX * k, baseScaleY * k);
                    footX = sx / (k * scale);
                    footY = sy / (k * scale);
                } else {
                    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
                }
                const float ox = std::round(footX * scale);
                const float shY = std::round(footY * scale);
                const float oy = std::round((footY - 0.30f * ts + bob) * scale);
                if (shadowTexture_) {
                    const float shW = 12.0f * scale;
                    const float shH = 5.0f * scale;
                    SDL_FRect oSh{ox - shW * 0.5f, shY - shH * 0.5f, shW, shH};
                    SDL_RenderTexture(renderer, shadowTexture_, nullptr, &oSh);
                }
                const float halo = 12.0f * scale;
                const float core = 6.0f * scale;
                SDL_SetRenderDrawColor(renderer, 225, 42, 68, 120);
                SDL_FRect hRect{ox - halo * 0.5f, oy - halo * 0.5f, halo, halo};
                SDL_RenderFillRect(renderer, &hRect);
                SDL_SetRenderDrawColor(renderer, 255, 185, 195, 245);
                SDL_FRect cRect{ox - core * 0.5f, oy - core * 0.5f, core, core};
                SDL_RenderFillRect(renderer, &cRect);
            }
        }
    }

    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
    if (withCards) {
        drawStandingCards(renderer, map, *proj, cards, nextCard, std::numeric_limits<float>::max(), camX, camY, scale, nowMs, extras);
        if (minZ == 0) flushTiltedGrassUntil(std::numeric_limits<float>::max());
    } else if (minZ == 0) {
        flushFlatGrassUntil(y1 + 1);
    }

    // 1. HP bars & Cast bars (deferred above characters & standing props).
    for (const auto& ov : overlays) {
        if (ov.hasHp) {
            const float barW = 28.0f * scale * ov.depthK;
            const float barH = 4.0f * scale * ov.depthK;
            const float bx = std::round(ov.cx - barW * 0.5f);
            const float by = std::round(ov.hpY);
            const float ratio = std::clamp(static_cast<float>(ov.e->hp) / static_cast<float>(ov.e->maxHp), 0.0f, 1.0f);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 14, 16, 22, 225);
            SDL_FRect bg{bx - 1.0f, by - 1.0f, barW + 2.0f, barH + 2.0f};
            SDL_RenderFillRect(renderer, &bg);
            SDL_SetRenderDrawColor(renderer, 212, 46, 54, 240);
            SDL_FRect fg{bx, by, barW * ratio, barH};
            SDL_RenderFillRect(renderer, &fg);
            if (ratio > 0.0f && barH >= 2.0f) {
                SDL_SetRenderDrawColor(renderer, 255, 195, 195, 72);
                SDL_FRect hi{bx, by, barW * ratio, std::max(1.0f, barH * 0.35f)};
                SDL_RenderFillRect(renderer, &hi);
            }
        }
        if (ov.hasCast) {
            const float cBarW = 30.0f * scale * ov.depthK;
            const float cBarH = 4.0f * scale * ov.depthK;
            const float cbx = std::round(ov.cx - cBarW * 0.5f);
            const float cby = std::round(ov.castY);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 14, 16, 22, 220);
            SDL_FRect cbg{cbx - 1.0f, cby - 1.0f, cBarW + 2.0f, cBarH + 2.0f};
            SDL_RenderFillRect(renderer, &cbg);
            SDL_SetRenderDrawColor(renderer, 145, 110, 245, 245);
            SDL_FRect cfg{cbx, cby, cBarW * std::clamp(ov.e->castProgress, 0.0f, 1.0f), cBarH};
            SDL_RenderFillRect(renderer, &cfg);
        }
    }

    // Names: yourself first, then your target, your party, other players, friendly characters and monsters last. A name
    // that would cover one placed before it moves up a line or two, or (if it is no one in particular) is left out.
    std::vector<std::optional<float>> placedNameY;
    if (!names.empty()) {
        constexpr float kNameH = 15.0f;
        std::vector<morgana::ui::NameLabelRequest> reqs;
        reqs.reserve(names.size());
        for (const auto& n : names) {
            int prio = 5;
            switch (n.e->nameKind) {
                case NameKind::SELF: prio = 0; break;
                case NameKind::PARTY: prio = 2; break;
                case NameKind::OTHER_PLAYER: prio = 3; break;
                case NameKind::FRIENDLY: prio = 4; break;
                case NameKind::HOSTILE: prio = 5; break;
            }
            if (n.target) prio = 1;
            const bool must = n.target || n.e->nameKind == NameKind::SELF;
            reqs.push_back(morgana::ui::NameLabelRequest{n.cx, n.y, n.w + 10.0f, kNameH, prio, must});
        }
        placedNameY = morgana::ui::placeNameLabels(reqs, kNameH, 3);
        const float bob = std::sin(static_cast<float>(nowMs) * 0.008f) * 3.0f;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!placedNameY[i]) continue;
            const auto& n = names[i];
            const float ny = std::round(*placedNameY[i]);
            if (!n.e->name.empty()) {
                Uint8 r = 246, g = 248, b = 255;
                switch (n.e->nameKind) {
                    case NameKind::SELF: r = 255; g = 214; b = 102; break;
                    case NameKind::PARTY: r = 103; g = 232; b = 249; break;
                    case NameKind::HOSTILE: r = 255; g = 150; b = 138; break;
                    case NameKind::FRIENDLY: r = 176; g = 240; b = 164; break;
                    case NameKind::OTHER_PLAYER: break;
                }
                const Uint8 na = static_cast<Uint8>(std::clamp(n.fade, 0.0f, 1.0f) * 255.0f);
                const float nx = std::round(n.cx - n.w * 0.5f);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                SDL_SetRenderDrawColor(renderer, 8, 18, 34, static_cast<Uint8>(std::clamp(n.fade, 0.0f, 1.0f) * 155.0f));
                SDL_FRect npPill{nx - 4.0f, ny - 1.0f, n.w + 8.0f, 13.0f};
                SDL_RenderFillRect(renderer, &npPill);
                drawOutlinedMapText(renderer, extras.font, nx, ny, n.e->name, r, g, b, na);
            }
            if (n.target) {
                // A bouncing arrow over the target's name, so it is clear which of two alike monsters is selected.
                const float ax = std::round(n.cx);
                const float ay = ny - 6.0f + bob;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                for (int row = 0; row < 7; ++row) {
                    const float half = 7.0f - static_cast<float>(row);
                    const float ry = ay - 8.0f + static_cast<float>(row);
                    SDL_SetRenderDrawColor(renderer, 14, 16, 22, 230);
                    SDL_RenderLine(renderer, ax - half - 1.0f, ry, ax + half + 1.0f, ry);
                    if (half > 0.5f) {
                        SDL_SetRenderDrawColor(renderer, 255, 214, 72, 255);
                        SDL_RenderLine(renderer, ax - half + 0.5f, ry, ax + half - 0.5f, ry);
                    }
                }
            }
        }
    }

    // 3. Quest markers (anchored directly over the NPC's head, or just above their placed nameplate).
    for (const auto& ov : overlays) {
        if (ov.e->questMarker.empty()) continue;
        const bool isTurnIn = (ov.e->questMarker == "TURN_IN");
        const bool isAvail = (ov.e->questMarker == "AVAILABLE");
        const bool isGold = isTurnIn || isAvail;
        const float bob = extras.reducedMotion ? 0.0f : (std::sin(static_cast<float>(nowMs) * 0.006f) * 1.8f);
        const float qmx = std::round(ov.cx);
        float baseQuestY = ov.questY;
        if (ov.nameIdx >= 0 && static_cast<std::size_t>(ov.nameIdx) < placedNameY.size() && placedNameY[static_cast<std::size_t>(ov.nameIdx)].has_value()) {
            baseQuestY = *placedNameY[static_cast<std::size_t>(ov.nameIdx)] - 8.0f;
        }
        const float qmy = std::round(baseQuestY + bob);
        const char* sym = isAvail ? "!" : "?";
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect badge{qmx - 9.0f, qmy - 10.0f, 18.0f, 19.0f};
        if (ui::skinMode() == ui::SkinMode::Terminal) {
            SDL_SetRenderDrawColor(renderer, 10, 22, 38, 232);
            SDL_RenderFillRect(renderer, &badge);
            if (isGold) {
                SDL_SetRenderDrawColor(renderer, 212, 166, 52, 235);
            } else {
                SDL_SetRenderDrawColor(renderer, 64, 158, 192, 225);
            }
            SDL_RenderRect(renderer, &badge);
            SDL_FRect topBar{badge.x, badge.y, badge.w, 2.0f};
            if (isGold) {
                SDL_SetRenderDrawColor(renderer, 245, 200, 66, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 104, 204, 232, 255);
            }
            SDL_RenderFillRect(renderer, &topBar);
            const Uint8 fgR = isGold ? 255 : 195;
            const Uint8 fgG = isGold ? 230 : 238;
            const Uint8 fgB = isGold ? 120 : 255;
            drawMapText(renderer, extras.font, qmx - 2.5f, qmy - 5.5f, sym, 6, 10, 18, 220);
            drawMapText(renderer, extras.font, qmx - 3.5f, qmy - 6.5f, sym, fgR, fgG, fgB, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 22, 20, 28, 235);
            SDL_FRect border{badge.x - 1.0f, badge.y - 1.0f, badge.w + 2.0f, badge.h + 2.0f};
            SDL_RenderFillRect(renderer, &border);
            SDL_SetRenderDrawColor(renderer, isGold ? 245 : 92, isGold ? 198 : 118, isGold ? 52 : 152, 255);
            SDL_RenderFillRect(renderer, &badge);
            SDL_FRect hi{badge.x + 1.0f, badge.y + 1.0f, badge.w - 2.0f, 2.0f};
            SDL_SetRenderDrawColor(renderer, isGold ? 255 : 148, isGold ? 232 : 178, isGold ? 132 : 212, 220);
            SDL_RenderFillRect(renderer, &hi);
            drawMapText(renderer, extras.font, qmx - 3.5f, qmy - 6.5f, sym, isGold ? 22 : 244, isGold ? 18 : 248, isGold ? 26 : 255, 255);
        }
    }

    // 4. Speech bubbles (topmost entity UI layer).
    for (const auto& ov : overlays) {
        if (ov.e->speechBubble.empty()) continue;
        const float textW = measureMapText(extras.font, ov.e->speechBubble);
        const float bx = std::round(ov.cx - textW * 0.5f);
        const float by = std::round(ov.bubbleY);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect bubble{bx - 6.0f, by - 4.0f, textW + 12.0f, 19.0f};
        if (ui::skinMode() == ui::SkinMode::Terminal) {
            SDL_SetRenderDrawColor(renderer, 8, 20, 38, 218);
            SDL_RenderFillRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 24, 148, 178, 210);
            SDL_RenderRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 56, 238, 255, 245);
            SDL_FRect topLine{bubble.x, bubble.y, bubble.w, 2.0f};
            SDL_RenderFillRect(renderer, &topLine);
            SDL_SetRenderDrawColor(renderer, 245, 184, 65, 245);
            SDL_FRect pip{bubble.x, bubble.y, 3.0f, 3.0f};
            SDL_RenderFillRect(renderer, &pip);
        } else {
            SDL_SetRenderDrawColor(renderer, 18, 24, 36, 225);
            SDL_RenderFillRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 165, 195, 245, 235);
            SDL_RenderRect(renderer, &bubble);
        }
        drawMapText(renderer, extras.font, bx, by, ov.e->speechBubble, 248, 250, 255, 255);
    }
    }; // drawEntitiesStage

    if (stages & kStageEntities) {
        if (proj && standingMap_ == &map) {
            updatePropFades(map, *proj, x0, x1, y0, y1, camX, camY, scale, nowMs, extras);
            drawEntitiesStage(0, 0, true);
            drawEntitiesStage(1, 99, true);
            drawElevatedCanopy(renderer, map, *proj, x0, x1, y0, y1, camX, camY, scale, nowMs, extras);
        } else {
            drawEntitiesStage(0, (standingMap_ == nullptr && (stages & kStageOverlay)) ? 0 : 99, false);
        }
    }

    if (!(stages & kStageOverlay)) return;
    // Flat: draw FRINGE_1 (bridge deck), then elevated (zLevel >= 1) entities walking on top, then FRINGE_2.
    if (standingMap_ == nullptr) {
        drawFringeLayer(world::MapLayer::FRINGE_1);
        drawEntitiesStage(1, 99, false);
        drawFringeLayer(world::MapLayer::FRINGE_2);
    }

    // Skill FX (effect-specific animations matching MorganaWorldRenderer)
    if (extras.skillEffects && !extras.skillEffects->empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        auto drawCircleRing = [&](float cx, float cy, float r, int segs, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
            if (r <= 0.5f || segs < 4) return;
            SDL_SetRenderDrawColor(renderer, cr, cg, cb, ca);
            const float step = 6.2831853f / static_cast<float>(segs);
            for (int i = 0; i < segs; ++i) {
                const float a0 = static_cast<float>(i) * step;
                const float a1 = static_cast<float>(i + 1) * step;
                SDL_RenderLine(renderer, cx + std::cos(a0) * r, cy + std::sin(a0) * r,
                               cx + std::cos(a1) * r, cy + std::sin(a1) * r);
            }
        };
        auto drawDot = [&](float cx, float cy, float sz, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
            SDL_SetRenderDrawColor(renderer, cr, cg, cb, ca);
            SDL_FRect d{cx - sz * 0.5f, cy - sz * 0.5f, sz, sz};
            SDL_RenderFillRect(renderer, &d);
        };
        auto drawAdditiveQuadSeg = [&](float x0, float y0, float x1, float y1, float halfW,
                                       float cr, float cg, float cb, float ca) {
            const float dx = x1 - x0, dy = y1 - y0;
            const float len = std::hypot(dx, dy);
            if (len < 0.5f) return;
            const float nx = -dy / len * halfW, ny = dx / len * halfW;
            const SDL_FColor c{cr, cg, cb, ca};
            SDL_Vertex v[4] = {
                {{x0 + nx, y0 + ny}, c, {0, 0}},
                {{x1 + nx, y1 + ny}, c, {0, 0}},
                {{x1 - nx, y1 - ny}, c, {0, 0}},
                {{x0 - nx, y0 - ny}, c, {0, 0}}
            };
            const int idx[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
        };
        auto drawAdditiveRing = [&](float cx, float cy, float r, float halfW, int segs,
                                    float cr, float cg, float cb, float ca) {
            if (r <= 0.5f || segs < 4) return;
            std::vector<SDL_Vertex> verts;
            std::vector<int> idx;
            verts.reserve(static_cast<std::size_t>(segs + 1) * 2);
            idx.reserve(static_cast<std::size_t>(segs) * 6);
            const SDL_FColor c{cr, cg, cb, ca};
            const float step = 6.2831853f / static_cast<float>(segs);
            const float rIn = std::max(0.5f, r - halfW);
            const float rOut = r + halfW;
            for (int i = 0; i <= segs; ++i) {
                const float a = static_cast<float>(i) * step;
                const float ca0 = std::cos(a), sa0 = std::sin(a);
                verts.push_back(SDL_Vertex{{cx + ca0 * rOut, cy + sa0 * rOut}, c, {0, 0}});
                verts.push_back(SDL_Vertex{{cx + ca0 * rIn, cy + sa0 * rIn}, c, {0, 0}});
                if (i > 0) {
                    const int b = (i - 1) * 2;
                    idx.insert(idx.end(), {b, b + 2, b + 3, b, b + 3, b + 1});
                }
            }
            SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
        };
        for (const auto& fx : *extras.skillEffects) {
            const float p = std::clamp(fx.ageSec / std::max(0.05f, fx.durationSec), 0.0f, 1.0f);
            const Uint8 alpha = static_cast<Uint8>(235.0f * (1.0f - p * 0.85f));
            const float fx1 = (fx.fromX - camX) * scale;
            const float fy1 = (fx.fromY - camY) * scale;
            const float fx2 = (fx.toX - camX) * scale;
            const float fy2 = (fx.toY - camY) * scale;
            const float baseR = std::max(18.0f, fx.radius) * scale;
            std::string ef = fx.effect;
            for (char& ch : ef) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

            if (ef == "SNARE") {
                const float r = baseR * (0.35f + 0.65f * std::min(1.0f, p * 2.2f));
                drawCircleRing(fx2, fy2, r, 16, 218, 175, 88, alpha);
                drawCircleRing(fx2, fy2, r * 0.55f, 12, 240, 205, 120, alpha);
                SDL_SetRenderDrawColor(renderer, 210, 165, 80, alpha);
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 0.785398f;
                    SDL_RenderLine(renderer, fx2, fy2, fx2 + std::cos(a) * r, fy2 + std::sin(a) * r);
                }
            } else if (ef == "ARROW_RAIN") {
                drawCircleRing(fx2, fy2, baseR, 20, 235, 190, 95, static_cast<Uint8>(alpha * 0.5f));
                SDL_Texture* arrowTex = assets_.getProjectile(1);
                for (int k = 0; k < 10; ++k) {
                    const float phase = std::fmod(p * 1.4f + static_cast<float>(k) * 0.13f, 1.0f);
                    const float ang = static_cast<float>(k) * 2.39996f;
                    const float dist = baseR * (0.18f + 0.72f * (static_cast<float>((k * 37) % 100) / 100.0f));
                    const float tx = fx2 + std::cos(ang) * dist;
                    const float ty = fy2 + std::sin(ang) * dist;
                    const float dropY = ty - (1.0f - phase) * 95.0f * scale;
                    if (arrowTex) {
                        const float asz = ts * 0.85f * scale;
                        SDL_FRect dst{tx - asz * 0.5f, dropY - asz * 0.5f, asz, asz};
                        SDL_SetTextureAlphaMod(arrowTex, alpha);
                        SDL_RenderTextureRotated(renderer, arrowTex, nullptr, &dst, 90.0, nullptr, SDL_FLIP_NONE);
                        SDL_SetTextureAlphaMod(arrowTex, 255);
                    } else {
                        SDL_SetRenderDrawColor(renderer, 255, 230, 140, alpha);
                        SDL_RenderLine(renderer, tx, dropY - 10.0f * scale, tx, dropY + 4.0f * scale);
                    }
                    if (phase > 0.75f) {
                        drawCircleRing(tx, ty, 8.0f * scale * (phase - 0.75f) * 4.0f, 8, 255, 225, 140, alpha);
                    }
                }
            } else if (ef == "FROST_NOVA") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p * 0.85f;
                const float r = baseR * (0.25f + 0.75f * p);
                drawAdditiveRing(fx2, fy2, r, 2.2f * scale, 20, 0.49f, 0.88f, 1.0f, 0.85f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.7f, 1.4f * scale, 16, 0.86f, 0.97f, 1.0f, 0.75f * fade);
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 0.785398f + p * 0.4f;
                    drawAdditiveQuadSeg(fx2, fy2, fx2 + std::cos(a) * r, fy2 + std::sin(a) * r, 1.2f * scale, 0.68f, 0.93f, 1.0f, 0.7f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "METEOR") {
                drawCircleRing(fx2, fy2, baseR, 20, 255, 105, 45, alpha);
                if (p < 0.55f) {
                    const float fall = p / 0.55f;
                    const float mx = fx2 + (1.0f - fall) * 48.0f * scale;
                    const float my = fy2 - (1.0f - fall) * 140.0f * scale;
                    drawDot(mx, my, 16.0f * scale, 255, 110, 30, 230);
                    drawDot(mx, my, 8.0f * scale, 255, 235, 140, 255);
                } else {
                    const float boom = (p - 0.55f) / 0.45f;
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                    drawAdditiveRing(fx2, fy2, baseR * (0.3f + 0.9f * boom), 3.0f * scale, 20, 1.0f, 0.7f, 0.27f, 0.85f * (1.0f - boom));
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    drawDot(fx2, fy2, 22.0f * scale * (1.0f - boom), 255, 140, 40, alpha);
                }
            } else if (ef == "BOLT" || ef == "SHOCK" || ef == "ELECTRIFY") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p * 0.85f;
                const float dx = fx2 - fx1;
                const float dy = fy2 - fy1;
                const float len = std::max(1.0f, std::hypot(dx, dy));
                const float nx = -dy / len;
                const float ny = dx / len;
                float px0 = fx1, py0 = fy1;
                for (int s = 1; s <= 5; ++s) {
                    const float t = static_cast<float>(s) / 5.0f;
                    const float jit = (s < 5) ? std::sin(static_cast<float>(nowMs) * 0.04f + static_cast<float>(s) * 2.1f) * 9.0f * scale : 0.0f;
                    const float px1 = fx1 + dx * t + nx * jit;
                    const float py1 = fy1 + dy * t + ny * jit;
                    drawAdditiveQuadSeg(px0, py0, px1, py1, 2.0f * scale, 0.43f, 0.82f, 1.0f, 0.78f * fade);
                    drawAdditiveQuadSeg(px0, py0, px1, py1, 0.9f * scale, 0.96f, 0.99f, 1.0f, 0.9f * fade);
                    px0 = px1; py0 = py1;
                }
                drawAdditiveRing(fx2, fy2, baseR * (0.4f + 0.6f * p), 1.8f * scale, 14, 0.63f, 0.92f, 1.0f, 0.82f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "BLINK" || ef == "BASH" || ef == "DASH" || ef == "DUST") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p * 0.85f;
                const bool violet = (ef == "BLINK");
                const float cr = violet ? 0.75f : 0.88f, cg = violet ? 0.47f : 0.80f, cb = violet ? 1.0f : 0.65f;
                drawAdditiveQuadSeg(fx1, fy1, fx2, fy2, 2.5f * scale * (1.0f - p * 0.5f), cr, cg, cb, 0.65f * fade);
                drawAdditiveRing(fx2, fy2, baseR * (0.35f + 0.65f * p), 1.8f * scale, 14, cr, cg, cb, 0.8f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "PULL") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p * 0.85f;
                const float r = baseR * (1.0f - 0.75f * p);
                drawAdditiveRing(fx2, fy2, r, 2.0f * scale, 16, 0.43f, 0.92f, 1.0f, 0.85f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.6f, 1.4f * scale, 12, 0.86f, 0.98f, 1.0f, 0.75f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "SPIN" || ef == "SHOCKWAVE" || ef == "EMPOWER_BURST" || ef == "EMPOWER_PULSE") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p * 0.85f;
                const float r = baseR * (0.3f + 0.8f * p);
                drawAdditiveRing(fx2, fy2, r, 2.4f * scale, 18, 1.0f, 0.86f, 0.39f, 0.85f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.65f, 1.6f * scale, 14, 1.0f, 0.97f, 0.78f, 0.75f * fade);
                for (int i = 0; i < 6; ++i) {
                    const float a = p * 8.0f + static_cast<float>(i) * 1.0472f;
                    drawDot(fx2 + std::cos(a) * r, fy2 + std::sin(a) * r, 4.5f * scale, 255, 240, 150, alpha);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "TELEGRAPH_CIRCLE" || ef == "TELEGRAPH_LINE") {
                drawCircleRing(fx2, fy2, baseR, 20, 255, 70, 60, alpha);
                drawCircleRing(fx2, fy2, baseR * p, 16, 255, 130, 110, alpha);
            } else if (ef == "TETHER") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float dx = fx2 - fx1, dy = fy2 - fy1;
                const float len = std::max(1.0f, std::hypot(dx, dy));
                const float nx = -dy / len, ny = dx / len;
                constexpr int kSteps = 10;
                float prevX0 = fx1, prevY0 = fy1, prevX1 = fx1, prevY1 = fy1;
                for (int s = 1; s <= kSteps; ++s) {
                    const float t = static_cast<float>(s) / kSteps;
                    const float env = std::sin(t * 3.1415926f);
                    const float wave = std::sin(t * 9.0f - p * 16.0f) * 7.0f * scale * env;
                    const float cx = fx1 + dx * t;
                    const float cy = fy1 + dy * t;
                    const float xA = cx + nx * wave, yA = cy + ny * wave;
                    const float xB = cx - nx * wave, yB = cy - ny * wave;
                    drawAdditiveQuadSeg(prevX0, prevY0, xA, yA, 1.8f * scale, 0.13f, 0.83f, 0.93f, 0.85f * fade);
                    drawAdditiveQuadSeg(prevX1, prevY1, xB, yB, 1.5f * scale, 0.91f, 0.47f, 0.97f, 0.75f * fade);
                    prevX0 = xA; prevY0 = yA; prevX1 = xB; prevY1 = yB;
                }
                drawAdditiveRing(fx2, fy2, baseR * (1.1f - 0.85f * p), 2.2f * scale, 18, 0.13f, 0.83f, 0.93f, 0.9f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "PULSE_RING") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float r = baseR * (0.4f + 0.85f * p);
                drawAdditiveRing(fx2, fy2, r, 2.5f * scale * (1.0f - 0.5f * p), 20, 0.91f, 0.47f, 0.97f, 0.9f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.65f, 1.8f * scale, 16, 1.0f, 0.85f, 1.0f, 0.75f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "LINK_RING") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float rOuter = baseR * (1.25f - 0.70f * p);
                const float rInner = baseR * (0.72f + 0.08f * std::sin(p * 12.566f));
                drawAdditiveRing(fx2, fy2, rOuter, 2.2f * scale, 22, 0.13f, 0.83f, 0.93f, 0.88f * fade);
                drawAdditiveRing(fx2, fy2, rInner, 1.6f * scale, 18, 0.99f, 0.88f, 0.28f, 0.80f * fade);
                for (int i = 0; i < 4; ++i) {
                    const float a = static_cast<float>(i) * 1.5707963f + p * 2.4f;
                    const float ca = std::cos(a), sa = std::sin(a);
                    drawAdditiveQuadSeg(fx2 + ca * (rOuter + 4.0f * scale), fy2 + sa * (rOuter + 4.0f * scale),
                                        fx2 + ca * rInner, fy2 + sa * rInner,
                                        1.4f * scale, 0.13f, 0.83f, 0.93f, 0.85f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "FINISHER_BURST") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float r = baseR * (0.18f + 1.02f * p);
                if (p < 0.45f) {
                    const float cf = 1.0f - (p / 0.45f);
                    drawAdditiveRing(fx2, fy2, baseR * 0.25f * (1.0f - p), 5.0f * scale * cf, 16, 0.88f, 0.99f, 1.0f, 0.95f * cf);
                }
                drawAdditiveRing(fx2, fy2, r, 4.4f * scale * (1.0f - 0.35f * p), 28, 0.91f, 0.47f, 0.97f, 0.94f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.72f, 3.0f * scale, 24, 0.13f, 0.83f, 0.93f, 0.88f * fade);
                for (int i = 0; i < 12; ++i) {
                    const float a = static_cast<float>(i) * 0.5235988f + p * 0.85f;
                    const float inner = r * 0.20f;
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * inner, fy2 + std::sin(a) * inner,
                                        fx2 + std::cos(a) * r, fy2 + std::sin(a) * r,
                                        2.2f * scale * fade, 1.0f, 0.94f, 1.0f, 0.88f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "HEAL_PULSE") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float r = baseR * (0.30f + 0.82f * p);
                drawAdditiveRing(fx2, fy2, r, 2.4f * scale * (1.0f - 0.35f * p), 22, 0.29f, 0.87f, 0.50f, 0.88f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.68f, 1.8f * scale, 18, 0.22f, 0.74f, 0.97f, 0.82f * fade);
                for (int i = 0; i < 6; ++i) {
                    const float a = static_cast<float>(i) * 1.0471975f + p * 1.2f;
                    const float rx = fx2 + std::cos(a) * r * 0.82f;
                    const float ry = fy2 + std::sin(a) * r * 0.82f - p * 18.0f * scale;
                    drawAdditiveQuadSeg(rx, ry + 10.0f * scale, rx, ry - 10.0f * scale,
                                        1.5f * scale, 0.45f, 0.96f, 0.72f, 0.80f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "SHATTER") {
                const float fade = 1.0f - p;
                const float r = baseR * (0.35f + 0.70f * p);
                drawCircleRing(fx2, fy2, r, 16, 251, 191, 36, static_cast<Uint8>(190.0f * fade));
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                drawAdditiveRing(fx2, fy2, r * 0.85f, 2.0f * scale * fade, 16, 0.98f, 0.75f, 0.14f, 0.82f * fade);
                const float sag = p * p * 18.0f * scale;
                for (int i = 0; i < 10; ++i) {
                    const float a = static_cast<float>(i) * 0.6283185f + 0.25f;
                    const float d0 = baseR * (0.15f + 0.45f * p);
                    const float d1 = baseR * (0.35f + 0.85f * p);
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * d0, fy2 + std::sin(a) * d0 + sag * 0.5f,
                                        fx2 + std::cos(a) * d1, fy2 + std::sin(a) * d1 + sag,
                                        1.7f * scale * fade, 0.99f, 0.82f, 0.36f, 0.88f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "SCAN_WAVE") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float r = baseR * (0.15f + 1.00f * p);
                drawAdditiveRing(fx2, fy2, r, 1.8f * scale, 28, 0.13f, 0.83f, 0.93f, 0.92f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.78f, 1.1f * scale, 22, 0.40f, 0.91f, 0.98f, 0.55f * fade);
                for (int i = 0; i < 4; ++i) {
                    const float a = static_cast<float>(i) * 1.5707963f + p * 1.8f;
                    const float ca = std::cos(a), sa = std::sin(a);
                    drawAdditiveQuadSeg(fx2 + ca * (r - 6.0f * scale), fy2 + sa * (r - 6.0f * scale),
                                        fx2 + ca * (r + 6.0f * scale), fy2 + sa * (r + 6.0f * scale),
                                        1.5f * scale, 0.55f, 0.96f, 1.0f, 0.85f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "TRAP_BLAST") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float r = baseR * (0.22f + 0.98f * p);
                if (p < 0.40f) {
                    const float cf = 1.0f - (p / 0.40f);
                    drawAdditiveRing(fx2, fy2, baseR * 0.28f * (1.0f - p), 5.5f * scale * cf, 16, 1.0f, 0.58f, 0.22f, 0.95f * cf);
                }
                drawAdditiveRing(fx2, fy2, r, 4.2f * scale * (1.0f - 0.35f * p), 24, 1.0f, 0.26f, 0.20f, 0.92f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.68f, 2.6f * scale, 20, 1.0f, 0.72f, 0.24f, 0.86f * fade);
                for (int i = 0; i < 10; ++i) {
                    const float a = static_cast<float>(i) * 0.6283185f + ((i % 2 == 0) ? 0.14f : -0.14f);
                    const float inner = r * 0.22f;
                    const float spike = r * ((i % 2 == 0) ? 1.08f : 0.86f);
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * inner, fy2 + std::sin(a) * inner,
                                        fx2 + std::cos(a) * spike, fy2 + std::sin(a) * spike,
                                        2.1f * scale * fade, 1.0f, 0.65f, 0.25f, 0.88f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "RADIAL_BURST") {
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                const float fade = 1.0f - p;
                const float r = baseR * (0.2f + 1.05f * p);
                drawAdditiveRing(fx2, fy2, r, 4.0f * scale * (1.0f - 0.4f * p), 28, 0.91f, 0.47f, 0.97f, 0.92f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.72f, 2.8f * scale, 24, 0.13f, 0.83f, 0.93f, 0.85f * fade);
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 0.7853981f + p * 0.6f;
                    const float inner = r * 0.25f;
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * inner, fy2 + std::sin(a) * inner,
                                        fx2 + std::cos(a) * r, fy2 + std::sin(a) * r,
                                        2.0f * scale * fade, 1.0f, 0.9f, 1.0f, 0.85f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else {
                SDL_SetRenderDrawColor(renderer, 110, 220, 255, alpha);
                SDL_RenderLine(renderer, fx1, fy1, fx2, fy2);
                const float rad = baseR * (0.4f + 0.6f * p);
                drawCircleRing(fx2, fy2, rad, 16, 255, 225, 110, alpha);
                drawCircleRing(fx2, fy2, rad * 0.6f, 12, 130, 225, 255, alpha);
            }
        }
    }

    // Projectiles (real rotated projectile sprites, with orb fallback)
    if (extras.projectiles) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (const auto& [_, pr] : *extras.projectiles) {
            const float worldPx = pr.free ? pr.px : (pr.tileX + 0.5f) * ts;
            const float worldPy = pr.free ? pr.py : (pr.tileY + 0.5f) * ts;
            const float px = std::round((worldPx - camX) * scale);
            const float py = std::round((worldPy - camY) * scale);
            float dirX = 1.0f, dirY = 0.0f;
            if (pr.free) {
                const float spd = std::hypot(pr.vx, pr.vy);
                if (spd > 0.001f) {
                    dirX = pr.vx / spd;
                    dirY = pr.vy / spd;
                }
            } else {
                switch (protocol::primaryCardinal(pr.direction)) {
                    case protocol::Direction::RIGHT: dirX = 1.0f; dirY = 0.0f; break;
                    case protocol::Direction::DOWN:  dirX = 0.0f; dirY = 1.0f; break;
                    case protocol::Direction::LEFT:  dirX = -1.0f; dirY = 0.0f; break;
                    case protocol::Direction::UP:    dirX = 0.0f; dirY = -1.0f; break;
                    default: break;
                }
            }
            {
                const float trailLen = 20.0f * scale;
                const float halfW = 3.2f * scale;
                const float nx = -dirY * halfW, ny = dirX * halfW;
                const float tx = px - dirX * trailLen, ty = py - dirY * trailLen;
                const SDL_FColor headC{1.0f, 0.90f, 0.62f, 0.55f};
                const SDL_FColor tailC{0.45f, 0.88f, 1.0f, 0.0f};
                SDL_Vertex tv[4] = {
                    {{px + nx, py + ny}, headC, {0, 0}},
                    {{px - nx, py - ny}, headC, {0, 0}},
                    {{tx - nx * 0.25f, ty - ny * 0.25f}, tailC, {0, 0}},
                    {{tx + nx * 0.25f, ty + ny * 0.25f}, tailC, {0, 0}}
                };
                const int tidx[6] = {0, 1, 2, 0, 2, 3};
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
                SDL_RenderGeometry(renderer, nullptr, tv, 4, tidx, 6);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            }
            if (SDL_Texture* ptex = assets_.getProjectile(pr.spriteId)) {
                const float drawSz = ts * scale;
                SDL_FRect dst{px - drawSz * 0.5f, py - drawSz * 0.5f, drawSz, drawSz};
                double angleDeg = 0.0;
                if (pr.free) {
                    angleDeg = std::atan2(static_cast<double>(pr.vy), static_cast<double>(pr.vx)) * (180.0 / 3.14159265358979323846);
                } else {
                    switch (protocol::primaryCardinal(pr.direction)) {
                        case protocol::Direction::RIGHT: angleDeg = 0.0; break;
                        case protocol::Direction::DOWN: angleDeg = 90.0; break;
                        case protocol::Direction::LEFT: angleDeg = 180.0; break;
                        case protocol::Direction::UP: angleDeg = 270.0; break;
                        default: angleDeg = 0.0; break;
                    }
                }
                SDL_RenderTextureRotated(renderer, ptex, nullptr, &dst, angleDeg, nullptr, SDL_FLIP_NONE);
            } else {
                const float halo = 12.0f * scale;
                const float core = 6.0f * scale;
                SDL_SetRenderDrawColor(renderer, 255, 160, 60, 120);
                SDL_FRect hRect{px - halo * 0.5f, py - halo * 0.5f, halo, halo};
                SDL_RenderFillRect(renderer, &hRect);
                SDL_SetRenderDrawColor(renderer, 255, 245, 180, 255);
                SDL_FRect cRect{px - core * 0.5f, py - core * 0.5f, core, core};
                SDL_RenderFillRect(renderer, &cRect);
            }
        }
    }

    // Sprite-sheet impact/spell animations
    if (extras.activeAnimations && extras.animationCatalog) {
        for (const auto& aa : *extras.activeAnimations) {
            auto ait = extras.animationCatalog->find(aa.animationId);
            if (ait == extras.animationCatalog->end()) continue;
            const auto& def = ait->second;
            SDL_Texture* tex = assets_.getAnimation(def.spriteSheetId);
            if (!tex) continue;
            float texW = 0.0f, texH = 0.0f;
            if (!SDL_GetTextureSize(tex, &texW, &texH) || texW <= 0.0f || texH <= 0.0f) continue;
            const int frames = std::max(1, def.frameCount);
            const float frameMs = static_cast<float>(std::max(1, def.frameDurationMs));
            const float totalSec = static_cast<float>(frames) * frameMs * 0.001f;
            if (aa.ageSec >= totalSec) continue;
            const float animProg = std::clamp(aa.ageSec / std::max(0.01f, totalSec), 0.0f, 1.0f);
            const float endFade = (animProg > 0.75f) ? (1.0f - (animProg - 0.75f) / 0.25f) : 1.0f;
            const float fw = texW / static_cast<float>(frames);
            const int frame = std::clamp(static_cast<int>(aa.ageSec * 1000.0f / frameMs), 0, frames - 1);
            SDL_FRect src{static_cast<float>(frame) * fw, 0.0f, fw, texH};
            const float drawW = fw * scale;
            const float drawH = texH * scale;
            const float ax = std::round(((aa.tileX + 0.5f) * ts - camX) * scale - drawW * 0.5f);
            const float ay = std::round(((aa.tileY + 0.5f) * ts - camY) * scale - drawH * 0.5f);
            SDL_FRect dst{ax, ay, drawW, drawH};
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(255.0f * endFade));
            SDL_RenderTextureRotated(renderer, tex, &src, &dst, static_cast<double>(aa.angleDeg), nullptr, SDL_FLIP_NONE);
            if (aa.additive) {
                const float glowW = drawW * 1.06f;
                const float glowH = drawH * 1.06f;
                SDL_FRect gDst{ax - (glowW - drawW) * 0.5f, ay - (glowH - drawH) * 0.5f, glowW, glowH};
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_ADD);
                SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(155.0f * endFade));
                SDL_RenderTextureRotated(renderer, tex, &src, &gDst, static_cast<double>(aa.angleDeg), nullptr, SDL_FLIP_NONE);
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            }
            SDL_SetTextureAlphaMod(tex, 255);
        }
    }

    // Quest guide directional waypoints (on-screen markers + off-screen edge compass). Tilted: drawn upright by render().
    if (extras.questGuides && !extras.questGuides->empty() && standingMap_ == nullptr) {
        const float playerPx = (extras.hasFocusEntity ? (extras.focusTileX + 0.5f) * ts : camX + viewWorldW * 0.5f);
        const float playerPy = (extras.hasFocusEntity ? (extras.focusTileY + 0.5f) * ts : camY + viewWorldH * 0.5f);
        drawQuestGuides(renderer, map, extras, static_cast<float>(screenWidth), static_cast<float>(screenHeight), playerPx, playerPy, ts, nowMs,
                        [&](float wx, float wy, float& sx, float& sy) { sx = (wx - camX) * scale; sy = (wy - camY) * scale; });
    }
    if (!map.moral.empty() && map.moral != "SAFE_ZONE" && standingMap_ == nullptr) {
        const float focusPx = (extras.hasFocusEntity ? (extras.focusTileX + 0.5f) * ts : camX + viewWorldW * 0.5f);
        const float focusPy = (extras.hasFocusEntity ? (extras.focusTileY + 0.5f) * ts : camY + viewWorldH * 0.5f);
        drawWarpMarkers(renderer, map, extras, focusPx, focusPy, ts, nowMs,
                        [&](float wx, float wy, float& sx, float& sy) { sx = (wx - camX) * scale; sy = (wy - camY) * scale; });
    }

    // Combat & ambient particles
    if (extras.particles && !extras.particles->empty()) {
        for (const auto& pt : *extras.particles) {
            const float progress = std::clamp(pt.ageSec / std::max(0.05f, pt.durationSec), 0.0f, 1.0f);
            const float alphaF = 1.0f - progress * progress;
            const Uint8 alpha = static_cast<Uint8>(std::clamp(alphaF, 0.0f, 1.0f) * 235.0f);
            const float sz = std::max(1.5f, pt.size * (1.0f - 0.35f * progress) * (0.65f + 0.35f * scale));
            const float cx = (pt.tileX * ts - camX) * scale;
            const float cy = (pt.tileY * ts - camY) * scale;
            SDL_SetRenderDrawBlendMode(renderer, pt.additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
            const float spd = std::hypot(pt.vx, pt.vy);
            if (pt.streak && spd > 0.35f) {
                const float dirX = pt.vx / spd, dirY = pt.vy / spd;
                const float tailLen = std::min(14.0f * scale, spd * 2.4f * scale) * (1.0f - 0.45f * progress);
                const float nx = -dirY * (sz * 0.45f), ny = dirX * (sz * 0.45f);
                const float tx = cx - dirX * tailLen, ty = cy - dirY * tailLen;
                const SDL_FColor headC{pt.r / 255.0f, pt.g / 255.0f, pt.b / 255.0f, alphaF * 0.92f};
                const SDL_FColor tailC{pt.r / 255.0f, pt.g / 255.0f, pt.b / 255.0f, 0.0f};
                SDL_Vertex v[4] = {
                    {{cx + nx, cy + ny}, headC, {0, 0}},
                    {{cx - nx, cy - ny}, headC, {0, 0}},
                    {{tx - nx * 0.3f, ty - ny * 0.3f}, tailC, {0, 0}},
                    {{tx + nx * 0.3f, ty + ny * 0.3f}, tailC, {0, 0}}
                };
                const int idx[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
            } else {
                const float px = std::round(cx - sz * 0.5f);
                const float py = std::round(cy - sz * 0.5f);
                SDL_SetRenderDrawColor(renderer, pt.r, pt.g, pt.b, alpha);
                SDL_FRect pRect{px, py, sz, sz};
                SDL_RenderFillRect(renderer, &pRect);
            }
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    }

    // Floating combat / XP text (arcing hop + scale pop + crisp outline). Tilted: drawn upright by render().
    if (standingMap_ == nullptr) {
        drawFloatingTexts(renderer, map, spriteProfile, extras, [&](float wx, float wy, float& sx, float& sy, float& k) {
            sx = (wx - camX) * scale;
            sy = (wy - camY) * scale;
            k = scale;
        });
        drawReadyBubbles(renderer, map, extras, nowMs, [&](float wx, float wy, float& sx, float& sy, float& k) {
            sx = (wx - camX) * scale;
            sy = (wy - camY) * scale;
            k = scale;
        });
    }

    // Procedural map weather (RAIN / STORM / SNOW)
    if (map.weather == "RAIN" || map.weather == "STORM" || map.weather == "SNOW") {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const int count = std::clamp(static_cast<int>(45.0f + map.weatherIntensity * 75.0f), 15, 140);
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const bool isSnow = (map.weather == "SNOW");
        SDL_SetRenderDrawColor(renderer, isSnow ? 240 : 165, isSnow ? 248 : 205, 255, isSnow ? 175 : 135);
        for (int i = 0; i < count; ++i) {
            const float sx = std::fmod(static_cast<float>(i * 97 + 31) + tSec * (isSnow ? 24.0f : -120.0f) + static_cast<float>(screenWidth) * 2.0f,
                                       static_cast<float>(std::max(1, screenWidth)));
            const float sy = std::fmod(static_cast<float>(i * 53 + 17) + tSec * (isSnow ? 55.0f : 420.0f),
                                       static_cast<float>(std::max(1, screenHeight)));
            if (isSnow) {
                SDL_FRect flake{sx, sy, 3.0f, 3.0f};
                SDL_RenderFillRect(renderer, &flake);
            } else {
                SDL_RenderLine(renderer, sx, sy, sx - 6.0f, sy + 16.0f);
            }
        }
        if (map.weather == "STORM") {
            const float cycle = std::fmod(tSec, 8.4f);
            float flash = 0.0f;
            if (cycle < 0.14f) {
                flash = 1.0f - (cycle / 0.14f);
            } else if (cycle > 0.24f && cycle < 0.42f) {
                flash = 0.72f * (1.0f - (cycle - 0.24f) / 0.18f);
            }
            if (flash > 0.01f) {
                const Uint8 la = static_cast<Uint8>(std::clamp(flash * (85.0f + map.weatherIntensity * 70.0f), 0.0f, 165.0f));
                SDL_SetRenderDrawColor(renderer, 210, 226, 255, la);
                SDL_FRect fRect{0.0f, 0.0f, static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
                SDL_RenderFillRect(renderer, &fRect);
            }
        }
    }

    // Ambient map light + day/night tint
    Uint8 ambR = 255, ambG = 255, ambB = 255;
    parseHexRgb(map.ambientLightHex, ambR, ambG, ambB);
    const float night = std::clamp(1.0f - daylight, 0.0f, 1.0f);
    if (night > 0.02f || ambR < 245 || ambG < 245 || ambB < 245) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const Uint8 tintR = static_cast<Uint8>(std::min<int>(255, (ambR / 4) + (night > 0.02f ? 16 : 0)));
        const Uint8 tintG = static_cast<Uint8>(std::min<int>(255, (ambG / 4) + (night > 0.02f ? 24 : 0)));
        const Uint8 tintB = static_cast<Uint8>(std::min<int>(255, (ambB / 3) + (night > 0.02f ? 56 : 0)));
        const int ambDark = (255 - std::min({ambR, ambG, ambB})) / 3;
        const Uint8 alpha = static_cast<Uint8>(std::clamp(static_cast<int>(night * 115.0f) + ambDark, 0, 170));
        SDL_SetRenderDrawColor(renderer, tintR, tintG, tintB, alpha);
        SDL_FRect screenRect{0.0f, 0.0f, static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
        SDL_RenderFillRect(renderer, &screenRect);
    }

    // The map's colour grade, over the whole screen (tilted, render() lays it over the screen after the warp instead).
    if (map.grade && standingMap_ == nullptr) {
        drawGrade(renderer, gradeStyleFrom(true, map.gradeKeyHex, map.gradeShadowHex, map.gradeStrength, map.gradeLightFrom,
                                           map.gradeVignette), static_cast<float>(screenWidth), static_cast<float>(screenHeight));
    }

    // The map's own ambient particles (`motes`), glowing over everything below. Tilted, render() draws them on the screen
    // after the warp instead (here they would be spread over the much larger flat picture).
    if (!map.motesStyle.empty()) {
        if (standingMap_ == nullptr) {
            drawMapMotes(renderer, map, static_cast<float>(screenWidth), static_cast<float>(screenHeight), nowMs, scale);
        }
    }
    // Gentle drifting ambient motes (sun-motes by day, pulsing fireflies at night) when the map names none of its own
    else if (map.weather.empty() || map.weather == "NONE" || map.weather == "CLEAR") {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const bool fireflies = (night > 0.25f);
        for (int i = 0; i < 20; ++i) {
            const float mx = std::fmod(static_cast<float>(i * 113 + 29) + tSec * (fireflies ? 10.0f : 14.0f) +
                                       std::sin(tSec * 0.7f + static_cast<float>(i)) * 18.0f + static_cast<float>(screenWidth) * 2.0f,
                                       static_cast<float>(std::max(1, screenWidth)));
            const float my = std::fmod(static_cast<float>(i * 71 + 19) + tSec * (fireflies ? -8.0f : 9.0f) +
                                       std::cos(tSec * 0.9f + static_cast<float>(i) * 1.3f) * 14.0f + static_cast<float>(screenHeight) * 2.0f,
                                       static_cast<float>(std::max(1, screenHeight)));
            const float pulse = 0.45f + 0.55f * std::sin(tSec * (fireflies ? 3.2f : 1.6f) + static_cast<float>(i) * 1.7f);
            const Uint8 ma = static_cast<Uint8>((fireflies ? 155.0f : 65.0f) * pulse);
            if (fireflies) {
                SDL_SetRenderDrawColor(renderer, 188, 245, 115, ma);
                SDL_FRect fRect{mx, my, 3.0f, 3.0f};
                SDL_RenderFillRect(renderer, &fRect);
            } else {
                SDL_SetRenderDrawColor(renderer, 255, 244, 195, ma);
                SDL_FRect mRect{mx, my, 2.0f, 2.0f};
                SDL_RenderFillRect(renderer, &mRect);
            }
        }
    }

    // Additive 2D dynamic lighting (lantern halos at night + projectile/orb/skill glows)
    if (glowTexture_) {
        auto drawGlow = [&](float cx, float cy, float radiusPx, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
            SDL_SetTextureColorMod(glowTexture_, r, g, b);
            SDL_SetTextureAlphaMod(glowTexture_, a);
            SDL_FRect dst{cx - radiusPx, cy - radiusPx, radiusPx * 2.0f, radiusPx * 2.0f};
            SDL_RenderTexture(renderer, glowTexture_, nullptr, &dst);
        };
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const bool darkEnv = (night > 0.08f || ambR < 245 || ambG < 245 || ambB < 245);
        if (darkEnv) {
            const float flicker = 0.92f + 0.08f * std::sin(tSec * 5.0f);
            const Uint8 lanternA = static_cast<Uint8>(std::clamp(45.0f + night * 95.0f, 35.0f, 135.0f));
            for (const auto& ent : entities) {
                const float ex = ((ent.tileX + 0.5f) * ts - camX) * scale;
                const float ey = ((ent.tileY + 0.5f) * ts - camY) * scale;
                const float rad = (ent.paperdollLayers.empty() ? 38.0f : 64.0f) * scale * flicker;
                drawGlow(ex, ey, rad, 255, 212, 135, ent.paperdollLayers.empty() ? static_cast<Uint8>(lanternA / 2) : lanternA);
            }
        }
        auto drawMapLight = [&](const world::MapLight& ml, float offX, float offY) {
            const float lx = ((ml.tileX + offX + 0.5f) * ts - camX) * scale;
            const float ly = ((ml.tileY + offY + 0.5f) * ts - camY) * scale;
            const float flk = ml.flicker ? (0.90f + 0.10f * std::sin(tSec * 6.5f + ml.tileX * 1.7f + ml.tileY)) : 1.0f;
            const float rad = ml.radiusTiles * ts * scale * flk;
            if (lx + rad < 0.0f || lx - rad > static_cast<float>(screenWidth) ||
                ly + rad < 0.0f || ly - rad > static_cast<float>(screenHeight)) {
                return;
            }
            Uint8 lr = 255, lg = 204, lb = 119;
            parseHexRgb(ml.colorHex, lr, lg, lb);
            const float envBoost = darkEnv ? 1.0f : 0.45f;
            const Uint8 la = static_cast<Uint8>(std::clamp(ml.intensity * envBoost * 155.0f, 0.0f, 220.0f));
            if (la > 2) drawGlow(lx, ly, rad, lr, lg, lb, la);
        };
        if (standingMap_ == nullptr) {
            for (const auto& ml : map.lights) {
                drawMapLight(ml, 0.0f, 0.0f);
            }
            if (extras.neighborMaps) {
                for (const auto& nb : *extras.neighborMaps) {
                    if (!nb.map || (nb.dx == 0 && nb.dy == 0)) continue;
                    for (const auto& ml : nb.map->lights) {
                        drawMapLight(ml, static_cast<float>(nb.dx), static_cast<float>(nb.dy));
                    }
                }
            }
        }
        if (extras.projectiles) {
            for (const auto& [_, pr] : *extras.projectiles) {
                const float px = (pr.px - camX) * scale;
                const float py = (pr.py - camY) * scale;
                drawGlow(px, py, 24.0f * scale, 255, 224, 145, 95);
            }
        }
        if (extras.healthOrbs) {
            for (const auto& orb : *extras.healthOrbs) {
                const float ox = ((orb.x + 0.5f) * ts - camX) * scale;
                const float oy = ((orb.y + 0.5f) * ts - camY) * scale;
                drawGlow(ox, oy, 26.0f * scale, 245, 72, 95, 110);
            }
        }
        if (extras.skillEffects) {
            for (const auto& fx : *extras.skillEffects) {
                const float prog = std::clamp(fx.ageSec / std::max(0.05f, fx.durationSec), 0.0f, 1.0f);
                const float sx = (fx.toX - camX) * scale;
                const float sy = (fx.toY - camY) * scale;
                const Uint8 fa = static_cast<Uint8>(135.0f * (1.0f - prog));
                std::string ef = fx.effect;
                for (char& ch : ef) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                Uint8 gr = 155, gg = 215, gb = 255;
                if (ef == "TRAP_BLAST" || ef == "METEOR") {
                    gr = 255; gg = 110; gb = 60;
                } else if (ef == "HEAL_PULSE") {
                    gr = 80; gg = 235; gb = 165;
                } else if (ef == "SCAN_WAVE") {
                    gr = 45; gg = 220; gb = 245;
                } else if (ef == "FROST_NOVA") {
                    gr = 110; gg = 228; gb = 255;
                } else if (ef == "SHATTER" || ef == "SPIN" || ef == "SHOCKWAVE") {
                    gr = 255; gg = 210; gb = 105;
                } else if (ef == "FINISHER_BURST" || ef == "RADIAL_BURST" || ef == "TETHER" || ef == "LINK_RING") {
                    gr = 215; gg = 130; gb = 255;
                }
                drawGlow(sx, sy, std::max(28.0f, fx.radius * 1.4f) * scale, gr, gg, gb, fa);
            }
        }
        SDL_SetTextureColorMod(glowTexture_, 255, 255, 255);
        SDL_SetTextureAlphaMod(glowTexture_, 255);
    }
}

} // namespace morgana::render
