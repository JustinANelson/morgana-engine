#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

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


} // namespace morgana::render
