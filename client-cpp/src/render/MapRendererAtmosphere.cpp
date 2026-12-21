#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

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


} // namespace morgana::render
