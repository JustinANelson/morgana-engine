#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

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
    standees_ = extras.standees;
    lastTilted_ = false;
    lastProjection_ = MapProjection::ORTHOGONAL;
    if (screenWidth > 0 && screenHeight > 0 && (map.projection == "isometric" || map.projection == "hex")) {
        renderProjected(renderer, map, spriteProfile, parseMapProjection(map.projection), camCenterTileX, camCenterTileY,
                        entities, screenWidth, screenHeight, zoomScale, nowMs, daylight, extras);
        return;
    }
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
    proj.t = 0.85f * tilt * std::clamp(extras.perspective, 0.0f, 1.0f);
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
        standingStandees_ != (standees_ ? standees_->version() : -1) ||
        standing_.width != map.width || standing_.height != map.height) {
        const bool hasStandees = standees_ && !standees_->empty();
        standing_ = StandingProps::compute(hasStandees ? standees_->withoutStandees(map) : map);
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
            wallRoofs_ = WallRoofs::learn(map, [&](int wx, int wy) {
                return (standing_.flagsAt(wx, wy) & (StandingProps::kWallTop | StandingProps::kWallFace)) != 0;
            }, [&](int wx, int wy) { return isFaceTexturedWallCell(map, wx, wy); });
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
        standingStandees_ = standees_ ? standees_->version() : -1;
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
    if (extras.backdropHex && !extras.backdropHex->empty() && !map.indoors && !map.island) {
        Uint8 br = 0, bg = 0, bb = 0;
        parseHexRgb(*extras.backdropHex, br, bg, bb);
        const SDL_FColor fill = fcol(Rgb{static_cast<float>(br), static_cast<float>(bg), static_cast<float>(bb)}, 1.0f);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        gradient(std::max(0.0f, skyBottom), H, fill, fill);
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

    prepareTiltedProjectiles(map, proj, camX, camY, scale, extras);
    renderFlat(renderer, map, spriteProfile, ccx, ccy, entities, fw, fh, zoomScale, nowMs, daylight, extras,
               kStageEntities, &proj, false, nullptr, nullptr);
    tiltedProjectiles_.clear();
    nextTiltedProjectile_ = 0;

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
    if (lastProjection_ != MapProjection::ORTHOGONAL) {
        const float ts = std::max(1.0f, lastProjTileSize_);
        const ProjectedPt pt = tileToProjected(worldX / ts, worldY / ts, ts, lastProjection_);
        outSx = (pt.x - lastProjCamX_) * lastProjScale_;
        outSy = (pt.y - lastProjCamY_) * lastProjScale_;
        outScale = lastProjScale_;
        return outScale > 0.05f;
    }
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


} // namespace morgana::render
