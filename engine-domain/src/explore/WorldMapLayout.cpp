#include "morgana/domain/explore/WorldMapLayout.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <tuple>

namespace morgana::domain::explore {

namespace {

GridPos nearestFree(GridPos around, int ring, const std::set<GridPos>& taken) {
    for (int dy = -ring; dy <= ring; ++dy) {
        for (int dx = -ring; dx <= ring; ++dx) {
            if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
            const GridPos p{around.x + dx, around.y + dy};
            if (!taken.contains(p)) return p;
        }
    }
    return {around.x + ring + 1, around.y};
}

} // namespace

std::vector<std::pair<int, GridPos>> WorldMapLayout::layout(const std::vector<MapNode>& nodes) {
    std::map<int, MapNode> byId;
    for (const auto& n : nodes) byId[n.id] = n;

    std::map<int, GridPos> placed;
    std::vector<std::pair<int, GridPos>> result;
    int cursorX = 0;

    for (const auto& start : nodes) {
        if (placed.contains(start.id)) continue;

        std::vector<std::pair<int, GridPos>> group;
        std::map<int, GridPos> groupMap;
        std::set<GridPos> taken;

        auto put = [&](int id, GridPos wanted) {
            GridPos pos = wanted;
            int ring = 0;
            while (taken.contains(pos)) {
                ++ring;
                pos = nearestFree(wanted, ring, taken);
            }
            taken.insert(pos);
            group.emplace_back(id, pos);
            groupMap[id] = pos;
        };

        put(start.id, {0, 0});
        std::deque<int> queue;
        queue.push_back(start.id);

        while (!queue.empty()) {
            const int id = queue.front();
            queue.pop_front();
            const MapNode& node = byId.at(id);
            const GridPos at = groupMap.at(id);
            const std::array<std::tuple<int, int, int>, 4> links = {{
                {node.north, 0, -1},
                {node.south, 0, 1},
                {node.east, 1, 0},
                {node.west, -1, 0},
            }};
            for (const auto& [target, dx, dy] : links) {
                if (target == 0 || !byId.contains(target) || placed.contains(target) || groupMap.contains(target)) {
                    continue;
                }
                put(target, {at.x + dx, at.y + dy});
                queue.push_back(target);
            }
        }

        int minX = group.front().second.x;
        int minY = group.front().second.y;
        int maxX = group.front().second.x;
        for (const auto& [id, p] : group) {
            minX = std::min(minX, p.x);
            minY = std::min(minY, p.y);
            maxX = std::max(maxX, p.x);
        }
        for (const auto& [id, p] : group) {
            const GridPos shifted{p.x - minX + cursorX, p.y - minY};
            placed[id] = shifted;
            result.emplace_back(id, shifted);
        }
        cursorX += (maxX - minX + 2);
    }
    return result;
}

} // namespace morgana::domain::explore
