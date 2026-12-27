#include "render/MapRenderer.hpp"
#include "render/UiSkin.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

void MapRenderer::renderFlatEntityUi(
    const FlatRenderCtx& ctx,
    const std::vector<FlatPendingName>& names,
    const std::vector<FlatPendingOverlay>& overlays,
    float baseScaleX,
    float baseScaleY
) {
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
    (void)proj; (void)ts; (void)camX; (void)camY; (void)scale; (void)nowMs;
    // Ground items & health orbs (standing upright when the world is tilted).
    if ((extras.groundItems && !extras.groundItems->empty()) || (extras.healthOrbs && !extras.healthOrbs->empty())) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (extras.groundItems) {
            const float bob = std::sin(static_cast<float>(nowMs) * 0.005f) * 2.0f;
            for (const auto& gi : *extras.groundItems) {
                float footX = (gi.tileX + 0.5f) * ts - camX;
                float footY = (gi.tileY + 0.80f) * ts - camY;
                if (proj) {
                    float sx = 0.0f, sy = 0.0f;
                    proj->project(footX * scale, footY * scale, sx, sy);
                    const float k = proj->scaleAt(footX * scale, footY * scale);
                    SDL_SetRenderScale(renderer, baseScaleX * k, baseScaleY * k);
                    footX = sx / (k * scale);
                    footY = sy / (k * scale);
                } else {
                    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
                }
                const float gx = std::round(footX * scale);
                const float shY = std::round(footY * scale);
                const float gy = std::round((footY - 0.35f * ts + bob) * scale);
                if (shadowTexture_) {
                    const float shW = 16.0f * scale;
                    const float shH = 7.0f * scale;
                    SDL_FRect gSh{gx - shW * 0.5f, shY - shH * 0.5f, shW, shH};
                    SDL_RenderTexture(renderer, shadowTexture_, nullptr, &gSh);
                }
                SDL_Texture* iconTex = nullptr;
                if (extras.itemCatalog) {
                    if (auto iit = extras.itemCatalog->find(gi.itemId); iit != extras.itemCatalog->end() && iit->second.iconId > 0) {
                        iconTex = assets_.getIcon(iit->second.iconId);
                    }
                }
                if (iconTex) {
                    const float bgSz = 18.0f * scale;
                    const float icSz = 20.0f * scale;
                    if (ui::skinMode() != ui::SkinMode::Cozy) { // the cozy look has no dark plate behind a dropped item
                        SDL_SetRenderDrawColor(renderer, 12, 16, 24, 150);
                        SDL_FRect bgR{gx - bgSz * 0.5f, gy - bgSz * 0.5f, bgSz, bgSz};
                        SDL_RenderFillRect(renderer, &bgR);
                    }
                    SDL_FRect icR{gx - icSz * 0.5f, gy - icSz * 0.5f, icSz, icSz};
                    SDL_RenderTexture(renderer, iconTex, nullptr, &icR);
                } else {
                    const float sz = 10.0f * scale;
                    SDL_SetRenderDrawColor(renderer, 14, 16, 22, 220);
                    SDL_FRect outer{gx - sz * 0.5f - 1.0f, gy - sz * 0.5f - 1.0f, sz + 2.0f, sz + 2.0f};
                    SDL_RenderFillRect(renderer, &outer);
                    SDL_SetRenderDrawColor(renderer, 248, 200, 72, 255);
                    SDL_FRect inner{gx - sz * 0.5f, gy - sz * 0.5f, sz, sz};
                    SDL_RenderFillRect(renderer, &inner);
                }
                if (gi.quantity > 1) {
                    const std::string qty = std::to_string(gi.quantity);
                    drawMapText(renderer, extras.font, gx + 7.0f * scale, gy - 8.0f * scale, qty, 255, 255, 255, 255);
                }
            }
        }
        if (extras.healthOrbs && !extras.healthOrbs->empty()) {
            const float bob = std::sin(static_cast<float>(nowMs) * 0.006f) * 2.5f;
            for (const auto& orb : *extras.healthOrbs) {
                float footX = (orb.x + 0.5f) * ts - camX;
                float footY = (orb.y + 0.78f) * ts - camY;
                if (proj) {
                    float sx = 0.0f, sy = 0.0f;
                    proj->project(footX * scale, footY * scale, sx, sy);
                    const float k = proj->scaleAt(footX * scale, footY * scale);
                    SDL_SetRenderScale(renderer, baseScaleX * k, baseScaleY * k);
                    footX = sx / (k * scale);
                    footY = sy / (k * scale);
                } else {
                    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);
                }
                const float ox = std::round(footX * scale);
                const float shY = std::round(footY * scale);
                const float oy = std::round((footY - 0.30f * ts + bob) * scale);
                if (shadowTexture_) {
                    const float shW = 12.0f * scale;
                    const float shH = 5.0f * scale;
                    SDL_FRect oSh{ox - shW * 0.5f, shY - shH * 0.5f, shW, shH};
                    SDL_RenderTexture(renderer, shadowTexture_, nullptr, &oSh);
                }
                const float halo = 12.0f * scale;
                const float core = 6.0f * scale;
                SDL_SetRenderDrawColor(renderer, 225, 42, 68, 120);
                SDL_FRect hRect{ox - halo * 0.5f, oy - halo * 0.5f, halo, halo};
                SDL_RenderFillRect(renderer, &hRect);
                SDL_SetRenderDrawColor(renderer, 255, 185, 195, 245);
                SDL_FRect cRect{ox - core * 0.5f, oy - core * 0.5f, core, core};
                SDL_RenderFillRect(renderer, &cRect);
            }
        }
    }

    SDL_SetRenderScale(renderer, baseScaleX, baseScaleY);

    // 1. HP bars & Cast bars (deferred above characters & standing props).
    for (const auto& ov : overlays) {
        if (ov.hasHp) {
            const float barW = 28.0f * scale * ov.depthK;
            const float barH = 4.0f * scale * ov.depthK;
            const float bx = std::round(ov.cx - barW * 0.5f);
            const float by = std::round(ov.hpY);
            const float ratio = std::clamp(static_cast<float>(ov.e->hp) / static_cast<float>(ov.e->maxHp), 0.0f, 1.0f);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 14, 16, 22, 225);
            SDL_FRect bg{bx - 1.0f, by - 1.0f, barW + 2.0f, barH + 2.0f};
            SDL_RenderFillRect(renderer, &bg);
            SDL_SetRenderDrawColor(renderer, 212, 46, 54, 240);
            SDL_FRect fg{bx, by, barW * ratio, barH};
            SDL_RenderFillRect(renderer, &fg);
            if (ratio > 0.0f && barH >= 2.0f) {
                SDL_SetRenderDrawColor(renderer, 255, 195, 195, 72);
                SDL_FRect hi{bx, by, barW * ratio, std::max(1.0f, barH * 0.35f)};
                SDL_RenderFillRect(renderer, &hi);
            }
        }
        if (ov.hasCast) {
            const float cBarW = 30.0f * scale * ov.depthK;
            const float cBarH = 4.0f * scale * ov.depthK;
            const float cbx = std::round(ov.cx - cBarW * 0.5f);
            const float cby = std::round(ov.castY);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 14, 16, 22, 220);
            SDL_FRect cbg{cbx - 1.0f, cby - 1.0f, cBarW + 2.0f, cBarH + 2.0f};
            SDL_RenderFillRect(renderer, &cbg);
            SDL_SetRenderDrawColor(renderer, 145, 110, 245, 245);
            SDL_FRect cfg{cbx, cby, cBarW * std::clamp(ov.e->castProgress, 0.0f, 1.0f), cBarH};
            SDL_RenderFillRect(renderer, &cfg);
        }
    }

    // Names: yourself first, then your target, your party, other players, friendly characters and monsters last. A name
    // that would cover one placed before it moves up a line or two, or (if it is no one in particular) is left out.
    std::vector<std::optional<float>> placedNameY;
    if (!names.empty()) {
        constexpr float kNameH = 15.0f;
        std::vector<morgana::ui::NameLabelRequest> reqs;
        reqs.reserve(names.size());
        for (const auto& n : names) {
            int prio = 5;
            switch (n.e->nameKind) {
                case NameKind::SELF: prio = 0; break;
                case NameKind::PARTY: prio = 2; break;
                case NameKind::OTHER_PLAYER: prio = 3; break;
                case NameKind::FRIENDLY: prio = 4; break;
                case NameKind::HOSTILE: prio = 5; break;
            }
            if (n.target) prio = 1;
            const bool must = n.target || n.e->nameKind == NameKind::SELF;
            reqs.push_back(morgana::ui::NameLabelRequest{n.cx, n.y, n.w + 10.0f, kNameH, prio, must});
        }
        placedNameY = morgana::ui::placeNameLabels(reqs, kNameH, 3);
        const float bob = std::sin(static_cast<float>(nowMs) * 0.008f) * 3.0f;
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (!placedNameY[i]) continue;
            const auto& n = names[i];
            const float ny = std::round(*placedNameY[i]);
            if (!n.e->name.empty()) {
                Uint8 r = 246, g = 248, b = 255;
                switch (n.e->nameKind) {
                    case NameKind::SELF: r = 255; g = 214; b = 102; break;
                    case NameKind::PARTY: r = 103; g = 232; b = 249; break;
                    case NameKind::HOSTILE: r = 255; g = 150; b = 138; break;
                    case NameKind::FRIENDLY: r = 176; g = 240; b = 164; break;
                    case NameKind::OTHER_PLAYER: break;
                }
                const Uint8 na = static_cast<Uint8>(std::clamp(n.fade, 0.0f, 1.0f) * 255.0f);
                const float nx = std::round(n.cx - n.w * 0.5f);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                if (ui::skinMode() == ui::SkinMode::Cozy) {
                    SDL_SetRenderDrawColor(renderer, 56, 34, 16, static_cast<Uint8>(std::clamp(n.fade, 0.0f, 1.0f) * 125.0f));
                } else {
                    SDL_SetRenderDrawColor(renderer, 8, 18, 34, static_cast<Uint8>(std::clamp(n.fade, 0.0f, 1.0f) * 155.0f));
                }
                SDL_FRect npPill{nx - 4.0f, ny - 1.0f, n.w + 8.0f, 13.0f};
                SDL_RenderFillRect(renderer, &npPill);
                drawOutlinedMapText(renderer, extras.font, nx, ny, n.e->name, r, g, b, na);
            }
            if (n.target) {
                // A bouncing arrow over the target's name, so it is clear which of two alike monsters is selected.
                const float ax = std::round(n.cx);
                const float ay = ny - 6.0f + bob;
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                for (int row = 0; row < 7; ++row) {
                    const float half = 7.0f - static_cast<float>(row);
                    const float ry = ay - 8.0f + static_cast<float>(row);
                    SDL_SetRenderDrawColor(renderer, 14, 16, 22, 230);
                    SDL_RenderLine(renderer, ax - half - 1.0f, ry, ax + half + 1.0f, ry);
                    if (half > 0.5f) {
                        SDL_SetRenderDrawColor(renderer, 255, 214, 72, 255);
                        SDL_RenderLine(renderer, ax - half + 0.5f, ry, ax + half - 0.5f, ry);
                    }
                }
            }
        }
    }

    // 3. Quest markers (anchored directly over the NPC's head, or just above their placed nameplate).
    for (const auto& ov : overlays) {
        if (ov.e->questMarker.empty()) continue;
        const bool isTurnIn = (ov.e->questMarker == "TURN_IN");
        const bool isAvail = (ov.e->questMarker == "AVAILABLE");
        const bool isGold = isTurnIn || isAvail;
        const float bob = extras.reducedMotion ? 0.0f : (std::sin(static_cast<float>(nowMs) * 0.006f) * 1.8f);
        const float qmx = std::round(ov.cx);
        float baseQuestY = ov.questY;
        if (ov.nameIdx >= 0 && static_cast<std::size_t>(ov.nameIdx) < placedNameY.size() && placedNameY[static_cast<std::size_t>(ov.nameIdx)].has_value()) {
            baseQuestY = *placedNameY[static_cast<std::size_t>(ov.nameIdx)] - 8.0f;
        }
        const float qmy = std::round(baseQuestY + bob);
        const char* sym = isAvail ? "!" : "?";
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect badge{qmx - 9.0f, qmy - 10.0f, 18.0f, 19.0f};
        if (ui::skinMode() == ui::SkinMode::Tactical) {
            SDL_SetRenderDrawColor(renderer, 13, 15, 20, 240);
            SDL_RenderFillRect(renderer, &badge);
            SDL_SetRenderDrawColor(renderer, isGold ? 255 : 148, isGold ? 94 : 163, isGold ? 26 : 184, 245);
            SDL_RenderRect(renderer, &badge);
            SDL_FRect topBar{badge.x, badge.y, badge.w, 3.0f};
            SDL_RenderFillRect(renderer, &topBar);
            const Uint8 fgR = isGold ? 255 : 226;
            const Uint8 fgG = isGold ? 196 : 232;
            const Uint8 fgB = isGold ? 140 : 240;
            drawMapText(renderer, extras.font, qmx - 2.5f, qmy - 5.5f, sym, 6, 8, 12, 220);
            drawMapText(renderer, extras.font, qmx - 3.5f, qmy - 6.5f, sym, fgR, fgG, fgB, 255);
        } else if (ui::skinMode() == ui::SkinMode::Terminal) {
            SDL_SetRenderDrawColor(renderer, 10, 22, 38, 232);
            SDL_RenderFillRect(renderer, &badge);
            if (isGold) {
                SDL_SetRenderDrawColor(renderer, 212, 166, 52, 235);
            } else {
                SDL_SetRenderDrawColor(renderer, 64, 158, 192, 225);
            }
            SDL_RenderRect(renderer, &badge);
            SDL_FRect topBar{badge.x, badge.y, badge.w, 2.0f};
            if (isGold) {
                SDL_SetRenderDrawColor(renderer, 245, 200, 66, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, 104, 204, 232, 255);
            }
            SDL_RenderFillRect(renderer, &topBar);
            const Uint8 fgR = isGold ? 255 : 195;
            const Uint8 fgG = isGold ? 230 : 238;
            const Uint8 fgB = isGold ? 120 : 255;
            drawMapText(renderer, extras.font, qmx - 2.5f, qmy - 5.5f, sym, 6, 10, 18, 220);
            drawMapText(renderer, extras.font, qmx - 3.5f, qmy - 6.5f, sym, fgR, fgG, fgB, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 22, 20, 28, 235);
            SDL_FRect border{badge.x - 1.0f, badge.y - 1.0f, badge.w + 2.0f, badge.h + 2.0f};
            SDL_RenderFillRect(renderer, &border);
            SDL_SetRenderDrawColor(renderer, isGold ? 245 : 92, isGold ? 198 : 118, isGold ? 52 : 152, 255);
            SDL_RenderFillRect(renderer, &badge);
            SDL_FRect hi{badge.x + 1.0f, badge.y + 1.0f, badge.w - 2.0f, 2.0f};
            SDL_SetRenderDrawColor(renderer, isGold ? 255 : 148, isGold ? 232 : 178, isGold ? 132 : 212, 220);
            SDL_RenderFillRect(renderer, &hi);
            drawMapText(renderer, extras.font, qmx - 3.5f, qmy - 6.5f, sym, isGold ? 22 : 244, isGold ? 18 : 248, isGold ? 26 : 255, 255);
        }
    }

    // 4. Speech bubbles (topmost entity UI layer).
    for (const auto& ov : overlays) {
        if (ov.e->speechBubble.empty()) continue;
        const float textW = measureMapText(extras.font, ov.e->speechBubble);
        const float bx = std::round(ov.cx - textW * 0.5f);
        const float by = std::round(ov.bubbleY);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect bubble{bx - 6.0f, by - 4.0f, textW + 12.0f, 19.0f};
        if (ui::skinMode() == ui::SkinMode::Tactical) {
            SDL_SetRenderDrawColor(renderer, 13, 15, 20, 232);
            SDL_RenderFillRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 118, 132, 152, 220);
            SDL_RenderRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 255, 94, 26, 250);
            SDL_FRect sideBar{bubble.x, bubble.y, 3.0f, bubble.h};
            SDL_RenderFillRect(renderer, &sideBar);
        } else if (ui::skinMode() == ui::SkinMode::Terminal) {
            SDL_SetRenderDrawColor(renderer, 8, 20, 38, 218);
            SDL_RenderFillRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 24, 148, 178, 210);
            SDL_RenderRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 56, 238, 255, 245);
            SDL_FRect topLine{bubble.x, bubble.y, bubble.w, 2.0f};
            SDL_RenderFillRect(renderer, &topLine);
            SDL_SetRenderDrawColor(renderer, 245, 184, 65, 245);
            SDL_FRect pip{bubble.x, bubble.y, 3.0f, 3.0f};
            SDL_RenderFillRect(renderer, &pip);
        } else {
            SDL_SetRenderDrawColor(renderer, 18, 24, 36, 225);
            SDL_RenderFillRect(renderer, &bubble);
            SDL_SetRenderDrawColor(renderer, 165, 195, 245, 235);
            SDL_RenderRect(renderer, &bubble);
        }
        drawMapText(renderer, extras.font, bx, by, ov.e->speechBubble, 248, 250, 255, 255);
    }
}

} // namespace morgana::render
