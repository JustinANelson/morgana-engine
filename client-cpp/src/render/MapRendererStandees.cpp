#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

namespace {
/** A tall prop rooted this many cells outside the view can still reach into it. */
constexpr int kStandeeMarginTiles = 10;
constexpr float kStandeeSwayPx = 0.8f;
} // namespace

const std::vector<MapRenderer::StandeeCell>& MapRenderer::standeeCellsOf(const world::MapDefinition& map) {
    auto& entry = standeeCells_[map.id];
    if (entry.revision != map.revision || entry.cellsPtr != map.cells.data() || entry.version != standees_->version()) {
        entry.revision = map.revision;
        entry.cellsPtr = map.cells.data();
        entry.version = standees_->version();
        entry.cells.clear();
        for (int y = 0; y < map.height; ++y) {
            for (int x = 0; x < map.width; ++x) {
                const auto* cell = map.cellAt(x, y);
                if (!cell) continue;
                for (const auto& layer : cell->layers) {
                    if (layer.has_value() && standees_->find(*layer)) entry.cells.push_back(StandeeCell{x, y, *layer});
                }
            }
        }
    }
    return entry.cells;
}

SDL_FRect MapRenderer::standeeRect(const TiltProjection* proj, const world::TileStandee& s, float flatX, float flatY,
                                   float ts, float scale) {
    const float halfW = static_cast<float>(s.widthTiles) * ts * scale * 0.5f;
    const float bottom = -static_cast<float>(s.basePx) * scale;
    const float top = bottom + static_cast<float>(s.heightTiles) * ts * scale;
    SDL_FRect r{};
    if (proj) {
        proj->billboardRect(flatX, flatY, -halfW, halfW, bottom, top, r.x, r.y, r.w, r.h);
    } else {
        r = SDL_FRect{std::round(flatX - halfW), std::round(flatY - top), halfW * 2.0f, top - bottom};
    }
    return r;
}

