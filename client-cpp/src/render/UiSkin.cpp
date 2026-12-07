#include "render/UiSkin.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::render::ui {

namespace {

inline Uint8 scaleAlpha(Uint8 base, float factor) {
    return static_cast<Uint8>(std::clamp(static_cast<float>(base) * factor, 0.0f, 255.0f));
}

inline void drawCornerRivets(SDL_Renderer* renderer, const SDL_FRect& r, float aScale) {
    const Uint8 rimA = scaleAlpha(235, aScale);
    const Uint8 hiA = scaleAlpha(255, aScale);
    const SDL_FRect corners[4] = {
        {r.x + 3.0f, r.y + 3.0f, 3.0f, 3.0f},
        {r.x + r.w - 6.0f, r.y + 3.0f, 3.0f, 3.0f},
        {r.x + 3.0f, r.y + r.h - 6.0f, 3.0f, 3.0f},
        {r.x + r.w - 6.0f, r.y + r.h - 6.0f, 3.0f, 3.0f}
    };
    SDL_SetRenderDrawColor(renderer, 168, 134, 72, rimA);
    for (const auto& c : corners) {
        SDL_RenderFillRect(renderer, &c);
    }
    SDL_SetRenderDrawColor(renderer, 232, 200, 132, hiA);
    for (const auto& c : corners) {
        SDL_FRect dot{c.x, c.y, 1.5f, 1.5f};
        SDL_RenderFillRect(renderer, &dot);
    }
}

} // namespace

void drawFantasyPanel(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    Uint8 bgR,
    Uint8 bgG,
    Uint8 bgB,
    Uint8 bgA,
    bool ornate
) {
    if (!renderer || r.w <= 0.0f || r.h <= 0.0f) return;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const float aScale = std::clamp(static_cast<float>(bgA) / 255.0f, 0.0f, 1.0f);

    // Outer drop shadow
    SDL_SetRenderDrawColor(renderer, 4, 6, 10, scaleAlpha(115, aScale));
    SDL_FRect shadow{r.x + 2.0f, r.y + 3.0f, r.w, r.h};
    SDL_RenderFillRect(renderer, &shadow);

    // Main panel fill
    SDL_SetRenderDrawColor(renderer, bgR, bgG, bgB, bgA);
    SDL_RenderFillRect(renderer, &r);

    // Subtle warm top sheen + bottom vignette
    if (r.h >= 12.0f) {
        const float sheenH = std::min(14.0f, r.h * 0.28f);
        SDL_SetRenderDrawColor(renderer, 255, 240, 205, scaleAlpha(16, aScale));
        SDL_FRect sheen{r.x + 2.0f, r.y + 2.0f, std::max(0.0f, r.w - 4.0f), sheenH};
        SDL_RenderFillRect(renderer, &sheen);

        const float shadeH = std::min(12.0f, r.h * 0.24f);
        SDL_SetRenderDrawColor(renderer, 4, 6, 10, scaleAlpha(42, aScale));
        SDL_FRect shade{r.x + 2.0f, r.y + r.h - shadeH - 2.0f, std::max(0.0f, r.w - 4.0f), shadeH};
        SDL_RenderFillRect(renderer, &shade);
    }

    // 1px outer dark ink border
    SDL_SetRenderDrawColor(renderer, 10, 12, 18, scaleAlpha(245, aScale));
    SDL_RenderRect(renderer, &r);

    // 1px beveled antique-bronze/gold inner border
    if (r.w >= 6.0f && r.h >= 6.0f) {
        const float ix0 = r.x + 1.0f;
        const float iy0 = r.y + 1.0f;
        const float ix1 = r.x + r.w - 2.0f;
        const float iy1 = r.y + r.h - 2.0f;

        SDL_SetRenderDrawColor(renderer, 186, 152, 92, scaleAlpha(220, aScale));
        SDL_RenderLine(renderer, ix0, iy0, ix1, iy0);
        SDL_RenderLine(renderer, ix0, iy0, ix0, iy1);

        SDL_SetRenderDrawColor(renderer, 112, 88, 52, scaleAlpha(220, aScale));
        SDL_RenderLine(renderer, ix0, iy1, ix1, iy1);
        SDL_RenderLine(renderer, ix1, iy0, ix1, iy1);
    }

    if (ornate && r.w >= 40.0f && r.h >= 28.0f) {
        drawCornerRivets(renderer, r, aScale);
    }
}

