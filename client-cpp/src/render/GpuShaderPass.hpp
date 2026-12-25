#pragma once

#include "render/LightShadow2D.hpp"
#include "world/MapData.hpp"

#include <SDL3/SDL.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace morgana::render {

struct RenderEntity;
struct RenderWorldExtras;

struct GpuCapabilities {
    bool active = false;
    bool supportsSpirv = false;
    bool supportsDxil = false;
    bool supportsMsl = false;
    std::string driverName;

    static GpuCapabilities query(SDL_Renderer* renderer);
};

/**
 * Progressive GPU/renderer shader pass:
 * - Queries active SDL3 GPU backend capabilities (`SDL_GPUDevice` when `"gpu"` backend is active).
 * - Renders 2D raycast shadow-casting polygons through a half-res multiplicative offscreen lightmap.
 * - Renders optional multi-scale additive bloom halos around emissive lights/FX.
 * - Renders optional translucent vertically-flipped water reflections for entities above water tiles.
 */
class GpuShaderPass {
public:
    GpuShaderPass() = default;
    ~GpuShaderPass();

    GpuShaderPass(const GpuShaderPass&) = delete;
    GpuShaderPass& operator=(const GpuShaderPass&) = delete;

    void init(SDL_Renderer* renderer);
    const GpuCapabilities& capabilities() const { return caps_; }

    void renderShadowLightmap(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        const world::LightingProfile& lighting,
        const std::vector<RenderEntity>& entities,
        const RenderWorldExtras& extras,
        int screenWidth,
        int screenHeight,
        float camX,
        float camY,
        float scale,
        float daylight,
        std::uint64_t nowMs
    );

    void renderBloomPass(
        SDL_Renderer* renderer,
        SDL_Texture* glowTexture,
        const world::MapDefinition& map,
        const world::LightingProfile& lighting,
        const RenderWorldExtras& extras,
        int screenWidth,
        int screenHeight,
        float camX,
        float camY,
        float scale,
        std::uint64_t nowMs
    );

    void renderWaterReflections(
        SDL_Renderer* renderer,
        const world::MapDefinition& map,
        const std::vector<RenderEntity>& entities,
        const std::function<SDL_Texture*(const RenderEntity&)>& resolveTex,
        int cellWidth,
        int cellHeight,
        float camX,
        float camY,
        float scale,
        std::uint64_t nowMs
    );

private:
    bool ensureLightmap(SDL_Renderer* renderer, int w, int h);

    GpuCapabilities caps_;
    SDL_Texture* lightmap_ = nullptr;
    int lightmapW_ = 0;
    int lightmapH_ = 0;
};

} // namespace morgana::render
