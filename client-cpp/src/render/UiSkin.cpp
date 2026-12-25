#include "render/UiSkin.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::render::ui {

namespace {

SkinMode g_skinMode = SkinMode::Classic;
bool g_highContrast = false;

inline Uint8 scaleAlpha(Uint8 base, float factor) {
    return static_cast<Uint8>(std::clamp(static_cast<float>(base) * factor, 0.0f, 255.0f));
}

inline SDL_FColor makeFColor(Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    return SDL_FColor{static_cast<float>(r) / 255.0f, static_cast<float>(g) / 255.0f, static_cast<float>(b) / 255.0f, static_cast<float>(a) / 255.0f};
}

inline void drawChamferedPoly(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    float cut,
    Uint8 bgR,
    Uint8 bgG,
    Uint8 bgB,
    Uint8 bgA,
    Uint8 borderR,
    Uint8 borderG,
    Uint8 borderB,
    Uint8 borderA
) {
    const float c = std::clamp(cut, 0.0f, std::min(r.w, r.h) * 0.42f);
    if (c < 1.0f) {
        SDL_SetRenderDrawColor(renderer, bgR, bgG, bgB, bgA);
        SDL_RenderFillRect(renderer, &r);
        SDL_SetRenderDrawColor(renderer, borderR, borderG, borderB, borderA);
        SDL_RenderRect(renderer, &r);
        return;
    }
    const float x0 = r.x;
    const float y0 = r.y;
    const float x1 = r.x + r.w;
    const float y1 = r.y + r.h;
    const SDL_FColor fc = makeFColor(bgR, bgG, bgB, bgA);
    SDL_Vertex v[6] = {
        {{x0 + c, y0}, fc, {0, 0}},
        {{x1, y0}, fc, {0, 0}},
        {{x1, y1 - c}, fc, {0, 0}},
        {{x1 - c, y1}, fc, {0, 0}},
        {{x0, y1}, fc, {0, 0}},
        {{x0, y0 + c}, fc, {0, 0}}
    };
    const int idx[12] = {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 5};
    SDL_RenderGeometry(renderer, nullptr, v, 6, idx, 12);
    SDL_SetRenderDrawColor(renderer, borderR, borderG, borderB, borderA);
    SDL_RenderLine(renderer, x0 + c, y0, x1 - 1.0f, y0);
    SDL_RenderLine(renderer, x1 - 1.0f, y0, x1 - 1.0f, y1 - c);
    SDL_RenderLine(renderer, x1 - 1.0f, y1 - c, x1 - c, y1 - 1.0f);
    SDL_RenderLine(renderer, x1 - c, y1 - 1.0f, x0, y1 - 1.0f);
    SDL_RenderLine(renderer, x0, y1 - 1.0f, x0, y0 + c);
    SDL_RenderLine(renderer, x0, y0 + c, x0 + c, y0);
}

struct TacticalTone {
    Uint8 r, g, b;    // fill
    Uint8 er, eg, eb; // edge
    float tint;       // 0: a neutral plate, 1: a coloured control
};

// The tactical skin is carbon, but a control must still look like one: the colour a caller asks for shows as a tint of
// the plate and of its edge once it is clearly a colour (a green Play button, a red Delete, a blue selected row), and a
// lighter neutral shows as a slightly raised plate.
inline TacticalTone tacticalTone(Uint8 r, Uint8 g, Uint8 b) {
    const float hi = static_cast<float>(std::max({r, g, b})), lo = static_cast<float>(std::min({r, g, b}));
    const float t = std::clamp((hi - lo - 28.0f) / 42.0f, 0.0f, 1.0f);
    const float lift = std::clamp((hi - 28.0f) * 0.30f, 0.0f, 16.0f);
    const auto mix = [](float a, float c, float k) { return static_cast<Uint8>(std::clamp(a + (c - a) * k, 0.0f, 255.0f)); };
    const float bright = 205.0f / std::max(1.0f, hi);
    return TacticalTone{
        mix(13.0f + lift, static_cast<float>(r) * 0.72f, t * 0.85f), mix(15.0f + lift, static_cast<float>(g) * 0.72f, t * 0.85f),
        mix(20.0f + lift, static_cast<float>(b) * 0.72f, t * 0.85f),
        mix(92.0f, static_cast<float>(r) * bright, t * 0.8f), mix(104.0f, static_cast<float>(g) * bright, t * 0.8f),
        mix(122.0f, static_cast<float>(b) * bright, t * 0.8f), t};
}

inline void drawTerminalBrackets(SDL_Renderer* renderer, const SDL_FRect& r, float aScale) {
    const float len = std::min(8.0f, std::min(r.w, r.h) * 0.25f);
    if (len < 3.0f) return;
    const Uint8 amberA = scaleAlpha(235, aScale);
    const Uint8 cyanA = scaleAlpha(240, aScale);
    // Amber outer corner pips + cyan L-brackets
    SDL_SetRenderDrawColor(renderer, 245, 184, 65, amberA);
    SDL_RenderLine(renderer, r.x + 1.0f, r.y + 1.0f, r.x + len, r.y + 1.0f);
    SDL_RenderLine(renderer, r.x + 1.0f, r.y + 1.0f, r.x + 1.0f, r.y + len);
    SDL_RenderLine(renderer, r.x + r.w - len - 1.0f, r.y + r.h - 2.0f, r.x + r.w - 2.0f, r.y + r.h - 2.0f);
    SDL_RenderLine(renderer, r.x + r.w - 2.0f, r.y + r.h - len - 1.0f, r.x + r.w - 2.0f, r.y + r.h - 2.0f);

    SDL_SetRenderDrawColor(renderer, 88, 240, 255, cyanA);
    SDL_RenderLine(renderer, r.x + r.w - len - 1.0f, r.y + 1.0f, r.x + r.w - 2.0f, r.y + 1.0f);
    SDL_RenderLine(renderer, r.x + r.w - 2.0f, r.y + 1.0f, r.x + r.w - 2.0f, r.y + len);
    SDL_RenderLine(renderer, r.x + 1.0f, r.y + r.h - 2.0f, r.x + len, r.y + r.h - 2.0f);
    SDL_RenderLine(renderer, r.x + 1.0f, r.y + r.h - len - 1.0f, r.x + 1.0f, r.y + r.h - 2.0f);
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

void setSkinMode(SkinMode mode) { g_skinMode = mode; }
SkinMode skinMode() { return g_skinMode; }

void setHighContrast(bool enabled) { g_highContrast = enabled; }
bool highContrast() { return g_highContrast; }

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

    if (g_skinMode == SkinMode::Tactical) {
        const float cut = std::clamp(std::min(r.w, r.h) * 0.16f, 4.0f, 10.0f);
        const Uint8 fillA = g_highContrast ? scaleAlpha(252, aScale) : scaleAlpha(bgA, 0.90f);
        SDL_FRect shadow{r.x + 2.0f, r.y + 3.0f, r.w, r.h};
        drawChamferedPoly(renderer, shadow, cut, 4, 5, 8, scaleAlpha(128, aScale), 4, 5, 8, 0);
        const TacticalTone tone = tacticalTone(bgR, bgG, bgB);
        const Uint8 bR = g_highContrast ? 226 : tone.er;
        const Uint8 bG = g_highContrast ? 232 : tone.eg;
        const Uint8 bB = g_highContrast ? 240 : tone.eb;
        drawChamferedPoly(renderer, r, cut, tone.r, tone.g, tone.b, fillA, bR, bG, bB, scaleAlpha(220, aScale));
        if (r.h >= 18.0f && r.w >= 24.0f) {
            // Light from above: the top third fades from a faint sheen.
            const float sh = std::min(r.h * 0.45f, 26.0f);
            const SDL_FColor on = makeFColor(226, 232, 240, scaleAlpha(tone.tint > 0.3f ? 34 : 18, aScale)), off = makeFColor(226, 232, 240, 0);
            const SDL_Vertex v[4] = {{{r.x + cut, r.y + 1.0f}, on, {0, 0}}, {{r.x + r.w - 1.0f, r.y + 1.0f}, on, {0, 0}},
                                     {{r.x + r.w - 1.0f, r.y + sh}, off, {0, 0}}, {{r.x + 1.0f, r.y + sh}, off, {0, 0}}};
            const int idx[6] = {0, 1, 2, 0, 2, 3};
            SDL_RenderGeometry(renderer, nullptr, v, 4, idx, 6);
        }
        // The orange rail marks windows and HUD plates only; on every button and row it said nothing.
        if (ornate && r.h >= 64.0f && r.w >= 150.0f && tone.tint < 0.3f) {
            const float c = std::clamp(cut, 0.0f, std::min(r.w, r.h) * 0.42f);
            SDL_SetRenderDrawColor(renderer, 255, 94, 26, scaleAlpha(245, aScale));
            SDL_FRect rail{r.x + 1.0f, r.y + c + 1.0f, 3.0f, std::max(0.0f, r.h - c - 3.0f)};
            SDL_RenderFillRect(renderer, &rail);
            if (r.w >= 48.0f) {
                SDL_SetRenderDrawColor(renderer, 226, 232, 240, scaleAlpha(56, aScale));
                SDL_RenderLine(renderer, r.x + c + 4.0f, r.y + 2.0f, r.x + r.w - 6.0f, r.y + 2.0f);
            }
        }
        return;
    }

    if (g_skinMode == SkinMode::Terminal) {
        // Translucent deep-navy glass with soft drop shadow
        SDL_SetRenderDrawColor(renderer, 3, 7, 16, scaleAlpha(120, aScale));
        SDL_FRect shadow{r.x + 3.0f, r.y + 3.0f, r.w, r.h};
        SDL_RenderFillRect(renderer, &shadow);

        SDL_SetRenderDrawColor(renderer, g_highContrast ? 4 : 8, g_highContrast ? 10 : 20, g_highContrast ? 20 : 38,
                               g_highContrast ? scaleAlpha(252, aScale) : scaleAlpha(bgA, 0.86f));
        SDL_RenderFillRect(renderer, &r);

        // Faint horizontal terminal scanlines/grid on larger panels
        if (!g_highContrast && r.h >= 36.0f && r.w >= 48.0f) {
            SDL_SetRenderDrawColor(renderer, 56, 220, 255, scaleAlpha(14, aScale));
            for (float sy = r.y + 6.0f; sy < r.y + r.h - 4.0f; sy += 6.0f) {
                SDL_RenderLine(renderer, r.x + 2.0f, sy, r.x + r.w - 3.0f, sy);
            }
        }
        if (ornate && r.h >= 24.0f) {
            SDL_SetRenderDrawColor(renderer, 42, 205, 240, scaleAlpha(34, aScale));
            SDL_FRect hdr{r.x + 2.0f, r.y + 2.0f, std::max(0.0f, r.w - 4.0f), 3.0f};
            SDL_RenderFillRect(renderer, &hdr);
            // Subtle warm-gold inner hairline for HD-2D x Terminal polish
            if (!g_highContrast && r.w >= 48.0f) {
                SDL_SetRenderDrawColor(renderer, 245, 184, 65, scaleAlpha(95, aScale));
                SDL_RenderLine(renderer, r.x + 12.0f, r.y + 4.0f, r.x + r.w - 13.0f, r.y + 4.0f);
            }
        }

        if (g_highContrast) {
            SDL_SetRenderDrawColor(renderer, 180, 248, 255, scaleAlpha(250, aScale));
            SDL_RenderRect(renderer, &r);
            if (r.w >= 6.0f && r.h >= 6.0f) {
                SDL_FRect inner{r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
                SDL_RenderRect(renderer, &inner);
            }
        } else {
            // 1px dark outer edge + glowing cyan/teal inner frame
            SDL_SetRenderDrawColor(renderer, 6, 12, 22, scaleAlpha(240, aScale));
            SDL_RenderRect(renderer, &r);
            if (r.w >= 6.0f && r.h >= 6.0f) {
                const float ix0 = r.x + 1.0f;
                const float iy0 = r.y + 1.0f;
                const float ix1 = r.x + r.w - 2.0f;
                const float iy1 = r.y + r.h - 2.0f;
                SDL_SetRenderDrawColor(renderer, 56, 232, 255, scaleAlpha(215, aScale));
                SDL_RenderLine(renderer, ix0, iy0, ix1, iy0);
                SDL_RenderLine(renderer, ix0, iy0, ix0, iy1);
                SDL_SetRenderDrawColor(renderer, 24, 148, 178, scaleAlpha(210, aScale));
                SDL_RenderLine(renderer, ix0, iy1, ix1, iy1);
                SDL_RenderLine(renderer, ix1, iy0, ix1, iy1);
            }
        }
        if (ornate && r.w >= 36.0f && r.h >= 24.0f) {
            drawTerminalBrackets(renderer, r, aScale);
        }
        return;
    }

    if (g_skinMode == SkinMode::Cozy) {
        // Warm chestnut-wood & honey-bevel storybook card (rich cozy warmth with crisp light-text contrast).
        SDL_SetRenderDrawColor(renderer, 36, 20, 8, scaleAlpha(115, aScale));
        SDL_FRect shadow{r.x + 2.0f, r.y + 4.0f, r.w, r.h};
        SDL_RenderFillRect(renderer, &shadow);

        const Uint8 fillR = g_highContrast ? 54 : static_cast<Uint8>(std::clamp(static_cast<int>(bgR) / 3 + 78, 72, 118));
        const Uint8 fillG = g_highContrast ? 34 : static_cast<Uint8>(std::clamp(static_cast<int>(bgG) / 3 + 50, 48, 82));
        const Uint8 fillB = g_highContrast ? 18 : static_cast<Uint8>(std::clamp(static_cast<int>(bgB) / 3 + 28, 28, 50));
        SDL_SetRenderDrawColor(renderer, fillR, fillG, fillB, g_highContrast ? scaleAlpha(252, aScale) : scaleAlpha(bgA, 0.94f));
        SDL_RenderFillRect(renderer, &r);

        if (r.h >= 12.0f) {
            const float sheenH = std::min(18.0f, r.h * 0.34f);
            SDL_SetRenderDrawColor(renderer, 255, 242, 206, scaleAlpha(34, aScale));
            SDL_FRect sheen{r.x + 2.0f, r.y + 2.0f, std::max(0.0f, r.w - 4.0f), sheenH};
            SDL_RenderFillRect(renderer, &sheen);

            const float shadeH = std::min(10.0f, r.h * 0.20f);
            SDL_SetRenderDrawColor(renderer, 42, 22, 8, scaleAlpha(48, aScale));
            SDL_FRect shade{r.x + 2.0f, r.y + r.h - shadeH - 2.0f, std::max(0.0f, r.w - 4.0f), shadeH};
            SDL_RenderFillRect(renderer, &shade);
        }

        // Rich walnut outer border + warm cream-gold bevel inner border.
        SDL_SetRenderDrawColor(renderer, 62, 36, 16, scaleAlpha(252, aScale));
        SDL_RenderRect(renderer, &r);
        if (r.w >= 6.0f && r.h >= 6.0f) {
            const float ix0 = r.x + 1.0f;
            const float iy0 = r.y + 1.0f;
            const float ix1 = r.x + r.w - 2.0f;
            const float iy1 = r.y + r.h - 2.0f;
            SDL_SetRenderDrawColor(renderer, 246, 214, 148, scaleAlpha(242, aScale));
            SDL_RenderLine(renderer, ix0, iy0, ix1, iy0);
            SDL_RenderLine(renderer, ix0, iy0, ix0, iy1);
            SDL_SetRenderDrawColor(renderer, 156, 108, 56, scaleAlpha(235, aScale));
            SDL_RenderLine(renderer, ix0, iy1, ix1, iy1);
            SDL_RenderLine(renderer, ix1, iy0, ix1, iy1);
        }
        if (ornate && r.w >= 36.0f && r.h >= 24.0f) {
            const Uint8 pipA = scaleAlpha(238, aScale);
            SDL_SetRenderDrawColor(renderer, 255, 234, 168, pipA);
            for (const SDL_FRect pip : {
                SDL_FRect{r.x + 3.0f, r.y + 3.0f, 3.0f, 3.0f},
                SDL_FRect{r.x + r.w - 6.0f, r.y + 3.0f, 3.0f, 3.0f},
                SDL_FRect{r.x + 3.0f, r.y + r.h - 6.0f, 3.0f, 3.0f},
                SDL_FRect{r.x + r.w - 6.0f, r.y + r.h - 6.0f, 3.0f, 3.0f}
            }) {
                SDL_RenderFillRect(renderer, &pip);
            }
        }
        return;
    }

    // Outer drop shadow
    SDL_SetRenderDrawColor(renderer, 4, 6, 10, scaleAlpha(115, aScale));
    SDL_FRect shadow{r.x + 2.0f, r.y + 3.0f, r.w, r.h};
    SDL_RenderFillRect(renderer, &shadow);

    // Main panel fill
    SDL_SetRenderDrawColor(renderer, bgR, bgG, bgB, g_highContrast ? scaleAlpha(252, aScale) : bgA);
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

    if (g_highContrast) {
        SDL_SetRenderDrawColor(renderer, 255, 240, 170, scaleAlpha(250, aScale));
        SDL_RenderRect(renderer, &r);
        if (r.w >= 6.0f && r.h >= 6.0f) {
            SDL_FRect inner{r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
            SDL_RenderRect(renderer, &inner);
        }
        return;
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

    if (g_skinMode == SkinMode::Tactical && r.w >= 60.0f && r.h >= 7.0f) {
        // Power cells: thin gaps, evenly spread, so a glance tells how much is left.
        const int cells = std::clamp(static_cast<int>(r.w / 13.0f), 5, 40);
        SDL_SetRenderDrawColor(renderer, 13, 15, 20, scaleAlpha(170, aScale));
        for (int i = 1; i < cells; ++i) {
            const float tx = std::round(r.x + r.w * static_cast<float>(i) / static_cast<float>(cells));
            const SDL_FRect gap{tx, r.y + 1.0f, 1.0f, r.h - 2.0f};
            SDL_RenderFillRect(renderer, &gap);
        }
    }

    // Subtle 25% / 50% / 75% divider ticks
    if (g_skinMode != SkinMode::Tactical && r.w >= 110.0f && r.h >= 6.0f) {
        SDL_SetRenderDrawColor(renderer, 10, 12, 18, scaleAlpha(95, aScale));
        for (float frac : {0.25f, 0.50f, 0.75f}) {
            const float tx = r.x + r.w * frac;
            SDL_RenderLine(renderer, tx, r.y + 1.0f, tx, r.y + r.h - 2.0f);
        }
    }

    // Thin outer bronze/dark rim (or glowing cyan rim in Terminal skin)
    if (g_skinMode == SkinMode::Tactical) {
        if (clampedRatio > 0.02f && r.w >= 12.0f) {
            const float pipX = std::min(r.x + r.w - 2.0f, r.x + r.w * clampedRatio - 1.5f);
            SDL_SetRenderDrawColor(renderer, 248, 250, 252, scaleAlpha(235, aScale));
            SDL_FRect pip{pipX, r.y + 1.0f, 2.0f, std::max(1.0f, r.h - 2.0f)};
            SDL_RenderFillRect(renderer, &pip);
        }
        SDL_SetRenderDrawColor(renderer, 118, 132, 152, scaleAlpha(215, aScale));
        SDL_RenderRect(renderer, &r);
    } else if (g_skinMode == SkinMode::Terminal) {
        if (clampedRatio > 0.02f && r.w >= 12.0f) {
            const float pipX = std::min(r.x + r.w - 2.0f, r.x + r.w * clampedRatio - 1.0f);
            SDL_SetRenderDrawColor(renderer, 235, 252, 255, scaleAlpha(210, aScale));
            SDL_FRect pip{pipX, r.y + 1.0f, 1.5f, std::max(1.0f, r.h - 2.0f)};
            SDL_RenderFillRect(renderer, &pip);
        }
        SDL_SetRenderDrawColor(renderer, 52, 210, 238, scaleAlpha(220, aScale));
        SDL_RenderRect(renderer, &r);
    } else if (g_skinMode == SkinMode::Cozy) {
        SDL_SetRenderDrawColor(renderer, 236, 188, 102, scaleAlpha(230, aScale));
        SDL_RenderRect(renderer, &r);
    } else {
        SDL_SetRenderDrawColor(renderer, 118, 96, 60, scaleAlpha(210, aScale));
        SDL_RenderRect(renderer, &r);
    }
}

void drawPortraitFrame(SDL_Renderer* renderer, const SDL_FRect& r) {
    if (!renderer || r.w <= 2.0f || r.h <= 2.0f) return;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    if (g_skinMode == SkinMode::Tactical) {
        SDL_SetRenderDrawColor(renderer, 10, 12, 16, 245);
        SDL_RenderRect(renderer, &r);
        SDL_FRect inner1{r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
        SDL_SetRenderDrawColor(renderer, 132, 146, 166, 235);
        SDL_RenderRect(renderer, &inner1);
        const float tick = std::min(7.0f, std::min(r.w, r.h) * 0.25f);
        SDL_SetRenderDrawColor(renderer, 255, 94, 26, 250);
        SDL_RenderLine(renderer, r.x, r.y, r.x + tick, r.y);
        SDL_RenderLine(renderer, r.x, r.y, r.x, r.y + tick);
        SDL_RenderLine(renderer, r.x + r.w - tick, r.y + r.h - 1.0f, r.x + r.w - 1.0f, r.y + r.h - 1.0f);
        SDL_RenderLine(renderer, r.x + r.w - 1.0f, r.y + r.h - tick, r.x + r.w - 1.0f, r.y + r.h - 1.0f);
        return;
    }

    if (g_skinMode == SkinMode::Terminal) {
        SDL_SetRenderDrawColor(renderer, 6, 12, 22, 240);
        SDL_RenderRect(renderer, &r);
        SDL_FRect inner1{r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
        SDL_SetRenderDrawColor(renderer, 64, 234, 255, 240);
        SDL_RenderRect(renderer, &inner1);
        if (r.w >= 8.0f && r.h >= 8.0f) {
            SDL_FRect inner2{r.x + 2.0f, r.y + 2.0f, r.w - 4.0f, r.h - 4.0f};
            SDL_SetRenderDrawColor(renderer, 14, 42, 66, 220);
            SDL_RenderRect(renderer, &inner2);
        }
        drawTerminalBrackets(renderer, r, 1.0f);
        return;
    }

    if (g_skinMode == SkinMode::Cozy) {
        // Glossy sky-blue & warm gold storybook portrait badge.
        SDL_SetRenderDrawColor(renderer, 58, 36, 16, 250);
        SDL_RenderRect(renderer, &r);
        SDL_FRect inner1{r.x + 1.0f, r.y + 1.0f, r.w - 2.0f, r.h - 2.0f};
        SDL_SetRenderDrawColor(renderer, 112, 206, 250, 245);
        SDL_RenderRect(renderer, &inner1);
        if (r.w >= 8.0f && r.h >= 8.0f) {
            SDL_FRect inner2{r.x + 2.0f, r.y + 2.0f, r.w - 4.0f, r.h - 4.0f};
            SDL_SetRenderDrawColor(renderer, 244, 202, 112, 235);
            SDL_RenderRect(renderer, &inner2);
        }
        return;
    }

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
    if (g_skinMode == SkinMode::Tactical) {
        const float cut = std::clamp(std::min(r.w, r.h) * 0.20f, 4.0f, 8.0f);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        drawChamferedPoly(renderer, r, cut, 13, 15, 20, bgA, 120, 134, 154, static_cast<Uint8>(220.0f * clampedAlpha));
        if (r.w >= 10.0f && r.h >= 8.0f) {
            SDL_SetRenderDrawColor(renderer, accentR, accentG, accentB, static_cast<Uint8>(250.0f * clampedAlpha));
            SDL_FRect stripe{r.x + 1.0f, r.y + cut + 1.0f, 3.0f, std::max(0.0f, r.h - cut - 3.0f)};
            SDL_RenderFillRect(renderer, &stripe);
        }
        return;
    }
    if (g_skinMode == SkinMode::Terminal) {
        drawFantasyPanel(renderer, r, 8, 20, 38, bgA, false);
        if (r.w >= 8.0f && r.h >= 6.0f) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 56, 238, 255, static_cast<Uint8>(245.0f * clampedAlpha));
            SDL_FRect stripe{r.x + 2.0f, r.y + 2.0f, 3.0f, r.h - 4.0f};
            SDL_RenderFillRect(renderer, &stripe);
            SDL_SetRenderDrawColor(renderer, 245, 184, 65, static_cast<Uint8>(245.0f * clampedAlpha));
            SDL_FRect pip{r.x + 2.0f, r.y + 2.0f, 3.0f, 3.0f};
            SDL_RenderFillRect(renderer, &pip);
        }
        return;
    }
    if (g_skinMode == SkinMode::Cozy) {
        drawFantasyPanel(renderer, r, 62, 40, 20, bgA, false);
        if (r.w >= 8.0f && r.h >= 6.0f) {
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(renderer, 126, 212, 82, static_cast<Uint8>(245.0f * clampedAlpha));
            SDL_FRect stripe{r.x + 2.0f, r.y + 2.0f, 3.0f, r.h - 4.0f};
            SDL_RenderFillRect(renderer, &stripe);
        }
        return;
    }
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

void drawChamferedRect(
    SDL_Renderer* renderer,
    const SDL_FRect& r,
    float cut,
    Uint8 bgR,
    Uint8 bgG,
    Uint8 bgB,
    Uint8 bgA,
    Uint8 borderR,
    Uint8 borderG,
    Uint8 borderB,
    Uint8 borderA,
    bool accentRail,
    Uint8 railR,
    Uint8 railG,
    Uint8 railB
) {
    if (!renderer || r.w <= 0.0f || r.h <= 0.0f) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    drawChamferedPoly(renderer, r, cut, bgR, bgG, bgB, bgA, borderR, borderG, borderB, borderA);
    if (accentRail && r.h >= 12.0f) {
        const float c = std::clamp(cut, 0.0f, std::min(r.w, r.h) * 0.42f);
        SDL_SetRenderDrawColor(renderer, railR, railG, railB, 250);
        SDL_FRect rail{r.x + 1.0f, r.y + c + 1.0f, 3.5f, std::max(0.0f, r.h - c - 3.0f)};
        SDL_RenderFillRect(renderer, &rail);
    }
}

void drawDisc(SDL_Renderer* renderer, float cx, float cy, float radius, Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    if (radius <= 0.5f) return;
    Uint8 cr = r, cg = g, cb = b, ca = a;
    if (g_skinMode == SkinMode::Tactical) {
        cr = static_cast<Uint8>(std::clamp(13.0f * 0.55f + static_cast<float>(r) * 0.45f, 0.0f, 255.0f));
        cg = static_cast<Uint8>(std::clamp(15.0f * 0.55f + static_cast<float>(g) * 0.45f, 0.0f, 255.0f));
        cb = static_cast<Uint8>(std::clamp(20.0f * 0.55f + static_cast<float>(b) * 0.45f, 0.0f, 255.0f));
        ca = static_cast<Uint8>(std::clamp(static_cast<float>(a) * 0.92f, 0.0f, 255.0f));
    } else if (g_skinMode == SkinMode::Terminal) {
        // Translucent deep-navy tech-glass core tinted with the button's colour.
        cr = static_cast<Uint8>(std::clamp(8.0f * 0.60f + static_cast<float>(r) * 0.40f, 0.0f, 255.0f));
        cg = static_cast<Uint8>(std::clamp(22.0f * 0.60f + static_cast<float>(g) * 0.40f, 0.0f, 255.0f));
        cb = static_cast<Uint8>(std::clamp(40.0f * 0.60f + static_cast<float>(b) * 0.40f, 0.0f, 255.0f));
        ca = static_cast<Uint8>(std::clamp(static_cast<float>(a) * 0.86f, 0.0f, 255.0f));
    }
    SDL_Vertex verts[kDiscSegments + 2];
    int idx[kDiscSegments * 3];
    // Centre lighter, rim darker: a small radial gradient like the page's touch buttons.
    verts[0] = SDL_Vertex{SDL_FPoint{cx - radius * 0.25f, cy - radius * 0.3f},
                          fcolor(static_cast<Uint8>(std::min(255, cr + 40)), static_cast<Uint8>(std::min(255, cg + 40)), static_cast<Uint8>(std::min(255, cb + 40)), ca), SDL_FPoint{0, 0}};
    for (int i = 0; i <= kDiscSegments; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kDiscSegments) * 6.2831853f;
        verts[i + 1] = SDL_Vertex{SDL_FPoint{cx + std::cos(t) * radius, cy + std::sin(t) * radius},
                                  fcolor(static_cast<Uint8>(cr * 0.55f), static_cast<Uint8>(cg * 0.55f), static_cast<Uint8>(cb * 0.55f), ca), SDL_FPoint{0, 0}};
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
    if (g_skinMode == SkinMode::Terminal && thickness >= 2.0f && a > 40) {
        // Crisp 1px outer cyan-tinted halo rim.
        const Uint8 hr = static_cast<Uint8>(std::min(255, static_cast<int>(r) + 40));
        const Uint8 hg = static_cast<Uint8>(std::min(255, static_cast<int>(g) + 70));
        const Uint8 hb = static_cast<Uint8>(std::min(255, static_cast<int>(b) + 80));
        drawRing(renderer, cx, cy, radius + 1.0f, 1.0f, hr, hg, hb, static_cast<Uint8>(a / 2));
    }
}

} // namespace morgana::render::ui
