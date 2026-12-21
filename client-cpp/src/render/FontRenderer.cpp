#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include "render/FontRenderer.hpp"

#include "i18n/Utf8.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace morgana::render {

struct FontRenderer::Face {
    std::vector<unsigned char> bytes;
    stbtt_fontinfo info{};
    std::string path;
};

namespace {
/** Most pages the glyph cache may grow to before it starts over (CJK text needs a few). */
constexpr std::size_t kMaxPages = 8;
}

FontRenderer::FontRenderer() = default;

FontRenderer::~FontRenderer() {
    for (auto& p : pages_) {
        if (p.texture) SDL_DestroyTexture(p.texture);
    }
}

std::unique_ptr<FontRenderer::Face> FontRenderer::openFace(const std::string& spec) const {
    std::string path = spec;
    int faceIndex = 0;
    if (const auto hash = spec.rfind('#'); hash != std::string::npos && hash + 1 < spec.size()) {
        bool digits = std::all_of(spec.begin() + static_cast<long>(hash) + 1, spec.end(), [](char c) { return c >= '0' && c <= '9'; });
        if (digits) {
            path = spec.substr(0, hash);
            faceIndex = std::stoi(spec.substr(hash + 1));
        }
    }
    std::size_t sz = 0;
    void* raw = SDL_LoadFile(path.c_str(), &sz);
    if (!raw || sz == 0) {
        if (raw) SDL_free(raw);
        return nullptr;
    }
    auto face = std::make_unique<Face>();
    face->bytes.resize(sz);
    std::memcpy(face->bytes.data(), raw, sz);
    SDL_free(raw);
    face->path = spec;
    const int offset = stbtt_GetFontOffsetForIndex(face->bytes.data(), faceIndex);
    if (offset < 0 || !stbtt_InitFont(&face->info, face->bytes.data(), offset)) return nullptr;
    return face;
}

void FontRenderer::clearGlyphs() const {
    ++generation_;
    glyphs_.clear();
    for (auto& p : pages_) {
        if (p.texture) SDL_DestroyTexture(p.texture);
    }
    pages_.clear();
}

bool FontRenderer::newPage() const {
    if (!renderer_) return false;
    SDL_Texture* tex = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_STATIC, atlasW_, atlasH_);
    if (!tex) return false;
    std::vector<std::uint32_t> clear(static_cast<std::size_t>(atlasW_) * static_cast<std::size_t>(atlasH_), 0xFFFFFF00u);
    SDL_UpdateTexture(tex, nullptr, clear.data(), atlasW_ * 4);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_LINEAR);
    pages_.push_back(Page{tex, 1, 1, 0});
    return true;
}

bool FontRenderer::load(SDL_Renderer* renderer, const std::string& ttfPath, float pixelHeight) {
    return setFonts(renderer, {ttfPath}, pixelHeight);
}

bool FontRenderer::setFonts(SDL_Renderer* renderer, const std::vector<std::string>& paths, float pixelHeight) {
    if (!renderer) return false;
    std::vector<std::unique_ptr<Face>> faces;
    for (const auto& p : paths) {
        if (p.empty()) continue;
        if (auto f = openFace(p)) faces.push_back(std::move(f));
    }
    if (faces.empty()) return false;
    renderer_ = renderer;
    fonts_ = std::move(faces);
    lazy_.clear();
    pixelHeight_ = pixelHeight;
    bakeScale_ = 3.0f;
    const stbtt_fontinfo& primary = fonts_.front()->info;
    const float fontScale = stbtt_ScaleForPixelHeight(&primary, pixelHeight_);
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&primary, &ascent, &descent, &lineGap);
    ascent_ = static_cast<float>(ascent) * fontScale;
    clearGlyphs();
    if (!newPage()) {
        fonts_.clear();
        return false;
    }
    // Printable ASCII up front, so the first frame of English text never stalls; everything else on first use.
    for (char32_t cp = 32; cp < 127; ++cp) glyph(cp);
    missing_ = glyph(U'?');
    return true;
}

