#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace morgana::render {

namespace {

void swarmColorForKind(const std::string& kind, Uint8& r, Uint8& g, Uint8& b) {
    std::uint32_t h = 2166136261u;
    for (unsigned char c : kind) {
        h ^= c;
        h *= 16777619u;
    }
    static constexpr Uint8 kPalette[6][3] = {
        {239, 68, 68},   // crimson
        {249, 115, 22},  // orange
        {168, 85, 247},  // violet
        {34, 197, 94},   // emerald
        {234, 179, 8},   // amber
        {56, 189, 248},  // sky
    };
    const auto& c = kPalette[h % 6u];
    r = c[0];
    g = c[1];
    b = c[2];
}

} // namespace

void MapRenderer::renderSwarmEntities(const FlatRenderCtx& ctx) {
    if (!ctx.extras.swarmEntities || ctx.extras.swarmEntities->empty()) return;
    SDL_Renderer* renderer = ctx.renderer;
    const float ts = ctx.ts;
    const float scale = ctx.scale;
    const bool fogActive = ctx.extras.losFogEnabled && ctx.extras.losHideEntities && standingMap_ == nullptr;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    for (const auto& se : *ctx.extras.swarmEntities) {
        const int tx = static_cast<int>(std::floor(se.x + 0.5f));
        const int ty = static_cast<int>(std::floor(se.y + 0.5f));
        if (fogActive && !visibilityFog_.isVisible(tx, ty)) continue;

        const float worldX = (se.x + 0.5f) * ts;
        const float worldY = (se.y + 0.5f) * ts;
        float sx = 0.0f, sy = 0.0f, localScale = scale;
        if (ctx.proj) {
            const float flatX = (worldX - ctx.camX) * scale;
            const float flatY = (worldY - ctx.camY) * scale;
            ctx.proj->project(flatX, flatY, sx, sy);
            localScale = scale * ctx.proj->scaleAt(flatX, flatY);
        } else {
            sx = (worldX - ctx.camX) * scale;
            sy = (worldY - ctx.camY) * scale;
        }
        if (sx < -ts * localScale || sx > ctx.screenWidth + ts * localScale ||
            sy < -ts * localScale || sy > ctx.screenHeight + ts * localScale) {
            continue;
        }

        const float diam = std::max(4.0f, se.radiusTiles * 2.0f * ts * localScale);
        const float half = diam * 0.5f;

        // Ground shadow ellipse approximation.
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 110);
        SDL_FRect shadow{sx - half * 0.8f, sy + half * 0.25f, diam * 0.8f, std::max(2.0f, diam * 0.35f)};
        SDL_RenderFillRect(renderer, &shadow);

        SDL_Texture* tex = se.spriteId > 0 ? assets_.getProjectile(se.spriteId) : nullptr;
        if (tex) {
            SDL_FRect dst{sx - half, sy - half, diam, diam};
            SDL_RenderTexture(renderer, tex, nullptr, &dst);
        } else {
            Uint8 r = 239, g = 68, b = 68;
            swarmColorForKind(se.kind, r, g, b);
            SDL_FRect body{sx - half * 0.85f, sy - half * 0.85f, diam * 0.85f, diam * 0.85f};
            SDL_SetRenderDrawColor(renderer, r, g, b, 235);
            SDL_RenderFillRect(renderer, &body);
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 220);
            SDL_RenderRect(renderer, &body);
        }

        // Compact HP bar when damaged.
        if (se.maxHp > 0 && se.hp < se.maxHp) {
            const float ratio = std::clamp(static_cast<float>(se.hp) / static_cast<float>(se.maxHp), 0.0f, 1.0f);
            const float bw = std::max(10.0f, diam);
            const float bh = std::max(2.0f, 2.5f * localScale);
            SDL_FRect bg{sx - bw * 0.5f, sy - half - bh - 2.0f, bw, bh};
            SDL_SetRenderDrawColor(renderer, 15, 23, 42, 200);
            SDL_RenderFillRect(renderer, &bg);
            SDL_FRect fg{bg.x, bg.y, bw * ratio, bh};
            SDL_SetRenderDrawColor(renderer, 239, 68, 68, 240);
            SDL_RenderFillRect(renderer, &fg);
        }
    }
}

} // namespace morgana::render