void drawStyledBar(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    float ratio,
    float trailRatio,
    Uint8 rCol,
    Uint8 gCol,
    Uint8 bCol,
    Uint8 a
) {
    if (!renderer || r.w <= 0.0f || r.h <= 0.0f) return;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const float clampedRatio = std::clamp(ratio, 0.0f, 1.0f);
    const float clampedTrail = std::clamp(trailRatio, 0.0f, 1.0f);
    const float aScale = std::clamp(static_cast<float>(a) / 255.0f, 0.0f, 1.0f);

    // Recessed dark trough
    SDL_SetRenderDrawColor(renderer, 14, 17, 25, scaleAlpha(240, aScale));
    SDL_RenderFillRect(renderer, &r);

    // Top inner shadow inside trough
    if (r.h >= 5.0f) {
        SDL_SetRenderDrawColor(renderer, 4, 6, 10, scaleAlpha(130, aScale));
        SDL_FRect topShadow{r.x + 1.0f, r.y + 1.0f, std::max(0.0f, r.w - 2.0f), 2.0f};
        SDL_RenderFillRect(renderer, &topShadow);
    }

    // Trailing damage-drain bar
    if (clampedTrail > clampedRatio + 0.004f) {
        SDL_SetRenderDrawColor(renderer, 245, 224, 155, scaleAlpha(220, aScale));
        SDL_FRect trailRect{r.x, r.y, r.w * clampedTrail, r.h};
        SDL_RenderFillRect(renderer, &trailRect);
    }

    // Main fill
    if (clampedRatio > 0.0f) {
        const float fillW = r.w * clampedRatio;
        SDL_SetRenderDrawColor(renderer, rCol, gCol, bCol, a);
        SDL_FRect fillRect{r.x, r.y, fillW, r.h};
        SDL_RenderFillRect(renderer, &fillRect);

        // Top 35% glossy highlight
        if (r.h >= 4.0f) {
            const float hiH = std::max(1.0f, r.h * 0.35f);
            SDL_SetRenderDrawColor(renderer, 255, 255, 255, scaleAlpha(56, aScale));
            SDL_FRect hiRect{r.x, r.y, fillW, hiH};
            SDL_RenderFillRect(renderer, &hiRect);

            // Bottom 25% shade
            const float shH = std::max(1.0f, r.h * 0.25f);
            SDL_SetRenderDrawColor(renderer, 6, 8, 12, scaleAlpha(64, aScale));
            SDL_FRect shRect{r.x, r.y + r.h - shH, fillW, shH};
            SDL_RenderFillRect(renderer, &shRect);
        }
    }

    // Subtle 25% / 50% / 75% divider ticks
    if (r.w >= 110.0f && r.h >= 6.0f) {
        SDL_SetRenderDrawColor(renderer, 10, 12, 18, scaleAlpha(95, aScale));
        for (float frac : {0.25f, 0.50f, 0.75f}) {
            const float tx = r.x + r.w * frac;
            SDL_RenderLine(renderer, tx, r.y + 1.0f, tx, r.y + r.h - 2.0f);
        }
    }

    // Thin outer bronze/dark rim
    SDL_SetRenderDrawColor(renderer, 118, 96, 60, scaleAlpha(210, aScale));
    SDL_RenderRect(renderer, &r);
}

