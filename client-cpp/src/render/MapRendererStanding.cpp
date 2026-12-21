#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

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


} // namespace morgana::render
