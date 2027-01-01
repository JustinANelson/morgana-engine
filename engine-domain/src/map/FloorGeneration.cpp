#include "morgana/domain/map/FloorGeneration.hpp"

#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/sim/RandomSource.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <map>
#include <set>
#include <stdexcept>

namespace morgana::domain::map {

namespace {

int64_t floorModPositive(int64_t a, int64_t m) noexcept {
    int64_t r = a % m;
    if (r < 0) r += m;
    return r;
}

constexpr std::array<std::pair<int, int>, 4> kNeighbours = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

void carveLine(std::vector<bool>& floor, int w, int h, int x0, int y0, int x1, int y1, int width) {
    const int half = (width - 1) / 2;
    const int extra = width - 1 - half;
    auto stamp = [&](int cx, int cy) {
        for (int dy = -half; dy <= extra; ++dy) {
            for (int dx = -half; dx <= extra; ++dx) {
                const int nx = cx + dx;
                const int ny = cy + dy;
                if (nx >= 1 && nx < w - 1 && ny >= 1 && ny < h - 1) {
                    floor[static_cast<size_t>(ny * w + nx)] = true;
                }
            }
        }
    };
    int x = x0, y = y0;
    if (width <= 1) floor[static_cast<size_t>(y * w + x)] = true;
    else stamp(x, y);
    while (x != x1 || y != y1) {
        if (x != x1) x += (x1 > x) ? 1 : -1;
        else y += (y1 > y) ? 1 : -1;
        if (width <= 1) floor[static_cast<size_t>(y * w + x)] = true;
        else stamp(x, y);
    }
}

void carveCellularCaves(std::vector<bool>& floor, int w, int h, int fillPercent, sim::SeededRandomSource& rng) {
    std::vector<bool> grid(static_cast<size_t>(w * h), false);
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            grid[static_cast<size_t>(y * w + x)] = rng.nextInt(100) >= fillPercent;
        }
    }
    for (int iter = 0; iter < 4; ++iter) {
        std::vector<bool> next(static_cast<size_t>(w * h), false);
        for (int y = 1; y < h - 1; ++y) {
            for (int x = 1; x < w - 1; ++x) {
                int walls = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dy == 0) continue;
                        if (!grid[static_cast<size_t>((y + dy) * w + (x + dx))]) ++walls;
                    }
                }
                if (walls >= 5) next[static_cast<size_t>(y * w + x)] = false;
                else if (walls <= 3) next[static_cast<size_t>(y * w + x)] = true;
                else next[static_cast<size_t>(y * w + x)] = grid[static_cast<size_t>(y * w + x)];
            }
        }
        grid = std::move(next);
    }
    std::vector<bool> visited(static_cast<size_t>(w * h), false);
    std::vector<int> best;
    std::vector<int> queue(static_cast<size_t>(w * h), 0);
    for (int i = 0; i < w * h; ++i) {
        if (!grid[static_cast<size_t>(i)] || visited[static_cast<size_t>(i)]) continue;
        std::vector<int> comp;
        int head = 0, tail = 0;
        visited[static_cast<size_t>(i)] = true;
        queue[static_cast<size_t>(tail++)] = i;
        while (head < tail) {
            const int cur = queue[static_cast<size_t>(head++)];
            comp.push_back(cur);
            const int cx = cur % w;
            const int cy = cur / w;
            for (const auto& [dx, dy] : kNeighbours) {
                const int nx = cx + dx;
                const int ny = cy + dy;
                if (nx < 1 || nx >= w - 1 || ny < 1 || ny >= h - 1) continue;
                const int n = ny * w + nx;
                if (grid[static_cast<size_t>(n)] && !visited[static_cast<size_t>(n)]) {
                    visited[static_cast<size_t>(n)] = true;
                    queue[static_cast<size_t>(tail++)] = n;
                }
            }
        }
        if (comp.size() > best.size()) best = std::move(comp);
    }
    if (best.size() < 9) {
        for (int y = 2; y < h - 2; ++y) {
            for (int x = 2; x < w - 2; ++x) floor[static_cast<size_t>(y * w + x)] = true;
        }
    } else {
        for (int i : best) floor[static_cast<size_t>(i)] = true;
    }
}

