#include "morgana/domain/map/MapSummary.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <deque>
#include <set>

namespace morgana::domain::map {

namespace {

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

std::string enumNameLower(content::NpcBehavior b) {
    return toLowerAscii(schema::toJson(b).get<std::string>());
}

std::string enumNameLower(event::EventTriggerType t) {
    return toLowerAscii(schema::toJson(t).get<std::string>());
}

int kindRank(std::string_view kind) noexcept {
    static constexpr std::array<const char*, 9> kOrder = {
        "class_start", "region", "warp", "event", "shop", "npc_spawn", "resource", "key_door", "item_spawn"
    };
    for (size_t i = 0; i < kOrder.size(); ++i) {
        if (kind == kOrder[i]) return static_cast<int>(i);
    }
    return 99;
}

std::vector<int> fourNeighbors(int v, int w, int h) {
    const int x = v % w;
    const int y = v / w;
    std::vector<int> out;
    out.reserve(4);
    if (x + 1 < w) out.push_back(v + 1);
    if (x > 0) out.push_back(v - 1);
    if (y + 1 < h) out.push_back(v + w);
    if (y > 0) out.push_back(v - w);
    return out;
}

bool findLargestRectangle(const std::vector<bool>& free, int w, int h, int outRect[4]) {
    std::vector<int> heights(static_cast<size_t>(w), 0);
    bool found = false;
    int bestArea = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            heights[static_cast<size_t>(x)] = free[static_cast<size_t>(y * w + x)] ? heights[static_cast<size_t>(x)] + 1 : 0;
        }
        std::vector<int> stack;
        for (int x = 0; x <= w; ++x) {
            const int cur = (x == w) ? 0 : heights[static_cast<size_t>(x)];
            while (!stack.empty() && heights[static_cast<size_t>(stack.back())] >= cur) {
                const int top = stack.back();
                stack.pop_back();
                const int height = heights[static_cast<size_t>(top)];
                const int left = stack.empty() ? 0 : (stack.back() + 1);
                const int width = x - left;
                const int area = std::min(width, height * 3) * std::min(height, width * 3);
                if (height > 0 && area > bestArea) {
                    bestArea = area;
                    outRect[0] = left;
                    outRect[1] = y - height + 1;
                    outRect[2] = width;
                    outRect[3] = height;
                    found = true;
                }
            }
            stack.push_back(x);
        }
    }
    return found;
}

MapRoute computeRoute(const MapLandmark& a, const MapLandmark& b, const std::vector<bool>& open, int w, int h) {
    const int start = a.y * w + a.x;
    const int target = b.y * w + b.x;
    std::set<int> goals;
    if (open[static_cast<size_t>(target)]) {
        goals.insert(target);
    } else {
        for (int u : fourNeighbors(target, w, h)) {
            if (open[static_cast<size_t>(u)]) goals.insert(u);
        }
    }
    std::vector<int> starts;
    if (open[static_cast<size_t>(start)]) {
        starts.push_back(start);
    } else {
        for (int u : fourNeighbors(start, w, h)) {
            if (open[static_cast<size_t>(u)]) starts.push_back(u);
        }
    }
    if (goals.empty() || starts.empty()) return MapRoute{a.id, b.id, false, 0, {}};

    std::vector<int> prev(static_cast<size_t>(w * h), -2);
    std::deque<int> q;
    for (int s : starts) {
        prev[static_cast<size_t>(s)] = -1;
        q.push_back(s);
    }
    int end = -1;
    while (!q.empty()) {
        const int v = q.front();
        q.pop_front();
        if (goals.contains(v)) {
            end = v;
            break;
        }
        for (int u : fourNeighbors(v, w, h)) {
            if (open[static_cast<size_t>(u)] && prev[static_cast<size_t>(u)] == -2) {
                prev[static_cast<size_t>(u)] = v;
                q.push_back(u);
            }
        }
    }
    if (end < 0) return MapRoute{a.id, b.id, false, 0, {}};

    std::vector<int> path;
    for (int p = end; p >= 0; p = prev[static_cast<size_t>(p)]) path.push_back(p);
    std::reverse(path.begin(), path.end());

    std::vector<int> turns;
    turns.push_back(path.front());
    for (size_t i = 1; i + 1 < path.size(); ++i) {
        const int d1 = path[i] - path[i - 1];
        const int d2 = path[i + 1] - path[i];
        if (d1 != d2) turns.push_back(path[i]);
    }
    if (path.size() > 1) turns.push_back(path.back());

    std::vector<std::vector<int>> waypoints;
    waypoints.reserve(turns.size());
    for (int t : turns) waypoints.push_back({t % w, t / w});
    return MapRoute{a.id, b.id, true, static_cast<int>(path.size()) - 1, std::move(waypoints)};
}

} // namespace

