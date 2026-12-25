#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace morgana::render {

enum class MapProjection { ORTHOGONAL, ISOMETRIC, HEX };

inline MapProjection parseMapProjection(const std::string& s) {
    if (s == "isometric" || s == "ISOMETRIC") return MapProjection::ISOMETRIC;
    if (s == "hex" || s == "HEX") return MapProjection::HEX;
    return MapProjection::ORTHOGONAL;
}

inline const char* mapProjectionName(MapProjection p) {
    switch (p) {
        case MapProjection::ISOMETRIC: return "isometric";
        case MapProjection::HEX: return "hex";
        default: return "orthogonal";
    }
}

struct ProjectedPt {
    float x = 0.0f;
    float y = 0.0f;
};

struct TilePick {
    int x = 0;
    int y = 0;
};

/** Exact C++ mirror of `com.morgana.domain.spatial.GridProjection`. */
inline ProjectedPt tileToProjected(float tx, float ty, float tileSize, MapProjection proj) {
    const float ts = std::max(1.0f, tileSize);
    constexpr float kSqrt3Half = 0.8660254f;
    switch (proj) {
        case MapProjection::ISOMETRIC:
            return {(tx - ty) * ts, (tx + ty) * (ts * 0.5f)};
        case MapProjection::HEX: {
            const bool odd = (static_cast<int>(std::floor(ty + 0.5f)) & 1) != 0;
            return {(tx + (odd ? 0.5f : 0.0f)) * ts, ty * (ts * kSqrt3Half)};
        }
        default:
            return {(tx + 0.5f) * ts, (ty + 0.5f) * ts};
    }
}

inline TilePick projectedToTile(float wx, float wy, float tileSize, MapProjection proj) {
    const float ts = std::max(1.0f, tileSize);
    constexpr float kInvSqrt3 = 0.57735027f;
    switch (proj) {
        case MapProjection::ISOMETRIC: {
            const float u = wx / ts;
            const float v = wy / (ts * 0.5f);
            return {
                static_cast<int>(std::floor((u + v) * 0.5f + 0.5f)),
                static_cast<int>(std::floor((v - u) * 0.5f + 0.5f))
            };
        }
        case MapProjection::HEX: {
            const float r = ts * kInvSqrt3;
            const float qf = (kInvSqrt3 * wx - (1.0f / 3.0f) * wy) / r;
            const float rf = ((2.0f / 3.0f) * wy) / r;
            const float sf = -qf - rf;
            int rq = static_cast<int>(std::round(qf));
            int rr = static_cast<int>(std::round(rf));
            const int rs = static_cast<int>(std::round(sf));
            const float dq = std::abs(static_cast<float>(rq) - qf);
            const float dr = std::abs(static_cast<float>(rr) - rf);
            const float ds = std::abs(static_cast<float>(rs) - sf);
            if (dq > dr && dq > ds) {
                rq = -rr - rs;
            } else if (dr > ds) {
                rr = -rq - rs;
            }
            const int col = rq + ((rr - (rr & 1)) >> 1);
            return {col, rr};
        }
        default:
            return {
                static_cast<int>(std::floor(wx / ts)),
                static_cast<int>(std::floor(wy / ts))
            };
    }
}

/** 2:1 diamond vertices (Top, Right, Bottom, Left) centered at `(cx, cy)`. */
inline std::array<ProjectedPt, 4> isoDiamondVertices(float cx, float cy, float tileSize, float scale) {
    const float hw = tileSize * scale;
    const float hh = tileSize * 0.5f * scale;
    return {{
        {cx, cy - hh},
        {cx + hw, cy},
        {cx, cy + hh},
        {cx - hw, cy}
    }};
}

/** Pointy-top hexagon vertices (angles 30°, 90°, 150°, 210°, 270°, 330°) centered at `(cx, cy)`. */
inline std::array<ProjectedPt, 6> hexVertices(float cx, float cy, float tileSize, float scale) {
    constexpr float kInvSqrt3 = 0.57735027f;
    constexpr float kPi = 3.14159265358979323846f;
    const float r = tileSize * kInvSqrt3 * scale;
    std::array<ProjectedPt, 6> out{};
    for (int i = 0; i < 6; ++i) {
        const float ang = (30.0f + 60.0f * static_cast<float>(i)) * (kPi / 180.0f);
        out[static_cast<std::size_t>(i)] = {cx + r * std::cos(ang), cy + r * std::sin(ang)};
    }
    return out;
}

inline constexpr float kElevationStepRatio = 0.25f;

/** Screen-pixel vertical lift for a cell at terrain [elevation] (`0..8`). */
inline float elevationLiftPx(int elevation, float tileSize, float scale) {
    return static_cast<float>(std::clamp(elevation, 0, 8)) * std::max(1.0f, tileSize) * kElevationStepRatio * scale;
}

} // namespace morgana::render