std::vector<FloorRoom> findOpenZones(const std::vector<bool>& floor, int w, int h, int minZones, int maxZones, sim::SeededRandomSource& rng) {
    std::vector<int> walkable;
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) {
            if (floor[static_cast<size_t>(y * w + x)]) walkable.push_back(y * w + x);
        }
    }
    const int target = std::max(2, rng.nextIntInclusive(minZones, maxZones));
    std::vector<FloorRoom> zones;
    int attempts = 0;
    while (static_cast<int>(zones.size()) < target && attempts < target * 40 && !walkable.empty()) {
        ++attempts;
        const int pickIdx = walkable[static_cast<size_t>(rng.nextInt(static_cast<int>(walkable.size())))];
        const int cx = pickIdx % w;
        const int cy = pickIdx / w;
        const FloorRoom cand{std::max(1, cx - 1), std::max(1, cy - 1), std::min(3, w - 2), std::min(3, h - 2)};
        if (floor[static_cast<size_t>(cand.centerY() * w + cand.centerX())]) {
            bool ov = false;
            for (const auto& z : zones) if (z.overlaps(cand, 2)) { ov = true; break; }
            if (!ov) zones.push_back(cand);
        }
    }
    if (zones.empty() && !walkable.empty()) {
        zones.push_back(FloorRoom{walkable.front() % w, walkable.front() / w, 1, 1});
    }
    return zones;
}

void carveBspDungeon(std::vector<bool>& floor, int w, int h, const FloorGenerator& g, sim::SeededRandomSource& rng, std::vector<FloorRoom>& rooms) {
    struct Sector { int x, y, w, h; };
    std::vector<Sector> sectors = {{1, 1, w - 2, h - 2}};
    const int wanted = rng.nextIntInclusive(g.roomsMin, g.roomsMax);
    const int minLeaf = std::max(5, g.roomSizeMin + 2);
    int splits = 0;
    while (static_cast<int>(sectors.size()) < wanted && splits < wanted * 4) {
        ++splits;
        if (sectors.empty()) break;
        size_t idx = 0;
        for (size_t i = 1; i < sectors.size(); ++i) {
            if (sectors[i].w * sectors[i].h > sectors[idx].w * sectors[idx].h) idx = i;
        }
        const Sector s = sectors[idx];
        const bool canSplitH = s.h >= minLeaf * 2;
        const bool canSplitV = s.w >= minLeaf * 2;
        if (!canSplitH && !canSplitV) break;
        const bool splitV = (canSplitV && !canSplitH) ? true : ((canSplitH && !canSplitV) ? false : (s.w >= s.h));
        sectors.erase(sectors.begin() + static_cast<ptrdiff_t>(idx));
        if (splitV) {
            const int cut = rng.nextIntInclusive(minLeaf, s.w - minLeaf);
            sectors.push_back(Sector{s.x, s.y, cut, s.h});
            sectors.push_back(Sector{s.x + cut, s.y, s.w - cut, s.h});
        } else {
            const int cut = rng.nextIntInclusive(minLeaf, s.h - minLeaf);
            sectors.push_back(Sector{s.x, s.y, s.w, cut});
            sectors.push_back(Sector{s.x, s.y + cut, s.w, s.h - cut});
        }
    }
    for (const auto& s : sectors) {
        const int maxW = std::clamp(s.w - 1, 1, g.roomSizeMax);
        const int maxH = std::clamp(s.h - 1, 1, g.roomSizeMax);
        const int rw = rng.nextIntInclusive(std::min(g.roomSizeMin, maxW), maxW);
        const int rh = rng.nextIntInclusive(std::min(g.roomSizeMin, maxH), maxH);
        const int rx = s.x + rng.nextInt(std::max(1, s.w - rw));
        const int ry = s.y + rng.nextInt(std::max(1, s.h - rh));
        const FloorRoom room{std::clamp(rx, 1, w - rw - 1), std::clamp(ry, 1, h - rh - 1), rw, rh};
        rooms.push_back(room);
        for (int y = room.y; y < room.y + room.height; ++y) {
            for (int x = room.x; x < room.x + room.width; ++x) floor[static_cast<size_t>(y * w + x)] = true;
        }
    }
    for (size_t i = 1; i < rooms.size(); ++i) {
        const auto& a = rooms[i - 1];
        const auto& b = rooms[i];
        carveLine(floor, w, h, a.centerX(), a.centerY(), b.centerX(), a.centerY(), g.corridorWidth);
        carveLine(floor, w, h, b.centerX(), a.centerY(), b.centerX(), b.centerY(), g.corridorWidth);
    }
}

void carveOpenArena(std::vector<bool>& floor, int w, int h, const FloorGenerator& g, sim::SeededRandomSource& rng, std::vector<FloorRoom>& rooms) {
    for (int y = 1; y < h - 1; ++y) {
        for (int x = 1; x < w - 1; ++x) floor[static_cast<size_t>(y * w + x)] = true;
    }
    const int pillars = std::clamp((w * h) / 140, 2, 16);
    for (int i = 0; i < pillars; ++i) {
        const int px = rng.nextIntInclusive(3, std::max(3, w - 5));
        const int py = rng.nextIntInclusive(3, std::max(3, h - 5));
        floor[static_cast<size_t>(py * w + px)] = false;
        floor[static_cast<size_t>(py * w + px + 1)] = false;
        floor[static_cast<size_t>((py + 1) * w + px)] = false;
        floor[static_cast<size_t>((py + 1) * w + px + 1)] = false;
    }
    auto zones = findOpenZones(floor, w, h, g.roomsMin, g.roomsMax, rng);
    rooms.insert(rooms.end(), zones.begin(), zones.end());
}

