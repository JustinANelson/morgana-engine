#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

void MapRenderer::renderFlatEntities(const FlatRenderCtx& ctx, int minZ, int maxZ, bool includeCards) {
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
        if (extras.losFogEnabled && extras.losHideEntities && e.nameKind != NameKind::SELF) {
            const int tx = static_cast<int>(std::floor(e.tileX + 0.5f));
            const int ty = static_cast<int>(std::floor(e.tileY + 0.5f));
            if (!visibilityFog_.isVisible(tx, ty)) continue;
        }
        const int ez = effectiveZ(e);
        if (ez >= minZ && ez <= maxZ) sorted.push_back(SortedEnt{&e, ez});
    }
    const bool withCards = includeCards && proj && standingMap_ == &map;
    if (sorted.empty() && !withCards && minZ != 0) return;
    std::stable_sort(sorted.begin(), sorted.end(), [&](const SortedEnt& a, const SortedEnt& b) {
        if (a.z != b.z) return a.z < b.z;
        const float afw = static_cast<float>(std::max(1, a.e->footprintWidth));
        const float afh = static_cast<float>(std::max(1, a.e->footprintHeight));
        const float bfw = static_cast<float>(std::max(1, b.e->footprintWidth));
        const float bfh = static_cast<float>(std::max(1, b.e->footprintHeight));
        const float aCx = a.e->tileX + afw * 0.5f;
        const float aBy = a.e->tileY + afh - 0.5f;
        const float bCx = b.e->tileX + bfw * 0.5f;
        const float bBy = b.e->tileY + bfh - 0.5f;
        if (proj) {
            const float ay = proj->cameraYAt((aCx * ts - camX) * scale, (aBy * ts - camY) * scale);
            const float by = proj->cameraYAt((bCx * ts - camX) * scale, (bBy * ts - camY) * scale);
            return ay < by;
        }
        return aBy < bBy;
    });

    const float cw = static_cast<float>(spriteProfile.cellWidth);
    const float ch = static_cast<float>(spriteProfile.cellHeight);
    // Names and entity UI overlays (HP/cast bars, nameplates, quest badges, speech bubbles) are drawn after every
    // character and standing prop, in strict back-to-front order, so they never clip behind sprites or walls.
    using PendingName = FlatPendingName;
    using PendingOverlay = FlatPendingOverlay;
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
    // Everything upright up to a depth: standing tiles, grass and, between them, standees.
    const std::function<void(float)> cardsUntil = [&](float untilCamY) {
        if (!withCards) return;
        drawStandingCards(renderer, map, *proj, cards, nextCard, untilCamY, camX, camY, scale, nowMs, extras);
        if (minZ == 0) flushTiltedGrassUntil(untilCamY);
    };
    if (minZ == 0) prepareStandees(ctx);
    auto uprightUntil = [&](float untilCamY) {
        if (minZ == 0) drawStandeesUntil(ctx, untilCamY, cardsUntil);
        else cardsUntil(untilCamY);
    };
    for (const SortedEnt& se : sorted) {
        const RenderEntity* e = se.e;
        const float entFootW = static_cast<float>(std::max(1, e->footprintWidth));
        const float entFootH = static_cast<float>(std::max(1, e->footprintHeight));
        const float centerTileX = e->tileX + entFootW * 0.5f;
        const float bottomTileY = e->tileY + entFootH - 0.5f;
        SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
        if (withCards) {
            const float entCamY = proj->cameraYAt((centerTileX * ts - camX) * scale, (bottomTileY * ts - camY) * scale);
            uprightUntil(entCamY);
        } else if (minZ == 0) {
            SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
            flushFlatGrassUntil(static_cast<int>(std::floor(bottomTileY)));
            uprightUntil((bottomTileY * ts - camY) * scale);
        }
        float footX = centerTileX * ts - camX;
        float footY = bottomTileY * ts - camY;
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
            const float baseHalfW = 11.0f * entFootW * scale;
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
            const float altK = 1.0f / (1.0f + std::max(0.0f, e->altitudePx) * 0.008f);
            const float shW = (hasAura ? 36.0f : 30.0f) * entFootW * altK * scale;
            const float shH = (hasAura ? 15.0f : 12.5f) * std::max(1.0f, entFootH * 0.65f) * altK * scale;
            SDL_FRect shDst{
                std::round(footX * scale - shW * 0.5f),
                std::round(footY * scale - shH * 0.58f),
                shW,
                shH
            };
            SDL_RenderTexture(renderer, shadowTexture_, nullptr, &shDst);
        }

        if (extras.selectedEntityIds && extras.selectedEntityIds->count(e->id) > 0) {
            const float srw = 36.0f * scale, srh = 16.0f * scale;
            SDL_FRect sr{std::round(footX * scale - srw * 0.5f), std::round((footY - 2.0f) * scale - srh * 0.5f), srw, srh};
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 56, 224, 160, 210);
            SDL_RenderRect(renderer, &sr);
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

        const protocol::Direction visDir = cameraRelativeDirection(e->direction, proj, spriteProfile.directions);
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
                std::round((footY - e->altitudePx - ch + e->hitRecoilY) * scale),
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
                int dirRow = spriteProfile.rowForDirection(visDir);
                if (const auto* baseSheet = assets_.getSpriteSheet(e->spriteId);
                    baseSheet && (dirRow + 1) * spriteProfile.cellHeight > baseSheet->height) {
                    dirRow = static_cast<int>(protocol::primaryCardinal(visDir));
                }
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
    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
    if (!withCards && minZ == 0) flushFlatGrassUntil(y1 + 1);
    uprightUntil(std::numeric_limits<float>::max());
    renderFlatEntityUi(ctx, names, overlays, baseScaleX, baseScaleY);
}

} // namespace morgana::render
