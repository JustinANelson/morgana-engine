#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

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
    if (extras.losFogEnabled && extras.hasFocusEntity && standingMap_ == nullptr) {
        const int ox = static_cast<int>(std::floor(extras.focusTileX + 0.5f));
        const int oy = static_cast<int>(std::floor(extras.focusTileY + 0.5f));
        std::size_t objCount = extras.worldObjects ? extras.worldObjects->size() : 0;
        visibilityFog_.update(map.id, map.width, map.height, map.revision, objCount, ox, oy, extras.losVisionRadius,
                              [&](int tx, int ty) {
                                  const auto* cell = map.cellAt(tx, ty);
                                  if (cell && cell->isBlockedAtZ(0)) return true;
                                  if (extras.worldObjects && !extras.worldObjects->empty()) {
                                      for (const auto& [_, wo] : *extras.worldObjects) {
                                          int wt = 1, ht = 1;
                                          if (extras.objectSprites) {
                                              const auto lk = extras.objectSprites->lookOf(wo, extras.worldTick);
                                              if (!lk.blocksMovement) continue;
                                              wt = std::max(1, lk.widthTiles);
                                              ht = std::max(1, lk.heightTiles);
                                          }
                                          if (tx >= wo.tileX && tx < wo.tileX + wt && ty >= wo.tileY && ty < wo.tileY + ht) {
                                              return true;
                                          }
                                      }
                                  }
                                  return false;
                              });
    }

    FlatRenderCtx ctx{renderer, map, spriteProfile, entities, screenWidth, screenHeight, nowMs, daylight, extras, proj,
                      scale, ts, viewWorldW, viewWorldH, camX, camY, x0, y0, x1, y1};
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
    if (stages & kStageGround) {
        if (!proj && standingMap_ == nullptr) drawParallaxLayers(renderer, map, camX, camY, screenWidth, screenHeight, nowMs, false);
        renderFlatGround(ctx);
    }
    if (stages & kStageEntities) {
        if (proj && standingMap_ == &map) {
            updatePropFades(map, *proj, x0, x1, y0, y1, camX, camY, scale, nowMs, extras);
            renderFlatEntities(ctx, 0, 0, true);
            renderFlatEntities(ctx, 1, 99, true);
            drawElevatedCanopy(renderer, map, *proj, x0, x1, y0, y1, camX, camY, scale, nowMs, extras);
        } else {
            renderFlatEntities(ctx, 0, (standingMap_ == nullptr && (stages & kStageOverlay)) ? 0 : 99, false);
        }
        renderSwarmEntities(ctx);
    }
    if (!(stages & kStageOverlay)) return;
    if (standingMap_ == nullptr) {
        drawFringeLayer(world::MapLayer::FRINGE_1);
        renderFlatEntities(ctx, 1, 99, false);
        drawFringeLayer(world::MapLayer::FRINGE_2);
    }
    renderFlatOverlayFx(ctx);
    renderFlatLighting(ctx);
    if (!proj && standingMap_ == nullptr) drawParallaxLayers(renderer, map, camX, camY, screenWidth, screenHeight, nowMs, true);
}

} // namespace morgana::render