std::vector<int> walkDistances(const std::vector<bool>& floor, int w, int h, int sx, int sy) {
    std::vector<int> dist(static_cast<size_t>(w * h), INT_MAX);
    std::vector<int> queue(static_cast<size_t>(w * h), 0);
    int head = 0, tail = 0;
    dist[static_cast<size_t>(sy * w + sx)] = 0;
    queue[static_cast<size_t>(tail++)] = sy * w + sx;
    while (head < tail) {
        const int cur = queue[static_cast<size_t>(head++)];
        const int cx = cur % w;
        const int cy = cur / w;
        for (const auto& [dx, dy] : kNeighbours) {
            const int nx = cx + dx;
            const int ny = cy + dy;
            if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
            const int n = ny * w + nx;
            if (!floor[static_cast<size_t>(n)] || dist[static_cast<size_t>(n)] != INT_MAX) continue;
            dist[static_cast<size_t>(n)] = dist[static_cast<size_t>(cur)] + 1;
            queue[static_cast<size_t>(tail++)] = n;
        }
    }
    return dist;
}

template <typename T, typename WeightFn>
const T& pickWeighted(sim::SeededRandomSource& rng, const std::vector<T>& options, WeightFn&& weight) {
    int total = 0;
    for (const auto& o : options) total += std::max(1, weight(o));
    int roll = rng.nextInt(total);
    for (const auto& o : options) {
        roll -= std::max(1, weight(o));
        if (roll < 0) return o;
    }
    return options.back();
}

void wallSetProblems(const FloorWallSet& s, auto&& bad) {
    if (s.topColumns < 1 || s.topColumns > 47) bad("topColumns", "topColumns must be 1..47");
    if (s.faceRows < 1 || s.faceRows > 2) bad("faceRows", "faceRows must be 1 or 2");
}

} // namespace

int64_t FloorGeneration::mix(int64_t seed) noexcept {
    uint64_t z = static_cast<uint64_t>(seed) + 0x9E3779B97F4A7C15ULL;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return static_cast<int64_t>(z ^ (z >> 31));
}

int FloorGeneration::blobIndex(bool n, bool ne, bool e, bool se, bool s, bool sw, bool w, bool nw) noexcept {
    const int raw = (n ? 1 : 0) | (ne ? 2 : 0) | (e ? 4 : 0) | (se ? 8 : 0) |
                    (s ? 16 : 0) | (sw ? 32 : 0) | (w ? 64 : 0) | (nw ? 128 : 0);
    const int canon = Autotiler::canonicalBlob(raw);
    const auto& masks = Autotiler::blob47Masks();
    auto it = std::find(masks.begin(), masks.end(), canon);
    return it == masks.end() ? -1 : static_cast<int>(it - masks.begin());
}