bool FontRenderer::addFallback(const std::string& ttfPath) {
    for (const auto& f : fonts_) if (f->path == ttfPath) return true;
    auto face = openFace(ttfPath);
    if (!face) return false;
    fonts_.push_back(std::move(face));
    // Glyphs that were missing before may exist now: bake again from scratch.
    clearGlyphs();
    if (!newPage()) return false;
    for (char32_t cp = 32; cp < 127; ++cp) glyph(cp);
    missing_ = glyph(U'?');
    return true;
}

void FontRenderer::addLazyFallback(const std::string& ttfPath) {
    for (const auto& f : fonts_) if (f->path == ttfPath) return;
    if (std::find(lazy_.begin(), lazy_.end(), ttfPath) == lazy_.end()) lazy_.push_back(ttfPath);
}

bool FontRenderer::covers(char32_t cp) const {
    for (const auto& f : fonts_) if (stbtt_FindGlyphIndex(&f->info, static_cast<int>(cp)) != 0) return true;
    return false;
}

bool FontRenderer::bake(char32_t cp, BakedGlyph& out) const {
    const Face* face = nullptr;
    int glyphIndex = 0;
    for (const auto& f : fonts_) {
        glyphIndex = stbtt_FindGlyphIndex(&f->info, static_cast<int>(cp));
        if (glyphIndex != 0) { face = f.get(); break; }
    }
    // Open waiting fallback fonts one at a time until one has the glyph (each is read from disk only once).
    while (!face && !lazy_.empty()) {
        const std::string path = lazy_.front();
        lazy_.erase(lazy_.begin());
        auto opened = openFace(path);
        if (!opened) continue;
        const int gi = stbtt_FindGlyphIndex(&opened->info, static_cast<int>(cp));
        fonts_.push_back(std::move(opened));
        if (gi != 0) { face = fonts_.back().get(); glyphIndex = gi; }
    }
    if (!face) return false;
    const float scale = stbtt_ScaleForPixelHeight(&face->info, pixelHeight_ * bakeScale_);
    int advance = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&face->info, glyphIndex, &advance, &lsb);
    int bx0 = 0, by0 = 0, bx1 = 0, by1 = 0;
    stbtt_GetGlyphBitmapBox(&face->info, glyphIndex, scale, scale, &bx0, &by0, &bx1, &by1);
    const int gw = std::max(0, bx1 - bx0);
    const int gh = std::max(0, by1 - by0);
    out = BakedGlyph{};
    out.xoff = static_cast<float>(bx0) / bakeScale_;
    out.yoff = static_cast<float>(by0) / bakeScale_;
    out.xadvance = static_cast<float>(advance) * scale / bakeScale_;
    if (gw == 0 || gh == 0) return true; // a space: advance only
    if (gw + 2 > atlasW_ || gh + 2 > atlasH_) return false;

    if (pages_.empty() && !newPage()) return false;
    Page* page = &pages_.back();
    if (page->penX + gw + 1 > atlasW_) {
        page->penX = 1;
        page->penY += page->rowH + 1;
        page->rowH = 0;
    }
    if (page->penY + gh + 1 > atlasH_) {
        if (pages_.size() >= kMaxPages) {
            // Start over: the glyphs in use now are baked again as they are drawn.
            clearGlyphs();
            if (!newPage()) return false;
        } else if (!newPage()) {
            return false;
        }
        page = &pages_.back();
    }

    std::vector<unsigned char> mono(static_cast<std::size_t>(gw) * static_cast<std::size_t>(gh), 0);
    stbtt_MakeGlyphBitmap(&face->info, mono.data(), gw, gh, gw, scale, scale, glyphIndex);
    std::vector<std::uint32_t> rgba(mono.size());
    for (std::size_t i = 0; i < mono.size(); ++i) {
        const float normA = static_cast<float>(mono[i]) / 255.0f;
        const auto a = static_cast<std::uint32_t>(std::clamp(std::pow(normA, 0.78f) * 255.0f, 0.0f, 255.0f));
        rgba[i] = 0xFFFFFF00u | a;
    }
    const SDL_Rect dst{page->penX, page->penY, gw, gh};
    SDL_UpdateTexture(page->texture, &dst, rgba.data(), gw * 4);
    out.x0 = static_cast<float>(page->penX);
    out.y0 = static_cast<float>(page->penY);
    out.x1 = static_cast<float>(page->penX + gw);
    out.y1 = static_cast<float>(page->penY + gh);
    out.page = static_cast<int>(pages_.size()) - 1;
    page->penX += gw + 1;
    page->rowH = std::max(page->rowH, gh);
    return true;
}

