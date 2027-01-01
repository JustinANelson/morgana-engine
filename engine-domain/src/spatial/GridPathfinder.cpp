#include "morgana/domain/spatial/GridPathfinder.hpp"
#include "morgana/domain/spatial/GridProjection.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <limits>

namespace morgana::domain::spatial {

namespace {

constexpr int kCardinalCost = 10;
constexpr int kDiagonalCost = 14;

struct OpenNode {
    int idx;
    int g;
    int h;
    int x;
    int y;
    int f() const noexcept { return g + h; }

    bool operator<(const OpenNode& o) const noexcept {
        if (f() != o.f()) return f() < o.f();
        if (h != o.h) return h < o.h;
        if (y != o.y) return y < o.y;
        return x < o.x;
    }
};

// Binary min-heap matching Kotlin GridPathfinder.OpenHeap tie-breaking exactly.
class OpenHeap {
public:
    bool empty() const noexcept { return items_.empty(); }

    void push(OpenNode node) {
        items_.push_back(node);
        size_t idx = items_.size() - 1;
        while (idx > 0) {
            const size_t parent = (idx - 1) >> 1;
            if (!(items_[idx] < items_[parent])) break;
            std::swap(items_[idx], items_[parent]);
            idx = parent;
        }
    }

    OpenNode pop() {
        OpenNode top = items_[0];
        OpenNode last = items_.back();
        items_.pop_back();
        if (!items_.empty()) {
            items_[0] = last;
            size_t idx = 0;
            const size_t n = items_.size();
            while (true) {
                const size_t left = (idx << 1) + 1;
                const size_t right = left + 1;
                size_t smallest = idx;
                if (left < n && items_[left] < items_[smallest]) smallest = left;
                if (right < n && items_[right] < items_[smallest]) smallest = right;
                if (smallest == idx) break;
                std::swap(items_[idx], items_[smallest]);
                idx = smallest;
            }
        }
        return top;
    }

private:
    std::vector<OpenNode> items_;
};

int heuristic(int x, int y, int gx, int gy, bool allowDiagonal) noexcept {
    const int dx = std::abs(gx - x);
    const int dy = std::abs(gy - y);
    if (allowDiagonal) {
        const int diag = std::min(dx, dy);
        const int straight = std::max(dx, dy) - diag;
        return diag * kDiagonalCost + straight * kCardinalCost;
    }
    return (dx + dy) * kCardinalCost;
}

int distanceToGoal(int x, int y, int gx, int gy, bool allowDiagonal) noexcept {
    const int dx = std::abs(gx - x);
    const int dy = std::abs(gy - y);
    return allowDiagonal ? std::max(dx, dy) : (dx + dy);
}

} // namespace

PathResult GridPathfinder::findPath(int width,
                                    int height,
                                    TileCoord start,
                                    TileCoord goal,
                                    int maxNodes,
                                    bool allowDiagonal,
                                    int stopDistance,
                                    const CanStepFn& canStep,
                                    const TileCostFn& tileCost,
                                    MapProjection projection) {
    if (width <= 0 || height <= 0 || start.x < 0 || start.x >= width || start.y < 0 || start.y >= height) {
        return {{}, false, 0};
    }
    const bool isHex = (projection == MapProjection::HEX);
    auto distGoal = [&](int x, int y) {
        return isHex ? GridProjection::hexDistance({x, y}, goal)
                     : distanceToGoal(x, y, goal.x, goal.y, allowDiagonal);
    };
    auto hGoal = [&](int x, int y) {
        return isHex ? GridProjection::hexDistance({x, y}, goal) * kCardinalCost
                     : heuristic(x, y, goal.x, goal.y, allowDiagonal);
    };

    const int stop = std::max(0, stopDistance);
    if (distGoal(start.x, start.y) <= stop) {
        return {{start}, true, 0};
    }
    if (goal.x < 0 || goal.x >= width || goal.y < 0 || goal.y >= height) {
        return {{start}, false, 0};
    }

    const int limit = std::clamp(maxNodes, 1, kMaxAllowedNodes);
    const size_t total = static_cast<size_t>(width * height);
    std::vector<int> gScore(total, std::numeric_limits<int>::max());
    std::vector<int> parent(total, -1);
    std::vector<bool> closed(total, false);

    const int startIdx = start.y * width + start.x;
    const int startH = hGoal(start.x, start.y);
    gScore[static_cast<size_t>(startIdx)] = 0;
    parent[static_cast<size_t>(startIdx)] = startIdx;

    OpenHeap open;
    open.push({startIdx, 0, startH, start.x, start.y});

    int bestIdx = startIdx;
    int bestH = startH;
    int bestGoalIdx = -1;
    int expanded = 0;

    while (!open.empty() && expanded < limit) {
        const OpenNode cur = open.pop();
        if (closed[static_cast<size_t>(cur.idx)]) continue;
        closed[static_cast<size_t>(cur.idx)] = true;
        ++expanded;

        if (cur.h < bestH || (cur.h == bestH && cur.idx < bestIdx)) {
            bestH = cur.h;
            bestIdx = cur.idx;
        }
        if (distGoal(cur.x, cur.y) <= stop) {
            bestGoalIdx = cur.idx;
            break;
        }

        const TileCoord from{cur.x, cur.y};
        if (isHex) {
            for (const TileCoord to : GridProjection::hexNeighbors(from)) {
                if (to.x < 0 || to.x >= width || to.y < 0 || to.y >= height) continue;
                const int nIdx = to.y * width + to.x;
                if (closed[static_cast<size_t>(nIdx)]) continue;
                const Direction dir = directionFromDelta(std::clamp(to.x - cur.x, -1, 1),
                                                         std::clamp(to.y - cur.y, -1, 1)).value_or(Direction::RIGHT);
                if (!canStep(from, to, dir)) continue;
                const int weight = std::max(1, tileCost(to));
                const int tentativeG = cur.g + kCardinalCost * weight;
                if (tentativeG < gScore[static_cast<size_t>(nIdx)]) {
                    gScore[static_cast<size_t>(nIdx)] = tentativeG;
                    parent[static_cast<size_t>(nIdx)] = cur.idx;
                    open.push({nIdx, tentativeG, hGoal(to.x, to.y), to.x, to.y});
                }
            }
        } else {
            const size_t dirCount = allowDiagonal ? kAllDirections.size() : kCardinalDirections.size();
            for (size_t di = 0; di < dirCount; ++di) {
                const Direction dir = kAllDirections[di];
                const int nx = cur.x + directionDx(dir);
                const int ny = cur.y + directionDy(dir);
                if (nx < 0 || nx >= width || ny < 0 || ny >= height) continue;
                const int nIdx = ny * width + nx;
                if (closed[static_cast<size_t>(nIdx)]) continue;
                const TileCoord to{nx, ny};
                const bool isDiag = directionIsDiagonal(dir);
                if (isDiag) {
                    const TileCoord cornerX{nx, cur.y};
                    const TileCoord cornerY{cur.x, ny};
                    const auto dirX = directionFromDelta(directionDx(dir), 0);
                    const auto dirY = directionFromDelta(0, directionDy(dir));
                    if (!dirX || !dirY || !canStep(from, cornerX, *dirX) || !canStep(from, cornerY, *dirY)) {
                        continue;
                    }
                }
                if (!canStep(from, to, dir)) continue;

                const int stepBase = isDiag ? kDiagonalCost : kCardinalCost;
                const int weight = std::max(1, tileCost(to));
                const int tentativeG = cur.g + stepBase * weight;
                if (tentativeG < gScore[static_cast<size_t>(nIdx)]) {
                    gScore[static_cast<size_t>(nIdx)] = tentativeG;
                    parent[static_cast<size_t>(nIdx)] = cur.idx;
                    open.push({nIdx, tentativeG, hGoal(nx, ny), nx, ny});
                }
            }
        }
    }

    const int endIdx = (bestGoalIdx != -1) ? bestGoalIdx : bestIdx;
    std::vector<TileCoord> path;
    int at = endIdx;
    while (at != -1) {
        path.push_back({at % width, at / width});
        if (at == startIdx) break;
        at = parent[static_cast<size_t>(at)];
    }
    std::reverse(path.begin(), path.end());
    return {std::move(path), bestGoalIdx != -1, expanded};
}

std::vector<std::pair<TileCoord, int>> GridPathfinder::reachableTiles(
    int width,
    int height,
    TileCoord start,
    int maxSteps,
    MapProjection projection,
    bool allowDiagonal,
    const CanStepFn& canStep,
    const TileCostFn& tileCost) {
    if (width <= 0 || height <= 0 || maxSteps < 0 ||
        start.x < 0 || start.x >= width || start.y < 0 || start.y >= height) {
        return {};
    }
    const size_t total = static_cast<size_t>(width * height);
    std::vector<int> dist(total, std::numeric_limits<int>::max());
    const int startIdx = start.y * width + start.x;
    dist[static_cast<size_t>(startIdx)] = 0;

    OpenHeap open;
    open.push({startIdx, 0, 0, start.x, start.y});
    const bool isHex = (projection == MapProjection::HEX);
    const size_t dirCount = (allowDiagonal || projection == MapProjection::ISOMETRIC)
        ? kAllDirections.size() : kCardinalDirections.size();

    while (!open.empty()) {
        const OpenNode cur = open.pop();
        if (cur.g > dist[static_cast<size_t>(cur.idx)]) continue;
        if (cur.g >= maxSteps) continue;
        const TileCoord from{cur.x, cur.y};

        auto tryStep = [&](TileCoord to, Direction dir) {
            if (to.x < 0 || to.x >= width || to.y < 0 || to.y >= height) return;
            if (!canStep(from, to, dir)) return;
            const int nextCost = cur.g + std::max(1, tileCost(to));
            if (nextCost > maxSteps) return;
            const int nIdx = to.y * width + to.x;
            if (nextCost < dist[static_cast<size_t>(nIdx)]) {
                dist[static_cast<size_t>(nIdx)] = nextCost;
                open.push({nIdx, nextCost, 0, to.x, to.y});
            }
        };

        if (isHex) {
            for (const TileCoord to : GridProjection::hexNeighbors(from)) {
                const Direction dir = directionFromDelta(std::clamp(to.x - cur.x, -1, 1),
                                                         std::clamp(to.y - cur.y, -1, 1)).value_or(Direction::RIGHT);
                tryStep(to, dir);
            }
        } else {
            for (size_t di = 0; di < dirCount; ++di) {
                const Direction d = kAllDirections[di];
                tryStep({cur.x + directionDx(d), cur.y + directionDy(d)}, d);
            }
        }
    }

    std::vector<std::pair<TileCoord, int>> entries;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int c = dist[static_cast<size_t>(y * width + x)];
            if (c <= maxSteps) entries.push_back({{x, y}, c});
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) return a.second < b.second;
        if (a.first.y != b.first.y) return a.first.y < b.first.y;
        return a.first.x < b.first.x;
    });
    return entries;
}