void MapRenderer::prepareStandees(const FlatRenderCtx& ctx) {
    standeeDraws_.clear();
    nextStandee_ = 0;
    if (!standees_ || standees_->empty()) return;
    const RenderWorldExtras& extras = ctx.extras;
    const float ts = ctx.ts, scale = ctx.scale;
    const float screenW = ctx.proj ? ctx.proj->screenPivotX * 2.0f : static_cast<float>(ctx.screenWidth);
    const float screenH = ctx.proj ? ctx.proj->screenH : static_cast<float>(ctx.screenHeight);
    const float viewX0 = ctx.camX / ts - kStandeeMarginTiles, viewX1 = (ctx.camX + ctx.viewWorldW) / ts + kStandeeMarginTiles;
    const float viewY0 = ctx.camY / ts - kStandeeMarginTiles, viewY1 = (ctx.camY + ctx.viewWorldH) / ts + kStandeeMarginTiles;

    // Your character on screen: the middle of its body, and how near the viewer it stands.
    float bodyX = 0.0f, bodyY = 0.0f, focusCamY = 0.0f;
    if (extras.hasFocusEntity) {
        const float fx = ((extras.focusTileX + 0.5f) * ts - ctx.camX) * scale;
        const float fy = ((extras.focusTileY + 0.5f) * ts - ctx.camY) * scale;
        bodyX = fx;
        bodyY = fy;
        focusCamY = fy;
        float k = 1.0f;
        if (ctx.proj) {
            ctx.proj->project(fx, fy, bodyX, bodyY);
            k = ctx.proj->scaleAt(fx, fy);
            focusCamY = ctx.proj->cameraYAt(fx, fy);
        }
        bodyY -= 24.0f * scale * k;
    }
    const float dt = standeeFadeMs_ == 0 || ctx.nowMs < standeeFadeMs_
        ? 0.0f : static_cast<float>(std::min<std::uint64_t>(ctx.nowMs - standeeFadeMs_, 100));
    standeeFadeMs_ = ctx.nowMs;
    const float step = (1.0f - kPropFadeAlpha) * dt / kPropFadeMs;

    // [cx], [cy]: the ground point in tiles of the current map.
    const float turnedRad = extras.cameraYawRad - extras.cameraOpenYawRad;
    const auto add = [&](const world::TileRef& placed, float cx, float cy, float swayPx) {
        if (cx < viewX0 || cx > viewX1 || cy < viewY0 || cy > viewY1) return;
        const world::TileRef tile = standees_->facing(placed, turnedRad);
        const world::TileStandee* s = standees_->find(tile);
        if (!s) return;
        const float fx = (cx * ts - ctx.camX) * scale;
        const float fy = (cy * ts - ctx.camY) * scale;
        StandeeDraw d;
        d.tile = s->animated(tile);
        d.dst = standeeRect(ctx.proj, *s, fx, fy, ts, scale);
        d.camY = ctx.proj ? ctx.proj->cameraYAt(fx, fy) : fy;
        d.tileX = static_cast<int>(std::floor(cx));
        d.tileY = static_cast<int>(std::floor(cy));
        d.clockMs = extras.reducedMotion ? 0 : ctx.nowMs + s->startMs(d.tileX, d.tileY);
        d.src = SDL_FRect{0.0f, 0.0f, static_cast<float>(s->widthTiles) * ts, static_cast<float>(s->heightTiles) * ts};
        if (d.dst.x > screenW || d.dst.y > screenH || d.dst.x + d.dst.w < 0.0f || d.dst.y + d.dst.h < 0.0f) return;
        d.dst.x += swayPx * scale;
        // See-through while it stands in front of your character and covers its body (small things never do).
        if (extras.hasFocusEntity && s->heightTiles >= 3) {
            const float ground = d.dst.y + d.dst.h * (1.0f - static_cast<float>(s->basePx) / d.src.h);
            const bool hides = d.camY > focusCamY + 0.01f && bodyX > d.dst.x + d.dst.w * 0.22f && bodyX < d.dst.x + d.dst.w * 0.78f &&
                bodyY > d.dst.y + d.dst.h * 0.12f && bodyY < ground;
            const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(d.tileX)) << 32) | static_cast<std::uint32_t>(d.tileY);
            if (const auto it = standeeFade_.find(key); hides || it != standeeFade_.end()) {
                const float was = it == standeeFade_.end() ? 1.0f : it->second;
                d.alpha = hides ? std::max(kPropFadeAlpha, was - step) : std::min(1.0f, was + step);
                if (d.alpha >= 1.0f && !hides) standeeFade_.erase(key);
                else standeeFade_[key] = d.alpha;
            }
        }
        standeeDraws_.push_back(d);
    };

    for (const auto& c : standeeCellsOf(ctx.map)) {
        add(c.tile, static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, 0.0f);
    }
    if (extras.neighborMaps) {
        for (const auto& nb : *extras.neighborMaps) {
            if (!nb.map || (nb.dx == 0 && nb.dy == 0)) continue;
            for (const auto& c : standeeCellsOf(*nb.map)) {
                add(c.tile, static_cast<float>(nb.dx + c.x) + 0.5f, static_cast<float>(nb.dy + c.y) + 0.5f, 0.0f);
            }
        }
    }
    if (extras.worldObjects && extras.objectSprites) {
        for (const auto& [_, wo] : *extras.worldObjects) {
            const auto look = extras.objectSprites->lookOf(wo, extras.worldTick);
            const float cx = static_cast<float>(wo.tileX) + static_cast<float>(std::max(1, look.widthTiles)) * 0.5f;
            const float cy = static_cast<float>(wo.tileY) + static_cast<float>(std::max(1, look.heightTiles)) * 0.5f;
            for (std::size_t li = 0; li < look.layers.size(); ++li) {
                // Crops lean a little in the wind; the object itself stands still.
                const float sway = li == 0 || extras.reducedMotion ? 0.0f
                    : std::sin(static_cast<float>(ctx.nowMs) * 0.0028f + static_cast<float>(wo.tileX) * 0.9f + static_cast<float>(wo.tileY) * 0.6f) * kStandeeSwayPx;
                add(look.layers[li], cx, cy, sway);
            }
        }
    }
    std::stable_sort(standeeDraws_.begin(), standeeDraws_.end(), [](const StandeeDraw& a, const StandeeDraw& b) {
        // World objects arrive in no fixed order: equal depths are told apart by place, so the picture never flickers.
        if (std::abs(a.camY - b.camY) > 0.01f) return a.camY < b.camY;
        return a.tileX != b.tileX ? a.tileX < b.tileX : a.tileY < b.tileY;
    });
}

void MapRenderer::drawStandeesUntil(const FlatRenderCtx& ctx, float untilCamY, const std::function<void(float)>& before) {
    while (nextStandee_ < standeeDraws_.size() && standeeDraws_[nextStandee_].camY <= untilCamY) {
        const StandeeDraw& d = standeeDraws_[nextStandee_++];
        if (before) before(d.camY);
        drawStandee(ctx.renderer, d, ctx.ts, ctx.nowMs);
    }
    if (before) before(untilCamY);
}

void MapRenderer::drawStandee(SDL_Renderer* renderer, const StandeeDraw& d, float ts, std::uint64_t nowMs) {
    SDL_FRect at{};
    SDL_Texture* tex = sheetSource(d.tile, ts, d.clockMs, at);
    if (!tex) return;
    const SDL_FRect src{at.x, at.y, d.src.w, d.src.h};
    if (d.alpha < 1.0f) SDL_SetTextureAlphaModFloat(tex, d.alpha);
    SDL_RenderTexture(renderer, tex, &src, &d.dst);
    if (d.alpha < 1.0f) SDL_SetTextureAlphaModFloat(tex, 1.0f);
    drawTileGlow(renderer, d.tile, src, d.dst, ts, nowMs, d.tileX, d.tileY, d.alpha);
}

} // namespace morgana::render
