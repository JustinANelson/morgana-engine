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

void drawGrade(SDL_Renderer* renderer, const GradeStyle& grade, float w, float h) {
    if (!grade.active || w <= 0.0f || h <= 0.0f) return;
    constexpr int N = 9; // vertices a side; the grade's ramps are smooth enough for linear steps between them
    std::vector<SDL_Vertex> verts(static_cast<std::size_t>(N * N));
    std::vector<int> idx;
    idx.reserve(static_cast<std::size_t>((N - 1) * (N - 1) * 6));
    for (int y = 0; y + 1 < N; ++y) {
        for (int x = 0; x + 1 < N; ++x) {
            const int a = y * N + x;
            idx.insert(idx.end(), {a, a + 1, a + N + 1, a, a + N + 1, a + N});
        }
    }
    std::vector<GradeSample> samples(verts.size());
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float u = -1.0f + 2.0f * static_cast<float>(x) / (N - 1);
            const float v = -1.0f + 2.0f * static_cast<float>(y) / (N - 1);
            const std::size_t i = static_cast<std::size_t>(y * N + x);
            samples[i] = gradeAt(grade, u, v);
            verts[i].position = SDL_FPoint{(u + 1.0f) * 0.5f * w, (v + 1.0f) * 0.5f * h};
        }
    }
    auto pass = [&](SDL_BlendMode mode, auto colourOf) {
        for (std::size_t i = 0; i < verts.size(); ++i) verts[i].color = colourOf(samples[i]);
        SDL_SetRenderDrawBlendMode(renderer, mode);
        SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
    };
    const float sr = grade.sr / 255.0f, sg = grade.sg / 255.0f, sb = grade.sb / 255.0f;
    pass(SDL_BLENDMODE_MOD, [&](const GradeSample& s) {
        return SDL_FColor{1.0f + (sr - 1.0f) * s.shade, 1.0f + (sg - 1.0f) * s.shade, 1.0f + (sb - 1.0f) * s.shade, 1.0f};
    });
    pass(SDL_BLENDMODE_ADD, [&](const GradeSample& s) {
        return SDL_FColor{grade.kr / 255.0f, grade.kg / 255.0f, grade.kb / 255.0f, s.key};
    });
    if (grade.vignette > 0.0f) {
        pass(SDL_BLENDMODE_BLEND, [&](const GradeSample& s) { return SDL_FColor{0.02f, 0.02f, 0.05f, s.vignette}; });
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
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

void drawCrtOverlay(SDL_Renderer* renderer, float w, float h, std::uint64_t nowMs) {
    if (w <= 0.0f || h <= 0.0f) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    // Crisp, subtle horizontal scanlines so pixel art stays readable.
    SDL_SetRenderDrawColor(renderer, 4, 8, 16, 24);
    for (float y = 0.0f; y < h; y += 3.0f) {
        SDL_FRect line{0.0f, y, w, 1.0f};
        SDL_RenderFillRect(renderer, &line);
    }
    // Faint slow-rolling refresh band.
    const float rollY = std::fmod(static_cast<float>(nowMs) * 0.045f, h + 40.0f) - 20.0f;
    SDL_SetRenderDrawColor(renderer, 80, 200, 245, 9);
    SDL_FRect roll{0.0f, rollY, w, 16.0f};
    SDL_RenderFillRect(renderer, &roll);
    // Subtle corner/edge shadow framing.
    SDL_SetRenderDrawColor(renderer, 2, 6, 12, 34);
    SDL_FRect topEdge{0.0f, 0.0f, w, 4.0f};
    SDL_FRect botEdge{0.0f, h - 4.0f, w, 4.0f};
    SDL_FRect leftEdge{0.0f, 0.0f, 4.0f, h};
    SDL_FRect rightEdge{w - 4.0f, 0.0f, 4.0f, h};
    SDL_RenderFillRect(renderer, &topEdge);
    SDL_RenderFillRect(renderer, &botEdge);
    SDL_RenderFillRect(renderer, &leftEdge);
    SDL_RenderFillRect(renderer, &rightEdge);
}

void drawGlitchBurst(SDL_Renderer* renderer, float progress01, float w, float h) {
    if (w <= 0.0f || h <= 0.0f || progress01 < 0.0f || progress01 >= 1.0f) return;
    const float fade = 1.0f - progress01;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    for (int i = 0; i < 10; ++i) {
        const unsigned hsh = fxHash(static_cast<unsigned>(i), static_cast<unsigned>(progress01 * 20.0f) + 31u);
        const float y = h * (0.1f + 0.8f * static_cast<float>(hsh % 100) / 100.0f);
        const float bh = 2.0f + static_cast<float>((hsh >> 8) % 8);
        const float bw = w * (0.25f + 0.55f * static_cast<float>((hsh >> 16) % 100) / 100.0f);
        const float bx = (w - bw) * static_cast<float>((hsh >> 20) % 100) / 100.0f;
        if (i % 2 == 0) {
            SDL_SetRenderDrawColor(renderer, 56, 238, 255, static_cast<Uint8>(95.0f * fade));
        } else {
            SDL_SetRenderDrawColor(renderer, 232, 72, 245, static_cast<Uint8>(85.0f * fade));
        }
        SDL_FRect band{bx, y, bw, bh};
        SDL_RenderFillRect(renderer, &band);
    }
    if (progress01 < 0.25f) {
        const float q = 1.0f - progress01 / 0.25f;
        SDL_SetRenderDrawColor(renderer, 210, 250, 255, static_cast<Uint8>(110.0f * q));
        SDL_FRect flash{0.0f, h * 0.48f, w, 4.0f};
        SDL_RenderFillRect(renderer, &flash);
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
}

} // namespace morgana::render
