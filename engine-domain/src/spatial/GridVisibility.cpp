#include "morgana/domain/spatial/GridVisibility.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace morgana::domain::spatial {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr std::array<int, 8> kOctantXX = {1, 0, 0, -1, -1, 0, 0, 1};
constexpr std::array<int, 8> kOctantXY = {0, 1, -1, 0, 0, -1, 1, 0};
constexpr std::array<int, 8> kOctantYX = {0, 1, 1, 0, 0, -1, -1, 0};
constexpr std::array<int, 8> kOctantYY = {1, 0, 0, 1, -1, 0, 0, -1};

void castLight(int width,
               int height,
               int originX,
               int originY,
               int radius,
               int rSq,
               const GridVisibility::OpaqueFn& isOpaque,
               std::vector<bool>& visible,
               int row,
               double startSlope,
               double endSlope,
               int xx,
               int xy,
               int yx,
               int yy) {
    if (startSlope < endSlope) return;
    double nextStartSlope = startSlope;
    for (int i = row; i <= radius; ++i) {
        bool blocked = false;
        const int dy = -i;
        for (int dx = -i; dx <= 0; ++dx) {
            const double leftSlope = (static_cast<double>(dx) - 0.5) / (static_cast<double>(dy) + 0.5);
            const double rightSlope = (static_cast<double>(dx) + 0.5) / (static_cast<double>(dy) - 0.5);
            if (startSlope < rightSlope) continue;
            if (endSlope > leftSlope) break;

            const int mapX = originX + dx * xx + dy * xy;
            const int mapY = originY + dx * yx + dy * yy;
            const bool inBounds = mapX >= 0 && mapX < width && mapY >= 0 && mapY < height;
            if (inBounds && (dx * dx + dy * dy <= rSq)) {
                visible[static_cast<size_t>(mapY * width + mapX)] = true;
            }
            const bool opaque = !inBounds || isOpaque(mapX, mapY);
            if (blocked) {
                if (opaque) {
                    nextStartSlope = rightSlope;
                    continue;
                }
                blocked = false;
                startSlope = nextStartSlope;
            } else if (opaque && i < radius) {
                blocked = true;
                castLight(width, height, originX, originY, radius, rSq, isOpaque, visible,
                          i + 1, startSlope, leftSlope, xx, xy, yx, yy);
                nextStartSlope = rightSlope;
            }
        }
        if (blocked) break;
    }
}

} // namespace

RaycastHit GridVisibility::raycast(int width,
                                   int height,
                                   int x0,
                                   int y0,
                                   int x1,
                                   int y1,
                                   int maxSteps,
                                   const OpaqueFn& isOpaque) {
    const int limit = std::clamp(maxSteps, 1, kMaxRaySteps);
    const int dx = std::abs(x1 - x0);
    const int dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int x = x0;
    int y = y0;
    int prevX = x0;
    int prevY = y0;
    int steps = 0;

    while (true) {
        if (x == x1 && y == y1) {
            return {false, x, y, x, y, steps};
        }
        if (steps >= limit) {
            return {false, x, y, prevX, prevY, steps};
        }
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
        ++steps;
        if (x < 0 || x >= width || y < 0 || y >= height || isOpaque(x, y)) {
            return {true, x, y, prevX, prevY, steps};
        }
        prevX = x;
        prevY = y;
    }
}

bool GridVisibility::hasLineOfSight(int width,
                                    int height,
                                    int x0,
                                    int y0,
                                    int x1,
                                    int y1,
                                    const OpaqueFn& isOpaque) {
    if (x0 < 0 || x0 >= width || y0 < 0 || y0 >= height ||
        x1 < 0 || x1 >= width || y1 < 0 || y1 >= height) {
        return false;
    }
    const bool swap = !(x0 < x1 || (x0 == x1 && y0 <= y1));
    const int ax = swap ? x1 : x0;
    const int ay = swap ? y1 : y0;
    const int bx = swap ? x0 : x1;
    const int by = swap ? y0 : y1;

    const int dx = std::abs(bx - ax);
    const int dy = -std::abs(by - ay);
    const int sx = ax < bx ? 1 : -1;
    const int sy = ay < by ? 1 : -1;
    int err = dx + dy;
    int x = ax;
    int y = ay;
    while (true) {
        if (x == bx && y == by) return true;
        if (!(x == ax && y == ay) && isOpaque(x, y)) return false;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
    }
}

std::vector<bool> GridVisibility::computeFov(int width,
                                             int height,
                                             int originX,
                                             int originY,
                                             int radius,
                                             const OpaqueFn& isOpaque) {
    const int total = std::max(0, width * height);
    std::vector<bool> visible(static_cast<size_t>(total), false);
    if (width <= 0 || height <= 0) return visible;
    const int r = std::clamp(radius, 0, kMaxRadius);
    const int rSq = r * r;
    if (originX >= 0 && originX < width && originY >= 0 && originY < height) {
        visible[static_cast<size_t>(originY * width + originX)] = true;
    }
    if (r == 0) return visible;

    for (size_t oct = 0; oct < 8; ++oct) {
        castLight(width, height, originX, originY, r, rSq, isOpaque, visible,
                  1, 1.0, 0.0, kOctantXX[oct], kOctantXY[oct], kOctantYX[oct], kOctantYY[oct]);
    }
    return visible;
}

bool GridVisibility::inVisionCone(int dx, int dy, Direction facing, int coneHalfAngleDeg) noexcept {
    if (dx == 0 && dy == 0) return true;
    const int clamped = std::clamp(coneHalfAngleDeg, 1, 180);
    if (clamped >= 180) return true;
    const int fdx = directionDx(facing);
    const int fdy = directionDy(facing);
    const double fl = std::sqrt(static_cast<double>(fdx * fdx + fdy * fdy));
    const double vl = std::sqrt(static_cast<double>(dx * dx + dy * dy));
    if (fl == 0.0 || vl == 0.0) return true;
    const double dot = static_cast<double>(dx * fdx + dy * fdy) / (vl * fl);
    return dot >= std::cos(static_cast<double>(clamped) * kPi / 180.0) - 1e-9;
}

std::vector<TileCoord> GridVisibility::visibleTiles(int width,
                                                    int height,
                                                    int originX,
                                                    int originY,
                                                    int radius,
                                                    const OpaqueFn& isOpaque,
                                                    std::optional<Direction> facing,
                                                    int coneHalfAngleDeg) {
    const auto fov = computeFov(width, height, originX, originY, radius, isOpaque);
    std::vector<TileCoord> out;
    const bool useCone = facing.has_value() && coneHalfAngleDeg < 180;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!fov[static_cast<size_t>(y * width + x)]) continue;
            if (useCone && !inVisionCone(x - originX, y - originY, *facing, coneHalfAngleDeg)) continue;
            out.push_back({x, y});
        }
    }
    return out;
}

} // namespace morgana::domain::spatial
