#include "render/GpuShaderPass.hpp"
#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::render {

using namespace detail;

GpuCapabilities GpuCapabilities::query(SDL_Renderer* renderer) {
    GpuCapabilities caps;
#ifndef __EMSCRIPTEN__
    if (!renderer) return caps;
    const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
    if (props == 0) return caps;
    auto* device = static_cast<SDL_GPUDevice*>(
        SDL_GetPointerProperty(props, SDL_PROP_RENDERER_GPU_DEVICE_POINTER, nullptr)
    );
    if (!device) return caps;
    caps.active = true;
    const char* drv = SDL_GetGPUDeviceDriver(device);
    if (drv) caps.driverName = drv;
    const SDL_GPUShaderFormat fmts = SDL_GetGPUShaderFormats(device);
    caps.supportsSpirv = (fmts & SDL_GPU_SHADERFORMAT_SPIRV) != 0;
    caps.supportsDxil = (fmts & SDL_GPU_SHADERFORMAT_DXIL) != 0;
    caps.supportsMsl = (fmts & (SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_METALLIB)) != 0;
#else
    (void)renderer;
#endif
    return caps;
}

GpuShaderPass::~GpuShaderPass() {
    if (lightmap_) {
        SDL_DestroyTexture(lightmap_);
        lightmap_ = nullptr;
    }
}

void GpuShaderPass::init(SDL_Renderer* renderer) {
    caps_ = GpuCapabilities::query(renderer);
}

bool GpuShaderPass::ensureLightmap(SDL_Renderer* renderer, int w, int h) {
    if (w <= 0 || h <= 0) return false;
    if (lightmap_ && lightmapW_ == w && lightmapH_ == h) return true;
    if (lightmap_) {
        SDL_DestroyTexture(lightmap_);
        lightmap_ = nullptr;
    }
    lightmap_ = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!lightmap_) return false;
    SDL_SetTextureBlendMode(lightmap_, SDL_BLENDMODE_MOD);
    SDL_SetTextureScaleMode(lightmap_, SDL_SCALEMODE_LINEAR);
    lightmapW_ = w;
    lightmapH_ = h;
    return true;
}

