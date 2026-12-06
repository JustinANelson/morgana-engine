#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <string>

namespace morgana::render {

struct BakedGlyph {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float xoff = 0.0f;
    float yoff = 0.0f;
    float xadvance = 8.0f;
};

/**
 * Crisp TrueType font atlas renderer backed by stb_truetype.
 * Falls back cleanly to SDL_RenderDebugText if no TTF font is loaded.
 */
class FontRenderer {
public:
    FontRenderer() = default;
    ~FontRenderer();

    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;

    bool load(SDL_Renderer* renderer, const std::string& ttfPath, float pixelHeight = 13.0f);
    bool isLoaded() const { return atlas_ != nullptr; }

    float measureWidth(const std::string& text, float scale = 1.0f) const;

    void drawText(
        SDL_Renderer* renderer,
        float x,
        float y,
        const std::string& text,
        Uint8 r,
        Uint8 g,
        Uint8 b,
        Uint8 a = 255,
        float scale = 1.0f,
        bool shadow = true
    ) const;

    void drawOutlinedText(
        SDL_Renderer* renderer,
        float x,
        float y,
        const std::string& text,
        Uint8 r,
        Uint8 g,
        Uint8 b,
        Uint8 a = 255,
        float scale = 1.0f
    ) const;

private:
    SDL_Texture* atlas_ = nullptr;
    int atlasW_ = 1024;
    int atlasH_ = 1024;
    float pixelHeight_ = 13.0f;
    float bakeScale_ = 3.0f;
    float ascent_ = 10.0f;
    std::array<BakedGlyph, 96> glyphs_{};
};

} // namespace morgana::render