void drawPortraitFrame(SDL_Renderer* renderer, const SDL_FRect& r) {
    if (!renderer || r.w <= 2.0f || r.h <= 2.0f) return;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Outer dark ink rim
    SDL_SetRenderDrawColor(renderer, 10, 12, 18, 245);
    SDL_RenderRect(renderer, &r);

    // Outer antique-gold bevel
    SDL_FRect inner1{r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
    SDL_SetRenderDrawColor(renderer, 206, 168, 98, 240);
    SDL_RenderLine(renderer, inner1.x, inner1.y, inner1.x + inner1.w - 1.0f, inner1.y);
    SDL_RenderLine(renderer, inner1.x, inner1.y, inner1.x, inner1.y + inner1.h - 1.0f);
    SDL_SetRenderDrawColor(renderer, 118, 92, 52, 240);
    SDL_RenderLine(renderer, inner1.x, inner1.y + inner1.h - 1.0f, inner1.x + inner1.w - 1.0f, inner1.y + inner1.h - 1.0f);
    SDL_RenderLine(renderer, inner1.x + inner1.w - 1.0f, inner1.y, inner1.x + inner1.w - 1.0f, inner1.y + inner1.h - 1.0f);

    // Inner dark separator
    if (r.w >= 8.0f && r.h >= 8.0f) {
        SDL_FRect inner2{r.x + 2.0f, r.y + 2.0f, r.w - 4.0f, r.h - 4.0f};
        SDL_SetRenderDrawColor(renderer, 28, 24, 18, 220);
        SDL_RenderRect(renderer, &inner2);
    }

    drawCornerRivets(renderer, r, 1.0f);
}

void drawToastPill(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    Uint8 accentR,
    Uint8 accentG,
    Uint8 accentB,
    float alpha
) {
    if (!renderer || r.w <= 0.0f || r.h <= 0.0f) return;
    const float clampedAlpha = std::clamp(alpha, 0.0f, 1.0f);
    if (clampedAlpha <= 0.01f) return;

    const Uint8 bgA = static_cast<Uint8>(222.0f * clampedAlpha);
    drawFantasyPanel(renderer, r, 14, 19, 30, bgA, false);

    // Crisp 3px left accent stripe
    if (r.w >= 8.0f && r.h >= 6.0f) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, accentR, accentG, accentB, static_cast<Uint8>(245.0f * clampedAlpha));
        SDL_FRect stripe{r.x + 2.0f, r.y + 2.0f, 3.0f, r.h - 4.0f};
        SDL_RenderFillRect(renderer, &stripe);
    }
}

namespace {

constexpr int kDiscSegments = 36;

SDL_FColor fcolor(Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    return SDL_FColor{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, static_cast<float>(a) / 255.0f};
}

} // namespace

void drawDisc(SDL_Renderer* renderer, float cx, float cy, float radius, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (radius <= 0.5f) return;
    SDL_Vertex verts[kDiscSegments + 2];
    int idx[kDiscSegments * 3];
    // Centre lighter, rim darker: a small radial gradient like the page's touch buttons.
    verts[0] = SDL_Vertex{SDL_FPoint{cx - radius * 0.25f, cy - radius * 0.3f},
                          fcolor(static_cast<Uint8>(std::min(255, r + 40)), static_cast<Uint8>(std::min(255, g + 40)), static_cast<Uint8>(std::min(255, b + 40)), a), SDL_FPoint{0, 0}};
    for (int i = 0; i <= kDiscSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kDiscSegments) * 6.2831853f;
        verts[i + 1] = SDL_Vertex{SDL_FPoint{cx + std::cos(t) * radius, cy + std::sin(t) * radius},
                                  fcolor(static_cast<Uint8>(r * 0.55f), static_cast<Uint8>(g * 0.55f), static_cast<Uint8>(b * 0.55f), a), SDL_FPoint{0, 0}};
    }
    for (int i = 0; i < kDiscSegments; ++i) {
        idx[i * 3] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = i + 2;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, verts, kDiscSegments + 2, idx, kDiscSegments * 3);
}

void drawRing(SDL_Renderer* renderer, float cx, float cy, float radius, float thickness, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (radius <= 0.5f || thickness <= 0.0f) return;
    const float inner = std::max(0.0f, radius - thickness);
    SDL_Vertex verts[(kDiscSegments + 1) * 2];
    int idx[kDiscSegments * 6];
    const SDL_FColor c = fcolor(r, g, b, a);
    for (int i = 0; i <= kDiscSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kDiscSegments) * 6.2831853f;
        verts[i * 2] = SDL_Vertex{SDL_FPoint{cx + std::cos(t) * radius, cy + std::sin(t) * radius}, c, SDL_FPoint{0, 0}};
        verts[i * 2 + 1] = SDL_Vertex{SDL_FPoint{cx + std::cos(t) * inner, cy + std::sin(t) * inner}, c, SDL_FPoint{0, 0}};
    }
    for (int i = 0; i < kDiscSegments; ++i) {
        const int o = i * 2;
        idx[i * 6] = o;
        idx[i * 6 + 1] = o + 1;
        idx[i * 6 + 2] = o + 2;
        idx[i * 6 + 3] = o + 1;
        idx[i * 6 + 4] = o + 3;
        idx[i * 6 + 5] = o + 2;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, verts, (kDiscSegments + 1) * 2, idx, kDiscSegments * 6);
}

} // namespace morgana::render::ui
