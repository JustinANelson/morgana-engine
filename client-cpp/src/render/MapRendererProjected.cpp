#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

namespace {

void drawTileQuadIso(
    SDL_Renderer* renderer,
    SDL_Texture* tex,
    const SDL_FRect& src,
    float tw,
    float th,
    float cx,
    float cy,
    float ts,
    float scale
) {
    const auto pts = isoDiamondVertices(cx, cy, ts, scale);
    const float u0 = src.x / tw;
    const float v0 = src.y / th;
    const float u1 = (src.x + src.w) / tw;
    const float v1 = (src.y + src.h) / th;
    const SDL_FColor white{1.0f, 1.0f, 1.0f, 1.0f};
    SDL_Vertex v[4]{};
    v[0] = {{pts[0].x, pts[0].y}, white, {u0, v0}};
    v[1] = {{pts[1].x, pts[1].y}, white, {u1, v0}};
    v[2] = {{pts[2].x, pts[2].y}, white, {u1, v1}};
    v[3] = {{pts[3].x, pts[3].y}, white, {u0, v1}};
    static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, tex, v, 4, idx, 6);
}

void drawTileHexFan(
    SDL_Renderer* renderer,
    SDL_Texture* tex,
    const SDL_FRect& src,
    float tw,
    float th,
    float cx,
    float cy,
    float ts,
    float scale
) {
    const auto pts = hexVertices(cx, cy, ts, scale);
    const float uc = (src.x + src.w * 0.5f) / tw;
    const float vc = (src.y + src.h * 0.5f) / th;
    const float ur = (src.w * 0.48f) / tw;
    const float vr = (src.h * 0.48f) / th;
    const SDL_FColor white{1.0f, 1.0f, 1.0f, 1.0f};
    constexpr float kPi = 3.14159265358979323846f;
    SDL_Vertex v[7]{};
    v[0] = {{cx, cy}, white, {uc, vc}};
    for (int i = 0; i < 6; ++i) {
        const float ang = (30.0f + 60.0f * static_cast<float>(i)) * (kPi / 180.0f);
        v[i + 1] = {
            {pts[static_cast<std::size_t>(i)].x, pts[static_cast<std::size_t>(i)].y},
            white,
            {uc + ur * std::cos(ang), vc + vr * std::sin(ang)}
        };
    }
    static constexpr int idx[18] = {
        0, 1, 2,  0, 2, 3,  0, 3, 4,
        0, 4, 5,  0, 5, 6,  0, 6, 1
    };
    SDL_RenderGeometry(renderer, tex, v, 7, idx, 18);
}

void drawIsoFill(SDL_Renderer* renderer, float cx, float cy, float ts, float scale, SDL_FColor col) {
    const auto pts = isoDiamondVertices(cx, cy, ts, scale);
    SDL_Vertex v[4]{};
    for (int i = 0; i < 4; ++i) v[i] = {{pts[static_cast<std::size_t>(i)].x, pts[static_cast<std::size_t>(i)].y}, col, {0.0f, 0.0f}};
    static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
}

void drawHexFill(SDL_Renderer* renderer, float cx, float cy, float ts, float scale, SDL_FColor col) {
    const auto pts = hexVertices(cx, cy, ts, scale);
    SDL_Vertex v[7]{};
    v[0] = {{cx, cy}, col, {0.0f, 0.0f}};
    for (int i = 0; i < 6; ++i) v[i + 1] = {{pts[static_cast<std::size_t>(i)].x, pts[static_cast<std::size_t>(i)].y}, col, {0.0f, 0.0f}};
    static constexpr int idx[18] = {
        0, 1, 2,  0, 2, 3,  0, 3, 4,
        0, 4, 5,  0, 5, 6,  0, 6, 1
    };
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, v, 7, idx, 18);
}

void drawSideQuad(SDL_Renderer* renderer, ProjectedPt a, ProjectedPt b, float elevPx, SDL_FColor col) {
    SDL_Vertex v[4]{
        {{a.x, a.y}, col, {0.0f, 0.0f}},
        {{b.x, b.y}, col, {0.0f, 0.0f}},
        {{b.x, b.y + elevPx}, col, {0.0f, 0.0f}},
        {{a.x, a.y + elevPx}, col, {0.0f, 0.0f}}
    };
    static constexpr int idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
}

