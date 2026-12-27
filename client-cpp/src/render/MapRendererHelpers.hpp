#pragma once

#include "render/MapRenderer.hpp"
#include "render/Atmosphere.hpp"
#include "render/UiSkin.hpp"
#include "render/WorldFxDraw.hpp"
#include "core/WorldZoom.hpp"
#include "ui/NameLabels.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace morgana::render {

struct FlatRenderCtx {
    SDL_Renderer* renderer;
    const world::MapDefinition& map;
    const world::SpriteProfile& spriteProfile;
    const std::vector<RenderEntity>& entities;
    int screenWidth;
    int screenHeight;
    std::uint64_t nowMs;
    float daylight;
    const RenderWorldExtras& extras;
    const TiltProjection* proj;
    float scale;
    float ts;
    float viewWorldW;
    float viewWorldH;
    float camX;
    float camY;
    int x0;
    int y0;
    int x1;
    int y1;
};

struct FlatPendingName { const RenderEntity* e; float cx; float y; float w; bool target; float fade; };
struct FlatPendingOverlay {
    const RenderEntity* e;
    float cx;
    float hpY;
    float castY;
    float questY;
    float bubbleY;
    float depthK;
    bool hasHp;
    bool hasCast;
    int nameIdx;
};

namespace detail {

/** A standing prop card (footprint, canopy, warp or elevated prop), as opposed to a wall or a bridge deck. */
inline bool isStandingPropCell(std::uint8_t f) {
    if (f & StandingProps::kElevatedProp) return true;
    if (f & (StandingProps::kElevatedDeck | StandingProps::kWallTop | StandingProps::kWallFace)) return false;
    return (f & (StandingProps::kMaskStands | StandingProps::kFringeStands)) != 0;
}

/** Whether ([nx], [ny]) is canal water (animated ground, or ground beside the same animated tileset). */
inline bool isWaterCellForProp(const world::MapDefinition& map, int nx, int ny) {
    const auto* nc = map.cellAt(nx, ny);
    if (!nc) return false;
    const auto& ng = nc->layers[static_cast<int>(world::MapLayer::GROUND)];
    if (!ng.has_value()) return false;
    if (ng->animationFrames > 1) return true;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const auto* ac = map.cellAt(nx + dx, ny + dy);
            if (!ac) continue;
            const auto& ag = ac->layers[static_cast<int>(world::MapLayer::GROUND)];
            if (ag.has_value() && ag->animationFrames > 1 && ag->tilesetId == ng->tilesetId) return true;
        }
    }
    return false;
}

/** Whether ([nx], [ny]) is animated water (animated ground, or non-ramp ground beside the same animated tileset). */
inline bool isAnimatedWaterCell(const world::MapDefinition& map, int nx, int ny) {
    const auto* nc = map.cellAt(nx, ny);
    if (!nc) return false;
    const auto& ng = nc->layers[static_cast<int>(world::MapLayer::GROUND)];
    if (!ng.has_value()) return false;
    if (ng->animationFrames > 1) return true;
    if (nc->isZGateway && nc->zGatewayTarget >= 1) return false;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if (dx == 0 && dy == 0) continue;
            const auto* ac = map.cellAt(nx + dx, ny + dy);
            if (!ac) continue;
            const auto& ag = ac->layers[static_cast<int>(world::MapLayer::GROUND)];
            if (ag.has_value() && ag->animationFrames > 1 && ag->tilesetId == ng->tilesetId) return true;
        }
    }
    return false;
}

/** Whether a standing card is an open overpass deck (walkable underneath at z=0, not a solid wall or stair ramp). */
inline bool isOpenOverpassDeck(const world::MapDefinition& map, int x, int y, std::uint8_t flags) {
    if ((flags & StandingProps::kElevatedProp) != 0 || (flags & StandingProps::kElevatedDeck) == 0) return false;
    const auto* cell = map.cellAt(x, y);
    return cell != nullptr && !cell->isBlockedAtZ(0) && !(cell->isZGateway && cell->zGatewayTarget >= 1);
}

/** Back-to-front camera-space Y sort key for a standing card (wall prisms use their tile center so all 360° yaws sort symmetrically). */
inline float standingCardSortCamY(
    const world::MapDefinition& map,
    const TiltProjection& proj,
    int x,
    int y,
    int anchor,
    std::uint8_t flags,
    float camX,
    float camY,
    float scale
) {
    const float ts = static_cast<float>(map.tileSize);
    const float flatX = ((static_cast<float>(x) + 0.5f) * ts - camX) * scale;
    const float worldY = (flags & (StandingProps::kWallTop | StandingProps::kWallFace))
        ? ((static_cast<float>(y) + 0.5f) * ts)
        : ((static_cast<float>(anchor + 1) + (isOpenOverpassDeck(map, x, y, flags) ? 0.45f : 0.0f)) * ts);
    return proj.cameraYAt(flatX, (worldY - camY) * scale);
}

