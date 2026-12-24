#include "render/MapRenderer.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::render {

void MapRenderer::drawParallaxLayers(
    SDL_Renderer* renderer,
    const world::MapDefinition& map,
    float camX,
    float camY,
    int screenWidth,
    int screenHeight,
    std::uint64_t nowMs,
    bool above
) {
    if (map.parallax.empty() || screenWidth <= 0 || screenHeight <= 0) return;
    const float tSec = static_cast<float>(nowMs % 3600000ULL) * 0.001f;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    for (const auto& layer : map.parallax) {
        if (layer.above != above || layer.alpha <= 0.004f || layer.asset.empty()) continue;
        SDL_Texture* tex = assets_.getPicture(layer.asset);
        if (!tex) continue;
        float tw = 0.0f, th = 0.0f;
        if (!SDL_GetTextureSize(tex, &tw, &th) || tw < 1.0f || th < 1.0f) continue;

        const Uint8 a = static_cast<Uint8>(std::clamp(layer.alpha, 0.0f, 1.0f) * 255.0f);
        SDL_SetTextureAlphaMod(tex, a);

        float offX = -camX * layer.scrollX + layer.driftX * tSec;
        float offY = -camY * layer.scrollY + layer.driftY * tSec;
        const float sw = static_cast<float>(screenWidth);
        const float sh = static_cast<float>(screenHeight);

        if (layer.repeatX) {
            offX = std::fmod(offX, tw);
            if (offX > 0.0f) offX -= tw;
        }
        if (layer.repeatY) {
            offY = std::fmod(offY, th);
            if (offY > 0.0f) offY -= th;
        }

        const float startX = layer.repeatX ? offX : std::round(offX);
        const float startY = layer.repeatY ? offY : std::round(offY);
        const float endX = layer.repeatX ? sw : (startX + 1.0f);
        const float endY = layer.repeatY ? sh : (startY + 1.0f);

        for (float y = startY; y < endY; y += th) {
            for (float x = startX; x < endX; x += tw) {
                SDL_FRect dst{x, y, tw, th};
                SDL_RenderTexture(renderer, tex, nullptr, &dst);
                if (!layer.repeatX) break;
            }
            if (!layer.repeatY) break;
        }
        SDL_SetTextureAlphaMod(tex, 255);
    }
}

} // namespace morgana::render
