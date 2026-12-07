#include "render/WorldFxDraw.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::render {

void drawAuraSegments(SDL_Renderer* renderer, const AuraStyle& aura, const std::vector<AuraSegment>& segs, float camX, float camY,
                      float scale, float width) {
    if (segs.empty()) return;
    std::vector<SDL_Vertex> verts;
    std::vector<int> idx;
    verts.reserve(segs.size() * 4);
    idx.reserve(segs.size() * 6);
    const float half = std::max(0.5f, width * 0.5f);
    for (const AuraSegment& s : segs) {
        const float x0 = (s.x0 - camX) * scale, y0 = (s.y0 - camY) * scale;
        const float x1 = (s.x1 - camX) * scale, y1 = (s.y1 - camY) * scale;
        const float dx = x1 - x0, dy = y1 - y0;
        const float len = std::max(0.001f, std::hypot(dx, dy));
        const float nx = -dy / len * half, ny = dx / len * half;
        const SDL_FColor c{aura.r / 255.0f, aura.g / 255.0f, aura.b / 255.0f, std::clamp(s.alpha, 0.0f, 1.0f)};
        const int base = static_cast<int>(verts.size());
        verts.push_back(SDL_Vertex{SDL_FPoint{x0 + nx, y0 + ny}, c, SDL_FPoint{0, 0}});
        verts.push_back(SDL_Vertex{SDL_FPoint{x1 + nx, y1 + ny}, c, SDL_FPoint{0, 0}});
        verts.push_back(SDL_Vertex{SDL_FPoint{x1 - nx, y1 - ny}, c, SDL_FPoint{0, 0}});
        verts.push_back(SDL_Vertex{SDL_FPoint{x0 - nx, y0 - ny}, c, SDL_FPoint{0, 0}});
        for (int q : {0, 1, 2, 0, 2, 3}) idx.push_back(base + q);
    }
    SDL_BlendMode prev = SDL_BLENDMODE_BLEND;
    SDL_GetRenderDrawBlendMode(renderer, &prev);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
    SDL_SetRenderDrawBlendMode(renderer, prev);
}

void drawMapTransition(SDL_Renderer* renderer, int style, float elapsedMs, float w, float h) {
    const float dur = mapTransitionDurationMs(style);
    if (dur <= 0.0f || elapsedMs < 0.0f || elapsedMs >= dur) return;
    const float p = elapsedMs / dur;       // 0 just arrived .. 1 done
    const float left = 1.0f - p;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    if (style == 1) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, static_cast<Uint8>(255.0f * left * left));
        SDL_FRect all{0, 0, w, h};
        SDL_RenderFillRect(renderer, &all);
        return;
    }
    // Data: the new scene resolves out of a dark field of scanlines, slipping bands and streaks of light.
    SDL_SetRenderDrawColor(renderer, 4, 10, 20, static_cast<Uint8>(235.0f * left * left));
    SDL_FRect all{0, 0, w, h};
    SDL_RenderFillRect(renderer, &all);
    // Scanlines.
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, static_cast<Uint8>(110.0f * left));
    for (float y = 0.0f; y < h; y += 3.0f) {
        SDL_FRect line{0, y, w, 1.0f};
        SDL_RenderFillRect(renderer, &line);
    }
    // Bands of the picture slip sideways and settle.
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    const int bands = 18;
    for (int i = 0; i < bands; ++i) {
        const unsigned hsh = fxHash(static_cast<unsigned>(i), 77u);
        const float bandH = h / bands * (0.25f + static_cast<float>(hsh % 50) / 100.0f);
        const float y = h * static_cast<float>(i) / bands;
        const float shift = (static_cast<float>(hsh % 200) / 100.0f - 1.0f) * w * 0.6f * left * left;
        const float bw = w * (0.2f + static_cast<float>((hsh >> 8) % 60) / 100.0f);
        const float x = (w - bw) * static_cast<float>((hsh >> 16) % 100) / 100.0f + shift;
        SDL_SetRenderDrawColor(renderer, 60, 170, 230, static_cast<Uint8>(90.0f * left));
        SDL_FRect band{x, y, bw, bandH};
        SDL_RenderFillRect(renderer, &band);
    }
    // A bright horizontal beam at the start that opens up and fades, like a screen switching on.
    if (p < 0.35f) {
        const float q = p / 0.35f;
        const float beamH = std::max(2.0f, h * q);
        SDL_SetRenderDrawColor(renderer, 200, 240, 255, static_cast<Uint8>(200.0f * (1.0f - q)));
        SDL_FRect beam{0, (h - beamH) * 0.5f, w, beamH};
        SDL_RenderFillRect(renderer, &beam);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
}

} // namespace morgana::render