GeneratedFloor FloorGeneration::generate(const MapDefinition& templateMap, int mapId, int64_t seed) {
    if (!templateMap.generator.has_value()) {
        throw std::invalid_argument("Map " + std::to_string(templateMap.id) + " has no generator");
    }
    const FloorGenerator& g = *templateMap.generator;
    const int64_t usedSeed = (g.fixedSeed != 0) ? g.fixedSeed : seed;
    sim::SeededRandomSource rng(mix(usedSeed));
    const int w = g.width;
    const int h = g.height;
    std::vector<bool> floor(static_cast<size_t>(w * h), false);
    auto idx = [w](int x, int y) noexcept { return y * w + x; };

    std::vector<FloorRoom> rooms;
    switch (g.algorithm) {
        case FloorAlgorithm::ROOMS_AND_CORRIDORS: {
            const int wanted = rng.nextIntInclusive(g.roomsMin, g.roomsMax);
            int attempts = 0;
            while (static_cast<int>(rooms.size()) < wanted && attempts < wanted * 40) {
                ++attempts;
                const int rw = std::min(rng.nextIntInclusive(g.roomSizeMin, g.roomSizeMax), w - 2);
                const int rh = std::min(rng.nextIntInclusive(g.roomSizeMin, g.roomSizeMax), h - 2);
                const FloorRoom room{rng.nextIntInclusive(1, w - rw - 1), rng.nextIntInclusive(1, h - rh - 1), rw, rh};
                bool ov = false;
                for (const auto& r : rooms) if (r.overlaps(room)) { ov = true; break; }
                if (!ov) rooms.push_back(room);
            }
            if (rooms.empty()) {
                rooms.push_back(FloorRoom{1, 1, std::min(w - 2, g.roomSizeMax), std::min(h - 2, g.roomSizeMax)});
            }
            for (const auto& r : rooms) {
                for (int y = r.y; y < r.y + r.height; ++y) {
                    for (int x = r.x; x < r.x + r.width; ++x) floor[static_cast<size_t>(idx(x, y))] = true;
                }
            }
            for (size_t i = 1; i < rooms.size(); ++i) {
                const auto& a = rooms[i - 1];
                const auto& b = rooms[i];
                const bool horizFirst = rng.nextInt(2) == 0;
                const int cornerX = horizFirst ? b.centerX() : a.centerX();
                const int cornerY = horizFirst ? a.centerY() : b.centerY();
                carveLine(floor, w, h, a.centerX(), a.centerY(), cornerX, cornerY, g.corridorWidth);
                carveLine(floor, w, h, cornerX, cornerY, b.centerX(), b.centerY(), g.corridorWidth);
            }
            break;
        }
        case FloorAlgorithm::CELLULAR_CAVES: {
            carveCellularCaves(floor, w, h, g.caveFillPercent, rng);
            auto zones = findOpenZones(floor, w, h, g.roomsMin, g.roomsMax, rng);
            rooms.insert(rooms.end(), zones.begin(), zones.end());
            break;
        }
        case FloorAlgorithm::BSP_DUNGEON:
            carveBspDungeon(floor, w, h, g, rng, rooms);
            break;
        case FloorAlgorithm::OPEN_ARENA:
            carveOpenArena(floor, w, h, g, rng, rooms);
            break;
    }

    const FloorRoom& start = rooms[0];
    const int entryX = start.centerX();
    const int entryY = start.centerY();
    const auto dist = walkDistances(floor, w, h, entryX, entryY);
    size_t exitRoom = 0;
    if (rooms.size() > 1) {
        exitRoom = 1;
        for (size_t i = 2; i < rooms.size(); ++i) {
            if (dist[static_cast<size_t>(idx(rooms[i].centerX(), rooms[i].centerY()))] >
                dist[static_cast<size_t>(idx(rooms[exitRoom].centerX(), rooms[exitRoom].centerY()))]) {
                exitRoom = i;
            }
        }
    }
    const FloorRoom& exitR = rooms[exitRoom];
    const int stairsX = exitR.centerX();
    const int stairsY = (exitRoom == 0 && exitR.height > 1)
        ? std::min(exitR.centerY() + 1, exitR.y + exitR.height - 1)
        : exitR.centerY();

    const bool hasStairs = (g.nextMapId != 0) || (!g.exitAtEntrance && !g.noExitWarp);
    std::set<int> taken;
    taken.insert(idx(entryX, entryY));
    if (hasStairs) taken.insert(idx(stairsX, stairsY));

    int entranceX = -1, entranceY = -1;
    if (g.exitAtEntrance && !g.noExitWarp && g.exitMapId != 0) {
        const std::array<std::pair<int, int>, 4> adj = {{{entryX, entryY - 1}, {entryX - 1, entryY}, {entryX + 1, entryY}, {entryX, entryY + 1}}};
        bool placed = false;
        for (const auto& [x, y] : adj) {
            if (x >= 0 && x < w && y >= 0 && y < h && floor[static_cast<size_t>(idx(x, y))] && !taken.contains(idx(x, y))) {
                entranceX = x;
                entranceY = y;
                placed = true;
                break;
            }
        }
        if (!placed) {
            for (int ry = start.y; ry < start.y + start.height && !placed; ++ry) {
                for (int rx = start.x; rx < start.x + start.width && !placed; ++rx) {
                    if (floor[static_cast<size_t>(idx(rx, ry))] && !taken.contains(idx(rx, ry))) {
                        entranceX = rx;
                        entranceY = ry;
                        placed = true;
                    }
                }
            }
        }
        if (placed) taken.insert(idx(entranceX, entranceY));
    }

    std::vector<MapNpcSpawnSlot> spawns;
    auto freeTileIn = [&](const FloorRoom& room) -> std::optional<std::pair<int, int>> {
        for (int t = 0; t < 12; ++t) {
            const int x = rng.nextIntInclusive(room.x, room.x + room.width - 1);
            const int y = rng.nextIntInclusive(room.y, room.y + room.height - 1);
            if (floor[static_cast<size_t>(idx(x, y))] && taken.insert(idx(x, y)).second) {
                return std::make_pair(x, y);
            }
        }
        return std::nullopt;
    };

    if (!g.monsters.empty()) {
        for (size_t i = 1; i < rooms.size(); ++i) {
            const int count = rng.nextIntInclusive(g.monstersPerRoomMin, g.monstersPerRoomMax);
            for (int m = 0; m < count; ++m) {
                const auto pt = freeTileIn(rooms[i]);
                if (!pt.has_value()) break;
                const auto& picked = pickWeighted(rng, g.monsters, [](const WeightedSpawn& s) { return s.weight; });
                spawns.push_back(MapNpcSpawnSlot{static_cast<int>(spawns.size()), picked.npcId, pt->first, pt->second, 0});
            }
        }
    }

    if (g.bossNpcId != 0) {
        const std::array<std::pair<int, int>, 4> beside = {{{stairsX, stairsY - 1}, {stairsX - 1, stairsY}, {stairsX + 1, stairsY}, {stairsX, stairsY + 1}}};
        std::optional<std::pair<int, int>> spot;
        for (const auto& [x, y] : beside) {
            if (x >= 0 && x < w && y >= 0 && y < h && floor[static_cast<size_t>(idx(x, y))] && !taken.contains(idx(x, y))) {
                spot = {x, y};
                break;
            }
        }
        if (!spot.has_value()) spot = freeTileIn(exitR);
        if (spot.has_value()) {
            taken.insert(idx(spot->first, spot->second));
            spawns.push_back(MapNpcSpawnSlot{static_cast<int>(spawns.size()), g.bossNpcId, spot->first, spot->second, 0});
        }
    }

    std::vector<PlacedLoot> loot;
    if (!g.loot.empty()) {
        const int count = rng.nextIntInclusive(g.lootMin, g.lootMax);
        for (int i = 0; i < count; ++i) {
            const FloorRoom& room = rooms[static_cast<size_t>(rng.nextInt(static_cast<int>(rooms.size())))];
            const auto pt = freeTileIn(room);
            if (!pt.has_value()) continue;
            const auto& entry = pickWeighted(rng, g.loot, [](const WeightedLoot& l) { return l.weight; });
            loot.push_back(PlacedLoot{pt->first, pt->second, entry.itemId, rng.nextIntInclusive(entry.minAmount, entry.maxAmount)});
        }
    }

    auto firstFreeOutsideArrival = [&]() -> std::optional<std::pair<int, int>> {
        for (size_t ri = 1; ri < rooms.size(); ++ri) {
            const auto& r = rooms[ri];
            for (int y = r.y; y < r.y + r.height; ++y) {
                for (int x = r.x; x < r.x + r.width; ++x) {
                    if (floor[static_cast<size_t>(idx(x, y))] && taken.insert(idx(x, y)).second) {
                        return std::make_pair(x, y);
                    }
                }
            }
        }
        return std::nullopt;
    };

    const size_t firstFeature = spawns.size();
    if (!g.features.empty() && rooms.size() > 1) {
        const int count = rng.nextIntInclusive(g.featuresMin, g.featuresMax);
        for (int fi = 0; fi < count; ++fi) {
            const FloorRoom& room = (fi == 0 && !hasStairs && g.bossNpcId != 0)
                ? exitR
                : rooms[static_cast<size_t>(1 + rng.nextInt(static_cast<int>(rooms.size() - 1)))];
            auto pt = freeTileIn(room);
            if (!pt.has_value()) pt = firstFreeOutsideArrival();
            if (!pt.has_value()) continue;
            const auto& picked = pickWeighted(rng, g.features, [](const WeightedSpawn& s) { return s.weight; });
            spawns.push_back(MapNpcSpawnSlot{static_cast<int>(spawns.size()), picked.npcId, pt->first, pt->second, 0});
        }
    }

    int shrineAt = -1;
    if (g.shrine.has_value()) {
        int slot = -1;
        for (size_t i = firstFeature; i < spawns.size(); ++i) {
            if (spawns[i].npcId == g.shrine->featureNpcId) { slot = static_cast<int>(i); break; }
        }
        if (slot >= 0) {
            auto& f = spawns[static_cast<size_t>(slot)];
            const FloorRoom* room = nullptr;
            for (const auto& r : rooms) if (r.contains(f.spawnX, f.spawnY)) { room = &r; break; }
            if (room && room->height >= 3) {
                const int own = idx(f.spawnX, f.spawnY);
                std::vector<int> cols;
                for (int dx = 0; dx < room->width; ++dx) cols.push_back(room->x + dx);
                std::stable_sort(cols.begin(), cols.end(), [&](int a, int b) {
                    return std::abs(a - room->centerX()) < std::abs(b - room->centerX());
                });
                for (int x : cols) {
                    const int sy = room->y;
                    const int fy = room->y + 1;
                    const bool ok = floor[static_cast<size_t>(idx(x, sy))] && floor[static_cast<size_t>(idx(x, fy))] &&
                                    (sy == 0 || !floor[static_cast<size_t>(idx(x, sy - 1))]) &&
                                    !taken.contains(idx(x, sy)) && (!taken.contains(idx(x, fy)) || idx(x, fy) == own);
                    if (!ok) continue;
                    taken.erase(own);
                    taken.insert(idx(x, sy));
                    taken.insert(idx(x, fy));
                    f.spawnX = x;
                    f.spawnY = fy;
                    shrineAt = idx(x, sy);
                    break;
                }
            }
        }
    }

    const TileAttribute stairsWarp = (g.nextMapId != 0)
        ? TileAttribute(tile_attr::Warp{g.nextMapId, 0, 0})
        : TileAttribute(tile_attr::Warp{g.exitMapId, g.exitX, g.exitY});

    int64_t variantWeight = 0;
    for (const auto& v : g.floorVariants) variantWeight += static_cast<int64_t>(v.weight);
    auto groundTile = [&](int x, int y) -> TilePlacement {
        if (variantWeight <= 0) return g.floorTile;
        const uint64_t xTerm = static_cast<uint64_t>(static_cast<int64_t>(x) * 73856093LL);
        const uint64_t yTerm = static_cast<uint64_t>(static_cast<int64_t>(y) * 19349663LL) << 20;
        const int64_t hVal = mix(static_cast<int64_t>(static_cast<uint64_t>(usedSeed) ^ xTerm ^ yTerm));
        int64_t roll = floorModPositive(hVal, variantWeight);
        for (const auto& v : g.floorVariants) {
            roll -= static_cast<int64_t>(v.weight);
            if (roll < 0) return v.tile;
        }
        return g.floorTile;
    };

    auto isFloor = [&](int x, int y) noexcept {
        return x >= 0 && x < w && y >= 0 && y < h && floor[static_cast<size_t>(idx(x, y))];
    };
    auto faceRow = [&](int x, int y) noexcept -> int {
        if (!g.wallSet.has_value() || x < 0 || x >= w || y < 0 || y >= h || floor[static_cast<size_t>(idx(x, y))]) return -1;
        if (isFloor(x, y + 1)) return g.wallSet->faceRows - 1;
        if (g.wallSet->faceRows == 2 && isFloor(x, y + 2)) return 0;
        return -1;
    };
    auto wallGround = [&](int x, int y) -> TilePlacement {
        if (!g.wallSet.has_value()) {
            return (g.wallFaceTile.has_value() && isFloor(x, y + 1)) ? *g.wallFaceTile : g.wallTile;
        }
        const auto& ws = *g.wallSet;
        const int row = faceRow(x, y);
        if (row >= 0) {
            const bool left = faceRow(x - 1, y) != row;
            const bool right = faceRow(x + 1, y) != row;
            const int col = (left && !right) ? 0 : ((right && !left) ? 2 : 1);
            TilePlacement t = ws.face;
            t.srcTileX += col;
            t.srcTileY += row;
            return t;
        }
        auto joined = [&](int dx, int dy) noexcept {
            const int nx = x + dx;
            const int ny = y + dy;
            return nx < 0 || nx >= w || ny < 0 || ny >= h || (!floor[static_cast<size_t>(idx(nx, ny))] && faceRow(nx, ny) < 0);
        };
        const int bi = blobIndex(joined(0, -1), joined(1, -1), joined(1, 0), joined(1, 1),
                                 joined(0, 1), joined(-1, 1), joined(-1, 0), joined(-1, -1));
        TilePlacement t = ws.top;
        t.srcTileX += bi % ws.topColumns;
        t.srcTileY += bi / ws.topColumns;
        return t;
    };

    std::map<int, TilePlacement> shrineAbove;
    if (g.shrine.has_value() && shrineAt >= 0) {
        for (size_t k = 0; k < g.shrine->above.size(); ++k) {
            const int c = shrineAt - static_cast<int>(k + 1) * w;
            if (c >= 0) shrineAbove[c] = g.shrine->above[k];
        }
    }

    std::vector<MapCell> cells(static_cast<size_t>(w * h));
    for (int i = 0; i < w * h; ++i) {
        const int x = i % w;
        const int y = i / w;
        const bool hasShade = g.wallSet.has_value() && g.wallSet->shadow.has_value() &&
                              floor[static_cast<size_t>(i)] && y > 0 && !floor[static_cast<size_t>(i - w)];
        auto makeFloorCell = [&](const TilePlacement* over, const TileAttribute& attr) {
            MapCell c;
            c.layers[MapLayer::GROUND] = groundTile(x, y);
            if (!over) {
                if (hasShade) c.layers[MapLayer::MASK_1] = *g.wallSet->shadow;
            } else if (hasShade) {
                c.layers[MapLayer::MASK_1] = *g.wallSet->shadow;
                c.layers[MapLayer::MASK_2] = *over;
            } else {
                c.layers[MapLayer::MASK_1] = *over;
            }
            c.attribute = attr;
            return c;
        };

        MapCell cell;
        if (!floor[static_cast<size_t>(i)]) {
            cell.layers[MapLayer::GROUND] = wallGround(x, y);
            cell.attribute = tile_attr::Blocked{};
        } else if (i == shrineAt && g.shrine.has_value()) {
            cell = makeFloorCell(&g.shrine->tile, tile_attr::Blocked{});
            cell.extraAttributes.push_back(tile_attr::LightSource{g.shrine->lightRadiusPixels, g.shrine->lightHex, g.shrine->lightIntensity, false});
        } else if (hasStairs && x == stairsX && y == stairsY) {
            cell = makeFloorCell(&g.stairsTile, stairsWarp);
            if (g.exitAtEntrance && g.nextMapId != 0) {
                cell.extraAttributes.push_back(tile_attr::LightSource{96.0f, "#F59E0B", 0.9f, false});
            }
        } else if (entranceX >= 0 && x == entranceX && y == entranceY) {
            const TilePlacement& et = g.entranceTile.has_value() ? *g.entranceTile : g.stairsTile;
            cell = makeFloorCell(&et, tile_attr::Warp{g.exitMapId, g.exitX, g.exitY});
            cell.extraAttributes.push_back(tile_attr::LightSource{96.0f, "#38BDF8", 0.9f, false});
        } else if (!taken.contains(i) && !g.decorations.empty() && rng.rollBasisPoints(g.decorationChanceBp)) {
            const auto& dec = pickWeighted(rng, g.decorations, [](const WeightedTile& wt) { return wt.weight; });
            if (dec.standing && !hasShade) {
                cell.layers[MapLayer::GROUND] = groundTile(x, y);
                cell.layers[MapLayer::MASK_2] = dec.tile;
                cell.attribute = tile_attr::None{};
            } else {
                cell = makeFloorCell(&dec.tile, tile_attr::None{});
            }
        } else {
            cell = makeFloorCell(nullptr, tile_attr::None{});
        }

        if (!(hasStairs && x == stairsX && y == stairsY)) {
            auto uit = shrineAbove.find(i);
            if (uit != shrineAbove.end()) cell.layers[MapLayer::FRINGE_1] = uit->second;
        }
        cells[static_cast<size_t>(i)] = std::move(cell);
    }

    MapDefinition out = templateMap;
    out.id = mapId;
    out.width = w;
    out.height = h;
    out.cells = std::move(cells);
    out.npcSpawns = std::move(spawns);
    out.generator = std::nullopt;
    out.neighbors = MapNeighborLinks{};
    out.isIndoors = true;
    if (g.wallSet.has_value()) out.walls = MapWalls{g.wallSet->faceRows};
    else if (g.wallFaceTile.has_value()) out.walls = MapWalls{1};

    return GeneratedFloor{std::move(out), entryX, entryY, stairsX, stairsY, std::move(rooms), static_cast<int>(exitRoom), std::move(loot)};
}