FlowField GridPathfinder::buildFlowField(int mapId,
                                         int width,
                                         int height,
                                         const std::vector<TileCoord>& goals,
                                         int maxRange,
                                         const CanStepFn& canStepToGoal) {
    const int safeW = std::max(0, width);
    const int safeH = std::max(0, height);
    const size_t total = static_cast<size_t>(safeW * safeH);
    std::vector<std::optional<Direction>> nextDir(total, std::nullopt);
    std::vector<int> distance(total, -1);

    if (width <= 0 || height <= 0 || goals.empty()) {
        return {mapId, safeW, safeH, {}, std::move(nextDir), std::move(distance)};
    }
    const int range = std::clamp(maxRange, 1, kMaxFlowRange);
    std::vector<TileCoord> cleanGoals;
    for (const TileCoord g : goals) {
        if (g.x >= 0 && g.x < width && g.y >= 0 && g.y < height) {
            cleanGoals.push_back(g);
        }
    }
    std::sort(cleanGoals.begin(), cleanGoals.end());
    cleanGoals.erase(std::unique(cleanGoals.begin(), cleanGoals.end()), cleanGoals.end());

    std::deque<int> queue;
    for (const TileCoord g : cleanGoals) {
        const int idx = g.y * width + g.x;
        distance[static_cast<size_t>(idx)] = 0;
        queue.push_back(idx);
    }

    while (!queue.empty()) {
        const int vIdx = queue.front();
        queue.pop_front();
        const int vDist = distance[static_cast<size_t>(vIdx)];
        if (vDist >= range) continue;
        const int vx = vIdx % width;
        const int vy = vIdx / width;
        const TileCoord v{vx, vy};
        for (const Direction dirToGoal : kCardinalDirections) {
            const int ux = vx - directionDx(dirToGoal);
            const int uy = vy - directionDy(dirToGoal);
            if (ux < 0 || ux >= width || uy < 0 || uy >= height) continue;
            const int uIdx = uy * width + ux;
            if (distance[static_cast<size_t>(uIdx)] != -1) continue;
            const TileCoord u{ux, uy};
            if (!canStepToGoal(u, v, dirToGoal)) continue;
            distance[static_cast<size_t>(uIdx)] = vDist + 1;
            nextDir[static_cast<size_t>(uIdx)] = dirToGoal;
            queue.push_back(uIdx);
        }
    }
    return {mapId, width, height, std::move(cleanGoals), std::move(nextDir), std::move(distance)};
}

} // namespace morgana::domain::spatial
