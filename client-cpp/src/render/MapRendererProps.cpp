#include "render/MapRenderer.hpp"
#include "render/MapRendererHelpers.hpp"

namespace morgana::render {

using namespace detail;

bool MapRenderer::standingCardRect(
    const world::MapDefinition& map, const TiltProjection& proj, const StandingCard& c,
    float camX, float camY, float scale, SDL_FRect& out
) const {
    const float ts = static_cast<float>(map.tileSize);
    const bool isElevatedProp = (c.flags & StandingProps::kElevatedProp) != 0;
    const bool isStandingWarp = !isElevatedProp && (c.flags & StandingProps::kWarpStands) != 0;
    const float groundWorld = static_cast<float>(c.anchor + 1) * ts;
    const bool isWaterBridgeProp = isElevatedProp && isWaterCellForProp(map, c.x, c.y);
    const float elevOffset = isElevatedProp ? ((isWaterBridgeProp ? 0.32f : kZLevelLiftTiles) * ts * scale) : 0.0f;
    const float bottom = elevOffset + static_cast<float>(c.anchor - c.y) * ts * scale;
    const float cardH = isStandingWarp ? (ts * scale * 1.9f) : (ts * scale);
    const float xPad = isStandingWarp ? (ts * 0.35f) : 0.0f;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    const bool rotated = std::abs(proj.sinY) > 0.0001f || proj.cosY < 0.9999f;
    if (rotated && !(c.flags & StandingProps::kWallFace)) {
        float centerTileX = static_cast<float>(c.x) + 0.5f;
        if (c.x >= 0 && c.y >= 0 && c.x < standing_.width && c.y < standing_.height && !propId_.empty()) {
            const int pid = propId_[static_cast<std::size_t>(c.y * standing_.width + c.x)];
            if (pid >= 0 && pid < static_cast<int>(propCenterX_.size())) {
                centerTileX = propCenterX_[static_cast<std::size_t>(pid)];
            }
        }
        proj.billboardRect(
            (centerTileX * ts - camX) * scale,
            (groundWorld - camY) * scale,
            ((c.x * ts - xPad) - centerTileX * ts) * scale,
            (((c.x + 1) * ts + xPad) - centerTileX * ts) * scale,
            bottom,
            bottom + cardH,
            x, y, w, h
        );
    } else {
        proj.uprightRect(((c.x * ts - xPad) - camX) * scale, (((c.x + 1) * ts + xPad) - camX) * scale, (groundWorld - camY) * scale,
                         bottom, bottom + cardH, x, y, w, h);
    }
    // Snap both edges, so neighbouring cards meet without a seam.
    const float l = std::round(x), r = std::round(x + w), t = std::round(y), b = std::round(y + h);
    if (r <= l || b <= t) return false;
    out = SDL_FRect{l, t, r - l, b - t};
    return true;
}

float MapRenderer::propAlphaAt(int x, int y) const {
    if (x < 0 || y < 0 || x >= standing_.width || y >= standing_.height || propId_.empty()) return 1.0f;
    const auto cellIdx = static_cast<std::size_t>(y * standing_.width + x);
    const int id = propId_[cellIdx];
    if (id < 0) return 1.0f;
    if (id < static_cast<int>(propIsLarge_.size()) && propIsLarge_[static_cast<std::size_t>(id)]) {
        const auto it = cellFade_.find(static_cast<int>(cellIdx));
        return it == cellFade_.end() ? 1.0f : it->second;
    }
    const auto it = propFade_.find(id);
    return it == propFade_.end() ? 1.0f : it->second;
}

bool MapRenderer::isWideStandingProp(int x, int y) const {
    if (x < 0 || y < 0 || x >= standing_.width || y >= standing_.height || propId_.empty()) return false;
    const int id = propId_[static_cast<std::size_t>(y * standing_.width + x)];
    if (id < 0 || id >= static_cast<int>(propSpanX_.size())) return false;
    return propSpanX_[static_cast<std::size_t>(id)] >= 3;
}

float MapRenderer::surfaceLiftTiles(const world::MapDefinition& map, float fx, float fy, int zLevel) const {
    if (standingMap_ != &map) {
        return zLevel > 0 ? static_cast<float>(zLevel) * kZLevelLiftTiles : 0.0f;
    }
    const int tx = static_cast<int>(std::floor(fx));
    const int ty = static_cast<int>(std::floor(fy));
    const auto* c = map.cellAt(tx, ty);
    if (!c) {
        return zLevel > 0 ? static_cast<float>(zLevel) * kZLevelLiftTiles : 0.0f;
    }
    const bool onDeck = (standing_.flagsAt(tx, ty) & StandingProps::kElevatedDeck) != 0;
    if (!onDeck) {
        return zLevel >= 2 ? static_cast<float>(zLevel) * kZLevelLiftTiles : 0.0f;
    }
    const bool isRamp = c->isZGateway && c->zGatewayTarget >= 1;
    const bool isSolidOrWater = c->isBlockedAtZ(0);
    if (!isRamp && !isSolidOrWater && zLevel <= 0) {
        return 0.0f;
    }
    if (zLevel >= 2) {
        return static_cast<float>(zLevel) * kZLevelLiftTiles;
    }
    const bool isWaterBridge = isAnimatedWaterCell(map, tx, ty) || (isRamp && (
        isAnimatedWaterCell(map, tx - 1, ty) || isAnimatedWaterCell(map, tx + 1, ty) ||
        isAnimatedWaterCell(map, tx, ty - 1) || isAnimatedWaterCell(map, tx, ty + 1)));
    const float deckLift = isWaterBridge ? 0.32f : kZLevelLiftTiles;
    if (!isRamp) {
        return deckLift;
    }
    const auto isLowEntry = [&](int nx, int ny) {
        const auto* nc = map.cellAt(nx, ny);
        if (!nc) return false;
        if (nc->isZGateway && nc->zGatewayTarget == 0) return true;
        return !(standing_.flagsAt(nx, ny) & StandingProps::kElevatedDeck) && !nc->blocked;
    };
    const float u = std::clamp(fx - static_cast<float>(tx), 0.0f, 1.0f);
    const float v = std::clamp(fy - static_cast<float>(ty), 0.0f, 1.0f);
    if (isLowEntry(tx, ty + 1)) return (1.0f - v) * deckLift;
    if (isLowEntry(tx, ty - 1)) return v * deckLift;
    if (isLowEntry(tx - 1, ty)) return u * deckLift;
    if (isLowEntry(tx + 1, ty)) return (1.0f - u) * deckLift;
    return 0.5f * deckLift;
}

void MapRenderer::updatePropFades(
    const world::MapDefinition& map, const TiltProjection& proj, int x0, int x1, int y0, int y1,
    float camX, float camY, float scale, std::uint64_t nowMs, const RenderWorldExtras& extras
) {
    const float ts = static_cast<float>(map.tileSize);
    std::vector<int> hiding;
    std::unordered_map<int, float> cellTargets;
    if (extras.hasFocusEntity && !propId_.empty()) {
        // The focus character's sprite on screen; its feet are at the centre of its tile box.
        const float fwX = ((extras.focusTileX + 0.5f) * ts - camX) * scale;
        const float fwY = ((extras.focusTileY + 0.5f) * ts - camY) * scale;
        float pfx = 0.0f, pfy = 0.0f;
        proj.project(fwX, fwY, pfx, pfy);
        const float pk = proj.scaleAt(fwX, fwY) * scale;
        const float focusLift = surfaceLiftTiles(map, extras.focusTileX + 0.5f, extras.focusTileY + 0.5f, extras.focusZLevel);
        if (focusLift > 0.0001f) pfy -= focusLift * ts * pk;
        const float focusL = pfx - 14.0f * pk, focusR = pfx + 14.0f * pk;
        const float focusT = pfy - 52.0f * pk, focusB = pfy;
        const float focusCamY = proj.cameraYAt(fwX, fwY);
        const int cy1 = std::min(map.height - 1, y1 + 10);
        for (int ty = std::max(0, y0); ty <= cy1; ++ty) {
            for (int tx = std::max(0, x0); tx <= std::min(map.width - 1, x1); ++tx) {
                const int id = propId_[static_cast<std::size_t>(ty * standing_.width + tx)];
                if (id < 0) continue;
                const bool isLarge = id < static_cast<int>(propIsLarge_.size()) && propIsLarge_[static_cast<std::size_t>(id)];
                if (!isLarge && std::find(hiding.begin(), hiding.end(), id) != hiding.end()) continue;
                const std::uint8_t f = standing_.flagsAt(tx, ty);
                const bool elevated = (f & StandingProps::kElevatedProp) != 0;
                // A raised character is drawn over every ground prop, and only raised props can cover them.
                if (elevated != (extras.focusZLevel >= 1)) continue;
                const StandingCard c{tx, ty, standing_.anchorAt(tx, ty), f};
                // Only a prop standing in front of the character (so drawn after it) can hide it.
                const float cardCamY = proj.cameraYAt(((static_cast<float>(tx) + 0.5f) * ts - camX) * scale,
                                                      (static_cast<float>(c.anchor + 1) * ts - camY) * scale);
                if (focusCamY >= cardCamY) continue;
                SDL_FRect dst{};
                if (!standingCardRect(map, proj, c, camX, camY, scale, dst)) continue;
                if (!isLarge) {
                    if (dst.x < focusR && dst.x + dst.w > focusL && dst.y < focusB && dst.y + dst.h > focusT) hiding.push_back(id);
                } else {
                    const float dx = std::max({0.0f, focusL - (dst.x + dst.w), dst.x - focusR});
                    const float dy = std::max({0.0f, focusT - (dst.y + dst.h), dst.y - focusB});
                    const float distPx = std::hypot(dx, dy);
                    const float featherPx = std::max(1.0f, dst.w * 1.15f);
                    if (distPx < featherPx) {
                        const float t = distPx / featherPx;
                        const float s = t * t * (3.0f - 2.0f * t);
                        const float target = kPropFadeAlpha + (1.0f - kPropFadeAlpha) * s;
                        const int cellKey = ty * standing_.width + tx;
                        auto [it, inserted] = cellTargets.emplace(cellKey, target);
                        if (!inserted) it->second = std::min(it->second, target);
                    }
                }
            }
        }
    }
    const float dt = propFadeMs_ == 0 || nowMs < propFadeMs_
        ? 0.0f : static_cast<float>(std::min<std::uint64_t>(nowMs - propFadeMs_, 100));
    propFadeMs_ = nowMs;
    const float step = (1.0f - kPropFadeAlpha) * dt / kPropFadeMs;
    for (const int id : hiding) {
        auto it = propFade_.emplace(id, 1.0f).first;
        it->second = std::max(kPropFadeAlpha, it->second - step);
    }
    for (auto it = propFade_.begin(); it != propFade_.end();) {
        if (std::find(hiding.begin(), hiding.end(), it->first) != hiding.end()) { ++it; continue; }
        it->second += step;
        if (it->second >= 1.0f) it = propFade_.erase(it);
        else ++it;
    }
    for (const auto& [cellKey, target] : cellTargets) {
        auto it = cellFade_.emplace(cellKey, 1.0f).first;
        if (it->second > target) it->second = std::max(target, it->second - step);
        else it->second = std::min(target, it->second + step);
    }
    for (auto it = cellFade_.begin(); it != cellFade_.end();) {
        if (cellTargets.find(it->first) != cellTargets.end()) { ++it; continue; }
        it->second += step;
        if (it->second >= 1.0f) it = cellFade_.erase(it);
        else ++it;
    }
}

namespace {
std::uint64_t tallGrassTileKey(int tx, int ty) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(tx)) << 32) |
           static_cast<std::uint32_t>(ty);
}
std::uint32_t tallGrassHash(int tx, int ty, int blade) {
    std::uint32_t h = static_cast<std::uint32_t>(tx) * 374761393u +
                      static_cast<std::uint32_t>(ty) * 668265263u +
                      static_cast<std::uint32_t>(blade) * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
} // namespace