const BakedGlyph& FontRenderer::glyph(char32_t cp) const {
    if (cp < 32 || cp == 0x7F) cp = U'?';
    if (auto it = glyphs_.find(cp); it != glyphs_.end()) return it->second;
    BakedGlyph g;
    if (!bake(cp, g)) {
        // No font has it: show the replacement box if some font has one, else '?'.
        if (cp != U'?' && cp != 0x25A1 && covers(0x25A1)) return glyph(0x25A1);
        if (cp != U'?') {
            auto q = glyphs_.find(U'?');
            if (q != glyphs_.end()) return glyphs_.emplace(cp, q->second).first->second;
        }
        return missing_;
    }
    return glyphs_.emplace(cp, g).first->second;
}

float FontRenderer::measureWidth(const std::string& text, float scale) const {
    if (!isLoaded()) {
        return static_cast<float>(i18n::utf8::length(text)) * 8.0f * scale;
    }
    float w = 0.0f;
    for (std::size_t pos = 0; pos < text.size();) {
        w += glyph(i18n::utf8::next(text, pos)).xadvance * scale;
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
    if (!isLoaded()) {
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

    // Bake every glyph first: baking can start the cache over, which would leave earlier lookups pointing at
    // destroyed pages if it happened mid-draw.
    std::vector<char32_t> cps;
    cps.reserve(text.size());
    for (std::size_t pos = 0; pos < text.size();) cps.push_back(i18n::utf8::next(text, pos));
    for (int attempt = 0; attempt < 2; ++attempt) {
        const std::uint64_t before = generation_;
        for (char32_t cp : cps) glyph(cp);
        if (generation_ == before) break;
    }

    auto renderPass = [&](float ox, float oy, Uint8 pr, Uint8 pg, Uint8 pb, Uint8 pa) {
        for (auto& p : pages_) {
            SDL_SetTextureColorMod(p.texture, pr, pg, pb);
            SDL_SetTextureAlphaMod(p.texture, pa);
        }
        float penX = x + ox;
        const float baselineY = y + oy + ascent_ * scale;
        for (char32_t cp : cps) {
            const auto& gdef = glyph(cp);
            const float gw = gdef.x1 - gdef.x0;
            const float gh = gdef.y1 - gdef.y0;
            if (gw > 0.0f && gh > 0.0f && gdef.page >= 0 && static_cast<std::size_t>(gdef.page) < pages_.size()) {
                const float drawW = (gw / bakeScale_) * scale;
                const float drawH = (gh / bakeScale_) * scale;
                SDL_FRect src{gdef.x0, gdef.y0, gw, gh};
                SDL_FRect dst{
                    std::round((penX + gdef.xoff * scale) * rx) / rx,
                    std::round((baselineY + gdef.yoff * scale) * ry) / ry,
                    drawW,
                    drawH
                };
                SDL_RenderTexture(renderer, pages_[static_cast<std::size_t>(gdef.page)].texture, &src, &dst);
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
    if (!isLoaded()) {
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
