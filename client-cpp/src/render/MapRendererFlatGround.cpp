#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

void MapRenderer::renderFlatGround(const FlatRenderCtx& ctx) {
    SDL_Renderer* renderer = ctx.renderer;
    const world::MapDefinition& map = ctx.map;
    const world::SpriteProfile& spriteProfile = ctx.spriteProfile;
    const std::vector<RenderEntity>& entities = ctx.entities;
    const int screenWidth = ctx.screenWidth;
    const int screenHeight = ctx.screenHeight;
    const std::uint64_t nowMs = ctx.nowMs;
    const float daylight = ctx.daylight;
    const RenderWorldExtras& extras = ctx.extras;
    const TiltProjection* proj = ctx.proj;
    const float scale = ctx.scale;
    const float ts = ctx.ts;
    const float viewWorldW = ctx.viewWorldW;
    const float viewWorldH = ctx.viewWorldH;
    const float camX = ctx.camX;
    const float camY = ctx.camY;
    const int x0 = ctx.x0;
    const int y0 = ctx.y0;
    const int x1 = ctx.x1;
    const int y1 = ctx.y1;
    (void)screenWidth; (void)screenHeight; (void)daylight; (void)entities;
    (void)spriteProfile; (void)viewWorldW; (void)viewWorldH; (void)x0; (void)y0; (void)x1; (void)y1;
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
    if (standingMap_ == &map) {
        const bool fade = extras.hasFocusEntity && standingMap_ == nullptr && extras.focusZLevel == 0;
        drawLayerPass(renderer, map, world::MapLayer::FRINGE_1, x0, x1, y0, y1, camX, camY, scale, nowMs,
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
                    drawLayerPass(renderer, *nb.map, world::MapLayer::FRINGE_1, nx0, nx1, ny0, ny1, nbCamX, nbCamY, scale, nowMs);
                }
            }
        }
    }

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
            const auto look = extras.objectSprites ? extras.objectSprites->lookOf(wo, extras.worldTick) : world::WorldObjectLook{};
            const int wt = std::max(1, look.widthTiles);
            const int ht = std::max(1, look.heightTiles);
            if (wo.tileX + wt - 1 < x0 || wo.tileX > x1 || wo.tileY + ht - 1 < y0 || wo.tileY > y1) continue;
            const float wx = std::round((static_cast<float>(wo.tileX) * ts - camX) * scale);
            const float wy = std::round((static_cast<float>(wo.tileY) * ts - camY) * scale);
            const float wsz = ts * scale;
            const float objW = wsz * static_cast<float>(wt);
            const float objH = wsz * static_cast<float>(ht);
            // The kind's sprite and, on farm soil, the crop's current stage on top; the soil darkens while watered.
            bool drawn = false;
            if (extras.objectSprites) {
                const SDL_FRect baseDst{wx, wy, objW, objH};
                for (size_t li = 0; li < look.layers.size(); ++li) {
                    SDL_FRect src{};
                    SDL_Texture* tex = tileSource(look.layers[li], ts, nowMs, src);
                    // A standee is drawn upright among the characters instead (prepareStandees).
                    if (!tex) { drawn = drawn || (standees_ && standees_->find(look.layers[li])); continue; }
                    if (wt > 1 || ht > 1) {
                        src.w *= static_cast<float>(wt);
                        src.h *= static_cast<float>(ht);
                    }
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
            SDL_FRect box{wx + 3.0f, wy + 3.0f, objW - 6.0f, objH - 6.0f};
            SDL_SetRenderDrawColor(renderer, 74, 58, 42, 220);
            SDL_RenderFillRect(renderer, &box);
            SDL_SetRenderDrawColor(renderer, 188, 152, 102, 240);
            SDL_RenderRect(renderer, &box);
            if (!wo.kind.empty()) {
                drawMapText(renderer, extras.font, wx + 6.0f, wy + 8.0f, wo.kind.substr(0, 4), 240, 230, 210, 255);
            }
        }
    }

    // Tactical tile highlight overlays (ranges, AoE previews, valid placement tiles).
    if (extras.tileHighlights && !extras.tileHighlights->empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (const auto& th : *extras.tileHighlights) {
            if (th.x < x0 || th.x > x1 || th.y < y0 || th.y > y1) continue;
            const float hx = std::round((static_cast<float>(th.x) * ts - camX) * scale);
            const float hy = std::round((static_cast<float>(th.y) * ts - camY) * scale);
            const float hsz = ts * scale;
            SDL_FRect hRect{hx + 1.0f, hy + 1.0f, std::max(1.0f, hsz - 2.0f), std::max(1.0f, hsz - 2.0f)};
            SDL_SetRenderDrawColor(renderer, th.r, th.g, th.b, th.a);
            SDL_RenderFillRect(renderer, &hRect);
            SDL_SetRenderDrawColor(renderer, th.r, th.g, th.b, static_cast<Uint8>(std::min(255, th.a + 90)));
            SDL_RenderRect(renderer, &hRect);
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
}

} // namespace morgana::render