inline void parseHexRgb(const std::string& hex, Uint8& r, Uint8& g, Uint8& b) {
    r = 255; g = 90; b = 90;
    if (hex.size() == 7 && hex[0] == '#') {
        unsigned int val = 0;
        std::istringstream ss(hex.substr(1));
        ss >> std::hex >> val;
        if (!ss.fail()) {
            r = static_cast<Uint8>((val >> 16) & 0xFFu);
            g = static_cast<Uint8>((val >> 8) & 0xFFu);
            b = static_cast<Uint8>(val & 0xFFu);
        }
    }
}

inline bool isWarmGrade(const world::MapDefinition& map) {
    if (!map.grade) return true;
    Uint8 r = 255, g = 217, b = 160;
    parseHexRgb(map.gradeKeyHex, r, g, b);
    return r >= b;
}

inline float measureMapText(const FontRenderer* font, const std::string& text, float scale = 1.0f) {
    return font ? font->measureWidth(text, scale) : (static_cast<float>(text.size()) * 8.0f * scale);
}

inline void drawMapText(
    SDL_Renderer* renderer,
    const FontRenderer* font,
    float x,
    float y,
    const std::string& text,
    Uint8 r,
    Uint8 g,
    Uint8 b,
    Uint8 a = 255
) {
    if (font && font->isLoaded()) {
        font->drawText(renderer, x, y, text, r, g, b, a);
    } else {
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        SDL_RenderDebugText(renderer, x, y, text.c_str());
    }
}

inline void drawOutlinedMapText(
    SDL_Renderer* renderer,
    const FontRenderer* font,
    float x,
    float y,
    const std::string& text,
    Uint8 r,
    Uint8 g,
    Uint8 b,
    Uint8 a = 255,
    float scale = 1.0f
) {
    if (font && font->isLoaded()) {
        font->drawOutlinedText(renderer, x, y, text, r, g, b, a, scale);
    } else {
        SDL_SetRenderDrawColor(renderer, 8, 10, 16, static_cast<Uint8>((static_cast<int>(a) * 3) / 4));
        SDL_RenderDebugText(renderer, x + 1.0f, y + 1.0f, text.c_str());
        SDL_SetRenderDrawColor(renderer, r, g, b, a);
        SDL_RenderDebugText(renderer, x, y, text.c_str());
    }
}


inline void drawReadyBubbles(
    SDL_Renderer* renderer, const world::MapDefinition& map, const RenderWorldExtras& extras,
    std::uint64_t nowMs,
    const std::function<void(float worldX, float worldY, float& sx, float& sy, float& k)>& toScreen
) {
    if (!extras.worldObjects || extras.worldObjects->empty() || !extras.objectSprites) return;
    const float ts = static_cast<float>(std::max(1, map.tileSize));
    const float t = static_cast<float>(nowMs) * 0.005f;
    for (const auto& [_, wo] : *extras.worldObjects) {
        const auto look = extras.objectSprites->lookOf(wo, extras.worldTick);
        if (!look.ready) continue;
        float sx = 0.0f, sy = 0.0f, k = 1.0f;
        toScreen((static_cast<float>(wo.tileX) + static_cast<float>(std::max(1, look.widthTiles)) * 0.5f) * ts,
                 (static_cast<float>(wo.tileY) + static_cast<float>(std::max(1, look.heightTiles)) * 0.5f) * ts, sx, sy, k);
        if (k <= 0.1f) continue;
        const float bob = std::sin(t + static_cast<float>(wo.tileX) * 0.7f + static_cast<float>(wo.tileY) * 1.1f) * 3.0f * std::min(k, 1.5f);
        const float radius = std::clamp(8.5f * k, 5.5f, 15.0f);
        const float bx = sx;
        const float by = sy - 20.0f * k + bob;
        // Soft drop shadow + glossy golden harvest bubble + crisp exclamation mark.
        ui::drawDisc(renderer, bx, by + 2.0f, radius, 24, 14, 6, 95);
        ui::drawDisc(renderer, bx, by, radius, 255, 224, 96, 238);
        ui::drawRing(renderer, bx, by, radius, std::max(1.2f, radius * 0.18f), 255, 250, 220, 245);
        const float barW = std::max(2.0f, radius * 0.28f);
        const float barH = std::max(3.5f, radius * 0.62f);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 96, 56, 12, 245);
        SDL_FRect stem{bx - barW * 0.5f, by - barH * 0.72f, barW, barH};
        SDL_RenderFillRect(renderer, &stem);
        SDL_FRect dot{bx - barW * 0.5f, by + barH * 0.42f, barW, barW};
        SDL_RenderFillRect(renderer, &dot);
    }
}


