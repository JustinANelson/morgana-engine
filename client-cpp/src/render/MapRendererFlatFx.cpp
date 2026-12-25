#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

void MapRenderer::renderFlatOverlayFx(const FlatRenderCtx& ctx) {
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
    // Skill FX (effect-specific animations matching MorganaWorldRenderer)
    // In tilted 2.5D mode, tiltOverlay_ is cleared to alpha=0 and composited onto the main target with
    // SDL_BLENDMODE_BLEND, so standard SDL_BLENDMODE_ADD (dst alpha = ONE) leaves alpha=0 and vanishes.
    // Compose an additive blend that also accumulates source alpha into the overlay texture.
    const SDL_BlendMode addMode = (standingMap_ != nullptr)
        ? SDL_ComposeCustomBlendMode(
              SDL_BLENDFACTOR_SRC_ALPHA, SDL_BLENDFACTOR_ONE, SDL_BLENDOPERATION_ADD,
              SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD)
        : SDL_BLENDMODE_ADD;
    if (extras.skillEffects && !extras.skillEffects->empty()) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        auto drawCircleRing = [&](float cx, float cy, float r, int segs, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
            if (r <= 0.5f || segs < 4) return;
            SDL_SetRenderDrawColor(renderer, cr, cg, cb, ca);
            const float step = 6.2831853f / static_cast<float>(segs);
            for (int i = 0; i < segs; ++i) {
                const float a0 = static_cast<float>(i) * step;
                const float a1 = static_cast<float>(i + 1) * step;
                SDL_RenderLine(renderer, cx + std::cos(a0) * r, cy + std::sin(a0) * r,
                               cx + std::cos(a1) * r, cy + std::sin(a1) * r);
            }
        };
        auto drawDot = [&](float cx, float cy, float sz, Uint8 cr, Uint8 cg, Uint8 cb, Uint8 ca) {
            SDL_SetRenderDrawColor(renderer, cr, cg, cb, ca);
            SDL_FRect d{cx - sz * 0.5f, cy - sz * 0.5f, sz, sz};
            SDL_RenderFillRect(renderer, &d);
        };
        auto drawAdditiveQuadSeg = [&](float x0, float y0, float x1, float y1, float halfW,
                                       float cr, float cg, float cb, float ca) {
            const float dx = x1 - x0, dy = y1 - y0;
            const float len = std::hypot(dx, dy);
            if (len < 0.5f) return;
            const float nx = -dy / len * halfW, ny = dx / len * halfW;
            const SDL_FColor c{cr, cg, cb, ca};
            SDL_Vertex v[4] = {
                {{x0 + nx, y0 + ny}, c, {0, 0}},
                {{x1 + nx, y1 + ny}, c, {0, 0}},
                {{x1 - nx, y1 - ny}, c, {0, 0}},
                {{x0 - nx, y0 - ny}, c, {0, 0}}
            };
            const int idx[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
        };
        auto drawAdditiveRing = [&](float cx, float cy, float r, float halfW, int segs,
                                    float cr, float cg, float cb, float ca) {
            if (r <= 0.5f || segs < 4) return;
            std::vector<SDL_Vertex> verts;
            std::vector<int> idx;
            verts.reserve(static_cast<std::size_t>(segs + 1) * 2);
            idx.reserve(static_cast<std::size_t>(segs) * 6);
            const SDL_FColor c{cr, cg, cb, ca};
            const float step = 6.2831853f / static_cast<float>(segs);
            const float rIn = std::max(0.5f, r - halfW);
            const float rOut = r + halfW;
            for (int i = 0; i <= segs; ++i) {
                const float a = static_cast<float>(i) * step;
                const float ca0 = std::cos(a), sa0 = std::sin(a);
                verts.push_back(SDL_Vertex{{cx + ca0 * rOut, cy + sa0 * rOut}, c, {0, 0}});
                verts.push_back(SDL_Vertex{{cx + ca0 * rIn, cy + sa0 * rIn}, c, {0, 0}});
                if (i > 0) {
                    const int b = (i - 1) * 2;
                    idx.insert(idx.end(), {b, b + 2, b + 3, b, b + 3, b + 1});
                }
            }
            SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
        };
        for (const auto& fx : *extras.skillEffects) {
            const float p = std::clamp(fx.ageSec / std::max(0.05f, fx.durationSec), 0.0f, 1.0f);
            const Uint8 alpha = static_cast<Uint8>(235.0f * (1.0f - p * 0.85f));
            const float fx1 = (fx.fromX - camX) * scale;
            const float fy1 = (fx.fromY - camY) * scale;
            const float fx2 = (fx.toX - camX) * scale;
            const float fy2 = (fx.toY - camY) * scale;
            const float baseR = std::max(18.0f, fx.radius) * scale;
            std::string ef = fx.effect;
            for (char& ch : ef) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

            if (ef == "SNARE") {
                const float r = baseR * (0.35f + 0.65f * std::min(1.0f, p * 2.2f));
                drawCircleRing(fx2, fy2, r, 16, 218, 175, 88, alpha);
                drawCircleRing(fx2, fy2, r * 0.55f, 12, 240, 205, 120, alpha);
                SDL_SetRenderDrawColor(renderer, 210, 165, 80, alpha);
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 0.785398f;
                    SDL_RenderLine(renderer, fx2, fy2, fx2 + std::cos(a) * r, fy2 + std::sin(a) * r);
                }
            } else if (ef == "ARROW_RAIN") {
                drawCircleRing(fx2, fy2, baseR, 20, 235, 190, 95, static_cast<Uint8>(alpha * 0.5f));
                SDL_Texture* arrowTex = assets_.getProjectile(1);
                for (int k = 0; k < 10; ++k) {
                    const float phase = std::fmod(p * 1.4f + static_cast<float>(k) * 0.13f, 1.0f);
                    const float ang = static_cast<float>(k) * 2.39996f;
                    const float dist = baseR * (0.18f + 0.72f * (static_cast<float>((k * 37) % 100) / 100.0f));
                    const float tx = fx2 + std::cos(ang) * dist;
                    const float ty = fy2 + std::sin(ang) * dist;
                    const float dropY = ty - (1.0f - phase) * 95.0f * scale;
                    if (arrowTex) {
                        const float asz = ts * 0.85f * scale;
                        SDL_FRect dst{tx - asz * 0.5f, dropY - asz * 0.5f, asz, asz};
                        SDL_SetTextureAlphaMod(arrowTex, alpha);
                        SDL_RenderTextureRotated(renderer, arrowTex, nullptr, &dst, 90.0, nullptr, SDL_FLIP_NONE);
                        SDL_SetTextureAlphaMod(arrowTex, 255);
                    } else {
                        SDL_SetRenderDrawColor(renderer, 255, 230, 140, alpha);
                        SDL_RenderLine(renderer, tx, dropY - 10.0f * scale, tx, dropY + 4.0f * scale);
                    }
                    if (phase > 0.75f) {
                        drawCircleRing(tx, ty, 8.0f * scale * (phase - 0.75f) * 4.0f, 8, 255, 225, 140, alpha);
                    }
                }
            } else if (ef == "FROST_NOVA") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p * 0.85f;
                const float r = baseR * (0.25f + 0.75f * p);
                drawAdditiveRing(fx2, fy2, r, 2.2f * scale, 20, 0.49f, 0.88f, 1.0f, 0.85f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.7f, 1.4f * scale, 16, 0.86f, 0.97f, 1.0f, 0.75f * fade);
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 0.785398f + p * 0.4f;
                    drawAdditiveQuadSeg(fx2, fy2, fx2 + std::cos(a) * r, fy2 + std::sin(a) * r, 1.2f * scale, 0.68f, 0.93f, 1.0f, 0.7f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "METEOR") {
                drawCircleRing(fx2, fy2, baseR, 20, 255, 105, 45, alpha);
                if (p < 0.55f) {
                    const float fall = p / 0.55f;
                    const float mx = fx2 + (1.0f - fall) * 48.0f * scale;
                    const float my = fy2 - (1.0f - fall) * 140.0f * scale;
                    drawDot(mx, my, 16.0f * scale, 255, 110, 30, 230);
                    drawDot(mx, my, 8.0f * scale, 255, 235, 140, 255);
                } else {
                    const float boom = (p - 0.55f) / 0.45f;
                    SDL_SetRenderDrawBlendMode(renderer, addMode);
                    drawAdditiveRing(fx2, fy2, baseR * (0.3f + 0.9f * boom), 3.0f * scale, 20, 1.0f, 0.7f, 0.27f, 0.85f * (1.0f - boom));
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    drawDot(fx2, fy2, 22.0f * scale * (1.0f - boom), 255, 140, 40, alpha);
                }
            } else if (ef == "BOLT" || ef == "SHOCK" || ef == "ELECTRIFY") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p * 0.85f;
                const float dx = fx2 - fx1;
                const float dy = fy2 - fy1;
                const float len = std::max(1.0f, std::hypot(dx, dy));
                const float nx = -dy / len;
                const float ny = dx / len;
                float px0 = fx1, py0 = fy1;
                for (int s = 1; s <= 5; ++s) {
                    const float t = static_cast<float>(s) / 5.0f;
                    const float jit = (s < 5) ? std::sin(static_cast<float>(nowMs) * 0.04f + static_cast<float>(s) * 2.1f) * 9.0f * scale : 0.0f;
                    const float px1 = fx1 + dx * t + nx * jit;
                    const float py1 = fy1 + dy * t + ny * jit;
                    drawAdditiveQuadSeg(px0, py0, px1, py1, 2.0f * scale, 0.43f, 0.82f, 1.0f, 0.78f * fade);
                    drawAdditiveQuadSeg(px0, py0, px1, py1, 0.9f * scale, 0.96f, 0.99f, 1.0f, 0.9f * fade);
                    px0 = px1; py0 = py1;
                }
                drawAdditiveRing(fx2, fy2, baseR * (0.4f + 0.6f * p), 1.8f * scale, 14, 0.63f, 0.92f, 1.0f, 0.82f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "BLINK" || ef == "BASH" || ef == "DASH" || ef == "DODGE" || ef == "DUST") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p * 0.85f;
                const bool violet = (ef == "BLINK");
                const bool cyan = (ef == "DASH" || ef == "DODGE");
                const float cr = violet ? 0.75f : (cyan ? 0.22f : 0.88f);
                const float cg = violet ? 0.47f : (cyan ? 0.86f : 0.80f);
                const float cb = violet ? 1.00f : (cyan ? 1.00f : 0.65f);
                drawAdditiveQuadSeg(fx1, fy1, fx2, fy2, 3.2f * scale * (1.0f - p * 0.45f), cr, cg, cb, 0.82f * fade);
                drawAdditiveRing(fx2, fy2, baseR * (0.35f + 0.65f * p), 2.2f * scale, 16, cr, cg, cb, 0.88f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "PULL") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p * 0.85f;
                const float r = baseR * (1.0f - 0.75f * p);
                drawAdditiveRing(fx2, fy2, r, 2.0f * scale, 16, 0.43f, 0.92f, 1.0f, 0.85f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.6f, 1.4f * scale, 12, 0.86f, 0.98f, 1.0f, 0.75f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "SPIN" || ef == "SHOCKWAVE" || ef == "EMPOWER_BURST" || ef == "EMPOWER_PULSE") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p * 0.85f;
                const float r = baseR * (0.28f + 0.88f * p);
                drawAdditiveRing(fx2, fy2, r, 3.4f * scale, 22, 1.0f, 0.86f, 0.39f, 0.94f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.65f, 2.2f * scale, 16, 1.0f, 0.97f, 0.78f, 0.86f * fade);
                for (int i = 0; i < 6; ++i) {
                    const float a = p * 8.0f + static_cast<float>(i) * 1.0472f;
                    drawDot(fx2 + std::cos(a) * r, fy2 + std::sin(a) * r, 4.5f * scale, 255, 240, 150, alpha);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "TELEGRAPH_CIRCLE" || ef == "TELEGRAPH_LINE") {
                drawCircleRing(fx2, fy2, baseR, 20, 255, 70, 60, alpha);
                drawCircleRing(fx2, fy2, baseR * p, 16, 255, 130, 110, alpha);
            } else if (ef == "TETHER") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float dx = fx2 - fx1, dy = fy2 - fy1;
                const float len = std::max(1.0f, std::hypot(dx, dy));
                const float nx = -dy / len, ny = dx / len;
                constexpr int kSteps = 10;
                float prevX0 = fx1, prevY0 = fy1, prevX1 = fx1, prevY1 = fy1;
                for (int s = 1; s <= kSteps; ++s) {
                    const float t = static_cast<float>(s) / kSteps;
                    const float env = std::sin(t * 3.1415926f);
                    const float wave = std::sin(t * 9.0f - p * 16.0f) * 7.0f * scale * env;
                    const float cx = fx1 + dx * t;
                    const float cy = fy1 + dy * t;
                    const float xA = cx + nx * wave, yA = cy + ny * wave;
                    const float xB = cx - nx * wave, yB = cy - ny * wave;
                    drawAdditiveQuadSeg(prevX0, prevY0, xA, yA, 1.8f * scale, 0.13f, 0.83f, 0.93f, 0.85f * fade);
                    drawAdditiveQuadSeg(prevX1, prevY1, xB, yB, 1.5f * scale, 0.91f, 0.47f, 0.97f, 0.75f * fade);
                    prevX0 = xA; prevY0 = yA; prevX1 = xB; prevY1 = yB;
                }
                drawAdditiveRing(fx2, fy2, baseR * (1.1f - 0.85f * p), 2.2f * scale, 18, 0.13f, 0.83f, 0.93f, 0.9f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "PULSE_RING") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float r = baseR * (0.32f + 0.92f * p);
                drawAdditiveRing(fx2, fy2, r, 3.4f * scale * (1.0f - 0.45f * p), 22, 0.91f, 0.47f, 0.97f, 0.96f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.65f, 2.2f * scale, 18, 0.55f, 0.94f, 1.0f, 0.86f * fade);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "LINK_RING") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float rOuter = baseR * (1.25f - 0.70f * p);
                const float rInner = baseR * (0.72f + 0.08f * std::sin(p * 12.566f));
                drawAdditiveRing(fx2, fy2, rOuter, 2.2f * scale, 22, 0.13f, 0.83f, 0.93f, 0.88f * fade);
                drawAdditiveRing(fx2, fy2, rInner, 1.6f * scale, 18, 0.99f, 0.88f, 0.28f, 0.80f * fade);
                for (int i = 0; i < 4; ++i) {
                    const float a = static_cast<float>(i) * 1.5707963f + p * 2.4f;
                    const float ca = std::cos(a), sa = std::sin(a);
                    drawAdditiveQuadSeg(fx2 + ca * (rOuter + 4.0f * scale), fy2 + sa * (rOuter + 4.0f * scale),
                                        fx2 + ca * rInner, fy2 + sa * rInner,
                                        1.4f * scale, 0.13f, 0.83f, 0.93f, 0.85f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "FINISHER_BURST") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float r = baseR * (0.18f + 1.02f * p);
                if (p < 0.45f) {
                    const float cf = 1.0f - (p / 0.45f);
                    drawAdditiveRing(fx2, fy2, baseR * 0.25f * (1.0f - p), 5.0f * scale * cf, 16, 0.88f, 0.99f, 1.0f, 0.95f * cf);
                }
                drawAdditiveRing(fx2, fy2, r, 4.4f * scale * (1.0f - 0.35f * p), 28, 0.91f, 0.47f, 0.97f, 0.94f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.72f, 3.0f * scale, 24, 0.13f, 0.83f, 0.93f, 0.88f * fade);
                for (int i = 0; i < 12; ++i) {
                    const float a = static_cast<float>(i) * 0.5235988f + p * 0.85f;
                    const float inner = r * 0.20f;
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * inner, fy2 + std::sin(a) * inner,
                                        fx2 + std::cos(a) * r, fy2 + std::sin(a) * r,
                                        2.2f * scale * fade, 1.0f, 0.94f, 1.0f, 0.88f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "HEAL_PULSE") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float r = baseR * (0.30f + 0.82f * p);
                drawAdditiveRing(fx2, fy2, r, 2.4f * scale * (1.0f - 0.35f * p), 22, 0.29f, 0.87f, 0.50f, 0.88f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.68f, 1.8f * scale, 18, 0.22f, 0.74f, 0.97f, 0.82f * fade);
                for (int i = 0; i < 6; ++i) {
                    const float a = static_cast<float>(i) * 1.0471975f + p * 1.2f;
                    const float rx = fx2 + std::cos(a) * r * 0.82f;
                    const float ry = fy2 + std::sin(a) * r * 0.82f - p * 18.0f * scale;
                    drawAdditiveQuadSeg(rx, ry + 10.0f * scale, rx, ry - 10.0f * scale,
                                        1.5f * scale, 0.45f, 0.96f, 0.72f, 0.80f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "SHATTER") {
                const float fade = 1.0f - p;
                const float r = baseR * (0.35f + 0.70f * p);
                drawCircleRing(fx2, fy2, r, 16, 251, 191, 36, static_cast<Uint8>(190.0f * fade));
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                drawAdditiveRing(fx2, fy2, r * 0.85f, 2.0f * scale * fade, 16, 0.98f, 0.75f, 0.14f, 0.82f * fade);
                const float sag = p * p * 18.0f * scale;
                for (int i = 0; i < 10; ++i) {
                    const float a = static_cast<float>(i) * 0.6283185f + 0.25f;
                    const float d0 = baseR * (0.15f + 0.45f * p);
                    const float d1 = baseR * (0.35f + 0.85f * p);
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * d0, fy2 + std::sin(a) * d0 + sag * 0.5f,
                                        fx2 + std::cos(a) * d1, fy2 + std::sin(a) * d1 + sag,
                                        1.7f * scale * fade, 0.99f, 0.82f, 0.36f, 0.88f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "SCAN_WAVE") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float r = baseR * (0.15f + 1.00f * p);
                drawAdditiveRing(fx2, fy2, r, 1.8f * scale, 28, 0.13f, 0.83f, 0.93f, 0.92f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.78f, 1.1f * scale, 22, 0.40f, 0.91f, 0.98f, 0.55f * fade);
                for (int i = 0; i < 4; ++i) {
                    const float a = static_cast<float>(i) * 1.5707963f + p * 1.8f;
                    const float ca = std::cos(a), sa = std::sin(a);
                    drawAdditiveQuadSeg(fx2 + ca * (r - 6.0f * scale), fy2 + sa * (r - 6.0f * scale),
                                        fx2 + ca * (r + 6.0f * scale), fy2 + sa * (r + 6.0f * scale),
                                        1.5f * scale, 0.55f, 0.96f, 1.0f, 0.85f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "TRAP_BLAST") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float r = baseR * (0.24f + 1.02f * p);
                if (p < 0.45f) {
                    const float cf = 1.0f - (p / 0.45f);
                    drawDot(fx2, fy2, baseR * 0.65f * cf, 255, 232, 165, static_cast<Uint8>(220.0f * cf));
                    drawAdditiveRing(fx2, fy2, baseR * 0.30f * (1.0f - p), 6.2f * scale * cf, 18, 1.0f, 0.62f, 0.25f, 0.98f * cf);
                }
                drawAdditiveRing(fx2, fy2, r, 5.2f * scale * (1.0f - 0.32f * p), 26, 1.0f, 0.28f, 0.18f, 0.96f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.68f, 3.4f * scale, 20, 1.0f, 0.78f, 0.26f, 0.92f * fade);
                for (int i = 0; i < 10; ++i) {
                    const float a = static_cast<float>(i) * 0.6283185f + ((i % 2 == 0) ? 0.14f : -0.14f);
                    const float inner = r * 0.22f;
                    const float spike = r * ((i % 2 == 0) ? 1.08f : 0.86f);
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * inner, fy2 + std::sin(a) * inner,
                                        fx2 + std::cos(a) * spike, fy2 + std::sin(a) * spike,
                                        2.1f * scale * fade, 1.0f, 0.65f, 0.25f, 0.88f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else if (ef == "RADIAL_BURST") {
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                const float fade = 1.0f - p;
                const float r = baseR * (0.2f + 1.05f * p);
                drawAdditiveRing(fx2, fy2, r, 4.0f * scale * (1.0f - 0.4f * p), 28, 0.91f, 0.47f, 0.97f, 0.92f * fade);
                drawAdditiveRing(fx2, fy2, r * 0.72f, 2.8f * scale, 24, 0.13f, 0.83f, 0.93f, 0.85f * fade);
                for (int i = 0; i < 8; ++i) {
                    const float a = static_cast<float>(i) * 0.7853981f + p * 0.6f;
                    const float inner = r * 0.25f;
                    drawAdditiveQuadSeg(fx2 + std::cos(a) * inner, fy2 + std::sin(a) * inner,
                                        fx2 + std::cos(a) * r, fy2 + std::sin(a) * r,
                                        2.0f * scale * fade, 1.0f, 0.9f, 1.0f, 0.85f * fade);
                }
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            } else {
                SDL_SetRenderDrawColor(renderer, 110, 220, 255, alpha);
                SDL_RenderLine(renderer, fx1, fy1, fx2, fy2);
                const float rad = baseR * (0.4f + 0.6f * p);
                drawCircleRing(fx2, fy2, rad, 16, 255, 225, 110, alpha);
                drawCircleRing(fx2, fy2, rad * 0.6f, 12, 130, 225, 255, alpha);
            }
        }
    }

    // Projectiles (real rotated projectile sprites, with orb fallback)
    if (extras.projectiles && standingMap_ == nullptr) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        for (const auto& [_, pr] : *extras.projectiles) {
            const float worldPx = pr.free ? pr.px : (pr.tileX + 0.5f) * ts;
            const float worldPy = pr.free ? pr.py : (pr.tileY + 0.5f) * ts;
            const float px = std::round((worldPx - camX) * scale);
            const float py = std::round((worldPy - camY) * scale);
            float dirX = 1.0f, dirY = 0.0f;
            if (pr.free) {
                const float spd = std::hypot(pr.vx, pr.vy);
                if (spd > 0.001f) {
                    dirX = pr.vx / spd;
                    dirY = pr.vy / spd;
                }
            } else {
                switch (protocol::primaryCardinal(pr.direction)) {
                    case protocol::Direction::RIGHT: dirX = 1.0f; dirY = 0.0f; break;
                    case protocol::Direction::DOWN:  dirX = 0.0f; dirY = 1.0f; break;
                    case protocol::Direction::LEFT:  dirX = -1.0f; dirY = 0.0f; break;
                    case protocol::Direction::UP:    dirX = 0.0f; dirY = -1.0f; break;
                    default: break;
                }
            }
            {
                const float trailLen = 20.0f * scale;
                const float halfW = 3.2f * scale;
                const float nx = -dirY * halfW, ny = dirX * halfW;
                const float tx = px - dirX * trailLen, ty = py - dirY * trailLen;
                const SDL_FColor headC = pr.isFromPlayer ? SDL_FColor{1.0f, 0.90f, 0.62f, 0.55f} : SDL_FColor{1.0f, 0.35f, 0.45f, 0.65f};
                const SDL_FColor tailC = pr.isFromPlayer ? SDL_FColor{0.45f, 0.88f, 1.0f, 0.0f} : SDL_FColor{0.95f, 0.15f, 0.55f, 0.0f};
                SDL_Vertex tv[4] = {
                    {{px + nx, py + ny}, headC, {0, 0}},
                    {{px - nx, py - ny}, headC, {0, 0}},
                    {{tx - nx * 0.25f, ty - ny * 0.25f}, tailC, {0, 0}},
                    {{tx + nx * 0.25f, ty + ny * 0.25f}, tailC, {0, 0}}
                };
                const int tidx[6] = {0, 1, 2, 0, 2, 3};
                SDL_SetRenderDrawBlendMode(renderer, addMode);
                SDL_RenderGeometry(renderer, nullptr, tv, 4, tidx, 6);
                SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            }
            if (SDL_Texture* ptex = assets_.getProjectile(pr.spriteId)) {
                const float drawSz = ts * scale;
                SDL_FRect dst{px - drawSz * 0.5f, py - drawSz * 0.5f, drawSz, drawSz};
                double angleDeg = 0.0;
                if (pr.free) {
                    angleDeg = std::atan2(static_cast<double>(pr.vy), static_cast<double>(pr.vx)) * (180.0 / 3.14159265358979323846);
                } else {
                    switch (protocol::primaryCardinal(pr.direction)) {
                        case protocol::Direction::RIGHT: angleDeg = 0.0; break;
                        case protocol::Direction::DOWN: angleDeg = 90.0; break;
                        case protocol::Direction::LEFT: angleDeg = 180.0; break;
                        case protocol::Direction::UP: angleDeg = 270.0; break;
                        default: angleDeg = 0.0; break;
                    }
                }
                SDL_RenderTextureRotated(renderer, ptex, nullptr, &dst, angleDeg, nullptr, SDL_FLIP_NONE);
            } else {
                const float halo = 12.0f * scale;
                const float core = 6.0f * scale;
                SDL_SetRenderDrawColor(renderer, 255, 160, 60, 120);
                SDL_FRect hRect{px - halo * 0.5f, py - halo * 0.5f, halo, halo};
                SDL_RenderFillRect(renderer, &hRect);
                SDL_SetRenderDrawColor(renderer, 255, 245, 180, 255);
                SDL_FRect cRect{px - core * 0.5f, py - core * 0.5f, core, core};
                SDL_RenderFillRect(renderer, &cRect);
            }
        }
    }

    // Sprite-sheet impact/spell animations
    if (extras.activeAnimations && extras.animationCatalog) {
        for (const auto& aa : *extras.activeAnimations) {
            auto ait = extras.animationCatalog->find(aa.animationId);
            if (ait == extras.animationCatalog->end()) continue;
            const auto& def = ait->second;
            SDL_Texture* tex = assets_.getAnimation(def.spriteSheetId);
            if (!tex) continue;
            float texW = 0.0f, texH = 0.0f;
            if (!SDL_GetTextureSize(tex, &texW, &texH) || texW <= 0.0f || texH <= 0.0f) continue;
            const int frames = std::max(1, def.frameCount);
            const float frameMs = static_cast<float>(std::max(1, def.frameDurationMs));
            const float totalSec = static_cast<float>(frames) * frameMs * 0.001f;
            if (aa.ageSec >= totalSec) continue;
            const float animProg = std::clamp(aa.ageSec / std::max(0.01f, totalSec), 0.0f, 1.0f);
            const float endFade = (animProg > 0.75f) ? (1.0f - (animProg - 0.75f) / 0.25f) : 1.0f;
            const float fw = texW / static_cast<float>(frames);
            const int frame = std::clamp(static_cast<int>(aa.ageSec * 1000.0f / frameMs), 0, frames - 1);
            SDL_FRect src{static_cast<float>(frame) * fw, 0.0f, fw, texH};
            const float drawW = fw * scale;
            const float drawH = texH * scale;
            const float ax = std::round(((aa.tileX + 0.5f) * ts - camX) * scale - drawW * 0.5f);
            const float ay = std::round(((aa.tileY + 0.5f) * ts - camY) * scale - drawH * 0.5f);
            SDL_FRect dst{ax, ay, drawW, drawH};
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(255.0f * endFade));
            SDL_RenderTextureRotated(renderer, tex, &src, &dst, static_cast<double>(aa.angleDeg), nullptr, SDL_FLIP_NONE);
            if (aa.additive) {
                const float glowW = drawW * 1.06f;
                const float glowH = drawH * 1.06f;
                SDL_FRect gDst{ax - (glowW - drawW) * 0.5f, ay - (glowH - drawH) * 0.5f, glowW, glowH};
                SDL_SetTextureBlendMode(tex, addMode);
                SDL_SetTextureAlphaMod(tex, static_cast<Uint8>(155.0f * endFade));
                SDL_RenderTextureRotated(renderer, tex, &src, &gDst, static_cast<double>(aa.angleDeg), nullptr, SDL_FLIP_NONE);
                SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            }
            SDL_SetTextureAlphaMod(tex, 255);
        }
    }

    // Quest guide directional waypoints (on-screen markers + off-screen edge compass). Tilted: drawn upright by render().
    if (extras.questGuides && !extras.questGuides->empty() && standingMap_ == nullptr) {
        const float playerPx = (extras.hasFocusEntity ? (extras.focusTileX + 0.5f) * ts : camX + viewWorldW * 0.5f);
        const float playerPy = (extras.hasFocusEntity ? (extras.focusTileY + 0.5f) * ts : camY + viewWorldH * 0.5f);
        drawQuestGuides(renderer, map, extras, static_cast<float>(screenWidth), static_cast<float>(screenHeight), playerPx, playerPy, ts, nowMs,
                        [&](float wx, float wy, float& sx, float& sy) { sx = (wx - camX) * scale; sy = (wy - camY) * scale; });
    }
    if (!map.moral.empty() && map.moral != "SAFE_ZONE" && standingMap_ == nullptr) {
        const float focusPx = (extras.hasFocusEntity ? (extras.focusTileX + 0.5f) * ts : camX + viewWorldW * 0.5f);
        const float focusPy = (extras.hasFocusEntity ? (extras.focusTileY + 0.5f) * ts : camY + viewWorldH * 0.5f);
        drawWarpMarkers(renderer, map, extras, focusPx, focusPy, ts, nowMs,
                        [&](float wx, float wy, float& sx, float& sy) { sx = (wx - camX) * scale; sy = (wy - camY) * scale; });
    }

    // Combat & ambient particles
    if (extras.particles && !extras.particles->empty()) {
        for (const auto& pt : *extras.particles) {
            const float progress = std::clamp(pt.ageSec / std::max(0.05f, pt.durationSec), 0.0f, 1.0f);
            const float alphaF = 1.0f - progress * progress;
            const Uint8 alpha = static_cast<Uint8>(std::clamp(alphaF, 0.0f, 1.0f) * 235.0f);
            const float sz = std::max(1.5f, pt.size * (1.0f - 0.35f * progress) * (0.65f + 0.35f * scale));
            const float cx = (pt.tileX * ts - camX) * scale;
            const float cy = (pt.tileY * ts - camY) * scale;
            SDL_SetRenderDrawBlendMode(renderer, pt.additive ? addMode : SDL_BLENDMODE_BLEND);
            const float spd = std::hypot(pt.vx, pt.vy);
            if (pt.streak && spd > 0.35f) {
                const float dirX = pt.vx / spd, dirY = pt.vy / spd;
                const float tailLen = std::min(14.0f * scale, spd * 2.4f * scale) * (1.0f - 0.45f * progress);
                const float nx = -dirY * (sz * 0.45f), ny = dirX * (sz * 0.45f);
                const float tx = cx - dirX * tailLen, ty = cy - dirY * tailLen;
                const SDL_FColor headC{pt.r / 255.0f, pt.g / 255.0f, pt.b / 255.0f, alphaF * 0.92f};
                const SDL_FColor tailC{pt.r / 255.0f, pt.g / 255.0f, pt.b / 255.0f, 0.0f};
                SDL_Vertex v[4] = {
                    {{cx + nx, cy + ny}, headC, {0, 0}},
                    {{cx - nx, cy - ny}, headC, {0, 0}},
                    {{tx - nx * 0.3f, ty - ny * 0.3f}, tailC, {0, 0}},
                    {{tx + nx * 0.3f, ty + ny * 0.3f}, tailC, {0, 0}}
                };
                const int idx[6] = {0, 1, 2, 0, 2, 3};
                SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
            } else {
                const float px = std::round(cx - sz * 0.5f);
                const float py = std::round(cy - sz * 0.5f);
                SDL_SetRenderDrawColor(renderer, pt.r, pt.g, pt.b, alpha);
                SDL_FRect pRect{px, py, sz, sz};
                SDL_RenderFillRect(renderer, &pRect);
            }
        }
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    }

    // Floating combat / XP text (arcing hop + scale pop + crisp outline). Tilted: drawn upright by render().
    if (standingMap_ == nullptr) {
        drawFloatingTexts(renderer, map, spriteProfile, extras, [&](float wx, float wy, float& sx, float& sy, float& k) {
            sx = (wx - camX) * scale;
            sy = (wy - camY) * scale;
            k = scale;
        });
        drawReadyBubbles(renderer, map, extras, nowMs, [&](float wx, float wy, float& sx, float& sy, float& k) {
            sx = (wx - camX) * scale;
            sy = (wy - camY) * scale;
            k = scale;
        });
    }

}

void MapRenderer::prepareTiltedProjectiles(
    const world::MapDefinition& map, const TiltProjection& proj,
    float camX, float camY, float scale, const RenderWorldExtras& extras
) {
    tiltedProjectiles_.clear();
    nextTiltedProjectile_ = 0;
    if (!extras.projectiles || extras.projectiles->empty()) return;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    tiltedProjectiles_.reserve(extras.projectiles->size());
    for (const auto& [_, pr] : *extras.projectiles) {
        const float worldPx = pr.free ? pr.px : (pr.tileX + 0.5f) * ts;
        const float worldPy = pr.free ? pr.py : (pr.tileY + 0.5f) * ts;
        const float fx = (worldPx - camX) * scale;
        const float fy = (worldPy - camY) * scale;
        float sx = 0.0f, sy = 0.0f;
        proj.project(fx, fy, sx, sy);
        const float depthK = proj.scaleAt(fx, fy) * scale;
        if (depthK <= 0.05f) continue;

        float dirX = 1.0f, dirY = 0.0f;
        if (pr.free) {
            const float spd = std::hypot(pr.vx, pr.vy);
            if (spd > 0.001f) { dirX = pr.vx / spd; dirY = pr.vy / spd; }
        } else {
            switch (protocol::primaryCardinal(pr.direction)) {
                case protocol::Direction::RIGHT: dirX = 1.0f; dirY = 0.0f; break;
                case protocol::Direction::DOWN:  dirX = 0.0f; dirY = 1.0f; break;
                case protocol::Direction::LEFT:  dirX = -1.0f; dirY = 0.0f; break;
                case protocol::Direction::UP:    dirX = 0.0f; dirY = -1.0f; break;
                default: break;
            }
        }
        const float tailFx = (worldPx - dirX * 18.0f - camX) * scale;
        const float tailFy = (worldPy - dirY * 18.0f - camY) * scale;
        float tailSx = sx, tailSy = sy;
        proj.project(tailFx, tailFy, tailSx, tailSy);
        const float tailK = proj.scaleAt(tailFx, tailFy) * scale;
        const float lift = 11.0f;
        sy -= lift * depthK;
        tailSy -= lift * tailK;
        const double angleDeg = std::atan2(static_cast<double>(sy - tailSy), static_cast<double>(sx - tailSx)) * (180.0 / 3.14159265358979323846);
        tiltedProjectiles_.push_back(TiltedProjectileDraw{
            proj.cameraYAt(fx, fy), sx, sy, tailSx, tailSy, depthK, angleDeg, pr.spriteId, pr.isFromPlayer
        });
    }
    std::sort(tiltedProjectiles_.begin(), tiltedProjectiles_.end(), [](const TiltedProjectileDraw& a, const TiltedProjectileDraw& b) {
        return a.camY < b.camY;
    });
}

void MapRenderer::drawTiltedProjectilesUntil(SDL_Renderer* renderer, float ts, float untilCamY) {
    if (nextTiltedProjectile_ >= tiltedProjectiles_.size()) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    while (nextTiltedProjectile_ < tiltedProjectiles_.size() && tiltedProjectiles_[nextTiltedProjectile_].camY <= untilCamY) {
        const auto& tp = tiltedProjectiles_[nextTiltedProjectile_++];
        const float tdx = tp.sx - tp.tailSx;
        const float tdy = tp.sy - tp.tailSy;
        const float tlen = std::hypot(tdx, tdy);
        if (tlen > 0.5f) {
            const float nx = (-tdy / tlen) * (3.2f * tp.depthScale);
            const float ny = (tdx / tlen) * (3.2f * tp.depthScale);
            const SDL_FColor headC = tp.isFromPlayer ? SDL_FColor{1.0f, 0.90f, 0.62f, 0.55f} : SDL_FColor{1.0f, 0.35f, 0.45f, 0.65f};
            const SDL_FColor tailC = tp.isFromPlayer ? SDL_FColor{0.45f, 0.88f, 1.0f, 0.0f} : SDL_FColor{0.95f, 0.15f, 0.55f, 0.0f};
            SDL_Vertex tv[4] = {
                {{tp.sx + nx, tp.sy + ny}, headC, {0, 0}},
                {{tp.sx - nx, tp.sy - ny}, headC, {0, 0}},
                {{tp.tailSx - nx * 0.25f, tp.tailSy - ny * 0.25f}, tailC, {0, 0}},
                {{tp.tailSx + nx * 0.25f, tp.tailSy + ny * 0.25f}, tailC, {0, 0}}
            };
            const int tidx[6] = {0, 1, 2, 0, 2, 3};
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            SDL_RenderGeometry(renderer, nullptr, tv, 4, tidx, 6);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        }
        if (SDL_Texture* ptex = assets_.getProjectile(tp.spriteId)) {
            const float drawSz = ts * tp.depthScale;
            SDL_FRect dst{tp.sx - drawSz * 0.5f, tp.sy - drawSz * 0.5f, drawSz, drawSz};
            SDL_RenderTextureRotated(renderer, ptex, nullptr, &dst, tp.angleDeg, nullptr, SDL_FLIP_NONE);
        } else {
            const float halo = 12.0f * tp.depthScale;
            const float core = 6.0f * tp.depthScale;
            SDL_SetRenderDrawColor(renderer, 255, 160, 60, 120);
            SDL_FRect hRect{tp.sx - halo * 0.5f, tp.sy - halo * 0.5f, halo, halo};
            SDL_RenderFillRect(renderer, &hRect);
            SDL_SetRenderDrawColor(renderer, 255, 245, 180, 255);
            SDL_FRect cRect{tp.sx - core * 0.5f, tp.sy - core * 0.5f, core, core};
            SDL_RenderFillRect(renderer, &cRect);
        }
    }
}

} // namespace morgana::render