void drawElevationSides(SDL_Renderer* renderer, MapProjection mode, float sx, float topY, float ts, float scale, float elevPx) {
    if (elevPx <= 0.5f) return;
    if (mode == MapProjection::ISOMETRIC) {
        const auto pts = isoDiamondVertices(sx, topY, ts, scale);
        drawSideQuad(renderer, pts[3], pts[2], elevPx, {0.26f, 0.24f, 0.22f, 1.0f});
        drawSideQuad(renderer, pts[2], pts[1], elevPx, {0.18f, 0.17f, 0.16f, 1.0f});
    } else {
        const auto pts = hexVertices(sx, topY, ts, scale);
        drawSideQuad(renderer, pts[2], pts[1], elevPx, {0.28f, 0.25f, 0.23f, 1.0f});
        drawSideQuad(renderer, pts[1], pts[0], elevPx, {0.22f, 0.20f, 0.18f, 1.0f});
        drawSideQuad(renderer, pts[0], pts[5], elevPx, {0.16f, 0.15f, 0.14f, 1.0f});
    }
}

} // namespace

void MapRenderer::renderProjected(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    const world::SpriteProfile& spriteProfile,
    MapProjection mode,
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
    ensureShadowTexture(renderer);
    ensureTargetReticleTexture(renderer);
    const float scale = std::clamp(zoomScale, core::WorldZoom::MIN_SCALE, static_cast<float>(core::WorldZoom::MAX));
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float viewWorldW = static_cast<float>(screenWidth) / scale;
    const float viewWorldH = static_cast<float>(screenHeight) / scale;

    const ProjectedPt camCenter = tileToProjected(camCenterTileX, camCenterTileY, ts, mode);
    const float camX = camCenter.x - viewWorldW * 0.5f;
    const float camY = camCenter.y - viewWorldH * 0.5f;
    lastProjection_ = mode;
    lastProjCamX_ = camX;
    lastProjCamY_ = camY;
    lastProjScale_ = scale;
    lastProjTileSize_ = ts;

    drawParallaxLayers(renderer, map, camX, camY, screenWidth, screenHeight, nowMs, false);

    auto drawCellLayer = [&](int tx, int ty, world::MapLayer layer) {
        const auto* cell = map.cellAt(tx, ty);
        if (!cell) return;
        const auto& opt = cell->layers[static_cast<int>(layer)];
        if (!opt.has_value()) return;
        SDL_FRect src{};
        SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
        if (const auto* s = tex || !standees_ ? nullptr : standees_->find(*opt)) {
            const ProjectedPt mid = tileToProjected(static_cast<float>(tx) + 0.5f, static_cast<float>(ty) + 0.5f, ts, mode);
            StandeeDraw d;
            d.tile = *opt;
            d.src = SDL_FRect{0.0f, 0.0f, static_cast<float>(s->widthTiles) * ts, static_cast<float>(s->heightTiles) * ts};
            d.dst = standeeRect(nullptr, *s, (mid.x - camX) * scale, (mid.y - camY) * scale - elevationLiftPx(cell->elevation, ts, scale), ts, scale);
            d.tileX = tx;
            d.tileY = ty;
            drawStandee(renderer, d, ts, nowMs);
            return;
        }
        if (!tex) return;
        float tw = 0.0f, th = 0.0f;
        SDL_GetTextureSize(tex, &tw, &th);
        if (tw <= 0.0f || th <= 0.0f) return;
        const ProjectedPt pt = tileToProjected(static_cast<float>(tx), static_cast<float>(ty), ts, mode);
        const float elevPx = elevationLiftPx(cell->elevation, ts, scale);
        const float sx = (pt.x - camX) * scale;
        const float sy = (pt.y - camY) * scale - elevPx;
        if (sx < -ts * 2.5f * scale || sx > screenWidth + ts * 2.5f * scale ||
            sy < -ts * 2.5f * scale || sy > screenHeight + ts * 2.5f * scale + elevPx) return;
        if (layer == world::MapLayer::GROUND && elevPx > 0.5f) {
            drawElevationSides(renderer, mode, sx, sy, ts, scale, elevPx);
        }
        if (mode == MapProjection::ISOMETRIC) {
            drawTileQuadIso(renderer, tex, src, tw, th, sx, sy, ts, scale);
        } else {
            drawTileHexFan(renderer, tex, src, tw, th, sx, sy, ts, scale);
        }
    };

    auto drawGroundPasses = [&](bool above) {
        static constexpr world::MapLayer kBelow[3] = {world::MapLayer::GROUND, world::MapLayer::MASK_1, world::MapLayer::MASK_2};
        static constexpr world::MapLayer kAbove[2] = {world::MapLayer::FRINGE_1, world::MapLayer::FRINGE_2};
        if (mode == MapProjection::ISOMETRIC) {
            const int maxSum = map.width + map.height - 2;
            for (int sum = 0; sum <= maxSum; ++sum) {
                for (int tx = std::max(0, sum - (map.height - 1)); tx <= std::min(map.width - 1, sum); ++tx) {
                    const int ty = sum - tx;
                    if (!above) {
                        for (auto l : kBelow) drawCellLayer(tx, ty, l);
                    } else {
                        for (auto l : kAbove) drawCellLayer(tx, ty, l);
                    }
                }
            }
        } else {
            for (int ty = 0; ty < map.height; ++ty) {
                for (int tx = 0; tx < map.width; ++tx) {
                    if (!above) {
                        for (auto l : kBelow) drawCellLayer(tx, ty, l);
                    } else {
                        for (auto l : kAbove) drawCellLayer(tx, ty, l);
                    }
                }
            }
        }
    };

    drawGroundPasses(false);

    // Tactical tile highlights & cursor overlay
    auto cellLiftAt = [&](int tx, int ty) -> float {
        const auto* c = map.cellAt(tx, ty);
        return c ? elevationLiftPx(c->elevation, ts, scale) : 0.0f;
    };
    if (extras.tileHighlights) {
        for (const auto& h : *extras.tileHighlights) {
            const ProjectedPt pt = tileToProjected(static_cast<float>(h.x), static_cast<float>(h.y), ts, mode);
            const float sx = (pt.x - camX) * scale;
            const float sy = (pt.y - camY) * scale - cellLiftAt(h.x, h.y);
            const SDL_FColor col{h.r / 255.0f, h.g / 255.0f, h.b / 255.0f, h.a / 255.0f};
            if (mode == MapProjection::ISOMETRIC) drawIsoFill(renderer, sx, sy, ts, scale, col);
            else drawHexFill(renderer, sx, sy, ts, scale, col);
        }
    }
    if (extras.showTileCursor) {
        const ProjectedPt pt = tileToProjected(static_cast<float>(extras.cursorTileX), static_cast<float>(extras.cursorTileY), ts, mode);
        const float sx = (pt.x - camX) * scale;
        const float sy = (pt.y - camY) * scale - cellLiftAt(extras.cursorTileX, extras.cursorTileY);
        const SDL_FColor col = (extras.cursorTone == 3)
            ? SDL_FColor{0.95f, 0.35f, 0.30f, 0.35f}
            : SDL_FColor{0.95f, 0.85f, 0.35f, 0.30f};
        if (mode == MapProjection::ISOMETRIC) drawIsoFill(renderer, sx, sy, ts, scale, col);
        else drawHexFill(renderer, sx, sy, ts, scale, col);
    }

    // Entities sorted back-to-front by projected screen Y
    struct ProjEnt { const RenderEntity* e; float sx; float sy; };
    std::vector<ProjEnt> sorted;
    sorted.reserve(entities.size());
    for (const auto& e : entities) {
        const float fw = static_cast<float>(std::max(1, e.footprintWidth));
        const float fh = static_cast<float>(std::max(1, e.footprintHeight));
        const ProjectedPt pt = tileToProjected(e.tileX + (fw - 1.0f) * 0.5f, e.tileY + (fh - 1.0f) * 0.5f, ts, mode);
        const float lift = cellLiftAt(static_cast<int>(std::floor(e.tileX + 0.5f)), static_cast<int>(std::floor(e.tileY + 0.5f)));
        sorted.push_back({&e, (pt.x - camX) * scale, (pt.y - camY) * scale - lift});
    }
    std::stable_sort(sorted.begin(), sorted.end(), [](const ProjEnt& a, const ProjEnt& b) {
        return a.sy < b.sy;
    });

    const float cw = static_cast<float>(spriteProfile.cellWidth);
    const float ch = static_cast<float>(spriteProfile.cellHeight);
    for (const auto& pe : sorted) {
        const RenderEntity* e = pe.e;
        const float altK = 1.0f / (1.0f + std::max(0.0f, e->altitudePx) * 0.008f);
        if (shadowTexture_) {
            const float sw = 28.0f * static_cast<float>(std::max(1, e->footprintWidth)) * altK * scale;
            const float sh = 12.0f * altK * scale;
            SDL_FRect sr{std::round(pe.sx - sw * 0.5f), std::round(pe.sy - sh * 0.5f), sw, sh};
            SDL_RenderTexture(renderer, shadowTexture_, nullptr, &sr);
        }
        int col = 0;
        if (e->moving) {
            col = spriteProfile.idleFrames +
                static_cast<int>((nowMs / 135) % static_cast<std::uint64_t>(std::max(1, spriteProfile.walkFrames)));
        } else {
            col = static_cast<int>((nowMs / 260) % static_cast<std::uint64_t>(std::max(1, spriteProfile.idleFrames)));
        }
        if (const auto* baseSheet = assets_.getSpriteSheet(e->spriteId);
            baseSheet && (col + 1) * spriteProfile.cellWidth > baseSheet->width) {
            col = 0;
        }
        const protocol::Direction visDir = cameraRelativeDirection(e->direction, nullptr, spriteProfile.directions);
        if (SDL_Texture* tex = getOrComposeEntityFrame(spriteProfile, *e, col, visDir)) {
            int row = spriteProfile.rowForDirection(visDir);
            if (const auto* baseSheet = assets_.getSpriteSheet(e->spriteId);
                baseSheet && (row + 1) * spriteProfile.cellHeight > baseSheet->height) {
                row = static_cast<int>(protocol::primaryCardinal(visDir));
            }
            const SDL_FRect src{col * cw, row * ch, cw, ch};
            const SDL_FRect dst{
                std::round(pe.sx - cw * 0.5f * scale),
                std::round(pe.sy - (ch * 0.85f + e->altitudePx) * scale),
                cw * scale,
                ch * scale
            };
            SDL_RenderTexture(renderer, tex, &src, &dst);
        }
        if (e->maxHp > 0 && e->hp < e->maxHp) {
            const float bw = 30.0f * scale;
            const float bh = std::max(3.0f, 4.0f * scale);
            const float bx = std::round(pe.sx - bw * 0.5f);
            const float by = std::round(pe.sy - (ch * 0.92f + e->altitudePx) * scale);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 16, 20, 28, 210);
            SDL_FRect bg{bx, by, bw, bh};
            SDL_RenderFillRect(renderer, &bg);
            const float pct = std::clamp(static_cast<float>(e->hp) / static_cast<float>(e->maxHp), 0.0f, 1.0f);
            SDL_SetRenderDrawColor(renderer, 220, 56, 56, 240);
            SDL_FRect fg{bx + 1.0f, by + 1.0f, std::max(0.0f, (bw - 2.0f) * pct), std::max(1.0f, bh - 2.0f)};
            SDL_RenderFillRect(renderer, &fg);
        }
    }

    drawGroundPasses(true);
    drawParallaxLayers(renderer, map, camX, camY, screenWidth, screenHeight, nowMs, true);

    if (daylight < 0.99f) {
        const float darkness = std::clamp((1.0f - daylight) * 0.55f, 0.0f, 0.55f);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 12, 18, 36, static_cast<Uint8>(darkness * 255.0f));
        SDL_FRect full{0.0f, 0.0f, static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
        SDL_RenderFillRect(renderer, &full);
    }
}

bool MapRenderer::projectedScreenToWorld(float sx, float sy, float& worldX, float& worldY) const {
    if (lastProjection_ == MapProjection::ORTHOGONAL || lastProjScale_ <= 0.001f) return false;
    const float px = sx / lastProjScale_ + lastProjCamX_;
    const float py = sy / lastProjScale_ + lastProjCamY_;
    const TilePick pick = projectedToTile(px, py, lastProjTileSize_, lastProjection_);
    worldX = (static_cast<float>(pick.x) + 0.5f) * lastProjTileSize_;
    worldY = (static_cast<float>(pick.y) + 0.5f) * lastProjTileSize_;
    return true;
}

} // namespace morgana::render
