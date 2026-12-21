#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct stbtt_fontinfo;

namespace morgana::render {

struct BakedGlyph {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
    float xoff = 0.0f;
    float yoff = 0.0f;
    float xadvance = 8.0f;
    int page = 0;
};

/**
 * Crisp TrueType text backed by stb_truetype, for any language: text is UTF-8 and glyphs are baked into atlas pages
 * the first time they are drawn. A chain of fonts is searched per character (a language's own font, the engine font,
 * then system fonts), so a Japanese or Russian string draws even when the engine font has only Latin letters.
 * Falls back cleanly to SDL_RenderDebugText (ASCII only) if no TTF font is loaded.
 */
class FontRenderer {
public:
    FontRenderer();
    ~FontRenderer();

    FontRenderer(const FontRenderer&) = delete;
    FontRenderer& operator=(const FontRenderer&) = delete;

    /** Makes [ttfPath] the only font (clearing the chain). "file.ttc#2" picks face 2 of a collection. */
    bool load(SDL_Renderer* renderer, const std::string& ttfPath, float pixelHeight = 13.0f);
    /** Adds a font searched after the ones already loaded; false if the file is missing or not a font. */
    bool addFallback(const std::string& ttfPath);
    /** Adds a font that is opened only when no loaded font has a glyph being drawn (big system CJK fonts). */
    void addLazyFallback(const std::string& ttfPath);
    /**
     * Rebuilds the chain from [paths] (first found becomes the primary font that sets the line metrics), keeping the
     * current chain when none of them loads. Clears every baked glyph.
     */
    bool setFonts(SDL_Renderer* renderer, const std::vector<std::string>& paths, float pixelHeight = 13.0f);
    bool isLoaded() const { return !fonts_.empty() && !pages_.empty(); }
    std::size_t fontCount() const { return fonts_.size(); }
    /** True when some font in the chain has a glyph for [cp]. */
    bool covers(char32_t cp) const;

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
    struct Face;
    struct Page {
        SDL_Texture* texture = nullptr;
        int penX = 1;
        int penY = 1;
        int rowH = 0;
    };

    std::unique_ptr<Face> openFace(const std::string& path) const;
    const BakedGlyph& glyph(char32_t cp) const;
    bool bake(char32_t cp, BakedGlyph& out) const;
    bool newPage() const;
    void clearGlyphs() const;

    SDL_Renderer* renderer_ = nullptr;
    mutable std::vector<std::unique_ptr<Face>> fonts_;
    mutable std::vector<std::string> lazy_;
    mutable std::vector<Page> pages_;
    mutable std::unordered_map<char32_t, BakedGlyph> glyphs_;
    BakedGlyph missing_{};
    mutable std::uint64_t generation_ = 0;
    int atlasW_ = 1024;
    int atlasH_ = 1024;
    float pixelHeight_ = 13.0f;
    float bakeScale_ = 3.0f;
    float ascent_ = 10.0f;
};

} // namespace morgana::render