MapSummary MapSummarizer::summarize(const MapDefinition& map,
                                    const MapSummaryCatalog& catalog,
                                    const MapSummaryOptions& options) {
    const int w = map.width;
    const int h = map.height;
    const bool generated = map.generator.has_value();
    const size_t total = static_cast<size_t>(w * h);

    std::vector<bool> open(total, false);
    std::vector<bool> occupied(total, false);
    std::string glyph(total, '#');
    int openCount = 0;
    for (size_t i = 0; i < total; ++i) {
        const bool isOpen = generated || (i < map.cells.size() && !map.cells[i].isBlocked());
        open[i] = isOpen;
        glyph[i] = isOpen ? '.' : '#';
        if (isOpen) ++openCount;
    }

    auto mark = [&](int x, int y, char c) {
        if (map.isInBounds(x, y)) {
            const size_t i = static_cast<size_t>(y * w + x);
            occupied[i] = true;
            glyph[i] = c;
        }
    };

    std::vector<MapLandmark> landmarks;
    if (!generated) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const MapCell* cell = map.getCell(x, y);
                if (!cell) continue;
                for (const auto& a : cell->attributes()) {
                    if (const auto* warp = a.as<tile_attr::Warp>()) {
                        auto it = catalog.maps.find(warp->targetMapId);
                        const std::string dest = (it != catalog.maps.end()) ? it->second.name : "missing map";
                        landmarks.push_back(MapLandmark{
                            "warp@" + std::to_string(x) + "," + std::to_string(y), "warp",
                            "to map " + std::to_string(warp->targetMapId) + " (" + dest + ") at " +
                                std::to_string(warp->targetX) + "," + std::to_string(warp->targetY),
                            x, y, 1, 1, {}
                        });
                        mark(x, y, 'W');
                    } else if (const auto* shop = a.as<tile_attr::ShopTile>()) {
                        auto it = catalog.shops.find(shop->shopId);
                        const std::string label = (it != catalog.shops.end()) ? it->second.name : ("shop " + std::to_string(shop->shopId));
                        landmarks.push_back(MapLandmark{"shop@" + std::to_string(x) + "," + std::to_string(y), "shop", label, x, y, 1, 1, {}});
                        mark(x, y, '$');
                    } else if (const auto* res = a.as<tile_attr::ResourceNode>()) {
                        auto it = catalog.resources.find(res->resourceId);
                        const std::string label = (it != catalog.resources.end()) ? it->second.name : ("resource " + std::to_string(res->resourceId));
                        landmarks.push_back(MapLandmark{"resource@" + std::to_string(x) + "," + std::to_string(y), "resource", label, x, y, 1, 1, {}});
                        mark(x, y, 'R');
                    } else if (const auto* door = a.as<tile_attr::KeyDoor>()) {
                        auto it = catalog.items.find(door->keyItemId);
                        const std::string itemName = (it != catalog.items.end()) ? it->second.name : ("item " + std::to_string(door->keyItemId));
                        landmarks.push_back(MapLandmark{"door@" + std::to_string(x) + "," + std::to_string(y), "key_door", "needs " + itemName, x, y, 1, 1, {}});
                        mark(x, y, 'D');
                    } else if (const auto* isp = a.as<tile_attr::ItemSpawn>()) {
                        auto it = catalog.items.find(isp->itemId);
                        const std::string itemName = (it != catalog.items.end()) ? it->second.name : ("item " + std::to_string(isp->itemId));
                        landmarks.push_back(MapLandmark{
                            "item@" + std::to_string(x) + "," + std::to_string(y), "item_spawn",
                            std::to_string(isp->amount) + " x " + itemName, x, y, 1, 1, {}
                        });
                        mark(x, y, 'I');
                    } else if (a.is<tile_attr::LightSource>()) {
                        mark(x, y, '*');
                    }
                }
            }
        }
    }

    std::vector<MapNpcSpawnSlot> sortedSpawns = map.npcSpawns;
    std::sort(sortedSpawns.begin(), sortedSpawns.end(), [](const auto& a, const auto& b) {
        return a.slotIndex < b.slotIndex;
    });
    for (const auto& s : sortedSpawns) {
        auto it = catalog.npcs.find(s.npcId);
        std::string label;
        if (it != catalog.npcs.end()) {
            label = it->second.name + " (level " + std::to_string(it->second.level) + ", " + enumNameLower(it->second.behavior) + ")";
        } else {
            label = "NPC " + std::to_string(s.npcId);
        }
        landmarks.push_back(MapLandmark{"npc" + std::to_string(s.slotIndex), "npc_spawn", std::move(label), s.spawnX, s.spawnY, 1, 1, {}});
        mark(s.spawnX, s.spawnY, 'N');
    }

    for (const auto& [id, ev] : catalog.events) {
        if (ev.mapId != map.id) continue;
        const std::string trigger = ev.pages.empty() ? "" : enumNameLower(ev.pages.front().trigger);
        landmarks.push_back(MapLandmark{"event" + std::to_string(id), "event", ev.name + " (" + trigger + ")", ev.tileX, ev.tileY, 1, 1, {}});
        mark(ev.tileX, ev.tileY, 'E');
    }
    for (const auto& [id, c] : catalog.classes) {
        if (c.startMapId != map.id) continue;
        landmarks.push_back(MapLandmark{"start" + std::to_string(id), "class_start", "start of " + c.name, c.startX, c.startY, 1, 1, {}});
    }
    for (const auto& r : map.regions) {
        landmarks.push_back(MapLandmark{"region:" + r.id, "region", r.name.empty() ? r.id : r.name, r.x, r.y, r.width, r.height, r.tags});
    }

    std::sort(landmarks.begin(), landmarks.end(), [](const MapLandmark& a, const MapLandmark& b) {
        const int ra = kindRank(a.kind);
        const int rb = kindRank(b.kind);
        if (ra != rb) return ra < rb;
        if (a.y != b.y) return a.y < b.y;
        if (a.x != b.x) return a.x < b.x;
        return a.id < b.id;
    });
    if (options.maxLandmarks >= 0 && landmarks.size() > static_cast<size_t>(options.maxLandmarks)) {
        landmarks.resize(static_cast<size_t>(options.maxLandmarks));
    }

    std::vector<int> area(total, -1);
    std::vector<int> sizes;
    for (int start = 0; start < static_cast<int>(total); ++start) {
        if (!open[static_cast<size_t>(start)] || area[static_cast<size_t>(start)] >= 0) continue;
        const int idx = static_cast<int>(sizes.size());
        int count = 0;
        std::deque<int> q;
        q.push_back(start);
        area[static_cast<size_t>(start)] = idx;
        while (!q.empty()) {
            const int v = q.front();
            q.pop_front();
            ++count;
            for (int u : fourNeighbors(v, w, h)) {
                if (open[static_cast<size_t>(u)] && area[static_cast<size_t>(u)] < 0) {
                    area[static_cast<size_t>(u)] = idx;
                    q.push_back(u);
                }
            }
        }
        sizes.push_back(count);
    }
    std::vector<int> order(sizes.size());
    for (size_t i = 0; i < sizes.size(); ++i) order[i] = static_cast<int>(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        return sizes[static_cast<size_t>(a)] > sizes[static_cast<size_t>(b)];
    });
    std::vector<MapArea> areas;
    int rank = 0;
    for (int a : order) {
        std::vector<std::string> ids;
        for (const auto& l : landmarks) {
            if (map.isInBounds(l.x, l.y) && area[static_cast<size_t>(l.y * w + l.x)] == a) {
                ids.push_back(l.id);
            }
        }
        if (sizes[static_cast<size_t>(a)] > 1 || !ids.empty()) {
            areas.push_back(MapArea{rank++, sizes[static_cast<size_t>(a)], std::move(ids)});
            if (areas.size() >= 12) break;
        }
    }

    std::vector<MapOpenSite> sites;
    if (!generated) {
        std::vector<bool> free(total, false);
        for (size_t i = 0; i < total; ++i) free[i] = open[i] && !occupied[i];
        for (int iter = 0; iter < options.maxSites; ++iter) {
            int rect[4] = {};
            if (!findLargestRectangle(free, w, h, rect)) break;
            if (rect[2] < options.minSiteSize || rect[3] < options.minSiteSize) break;
            const int cx = rect[0] + rect[2] / 2;
            const int cy = rect[1] + rect[3] / 2;
            std::string nearest;
            int bestDist = 1'000'000'000;
            for (const auto& l : landmarks) {
                if (l.kind == "region") continue;
                const int d = std::abs(l.x - cx) + std::abs(l.y - cy);
                if (d < bestDist) {
                    bestDist = d;
                    nearest = l.id;
                }
            }
            sites.push_back(MapOpenSite{rect[0], rect[1], rect[2], rect[3], std::move(nearest)});
            for (int yy = rect[1] - 1; yy <= rect[1] + rect[3]; ++yy) {
                for (int xx = rect[0] - 1; xx <= rect[0] + rect[2]; ++xx) {
                    if (xx >= 0 && xx < w && yy >= 0 && yy < h) {
                        free[static_cast<size_t>(yy * w + xx)] = false;
                    }
                }
            }
        }
    }

    std::vector<MapRoute> routes;
    if (!generated) {
        std::vector<MapLandmark> points;
        for (const auto& l : landmarks) {
            if (l.kind != "region" && map.isInBounds(l.x, l.y)) points.push_back(l);
        }
        for (const auto& l : landmarks) {
            if (l.kind == "region") {
                MapLandmark c = l;
                c.x = l.x + l.width / 2;
                c.y = l.y + l.height / 2;
                points.push_back(std::move(c));
            }
        }
        std::set<std::pair<std::string, std::string>> seen;
        std::vector<std::pair<const MapLandmark*, const MapLandmark*>> pairs;
        for (const auto& a : points) {
            if (a.kind != "class_start" && a.kind != "warp" && a.kind != "region") continue;
            for (const auto& b : points) {
                if (a.id == b.id) continue;
                const auto key = (a.id < b.id) ? std::make_pair(a.id, b.id) : std::make_pair(b.id, a.id);
                if (seen.insert(key).second) pairs.emplace_back(&a, &b);
            }
        }
        std::sort(pairs.begin(), pairs.end(), [](const auto& p1, const auto& p2) {
            const int d1 = std::abs(p1.first->x - p1.second->x) + std::abs(p1.first->y - p1.second->y);
            const int d2 = std::abs(p2.first->x - p2.second->x) + std::abs(p2.first->y - p2.second->y);
            if (d1 != d2) return d1 < d2;
            if (p1.first->id != p2.first->id) return p1.first->id < p2.first->id;
            return p1.second->id < p2.second->id;
        });
        for (const auto& [a, b] : pairs) {
            if (static_cast<int>(routes.size()) >= options.maxRoutes) break;
            routes.push_back(computeRoute(*a, *b, open, w, h));
        }
    }

    MapSummary out;
    out.mapId = map.id;
    out.name = map.name;
    out.width = w;
    out.height = h;
    out.openTiles = openCount;
    out.blockedTiles = static_cast<int>(total) - openCount;
    out.generated = generated;
    if (map.neighbors.northMapId > 0) out.neighbors["north"] = map.neighbors.northMapId;
    if (map.neighbors.southMapId > 0) out.neighbors["south"] = map.neighbors.southMapId;
    if (map.neighbors.eastMapId > 0) out.neighbors["east"] = map.neighbors.eastMapId;
    if (map.neighbors.westMapId > 0) out.neighbors["west"] = map.neighbors.westMapId;
    out.landmarks = std::move(landmarks);
    out.areas = std::move(areas);
    out.openSites = std::move(sites);
    out.routes = std::move(routes);
    if (options.includeAscii) {
        out.ascii.reserve(static_cast<size_t>(h));
        for (int y = 0; y < h; ++y) {
            out.ascii.push_back(glyph.substr(static_cast<size_t>(y * w), static_cast<size_t>(w)));
        }
        out.legend = kLegend;
    }
    return out;
}

} // namespace morgana::domain::map
