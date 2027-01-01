#include "morgana/domain/spatial/GridProjection.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace morgana::domain::spatial {

namespace {

constexpr float kSqrt3Half = 0.8660254f;
constexpr float kInvSqrt3 = 0.57735027f;

// Matches JVM Math.round(float) / Kotlin Float.roundToInt() (ties toward +infinity).
int roundToIntJvm(float x) noexcept {
    return static_cast<int>(std::floor(x + 0.5f));
}

int halfEvenParity(int r) noexcept {
    return (r - (r & 1)) / 2;
}

} // namespace

std::pair<float, float> GridProjection::tileToProjected(float tx, float ty, float tileSize, MapProjection projection) noexcept {
    const float ts = std::max(1.0f, tileSize);
    switch (projection) {
        case MapProjection::ORTHOGONAL:
            return {(tx + 0.5f) * ts, (ty + 0.5f) * ts};
        case MapProjection::ISOMETRIC:
            return {(tx - ty) * ts, (tx + ty) * (ts * 0.5f)};
        case MapProjection::HEX: {
            const bool odd = (static_cast<int>(std::floor(ty + 0.5f)) & 1) != 0;
            const float x = (tx + (odd ? 0.5f : 0.0f)) * ts;
            const float y = ty * (ts * kSqrt3Half);
            return {x, y};
        }
    }
    return {(tx + 0.5f) * ts, (ty + 0.5f) * ts};
}

TileCoord GridProjection::projectedToTile(float wx, float wy, float tileSize, MapProjection projection) noexcept {
    const float ts = std::max(1.0f, tileSize);
    switch (projection) {
        case MapProjection::ORTHOGONAL:
            return {static_cast<int>(std::floor(wx / ts)), static_cast<int>(std::floor(wy / ts))};
        case MapProjection::ISOMETRIC: {
            const float u = wx / ts;
            const float v = wy / (ts * 0.5f);
            const int tx = static_cast<int>(std::floor((u + v) * 0.5f + 0.5f));
            const int ty = static_cast<int>(std::floor((v - u) * 0.5f + 0.5f));
            return {tx, ty};
        }
        case MapProjection::HEX: {
            const float r = ts * kInvSqrt3;
            const float qf = (kInvSqrt3 * wx - (1.0f / 3.0f) * wy) / r;
            const float rf = ((2.0f / 3.0f) * wy) / r;
            const float sf = -qf - rf;
            int rq = roundToIntJvm(qf);
            int rr = roundToIntJvm(rf);
            const int rs = roundToIntJvm(sf);
            const float dq = std::abs(static_cast<float>(rq) - qf);
            const float dr = std::abs(static_cast<float>(rr) - rf);
            const float ds = std::abs(static_cast<float>(rs) - sf);
            if (dq > dr && dq > ds) {
                rq = -rr - rs;
            } else if (dr > ds) {
                rr = -rq - rs;
            }
            const int col = rq + halfEvenParity(rr);
            return {col, rr};
        }
    }
    return {0, 0};
}

std::array<TileCoord, 6> GridProjection::hexNeighbors(TileCoord coord) noexcept {
    const bool odd = (coord.y & 1) != 0;
    if (odd) {
        return {{
            {coord.x + 1, coord.y},
            {coord.x, coord.y - 1},
            {coord.x + 1, coord.y - 1},
            {coord.x - 1, coord.y},
            {coord.x, coord.y + 1},
            {coord.x + 1, coord.y + 1},
        }};
    }
    return {{
        {coord.x + 1, coord.y},
        {coord.x - 1, coord.y - 1},
        {coord.x, coord.y - 1},
        {coord.x - 1, coord.y},
        {coord.x - 1, coord.y + 1},
        {coord.x, coord.y + 1},
    }};
}

int GridProjection::hexDistance(TileCoord a, TileCoord b) noexcept {
    const int aq = a.x - halfEvenParity(a.y);
    const int ar = a.y;
    const int bq = b.x - halfEvenParity(b.y);
    const int br = b.y;
    const int dq = std::abs(aq - bq);
    const int dr = std::abs(ar - br);
    const int ds = std::abs((-aq - ar) - (-bq - br));
    return std::max({dq, dr, ds});
}

std::vector<TileCoord> GridProjection::neighborsFor(TileCoord coord, MapProjection projection) {
    std::vector<TileCoord> out;
    switch (projection) {
        case MapProjection::ORTHOGONAL:
            out.reserve(4);
            for (Direction d : kCardinalDirections) out.push_back(coord.step(d));
            break;
        case MapProjection::ISOMETRIC:
            out.reserve(8);
            for (Direction d : kAllDirections) out.push_back(coord.step(d));
            break;
        case MapProjection::HEX: {
            const auto hn = hexNeighbors(coord);
            out.assign(hn.begin(), hn.end());
            break;
        }
    }
    return out;
}

int GridProjection::distanceFor(TileCoord a, TileCoord b, MapProjection projection) noexcept {
    switch (projection) {
        case MapProjection::ORTHOGONAL: return a.manhattanDistanceTo(b);
        case MapProjection::ISOMETRIC: return a.chebyshevDistanceTo(b);
        case MapProjection::HEX: return hexDistance(a, b);
    }
    return a.manhattanDistanceTo(b);
}

} // namespace morgana::domain::spatial