std::vector<std::pair<std::string, std::string>> FloorGeneration::problems(const FloorGenerator& g) {
    std::vector<std::pair<std::string, std::string>> out;
    auto bad = [&](const std::string& field, const std::string& msg) { out.emplace_back("/generator/" + field, msg); };

    if (g.width < 10 || g.width > 256) bad("width", "width must be 10..256");
    if (g.height < 10 || g.height > 256) bad("height", "height must be 10..256");
    if (g.corridorWidth < 1 || g.corridorWidth > 3) bad("corridorWidth", "corridorWidth must be 1..3");
    if (g.caveFillPercent < 25 || g.caveFillPercent > 65) bad("caveFillPercent", "caveFillPercent must be 25..65");
    if (g.roomsMin < 1 || g.roomsMin > kMaxRooms || g.roomsMax < g.roomsMin || g.roomsMax > kMaxRooms) {
        bad("roomsMin", "need 1 <= roomsMin <= roomsMax <= 40");
    }
    if (g.roomSizeMin < kMinRoom || g.roomSizeMin > kMaxRoom || g.roomSizeMax < g.roomSizeMin || g.roomSizeMax > kMaxRoom) {
        bad("roomSizeMin", "need 3 <= roomSizeMin <= roomSizeMax <= 30");
    }
    if (g.roomSizeMax > g.width - 2 || g.roomSizeMax > g.height - 2) {
        bad("roomSizeMax", "rooms do not fit floor size");
    }
    if (g.decorationChanceBp < 0 || g.decorationChanceBp > 10'000) bad("decorationChanceBp", "decorationChanceBp must be 0..10000");
    if (g.monstersPerRoomMin < 0 || g.monstersPerRoomMax < g.monstersPerRoomMin || g.monstersPerRoomMax > kMaxPerRoom) {
        bad("monstersPerRoomMin", "need 0 <= monstersPerRoomMin <= monstersPerRoomMax <= 20");
    }
    if (g.lootMin < 0 || g.lootMax < g.lootMin || g.lootMax > kMaxLoot) bad("lootMin", "need 0 <= lootMin <= lootMax <= 100");
    if (g.bonusLootMin < 0 || g.bonusLootMax < g.bonusLootMin || g.bonusLootMax > kMaxLoot) bad("bonusLootMin", "need 0 <= bonusLootMin <= bonusLootMax <= 100");
    if (g.itemLevel < 1 || g.itemLevel > kMaxItemLevel) bad("itemLevel", "itemLevel must be 1..100");
    for (size_t i = 0; i < g.decorations.size(); ++i) if (g.decorations[i].weight < 1) bad("decorations/" + std::to_string(i) + "/weight", "weight must be >= 1");
    for (size_t i = 0; i < g.floorVariants.size(); ++i) if (g.floorVariants[i].weight < 1) bad("floorVariants/" + std::to_string(i) + "/weight", "weight must be >= 1");
    if (g.wallSet.has_value()) wallSetProblems(*g.wallSet, [&](const char* f, const char* m) { bad(std::string("wallSet/") + f, m); });
    for (size_t i = 0; i < g.monsters.size(); ++i) if (g.monsters[i].weight < 1) bad("monsters/" + std::to_string(i) + "/weight", "weight must be >= 1");
    for (size_t i = 0; i < g.features.size(); ++i) if (g.features[i].weight < 1) bad("features/" + std::to_string(i) + "/weight", "weight must be >= 1");
    if (g.featuresMin < 0 || g.featuresMax < g.featuresMin || g.featuresMax > kMaxPerRoom) bad("featuresMin", "need 0 <= featuresMin <= featuresMax <= 20");
    if (g.shrine.has_value()) {
        for (const auto& [f, m] : FloorShrine::problems(*g.shrine)) bad("shrine/" + f, m);
        if (g.shrine->featureNpcId > 0) {
            bool found = false;
            for (const auto& ft : g.features) if (ft.npcId == g.shrine->featureNpcId) found = true;
            for (const auto& th : g.themes) {
                if (th.features.has_value()) {
                    for (const auto& ft : *th.features) if (ft.npcId == g.shrine->featureNpcId) found = true;
                }
            }
            if (!found) bad("shrine/featureNpcId", "featureNpcId is not one of this floor's features");
        }
    }
    for (size_t i = 0; i < g.loot.size(); ++i) {
        if (g.loot[i].weight < 1) bad("loot/" + std::to_string(i) + "/weight", "weight must be >= 1");
        if (g.loot[i].minAmount < 1 || g.loot[i].maxAmount < g.loot[i].minAmount) bad("loot/" + std::to_string(i) + "/minAmount", "need 1 <= minAmount <= maxAmount");
    }
    if (g.nextMapId == 0 && !g.noExitWarp && g.exitMapId == 0) bad("exitMapId", "the last floor needs an exitMapId");
    if (!g.themes.empty() && g.themeVariable.find_first_not_of(" \t\r\n") == std::string::npos) bad("themeVariable", "floor themes need a themeVariable");
    if (static_cast<int>(g.themes.size()) > kMaxThemes) bad("themes", "at most 64 floor themes");
    for (size_t t = 0; t < g.themes.size(); ++t) {
        const auto& th = g.themes[t];
        auto badT = [&](const std::string& f, const std::string& m) { bad("themes/" + std::to_string(t) + "/" + f, m); };
        if (th.weatherIntensity.has_value() && !(*th.weatherIntensity >= 0.0f && *th.weatherIntensity <= 1.0f)) badT("weatherIntensity", "must be 0..1");
        if (th.motes.has_value()) for (const auto& [f, m] : MapMotes::problems(*th.motes)) badT("motes/" + f, m);
        if (th.wallSet.has_value()) wallSetProblems(*th.wallSet, [&](const char* f, const char* m) { badT(std::string("wallSet/") + f, m); });
        if (th.shrine.has_value()) for (const auto& [f, m] : FloorShrine::problems(*th.shrine)) badT("shrine/" + f, m);
        if (th.grade.has_value()) for (const auto& [f, m] : MapGrade::problems(*th.grade)) badT("grade/" + f, m);
        if (th.decorationChanceBp.has_value() && (*th.decorationChanceBp < 0 || *th.decorationChanceBp > 10'000)) badT("decorationChanceBp", "must be 0..10000");
        if (th.bossNpcId.has_value() && *th.bossNpcId < 0) badT("bossNpcId", "must be >= 0");
    }
    return out;
}

} // namespace morgana::domain::map