void GpuShaderPass::renderShadowLightmap(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    const world::LightingProfile& lighting,
    const std::vector<RenderEntity>& entities,
    const RenderWorldExtras& extras,
    int screenWidth,
    int screenHeight,
    float camX,
    float camY,
    float scale,
    float daylight,
    std::uint64_t nowMs
) {
    const int lw = std::max(1, screenWidth / 2);
    const int lh = std::max(1, screenHeight / 2);
    if (!ensureLightmap(renderer, lw, lh)) return;

    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float night = std::clamp(1.0f - daylight, 0.0f, 1.0f);
    Uint8 ambR = 255, ambG = 255, ambB = 255;
    parseHexRgb(map.ambientLightHex, ambR, ambG, ambB);
    const float soft = std::clamp(lighting.shadowSoftness, 0.0f, 1.0f);
    const float floorLum = std::clamp(soft * 0.55f + (1.0f - night) * 0.65f, 0.12f, 1.0f);
    const Uint8 baseR = static_cast<Uint8>(std::clamp(floorLum * (ambR / 255.0f) * 255.0f, 20.0f, 255.0f));
    const Uint8 baseG = static_cast<Uint8>(std::clamp(floorLum * (ambG / 255.0f) * 255.0f, 24.0f, 255.0f));
    const Uint8 baseB = static_cast<Uint8>(std::clamp(floorLum * (ambB / 255.0f) * 255.0f, 36.0f, 255.0f));

    SDL_Texture* prevTarget = SDL_GetRenderTarget(renderer);
    SDL_SetRenderTarget(renderer, lightmap_);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(renderer, baseR, baseG, baseB, 255);
    SDL_RenderClear(renderer);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);

    const auto isOpaque = [&](int tx, int ty) {
        if (const auto* cell = map.cellAt(tx, ty); cell && cell->isBlockedAtZ(0)) return true;
        if (extras.worldObjects && !extras.worldObjects->empty()) {
            for (const auto& [_, wo] : *extras.worldObjects) {
                int wt = 1, ht = 1;
                if (extras.objectSprites) {
                    const auto lk = extras.objectSprites->lookOf(wo, extras.worldTick);
                    if (!lk.blocksMovement) continue;
                    wt = std::max(1, lk.widthTiles);
                    ht = std::max(1, lk.heightTiles);
                }
                if (tx >= wo.tileX && tx < wo.tileX + wt && ty >= wo.tileY && ty < wo.tileY + ht) return true;
            }
        }
        return false;
    };

    const float halfScale = scale * 0.5f;
    const float tSec = static_cast<float>(nowMs) * 0.001f;
    auto drawLightFan = [&](float worldX, float worldY, float radiusPx, Uint8 r, Uint8 g, Uint8 b, float intensity) {
        const float cx = (worldX - camX) * halfScale;
        const float cy = (worldY - camY) * halfScale;
        const float radLm = radiusPx * halfScale;
        if (cx + radLm < 0.0f || cx - radLm > static_cast<float>(lw) ||
            cy + radLm < 0.0f || cy - radLm > static_cast<float>(lh)) return;

        const LightFan fan = castLightFan(worldX, worldY, radiusPx, ts, map.width, map.height, isOpaque, 72);
        const int n = static_cast<int>(fan.rim.size());
        if (n < 3) return;

        std::vector<SDL_Vertex> verts(static_cast<std::size_t>(n + 1));
        std::vector<int> indices;
        indices.reserve(static_cast<std::size_t>(n * 3));
        const float k = std::clamp(intensity, 0.0f, 1.0f);
        verts[0] = {{cx, cy}, {r / 255.0f * k, g / 255.0f * k, b / 255.0f * k, 1.0f}, {0.0f, 0.0f}};
        for (int i = 0; i < n; ++i) {
            const auto& pt = fan.rim[static_cast<std::size_t>(i)];
            const float rimK = k * (1.0f - pt.normDist * pt.normDist) * 0.85f;
            verts[static_cast<std::size_t>(i + 1)] = {
                {(pt.wx - camX) * halfScale, (pt.wy - camY) * halfScale},
                {r / 255.0f * rimK, g / 255.0f * rimK, b / 255.0f * rimK, 1.0f},
                {0.0f, 0.0f}
            };
            indices.push_back(0);
            indices.push_back(i + 1);
            indices.push_back(((i + 1) % n) + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, verts.data(), n + 1, indices.data(), static_cast<int>(indices.size()));
    };

    for (const auto& ml : map.lights) {
        const float flk = ml.flicker ? (0.92f + 0.08f * std::sin(tSec * 6.5f + ml.tileX * 1.7f + ml.tileY)) : 1.0f;
        Uint8 lr = 255, lg = 204, lb = 119;
        parseHexRgb(ml.colorHex, lr, lg, lb);
        drawLightFan((ml.tileX + 0.5f) * ts, (ml.tileY + 0.5f) * ts, ml.radiusTiles * ts * flk, lr, lg, lb, ml.intensity);
    }

    if (night > 0.08f || floorLum < 0.65f) {
        for (const auto& ent : entities) {
            if (ent.paperdollLayers.empty()) continue;
            drawLightFan((ent.tileX + 0.5f) * ts, (ent.tileY + 0.5f) * ts, 160.0f, 255, 224, 165, 0.72f);
        }
    }

    SDL_SetRenderTarget(renderer, prevTarget);
    SDL_FRect dst{0.0f, 0.0f, static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
    SDL_RenderTexture(renderer, lightmap_, nullptr, &dst);
}

void GpuShaderPass::renderBloomPass(
    SDL_Renderer* renderer,
    SDL_Texture* glowTexture,
    const world::MapDefinition& map,
    const world::LightingProfile& lighting,
    const RenderWorldExtras& extras,
    int screenWidth,
    int screenHeight,
    float camX,
    float camY,
    float scale,
    std::uint64_t nowMs
) {
    if (!glowTexture || lighting.bloomIntensity <= 0.01f) return;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float bScale = std::clamp(lighting.bloomIntensity, 0.0f, 1.0f);
    const float tSec = static_cast<float>(nowMs) * 0.001f;
    SDL_SetTextureBlendMode(glowTexture, SDL_BLENDMODE_ADD);

    auto drawBloom = [&](float cx, float cy, float rad, Uint8 r, Uint8 g, Uint8 b, float strength) {
        if (cx + rad < 0.0f || cx - rad > screenWidth || cy + rad < 0.0f || cy - rad > screenHeight) return;
        SDL_SetTextureColorMod(glowTexture, r, g, b);
        SDL_SetTextureAlphaMod(glowTexture, static_cast<Uint8>(std::clamp(strength * bScale * 140.0f, 0.0f, 220.0f)));
        SDL_FRect d1{cx - rad, cy - rad, rad * 2.0f, rad * 2.0f};
        SDL_RenderTexture(renderer, glowTexture, nullptr, &d1);
        const float r2 = rad * 1.85f;
        SDL_SetTextureAlphaMod(glowTexture, static_cast<Uint8>(std::clamp(strength * bScale * 55.0f, 0.0f, 140.0f)));
        SDL_FRect d2{cx - r2, cy - r2, r2 * 2.0f, r2 * 2.0f};
        SDL_RenderTexture(renderer, glowTexture, nullptr, &d2);
    };

    for (const auto& ml : map.lights) {
        const float flk = ml.flicker ? (0.94f + 0.06f * std::sin(tSec * 6.0f + ml.tileX)) : 1.0f;
        Uint8 lr = 255, lg = 204, lb = 119;
        parseHexRgb(ml.colorHex, lr, lg, lb);
        drawBloom(((ml.tileX + 0.5f) * ts - camX) * scale, ((ml.tileY + 0.5f) * ts - camY) * scale, ml.radiusTiles * ts * 0.85f * scale * flk, lr, lg, lb, ml.intensity);
    }
    if (extras.projectiles) {
        for (const auto& [_, pr] : *extras.projectiles) {
            drawBloom((pr.px - camX) * scale, (pr.py - camY) * scale, 34.0f * scale, 255, 224, 150, 0.8f);
        }
    }
    if (extras.skillEffects) {
        for (const auto& fx : *extras.skillEffects) {
            const float prog = std::clamp(fx.ageSec / std::max(0.05f, fx.durationSec), 0.0f, 1.0f);
            drawBloom((fx.toX - camX) * scale, (fx.toY - camY) * scale, std::max(40.0f, fx.radius * 1.6f) * scale, 180, 225, 255, 1.0f - prog);
        }
    }
    SDL_SetTextureColorMod(glowTexture, 255, 255, 255);
    SDL_SetTextureAlphaMod(glowTexture, 255);
}

void GpuShaderPass::renderWaterReflections(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    const std::vector<RenderEntity>& entities,
    const std::function<SDL_Texture*(const RenderEntity&)>& resolveTex,
    int cellWidth,
    int cellHeight,
    float camX,
    float camY,
    float scale,
    std::uint64_t nowMs
) {
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float cw = static_cast<float>(std::max(1, cellWidth));
    const float ch = static_cast<float>(std::max(1, cellHeight));
    const float shimmer = std::sin(static_cast<float>(nowMs) * 0.0045f) * 1.5f * scale;

    for (const auto& e : entities) {
        const int tx = static_cast<int>(std::floor(e.tileX + 0.5f));
        const int ty = static_cast<int>(std::floor(e.tileY + 1.0f));
        const auto* cell = map.cellAt(tx, ty);
        if (!cell) continue;
        const bool isWater = cell->isShallowWater || isAnimatedWaterCell(map, tx, ty);
        if (!isWater) continue;
        SDL_Texture* tex = resolveTex(e);
        if (!tex) continue;
        const float footX = ((e.tileX + 0.5f) * ts - camX) * scale;
        const float footY = ((e.tileY + 0.5f) * ts - camY) * scale;
        const SDL_FRect src{0.0f, 0.0f, cw, ch};
        const SDL_FRect dst{footX - cw * 0.5f * scale + shimmer, footY + 1.0f * scale, cw * scale, ch * 0.65f * scale};
        SDL_SetTextureAlphaMod(tex, 68);
        SDL_RenderTextureRotated(renderer, tex, &src, &dst, 0.0, nullptr, SDL_FLIP_VERTICAL);
        SDL_SetTextureAlphaMod(tex, 255);
    }
}

} // namespace morgana::render
