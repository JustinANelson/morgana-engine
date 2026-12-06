#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include "render/FontRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

namespace morgana::render {

FontRenderer::~FontRenderer() {
    if (atlas_) {
        SDL_DestroyTexture(atlas_);
        atlas_ = nullptr;
    }
}

bool FontRenderer::load(SDL_Renderer* renderer, const std::string& ttfPath, float pixelHeight) {
    if (!renderer) return false;
    std::ifstream in(ttfPath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    const auto sz = in.tellg();
    if (sz <= 0) return false;
    std::vector<unsigned char> ttfBytes(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(ttfBytes.data()), sz);
    if (!in) return false;

    stbtt_fontinfo info{};
    if (!stbtt_InitFont(&info, ttfBytes.data(), 0)) return false;

    pixelHeight_ = pixelHeight;
    bakeScale_ = 3.0f;
    const float fontScale = stbtt_ScaleForPixelHeight(&info, pixelHeight_);
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    ascent_ = static_cast<float>(ascent) * fontScale;

    std::vector<unsigned char> mono(static_cast<std::size_t>(atlasW_ * atlasH_), 0);
    std::array<stbtt_bakedchar, 96> cdata{};
    const int res = stbtt_BakeFontBitmap(
        ttfBytes.data(), 0, pixelHeight_ * bakeScale_,
        mono.data(), atlasW_, atlasH_,
        32, 95, cdata.data()
    );
    if (res <= 0) return false;

    for (std::size_t i = 0; i < 95; ++i) {
        glyphs_[i] = BakedGlyph{
            static_cast<float>(cdata[i].x0),
            static_cast<float>(cdata[i].y0),
            static_cast<float>(cdata[i].x1),
            static_cast<float>(cdata[i].y1),
            cdata[i].xoff / bakeScale_,
            cdata[i].yoff / bakeScale_,
            cdata[i].xadvance / bakeScale_
        };
    }

    std::vector<std::uint32_t> rgba(static_cast<std::size_t>(atlasW_ * atlasH_), 0);
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        const float normA = static_cast<float>(mono[i]) / 255.0f;
        const std::uint32_t a = static_cast<std::uint32_t>(std::clamp(std::pow(normA, 0.78f) * 255.0f, 0.0f, 255.0f));
        rgba[i] = 0xFFFFFF00u | a;
    }

    if (atlas_) {
        SDL_DestroyTexture(atlas_);
        atlas_ = nullptr;
    }
    atlas_ = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_RGBA8888,
        SDL_TEXTUREACCESS_STATIC,
        atlasW_,
        atlasH_
    );
    if (!atlas_) return false;
    SDL_UpdateTexture(atlas_, nullptr, rgba.data(), atlasW_ * 4);
    SDL_SetTextureBlendMode(atlas_, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(atlas_, SDL_SCALEMODE_LINEAR);
    return true;
}

float FontRenderer::measureWidth(const std::string& text, float scale) const {
    if (!atlas_) {
        return static_cast<float>(text.size()) * 8.0f * scale;
    }
    float w = 0.0f;
    for (unsigned char ch : text) {
        if (ch < 32 || ch >= 127) ch = '?';
        w += glyphs_[static_cast<std::size_t>(ch - 32)].xadvance * scale;
    }
    return w;
}

void FontRenderer::drawText(
    SDL_Renderer* renderer,
    float x,
    float y,
    const std::string& text,
    Uint8 r,
    Uint8 g,
    Uint8 b,
    Uint8 a,
    float scale,
    bool shadow
) const {
    if (!renderer || text.empty()) return;
    if (!atlas_) {
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        if (scale != 1.0f) {
            float prevX = 1.0f, prevY = 1.0f;
            SDL_GetRenderScale(renderer, &prevX, &prevY);
            SDL_SetRenderScale(renderer, prevX * scale, prevY * scale);
            SDL_RenderDebugText(renderer, x / scale, y / scale, text.c_str());
            SDL_SetRenderScale(renderer, prevX, prevY);
        } else {
            SDL_RenderDebugText(renderer, x, y, text.c_str());
        }
        return;
    }

    float rx = 1.0f, ry = 1.0f;
    SDL_GetRenderScale(renderer, &rx, &ry);
    rx = std::max(1.0f, rx);
    ry = std::max(1.0f, ry);

    auto renderPass = [&](float ox, float oy, Uint8 pr, Uint8 pg, Uint8 pb, Uint8 pa) {
        SDL_SetTextureColorMod(atlas_, pr, pg, pb);
        SDL_SetTextureAlphaMod(atlas_, pa);
        float penX = x + ox;
        const float baselineY = y + oy + ascent_ * scale;
        for (unsigned char ch : text) {
            if (ch < 32 || ch >= 127) ch = '?';
            const auto& gdef = glyphs_[static_cast<std::size_t>(ch - 32)];
            const float gw = gdef.x1 - gdef.x0;
            const float gh = gdef.y1 - gdef.y0;
            if (gw > 0.0f && gh > 0.0f) {
                const float drawW = (gw / bakeScale_) * scale;
                const float drawH = (gh / bakeScale_) * scale;
                SDL_FRect src{gdef.x0, gdef.y0, gw, gh};
                SDL_FRect dst{
                    std::round((penX + gdef.xoff * scale) * rx) / rx,
                    std::round((baselineY + gdef.yoff * scale) * ry) / ry,
                    drawW,
                    drawH
                };
                SDL_RenderTexture(renderer, atlas_, &src, &dst);
            }
            penX += gdef.xadvance * scale;
        }
    };

    if (shadow) {
        renderPass(1.0f, 1.0f, 8, 10, 16, static_cast<Uint8>((static_cast<int>(a) * 3) / 4));
    }
    renderPass(0.0f, 0.0f, r, g, b, a);
}

void FontRenderer::drawOutlinedText(
    SDL_Renderer* renderer,
    float x,
    float y,
    const std::string& text,
    Uint8 r,
    Uint8 g,
    Uint8 b,
    Uint8 a,
    float scale
) const {
    if (!renderer || text.empty()) return;
    if (!atlas_) {
        drawText(renderer, x + 1.0f, y + 1.0f, text, 8, 10, 16, static_cast<Uint8>((static_cast<int>(a) * 3) / 4), scale, false);
        drawText(renderer, x, y, text, r, g, b, a, scale, false);
        return;
    }

    const Uint8 outlineA = static_cast<Uint8>(static_cast<float>(a) * 0.85f);
    const Uint8 shadowA = static_cast<Uint8>(static_cast<float>(a) * 0.75f);
    drawText(renderer, x + 1.0f, y + 1.0f, text, 6, 8, 12, shadowA, scale, false);
    drawText(renderer, x - 1.0f, y, text, 8, 10, 16, outlineA, scale, false);
    drawText(renderer, x + 1.0f, y, text, 8, 10, 16, outlineA, scale, false);
    drawText(renderer, x, y - 1.0f, text, 8, 10, 16, outlineA, scale, false);
    drawText(renderer, x, y + 1.0f, text, 8, 10, 16, outlineA, scale, false);
    drawText(renderer, x, y, text, r, g, b, a, scale, false);
}

} // namespace morgana::render
