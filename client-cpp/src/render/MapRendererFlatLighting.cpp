#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

void MapRenderer::renderFlatLighting(const FlatRenderCtx& ctx) {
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
    // Procedural map weather (RAIN / STORM / SNOW)
    if (map.weather == "RAIN" || map.weather == "STORM" || map.weather == "SNOW") {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const int count = std::clamp(static_cast<int>(45.0f + map.weatherIntensity * 75.0f), 15, 140);
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const bool isSnow = (map.weather == "SNOW");
        SDL_SetRenderDrawColor(renderer, isSnow ? 240 : 165, isSnow ? 248 : 205, 255, isSnow ? 175 : 135);
        for (int i = 0; i < count; ++i) {
            const float sx = std::fmod(static_cast<float>(i * 97 + 31) + tSec * (isSnow ? 24.0f : -120.0f) + static_cast<float>(screenWidth) * 2.0f,
                                       static_cast<float>(std::max(1, screenWidth)));
            const float sy = std::fmod(static_cast<float>(i * 53 + 17) + tSec * (isSnow ? 55.0f : 420.0f),
                                       static_cast<float>(std::max(1, screenHeight)));
            if (isSnow) {
                SDL_FRect flake{sx, sy, 3.0f, 3.0f};
                SDL_RenderFillRect(renderer, &flake);
            } else {
                SDL_RenderLine(renderer, sx, sy, sx - 6.0f, sy + 16.0f);
            }
        }
        if (map.weather == "STORM") {
            const float cycle = std::fmod(tSec, 8.4f);
            float flash = 0.0f;
            if (cycle < 0.14f) {
                flash = 1.0f - (cycle / 0.14f);
            } else if (cycle > 0.24f && cycle < 0.42f) {
                flash = 0.72f * (1.0f - (cycle - 0.24f) / 0.18f);
            }
            if (flash > 0.01f) {
                const Uint8 la = static_cast<Uint8>(std::clamp(flash * (85.0f + map.weatherIntensity * 70.0f), 0.0f, 165.0f));
                SDL_SetRenderDrawColor(renderer, 210, 226, 255, la);
                SDL_FRect fRect{0.0f, 0.0f, static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
                SDL_RenderFillRect(renderer, &fRect);
            }
        }
    }

    // 2D shadowcast fog-of-war shroud overlay
    if (extras.losFogEnabled && standingMap_ == nullptr) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const float wsz = ts * scale;
        for (int ty = y0; ty <= y1; ++ty) {
            for (int tx = x0; tx <= x1; ++tx) {
                const std::uint8_t st = visibilityFog_.tileState(tx, ty);
                if (st == VisibilityFog::kVisible) continue;
                const float sx = std::round((static_cast<float>(tx) * ts - camX) * scale);
                const float sy = std::round((static_cast<float>(ty) * ts - camY) * scale);
                if (st == VisibilityFog::kRemembered && extras.losShroudMemory) {
                    SDL_SetRenderDrawColor(renderer, 8, 12, 22, 148);
                } else {
                    SDL_SetRenderDrawColor(renderer, 6, 8, 14, 240);
                }
                const SDL_FRect r{sx, sy, std::ceil(wsz) + 1.0f, std::ceil(wsz) + 1.0f};
                SDL_RenderFillRect(renderer, &r);
            }
        }
    }

    // Ambient map light + day/night tint
    Uint8 ambR = 255, ambG = 255, ambB = 255;
    parseHexRgb(map.ambientLightHex, ambR, ambG, ambB);
    const float night = std::clamp(1.0f - daylight, 0.0f, 1.0f);
    if (night > 0.02f || ambR < 245 || ambG < 245 || ambB < 245) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const Uint8 tintR = static_cast<Uint8>(std::min<int>(255, (ambR / 4) + (night > 0.02f ? 16 : 0)));
        const Uint8 tintG = static_cast<Uint8>(std::min<int>(255, (ambG / 4) + (night > 0.02f ? 24 : 0)));
        const Uint8 tintB = static_cast<Uint8>(std::min<int>(255, (ambB / 3) + (night > 0.02f ? 56 : 0)));
        const int ambDark = (255 - std::min({ambR, ambG, ambB})) / 3;
        const Uint8 alpha = static_cast<Uint8>(std::clamp(static_cast<int>(night * 115.0f) + ambDark, 0, 170));
        SDL_SetRenderDrawColor(renderer, tintR, tintG, tintB, alpha);
        SDL_FRect screenRect{0.0f, 0.0f, static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
        SDL_RenderFillRect(renderer, &screenRect);
    }

    // The map's colour grade, over the whole screen (tilted, render() lays it over the screen after the warp instead).
    if (map.grade && standingMap_ == nullptr) {
        drawGrade(renderer, gradeStyleFrom(true, map.gradeKeyHex, map.gradeShadowHex, map.gradeStrength, map.gradeLightFrom,
                                           map.gradeVignette), static_cast<float>(screenWidth), static_cast<float>(screenHeight));
    }

    // The map's own ambient particles (`motes`), glowing over everything below. Tilted, render() draws them on the screen
    // after the warp instead (here they would be spread over the much larger flat picture).
    if (!map.motesStyle.empty()) {
        if (standingMap_ == nullptr) {
            drawMapMotes(renderer, map, static_cast<float>(screenWidth), static_cast<float>(screenHeight), nowMs, scale);
        }
    }
    // Gentle drifting ambient motes (sun-motes by day, pulsing fireflies at night) when the map names none of its own
    else if (map.weather.empty() || map.weather == "NONE" || map.weather == "CLEAR") {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const bool fireflies = (night > 0.25f);
        for (int i = 0; i < 20; ++i) {
            const float mx = std::fmod(static_cast<float>(i * 113 + 29) + tSec * (fireflies ? 10.0f : 14.0f) +
                                       std::sin(tSec * 0.7f + static_cast<float>(i)) * 18.0f + static_cast<float>(screenWidth) * 2.0f,
                                       static_cast<float>(std::max(1, screenWidth)));
            const float my = std::fmod(static_cast<float>(i * 71 + 19) + tSec * (fireflies ? -8.0f : 9.0f) +
                                       std::cos(tSec * 0.9f + static_cast<float>(i) * 1.3f) * 14.0f + static_cast<float>(screenHeight) * 2.0f,
                                       static_cast<float>(std::max(1, screenHeight)));
            const float pulse = 0.45f + 0.55f * std::sin(tSec * (fireflies ? 3.2f : 1.6f) + static_cast<float>(i) * 1.7f);
            const Uint8 ma = static_cast<Uint8>((fireflies ? 155.0f : 65.0f) * pulse);
            if (fireflies) {
                SDL_SetRenderDrawColor(renderer, 188, 245, 115, ma);
                SDL_FRect fRect{mx, my, 3.0f, 3.0f};
                SDL_RenderFillRect(renderer, &fRect);
            } else {
                SDL_SetRenderDrawColor(renderer, 255, 244, 195, ma);
                SDL_FRect mRect{mx, my, 2.0f, 2.0f};
                SDL_RenderFillRect(renderer, &mRect);
            }
        }
    }

    // Additive 2D dynamic lighting (lantern halos at night + projectile/orb/skill glows)
    if (glowTexture_) {
        auto drawGlow = [&](float cx, float cy, float radiusPx, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
            SDL_SetTextureColorMod(glowTexture_, r, g, b);
            SDL_SetTextureAlphaMod(glowTexture_, a);
            SDL_FRect dst{cx - radiusPx, cy - radiusPx, radiusPx * 2.0f, radiusPx * 2.0f};
            SDL_RenderTexture(renderer, glowTexture_, nullptr, &dst);
        };
        const float tSec = static_cast<float>(nowMs) * 0.001f;
        const bool darkEnv = (night > 0.08f || ambR < 245 || ambG < 245 || ambB < 245);
        if (darkEnv) {
            const float flicker = 0.92f + 0.08f * std::sin(tSec * 5.0f);
            const Uint8 lanternA = static_cast<Uint8>(std::clamp(45.0f + night * 95.0f, 35.0f, 135.0f));
            for (const auto& ent : entities) {
                const float ex = ((ent.tileX + 0.5f) * ts - camX) * scale;
                const float ey = ((ent.tileY + 0.5f) * ts - camY) * scale;
                const float rad = (ent.paperdollLayers.empty() ? 38.0f : 64.0f) * scale * flicker;
                drawGlow(ex, ey, rad, 255, 212, 135, ent.paperdollLayers.empty() ? static_cast<Uint8>(lanternA / 2) : lanternA);
            }
        }
        auto drawMapLight = [&](const world::MapLight& ml, float offX, float offY) {
            const float lx = ((ml.tileX + offX + 0.5f) * ts - camX) * scale;
            const float ly = ((ml.tileY + offY + 0.5f) * ts - camY) * scale;
            const float flk = ml.flicker ? (0.90f + 0.10f * std::sin(tSec * 6.5f + ml.tileX * 1.7f + ml.tileY)) : 1.0f;
            const float rad = ml.radiusTiles * ts * scale * flk;
            if (lx + rad < 0.0f || lx - rad > static_cast<float>(screenWidth) ||
                ly + rad < 0.0f || ly - rad > static_cast<float>(screenHeight)) {
                return;
            }
            Uint8 lr = 255, lg = 204, lb = 119;
            parseHexRgb(ml.colorHex, lr, lg, lb);
            const float envBoost = darkEnv ? 1.0f : 0.45f;
            const Uint8 la = static_cast<Uint8>(std::clamp(ml.intensity * envBoost * 155.0f, 0.0f, 220.0f));
            if (la > 2) drawGlow(lx, ly, rad, lr, lg, lb, la);
        };
        if (standingMap_ == nullptr) {
            for (const auto& ml : map.lights) {
                drawMapLight(ml, 0.0f, 0.0f);
            }
            if (extras.neighborMaps) {
                for (const auto& nb : *extras.neighborMaps) {
                    if (!nb.map || (nb.dx == 0 && nb.dy == 0)) continue;
                    for (const auto& ml : nb.map->lights) {
                        drawMapLight(ml, static_cast<float>(nb.dx), static_cast<float>(nb.dy));
                    }
                }
            }
        }
        if (extras.projectiles) {
            for (const auto& [_, pr] : *extras.projectiles) {
                const float px = (pr.px - camX) * scale;
                const float py = (pr.py - camY) * scale;
                drawGlow(px, py, 24.0f * scale, 255, 224, 145, 95);
            }
        }
        if (extras.healthOrbs) {
            for (const auto& orb : *extras.healthOrbs) {
                const float ox = ((orb.x + 0.5f) * ts - camX) * scale;
                const float oy = ((orb.y + 0.5f) * ts - camY) * scale;
                drawGlow(ox, oy, 26.0f * scale, 245, 72, 95, 110);
            }
        }
        if (extras.skillEffects) {
            for (const auto& fx : *extras.skillEffects) {
                const float prog = std::clamp(fx.ageSec / std::max(0.05f, fx.durationSec), 0.0f, 1.0f);
                const float sx = (fx.toX - camX) * scale;
                const float sy = (fx.toY - camY) * scale;
                const Uint8 fa = static_cast<Uint8>(135.0f * (1.0f - prog));
                std::string ef = fx.effect;
                for (char& ch : ef) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                Uint8 gr = 155, gg = 215, gb = 255;
                if (ef == "TRAP_BLAST" || ef == "METEOR") {
                    gr = 255; gg = 110; gb = 60;
                } else if (ef == "HEAL_PULSE") {
                    gr = 80; gg = 235; gb = 165;
                } else if (ef == "SCAN_WAVE") {
                    gr = 45; gg = 220; gb = 245;
                } else if (ef == "FROST_NOVA") {
                    gr = 110; gg = 228; gb = 255;
                } else if (ef == "SHATTER" || ef == "SPIN" || ef == "SHOCKWAVE") {
                    gr = 255; gg = 210; gb = 105;
                } else if (ef == "FINISHER_BURST" || ef == "RADIAL_BURST" || ef == "TETHER" || ef == "LINK_RING") {
                    gr = 215; gg = 130; gb = 255;
                }
                drawGlow(sx, sy, std::max(28.0f, fx.radius * 1.4f) * scale, gr, gg, gb, fa);
            }
        }
        SDL_SetTextureColorMod(glowTexture_, 255, 255, 255);
        SDL_SetTextureAlphaMod(glowTexture_, 255);
    }

    // Progressive GPU/shader lighting passes (2D raycast shadows, bloom, water reflections)
    if (extras.lighting && standingMap_ == nullptr) {
        if (!gpuPass_) {
            gpuPass_ = std::make_unique<GpuShaderPass>();
            gpuPass_->init(renderer);
        }
        if (extras.lighting->waterReflections) {
            gpuPass_->renderWaterReflections(
                renderer, map, entities,
                [&](const RenderEntity& e) -> SDL_Texture* {
                    return getOrComposeEntityFrame(spriteProfile, e, 0, e.direction);
                },
                spriteProfile.cellWidth, spriteProfile.cellHeight,
                camX, camY, scale, nowMs
            );
        }
        if (extras.lighting->dynamicShadows) {
            gpuPass_->renderShadowLightmap(
                renderer, map, *extras.lighting, entities, extras,
                screenWidth, screenHeight, camX, camY, scale, daylight, nowMs
            );
        }
        if (extras.lighting->bloomIntensity > 0.01f && glowTexture_) {
            gpuPass_->renderBloomPass(
                renderer, glowTexture_, map, *extras.lighting, extras,
                screenWidth, screenHeight, camX, camY, scale, nowMs
            );
        }
    }
}

} // namespace morgana::render
