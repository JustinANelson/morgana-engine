#include "render/UiSkin.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace morgana::render::ui {

namespace {

SDL_FColor fc(float r, float g, float b, float a) { return SDL_FColor{r / 255.0f, g / 255.0f, b / 255.0f, std::clamp(a, 0.0f, 1.0f)}; }

SDL_FColor mixed(const SDL_FColor& p, const SDL_FColor& q, float t) {
    return SDL_FColor{p.r + (q.r - p.r) * t, p.g + (q.g - p.g) * t, p.b + (q.b - p.b) * t, p.a + (q.a - p.a) * t};
}

} // namespace

void drawRoundedRect(SDL_Renderer* renderer, const SDL_FRect& r, float radius, const SDL_FColor& top, const SDL_FColor& bottom) {
    if (!renderer || r.w <= 0.0f || r.h <= 0.0f) return;
    constexpr int kArc = 6;
    const float rad = std::clamp(radius, 0.0f, std::min(r.w, r.h) * 0.5f);
    std::array<SDL_Vertex, (kArc + 1) * 4 + 1> v{};
    std::array<int, (kArc + 1) * 12> idx{};
    const auto at = [&](float x, float y) {
        SDL_Vertex p{};
        p.position = SDL_FPoint{x, y};
        p.color = mixed(top, bottom, std::clamp((y - r.y) / r.h, 0.0f, 1.0f));
        return p;
    };
    v[0] = at(r.x + r.w * 0.5f, r.y + r.h * 0.5f);
    const float cx[4] = {r.x + r.w - rad, r.x + rad, r.x + rad, r.x + r.w - rad};
    const float cy[4] = {r.y + r.h - rad, r.y + r.h - rad, r.y + rad, r.y + rad};
    int n = 1;
    for (int c = 0; c < 4; ++c) {
        for (int i = 0; i <= kArc; ++i) {
            const float a = (static_cast<float>(c) + static_cast<float>(i) / static_cast<float>(kArc)) * 1.5707963f;
            v[static_cast<std::size_t>(n++)] = at(cx[c] + std::cos(a) * rad, cy[c] + std::sin(a) * rad);
        }
    }
    const int rim = n - 1;
    for (int i = 0; i < rim; ++i) {
        idx[static_cast<std::size_t>(i * 3)] = 0;
        idx[static_cast<std::size_t>(i * 3 + 1)] = 1 + i;
        idx[static_cast<std::size_t>(i * 3 + 2)] = 1 + (i + 1) % rim;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, v.data(), n, idx.data(), rim * 3);
}

void drawCozyPanel(SDL_Renderer* renderer, const SDL_FRect& r, Uint8 bgR, Uint8 bgG, Uint8 bgB, Uint8 bgA, bool strong) {
    const float a = static_cast<float>(bgA) / 255.0f;
    const float hi = static_cast<float>(std::max({bgR, bgG, bgB})), lo = static_cast<float>(std::min({bgR, bgG, bgB}));
    // A colour a caller asks for shows once it is clearly a colour (a green Play button, a red Close, a chosen row).
    const bool tinted = hi - lo > 44.0f && lo < hi * 0.62f;
    const bool window = r.h >= 90.0f && r.w >= 120.0f;
    const float rad = std::clamp(std::min(r.w, r.h) * 0.28f, 3.0f, window ? 14.0f : 10.0f);

    SDL_FColor top = window ? fc(255, 250, 238, a) : fc(255, 253, 247, a);
    SDL_FColor bottom = window ? fc(250, 236, 212, a) : fc(247, 232, 206, a);
    SDL_FColor edge = fc(206, 168, 120, a);
    if (tinted) {
        const float k = 206.0f / std::max(1.0f, hi);
        const SDL_FColor base = fc(std::min(232.0f, static_cast<float>(bgR) * k + 18.0f), std::min(232.0f, static_cast<float>(bgG) * k + 18.0f),
                                   std::min(232.0f, static_cast<float>(bgB) * k + 18.0f), a);
        top = mixed(base, fc(255, 255, 255, a), 0.16f);
        bottom = mixed(base, fc(60, 30, 10, a), 0.16f);
        edge = mixed(base, fc(60, 30, 10, a), 0.45f);
    }
    if (strong) edge = fc(70, 40, 20, 1.0f);

    // A soft shadow, a coloured rim, then the card, a pixel shorter so the rim is thicker below, like a pressed-out button.
    drawRoundedRect(renderer, SDL_FRect{r.x + 1.0f, r.y + 3.0f, r.w, r.h}, rad, fc(60, 36, 16, 0.26f * a), fc(60, 36, 16, 0.26f * a));
    drawRoundedRect(renderer, r, rad, edge, edge);
    const float rim = strong ? 2.0f : 1.5f;
    const float under = r.h >= 20.0f ? rim + 1.0f : rim;
    if (r.w > rim * 2.0f + 1.0f && r.h > rim + under + 1.0f) {
        // The rim is painted under a see-through card too, so clear it to the card's own colour.
        drawRoundedRect(renderer, SDL_FRect{r.x + rim, r.y + rim, r.w - rim * 2.0f, r.h - rim - under}, std::max(1.0f, rad - rim), top, bottom);
    }
    noteSurface(r, !tinted);
}

} // namespace morgana::render::ui