inline protocol::Direction cameraRelativeCardinal(protocol::Direction dir, const TiltProjection* proj) {
    if (!proj || (std::abs(proj->sinY) <= 0.0001f && proj->cosY > 0.9999f)) {
        return protocol::primaryCardinal(dir);
    }
    float vx = 0.0f, vy = 0.0f;
    switch (dir) {
        case protocol::Direction::UP:         vx =  0.0f; vy = -1.0f; break;
        case protocol::Direction::DOWN:       vx =  0.0f; vy =  1.0f; break;
        case protocol::Direction::LEFT:       vx = -1.0f; vy =  0.0f; break;
        case protocol::Direction::RIGHT:      vx =  1.0f; vy =  0.0f; break;
        case protocol::Direction::UP_LEFT:    vx = -0.7071f; vy = -0.7071f; break;
        case protocol::Direction::UP_RIGHT:   vx =  0.7071f; vy = -0.7071f; break;
        case protocol::Direction::DOWN_LEFT:  vx = -0.7071f; vy =  0.7071f; break;
        case protocol::Direction::DOWN_RIGHT: vx =  0.7071f; vy =  0.7071f; break;
    }
    const float rx = vx * proj->cosY + vy * proj->sinY;
    const float ry = -vx * proj->sinY + vy * proj->cosY;
    if (std::abs(rx) > std::abs(ry)) {
        return (rx < 0.0f) ? protocol::Direction::LEFT : protocol::Direction::RIGHT;
    }
    return (ry < 0.0f) ? protocol::Direction::UP : protocol::Direction::DOWN;
}

inline protocol::Direction cameraRelativeDirection(protocol::Direction dir, const TiltProjection* proj, int directions) {
    if (directions != 8) return cameraRelativeCardinal(dir, proj);
    if (!proj || (std::abs(proj->sinY) <= 0.0001f && proj->cosY > 0.9999f)) {
        return dir;
    }
    float vx = 0.0f, vy = 0.0f;
    switch (dir) {
        case protocol::Direction::UP:         vx =  0.0f; vy = -1.0f; break;
        case protocol::Direction::DOWN:       vx =  0.0f; vy =  1.0f; break;
        case protocol::Direction::LEFT:       vx = -1.0f; vy =  0.0f; break;
        case protocol::Direction::RIGHT:      vx =  1.0f; vy =  0.0f; break;
        case protocol::Direction::UP_LEFT:    vx = -0.7071f; vy = -0.7071f; break;
        case protocol::Direction::UP_RIGHT:   vx =  0.7071f; vy = -0.7071f; break;
        case protocol::Direction::DOWN_LEFT:  vx = -0.7071f; vy =  0.7071f; break;
        case protocol::Direction::DOWN_RIGHT: vx =  0.7071f; vy =  0.7071f; break;
    }
    const float rx = vx * proj->cosY + vy * proj->sinY;
    const float ry = -vx * proj->sinY + vy * proj->cosY;
    const float angle = std::atan2(ry, rx); // -pi..pi, 0=+X (RIGHT), +pi/2=+Y (DOWN)
    const int sector = (static_cast<int>(std::floor((angle + 3.14159265f / 8.0f) / (3.14159265f / 4.0f))) % 8 + 8) % 8;
    static constexpr protocol::Direction kOrder[8] = {
        protocol::Direction::RIGHT,
        protocol::Direction::DOWN_RIGHT,
        protocol::Direction::DOWN,
        protocol::Direction::DOWN_LEFT,
        protocol::Direction::LEFT,
        protocol::Direction::UP_LEFT,
        protocol::Direction::UP,
        protocol::Direction::UP_RIGHT
    };
    return kOrder[sector];
}

inline std::string makeEntityCacheKey(const RenderEntity& e, int column, protocol::Direction cardinalDir) {
    std::ostringstream ss;
    ss << e.id << '|' << e.spriteId << '|' << static_cast<int>(cardinalDir) << '|' << column << '|';
    for (const auto& l : e.paperdollLayers) {
        ss << static_cast<int>(l.slot) << ':' << l.spriteId << ':' << (l.tintHex ? *l.tintHex : "") << ';';
    }
    return ss.str();
}

} // namespace detail

} // namespace morgana::render