void MapRenderer::drawElevatedCanopy(
    SDL_Renderer* renderer, const world::MapDefinition& map, const TiltProjection& proj,
    int x0, int x1, int y0, int y1, float camX, float camY, float scale,
    std::uint64_t nowMs, const RenderWorldExtras& extras
) {
    const float ts = static_cast<float>(map.tileSize);
    const float lift = 2.0f * kZLevelLiftTiles * ts * scale;
    const int quad[6] = {0, 1, 2, 0, 2, 3};
    const int cy1 = std::min(map.height - 1, y1 + 10);
    for (int ty = std::max(0, y0 - 2); ty <= cy1; ++ty) {
        for (int tx = x0; tx <= x1; ++tx) {
            const std::uint8_t f = standing_.flagsAt(tx, ty);
            if (!(f & StandingProps::kElevatedCanopy) || (f & StandingProps::kElevatedProp)) continue;
            const auto* cell = map.cellAt(tx, ty);
            if (!cell) continue;
            const auto& opt = cell->layers[static_cast<int>(world::MapLayer::FRINGE_2)];
            if (!opt.has_value()) continue;
            SDL_FRect src{};
            SDL_Texture* tex = tileSource(*opt, ts, nowMs, src);
            if (!tex) continue;
            float tw = 1.0f, th = 1.0f;
            SDL_GetTextureSize(tex, &tw, &th);
            const float fl = (tx * ts - camX) * scale;
            const float fr = ((tx + 1) * ts - camX) * scale;
            const float ft = (ty * ts - camY) * scale;
            const float fb = ((ty + 1) * ts - camY) * scale;
            const bool faded = extras.hasFocusEntity &&
                std::abs(static_cast<float>(tx) - extras.focusTileX) <= 1.25f &&
                extras.focusTileY >= static_cast<float>(ty) - 1.5f &&
                extras.focusTileY <= static_cast<float>(ty) + 0.5f;
            const float a = faded ? 0.45f : 1.0f;
            SDL_Vertex v[4]{};
            const float fx[4] = {fl, fr, fr, fl};
            const float fy[4] = {ft, ft, fb, fb};
            const float u[4] = {src.x, src.x + src.w, src.x + src.w, src.x};
            const float wv[4] = {src.y, src.y, src.y + src.h, src.y + src.h};
            float minX = std::numeric_limits<float>::max(), minY = std::numeric_limits<float>::max();
            float maxX = std::numeric_limits<float>::lowest(), maxY = std::numeric_limits<float>::lowest();
            for (int k = 0; k < 4; ++k) {
                proj.project(fx[k], fy[k], v[k].position.x, v[k].position.y);
                v[k].position.y -= lift * proj.scaleAt(fx[k], fy[k]);
                v[k].color = SDL_FColor{1.0f, 1.0f, 1.0f, a};
                v[k].tex_coord = SDL_FPoint{u[k] / tw, wv[k] / th};
                minX = std::min(minX, v[k].position.x);
                minY = std::min(minY, v[k].position.y);
                maxX = std::max(maxX, v[k].position.x);
                maxY = std::max(maxY, v[k].position.y);
            }
            SDL_RenderGeometry(renderer, tex, v, 4, quad, 6);
            if (maxX > minX && maxY > minY) {
                drawTileGlow(renderer, *opt, src, SDL_FRect{minX, minY, maxX - minX, maxY - minY}, ts, nowMs, tx, ty, a);
            }
        }
    }
}

} // namespace morgana::render
