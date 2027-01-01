#include "morgana/domain/validation/ContentValidation.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace morgana::domain::validation {

namespace {

struct Tile {
    int mapId = 0;
    int x = 0;
    int y = 0;
    bool operator<(const Tile& o) const noexcept { return std::tie(mapId, x, y) < std::tie(o.mapId, o.x, o.y); }
    bool operator==(const Tile& o) const noexcept = default;
};

struct Exit {
    int fromX = 0;
    int fromY = 0;
    int toMap = 0;
    int toX = 0;
    int toY = 0;
    std::string kind;
};

constexpr std::array<std::pair<int, int>, 4> kSteps = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

bool isWalkable(const map::MapDefinition& m, int x, int y, const std::set<int>& obtainable) {
    if (m.generator.has_value()) return m.isInBounds(x, y);
    const auto* cell = m.getCell(x, y);
    if (!cell) return false;
    auto checkOne = [&](const map::TileAttribute& attr) {
        if (std::holds_alternative<map::tile_attr::Blocked>(attr.data)) return false;
        if (const auto* kd = std::get_if<map::tile_attr::KeyDoor>(&attr.data)) {
            return obtainable.contains(kd->keyItemId);
        }
        return true;
    };
    if (!checkOne(cell->attribute)) return false;
    for (const auto& extra : cell->extraAttributes) {
        if (!checkOne(extra)) return false;
    }
    return true;
}

template <typename AttrT>
const AttrT* findAttr(const map::MapCell& cell) noexcept {
    if (const auto* a = std::get_if<AttrT>(&cell.attribute.data)) return a;
    for (const auto& ex : cell.extraAttributes) {
        if (const auto* a = std::get_if<AttrT>(&ex.data)) return a;
    }
    return nullptr;
}

std::vector<Exit> exitsOf(const map::MapDefinition& m, const ContentCatalog& catalog) {
    std::vector<Exit> out;
    if (!m.generator.has_value()) {
        for (int y = 0; y < m.height; ++y) {
            for (int x = 0; x < m.width; ++x) {
                const auto* cell = m.getCell(x, y);
                if (!cell) continue;
                if (const auto* w = findAttr<map::tile_attr::Warp>(*cell)) {
                    out.push_back(Exit{x, y, w->targetMapId, w->targetX, w->targetY, "Warp"});
                }
            }
        }
    } else {
        const auto& g = *m.generator;
        if (g.nextMapId != 0) out.push_back(Exit{-1, -1, g.nextMapId, -1, -1, "Stairs"});
        if (g.exitMapId != 0 && !g.noExitWarp) out.push_back(Exit{-1, -1, g.exitMapId, g.exitX, g.exitY, "Floor exit"});
    }
    if (m.neighbors.eastMapId > 0) out.push_back(Exit{-2, 0, m.neighbors.eastMapId, -1, -1, "East seam"});
    if (m.neighbors.westMapId > 0) out.push_back(Exit{-2, 1, m.neighbors.westMapId, -1, -1, "West seam"});
    if (m.neighbors.southMapId > 0) out.push_back(Exit{-2, 2, m.neighbors.southMapId, -1, -1, "South seam"});
    if (m.neighbors.northMapId > 0) out.push_back(Exit{-2, 3, m.neighbors.northMapId, -1, -1, "North seam"});
    for (const auto& [eid, ev] : catalog.events) {
        (void)eid;
        if (ev.mapId != m.id) continue;
        for (const auto& p : ev.pages) {
            PlayabilityLint::walk(p.commands, [&](const event::EventCommand& cmd) {
                if (const auto* w = std::get_if<event::cmd::WarpPlayer>(&cmd.data)) {
                    out.push_back(Exit{ev.tileX, ev.tileY, w->mapId, w->tileX, w->tileY,
                                       "Event " + std::to_string(ev.id) + " warp"});
                }
            });
        }
    }
    return out;
}

bool exitUsableFrom(const Exit& e, const Tile& t, const map::MapDefinition& m) noexcept {
    if (e.fromX == -1) return m.generator.has_value();
    if (e.fromX == -2) {
        switch (e.fromY) {
            case 0: return t.x == m.width - 1;
            case 1: return t.x == 0;
            case 2: return t.y == m.height - 1;
            default: return t.y == 0;
        }
    }
    if (e.kind.starts_with("Event")) {
        return std::abs(t.x - e.fromX) + std::abs(t.y - e.fromY) <= 1;
    }
    return t.x == e.fromX && t.y == e.fromY;
}

template <typename EnterFn>
void enterExit(const Exit& e, const std::map<int, map::MapDefinition>& maps, EnterFn&& enter) {
    auto dit = maps.find(e.toMap);
    if (dit == maps.end()) return;
    const auto& dest = dit->second;
    if (dest.generator.has_value()) {
        enter(Tile{dest.id, 0, 0});
    } else if (e.fromX == -2) {
        if (e.fromY == 0) for (int y = 0; y < dest.height; ++y) enter(Tile{dest.id, 0, y});
        else if (e.fromY == 1) for (int y = 0; y < dest.height; ++y) enter(Tile{dest.id, dest.width - 1, y});
        else if (e.fromY == 2) for (int x = 0; x < dest.width; ++x) enter(Tile{dest.id, x, 0});
        else for (int x = 0; x < dest.width; ++x) enter(Tile{dest.id, x, dest.height - 1});
    } else if (e.toX >= 0) {
        enter(Tile{dest.id, e.toX, e.toY});
    }
}

bool isNear(const std::set<Tile>& reached, int mapId, int x, int y) {
    if (reached.contains(Tile{mapId, x, y})) return true;
    for (const auto& [dx, dy] : kSteps) {
        if (reached.contains(Tile{mapId, x + dx, y + dy})) return true;
    }
    return false;
}

std::set<std::pair<int, int>> flood(const map::MapDefinition& m, int sx, int sy, const std::set<int>& obtainable) {
    std::set<std::pair<int, int>> seen;
    std::deque<std::pair<int, int>> q;
    if (isWalkable(m, sx, sy, obtainable)) {
        seen.insert({sx, sy});
        q.push_back({sx, sy});
    }
    while (!q.empty()) {
        const auto [x, y] = q.front();
        q.pop_front();
        for (const auto& [dx, dy] : kSteps) {
            const int nx = x + dx;
            const int ny = y + dy;
            if (m.isInBounds(nx, ny) && !seen.contains({nx, ny}) && isWalkable(m, nx, ny, obtainable)) {
                seen.insert({nx, ny});
                q.push_back({nx, ny});
            }
        }
    }
    return seen;
}

void seamIssues(const map::MapDefinition& m,
                const std::map<int, map::MapDefinition>& maps,
                const std::set<int>& obtainable,
                std::vector<PlayabilityIssue>& issues) {
    struct Side {
        const char* name;
        int targetId;
        int (*back)(const map::MapDefinition&);
        bool horizontal;
        int edge;
        int (*otherEdge)(const map::MapDefinition&);
    };
    const std::array<Side, 4> sides = {{
        {"east", m.neighbors.eastMapId, [](const map::MapDefinition& o) { return o.neighbors.westMapId; }, true, m.width - 1, [](const map::MapDefinition&) { return 0; }},
        {"west", m.neighbors.westMapId, [](const map::MapDefinition& o) { return o.neighbors.eastMapId; }, true, 0, [](const map::MapDefinition& o) { return o.width - 1; }},
        {"south", m.neighbors.southMapId, [](const map::MapDefinition& o) { return o.neighbors.northMapId; }, false, m.height - 1, [](const map::MapDefinition&) { return 0; }},
        {"north", m.neighbors.northMapId, [](const map::MapDefinition& o) { return o.neighbors.southMapId; }, false, 0, [](const map::MapDefinition& o) { return o.height - 1; }},
    }};
    for (const auto& s : sides) {
        if (s.targetId <= 0) continue;
        auto oit = maps.find(s.targetId);
        if (oit == maps.end()) continue;
        const auto& other = oit->second;
        if (s.back(other) != m.id) {
            issues.push_back(PlayabilityIssue{
                PlayabilitySeverity::WARNING, "seam_not_reciprocal",
                "Map " + std::to_string(m.id) + "'s " + s.name + " neighbour is map " + std::to_string(other.id) + ", but map " + std::to_string(other.id) + " does not link back to it",
                ContentCollection::MAPS, m.id, m.id, -1, -1
            });
        }
        const int length = s.horizontal ? m.height : m.width;
        std::vector<int> open;
        for (int i = 0; i < length; ++i) {
            const bool w = s.horizontal ? isWalkable(m, s.edge, i, obtainable) : isWalkable(m, i, s.edge, obtainable);
            if (w) open.push_back(i);
        }
        if (open.empty()) {
            issues.push_back(PlayabilityIssue{
                PlayabilitySeverity::WARNING, "seam_closed",
                "Map " + std::to_string(m.id) + "'s " + s.name + " edge is blocked along its whole length, so the seam to map " + std::to_string(other.id) + " cannot be crossed",
                ContentCollection::MAPS, m.id, m.id, -1, -1
            });
            continue;
        }
        if (other.generator.has_value()) continue;
        const int oe = s.otherEdge(other);
        bool matched = false;
        for (int i : open) {
            const bool w = s.horizontal
                ? (i < other.height && isWalkable(other, oe, i, obtainable))
                : (i < other.width && isWalkable(other, i, oe, obtainable));
            if (w) { matched = true; break; }
        }
        if (!matched) {
            issues.push_back(PlayabilityIssue{
                PlayabilitySeverity::WARNING, "seam_mismatch",
                "Map " + std::to_string(m.id) + "'s " + s.name + " edge is open only where map " + std::to_string(other.id) + "'s matching edge is blocked, so no tile crosses the seam",
                ContentCollection::MAPS, m.id, m.id, -1, -1
            });
        }
    }
}

std::vector<std::pair<int, int>> findChokePoints(const map::MapDefinition& m,
                                                 const std::set<std::pair<int, int>>& important,
                                                 const std::set<int>& obtainable) {
    if (important.size() < 2) return {};
    const int w = m.width;
    const int h = m.height;
    std::vector<uint8_t> open(static_cast<size_t>(w * h), 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (isWalkable(m, x, y, obtainable)) open[static_cast<size_t>(y * w + x)] = 1;
        }
    }
    std::vector<int> disc(static_cast<size_t>(w * h), -1);
    std::vector<int> low(static_cast<size_t>(w * h), 0);
    std::vector<int> imp(static_cast<size_t>(w * h), 0);
    std::vector<uint8_t> isImp(static_cast<size_t>(w * h), 0);
    std::vector<int> roots;
    for (const auto& [x, y] : important) {
        const int idx = y * w + x;
        isImp[static_cast<size_t>(idx)] = 1;
        roots.push_back(idx);
    }
    std::sort(roots.begin(), roots.end());

    struct YXLess {
        bool operator()(const std::pair<int, int>& a, const std::pair<int, int>& b) const noexcept {
            return a.second != b.second ? a.second < b.second : a.first < b.first;
        }
    };
    std::set<std::pair<int, int>, YXLess> result;
    int timer = 0;
    for (int root : roots) {
        if (disc[static_cast<size_t>(root)] != -1 || !open[static_cast<size_t>(root)]) continue;
        const auto comp = flood(m, root % w, root / w, obtainable);
        int total = 0;
        for (const auto& p : comp) if (important.contains(p)) ++total;
        if (total < 2) continue;

        struct Frame { int v; int parent; int nextDir; };
        std::vector<Frame> stack;
        disc[static_cast<size_t>(root)] = timer;
        low[static_cast<size_t>(root)] = timer;
        ++timer;
        imp[static_cast<size_t>(root)] = isImp[static_cast<size_t>(root)] ? 1 : 0;
        stack.push_back(Frame{root, -1, 0});

        while (!stack.empty()) {
            auto& top = stack.back();
            const int v = top.v;
            if (top.nextDir < 4) {
                const auto [dx, dy] = kSteps[static_cast<size_t>(top.nextDir++)];
                const int nx = (v % w) + dx;
                const int ny = (v / w) + dy;
                if (nx < 0 || nx >= w || ny < 0 || ny >= h) continue;
                const int u = ny * w + nx;
                if (!open[static_cast<size_t>(u)]) continue;
                if (disc[static_cast<size_t>(u)] == -1) {
                    disc[static_cast<size_t>(u)] = timer;
                    low[static_cast<size_t>(u)] = timer;
                    ++timer;
                    imp[static_cast<size_t>(u)] = isImp[static_cast<size_t>(u)] ? 1 : 0;
                    stack.push_back(Frame{u, v, 0});
                } else if (u != top.parent) {
                    low[static_cast<size_t>(v)] = std::min(low[static_cast<size_t>(v)], disc[static_cast<size_t>(u)]);
                }
            } else {
                const int p = top.parent;
                stack.pop_back();
                if (p >= 0) {
                    low[static_cast<size_t>(p)] = std::min(low[static_cast<size_t>(p)], low[static_cast<size_t>(v)]);
                    imp[static_cast<size_t>(p)] += imp[static_cast<size_t>(v)];
                    if (p != root && low[static_cast<size_t>(v)] >= disc[static_cast<size_t>(p)] &&
                        imp[static_cast<size_t>(v)] > 0 &&
                        total - imp[static_cast<size_t>(v)] - (isImp[static_cast<size_t>(p)] ? 1 : 0) > 0 &&
                        !isImp[static_cast<size_t>(p)]) {
                        result.insert({p % w, p / w});
                    }
                }
            }
        }
    }
    return {result.begin(), result.end()};
}

} // namespace

std::vector<PlayabilityIssue> PlayabilityReport::errors() const {
    std::vector<PlayabilityIssue> out;
    for (const auto& i : issues) if (i.severity == PlayabilitySeverity::ERROR) out.push_back(i);
    return out;
}

std::vector<PlayabilityIssue> PlayabilityReport::warnings() const {
    std::vector<PlayabilityIssue> out;
    for (const auto& i : issues) if (i.severity == PlayabilitySeverity::WARNING) out.push_back(i);
    return out;
}

void PlayabilityLint::walk(const std::vector<event::EventCommand>& commands,
                           const std::function<void(const event::EventCommand&)>& visit) {
    for (const auto& c : commands) {
        visit(c);
        std::visit([&](const auto& cmd) {
            using T = std::decay_t<decltype(cmd)>;
            if constexpr (std::is_same_v<T, event::cmd::Conditional>) {
                walk(cmd.then, visit);
                walk(cmd.otherwise, visit);
            } else if constexpr (std::is_same_v<T, event::cmd::Loop>) {
                walk(cmd.commands, visit);
            } else if constexpr (std::is_same_v<T, event::cmd::ShowDialogue>) {
                for (const auto& ch : cmd.choices) walk(ch.commands, visit);
            }
        }, c.data);
    }
}

std::set<int> PlayabilityLint::obtainableItems(const ContentCatalog& catalog) {
    std::set<int> out;
    for (const auto& [id, s] : catalog.shops) { (void)id; for (const auto& e : s.entries) out.insert(e.itemId); }
    for (const auto& [id, n] : catalog.npcs) { (void)id; for (const auto& d : n.drops) out.insert(d.itemId); }
    for (const auto& [id, r] : catalog.recipes) { (void)id; out.insert(r.outputItemId); }
    for (const auto& [id, r] : catalog.resources) { (void)id; out.insert(r.rewardItemId); }
    for (const auto& [id, q] : catalog.quests) { (void)id; for (const auto& it : q.reward.items) out.insert(it.itemId); }
    for (const auto& [id, c] : catalog.classes) { (void)id; for (const auto& it : c.startingItems) out.insert(it.itemId); }
    for (const auto& [id, e] : catalog.events) {
        (void)id;
        for (const auto& p : e.pages) {
            walk(p.commands, [&](const event::EventCommand& cmd) {
                if (const auto* g = std::get_if<event::cmd::GiveItem>(&cmd.data)) out.insert(g->itemId);
            });
        }
    }
    for (const auto& [id, ce] : catalog.commonEvents) {
        (void)id;
        walk(ce.commands, [&](const event::EventCommand& cmd) {
            if (const auto* g = std::get_if<event::cmd::GiveItem>(&cmd.data)) out.insert(g->itemId);
        });
    }
    for (const auto& [id, m] : catalog.maps) {
        (void)id;
        if (m.generator.has_value()) {
            for (const auto& l : m.generator->loot) out.insert(l.itemId);
            for (const auto& th : m.generator->themes) {
                if (th.loot.has_value()) for (const auto& l : *th.loot) out.insert(l.itemId);
            }
        }
        for (const auto& c : m.cells) {
            if (const auto* sp = findAttr<map::tile_attr::ItemSpawn>(c)) out.insert(sp->itemId);
        }
    }
    return out;
}

PlayabilityReport PlayabilityLint::lint(const ContentCatalog& catalog, const PlayabilityOptions& options) {
    std::vector<PlayabilityIssue> issues;
    const auto& maps = catalog.maps;
    const auto obtainable = obtainableItems(catalog);

    std::map<int, std::vector<Exit>> exits;
    for (const auto& [id, m] : maps) exits[id] = exitsOf(m, catalog);
    std::map<int, std::vector<const event::EventDefinition*>> eventsByMap;
    for (const auto& [id, ev] : catalog.events) { (void)id; eventsByMap[ev.mapId].push_back(&ev); }

    std::vector<Tile> starts;
    for (const auto& [cid, c] : catalog.classes) {
        (void)cid;
        auto mit = maps.find(c.startMapId);
        if (mit == maps.end()) continue;
        if (!isWalkable(mit->second, c.startX, c.startY, obtainable)) {
            issues.push_back(PlayabilityIssue{
                PlayabilitySeverity::ERROR, "start_blocked",
                "Class " + std::to_string(c.id) + " (" + c.name + ") starts on map " + std::to_string(mit->second.id) +
                " at (" + std::to_string(c.startX) + "," + std::to_string(c.startY) + "), which is blocked or outside the map",
                ContentCollection::CLASSES, c.id, mit->second.id, c.startX, c.startY
            });
        } else {
            starts.push_back(Tile{mit->second.id, c.startX, c.startY});
        }
    }
    if (starts.empty() && !maps.empty()) {
        const auto& m = maps.begin()->second;
        if (m.generator.has_value()) {
            starts.push_back(Tile{m.id, 0, 0});
        } else {
            bool found = false;
            for (int y = 0; y < m.height && !found; ++y) {
                for (int x = 0; x < m.width && !found; ++x) {
                    if (isWalkable(m, x, y, obtainable)) { starts.push_back(Tile{m.id, x, y}); found = true; }
                }
            }
        }
    }

    std::set<Tile> reached;
    std::set<int> reachedMaps;
    std::deque<Tile> queue;
    auto enter = [&](const Tile& t) {
        auto mit = maps.find(t.mapId);
        if (mit == maps.end()) return;
        const auto& m = mit->second;
        reachedMaps.insert(m.id);
        if (m.generator.has_value()) {
            const Tile gen{m.id, -1, -1};
            if (reached.insert(gen).second) queue.push_back(gen);
            return;
        }
        if (!isWalkable(m, t.x, t.y, obtainable)) return;
        if (reached.insert(t).second) queue.push_back(t);
    };
    for (const auto& s : starts) enter(s);

    std::map<int, int> parentMap;
    while (!queue.empty()) {
        const Tile t = queue.front();
        queue.pop_front();
        const auto& m = maps.at(t.mapId);
        if (t.x < 0) {
            for (const auto& e : exits[m.id]) {
                parentMap.try_emplace(e.toMap, m.id);
                enterExit(e, maps, enter);
            }
            continue;
        }
        for (const auto& [dx, dy] : kSteps) {
            if (m.isInBounds(t.x + dx, t.y + dy)) enter(Tile{m.id, t.x + dx, t.y + dy});
        }
        for (const auto& e : exits[m.id]) {
            if (!exitUsableFrom(e, t, m)) continue;
            parentMap.try_emplace(e.toMap, m.id);
            enterExit(e, maps, enter);
        }
    }

    // 1. Landings
    for (const auto& [mid, m] : maps) {
        for (const auto& e : exits[mid]) {
            auto dit = maps.find(e.toMap);
            if (dit == maps.end() || e.toX < 0 || dit->second.generator.has_value() || !dit->second.isInBounds(e.toX, e.toY)) continue;
            if (!isWalkable(dit->second, e.toX, e.toY, obtainable)) {
                issues.push_back(PlayabilityIssue{
                    PlayabilitySeverity::ERROR, "warp_into_blocked",
                    e.kind + " on map " + std::to_string(m.id) + " at (" + std::to_string(e.fromX) + "," + std::to_string(e.fromY) +
                    ") lands on blocked tile (" + std::to_string(e.toX) + "," + std::to_string(e.toY) + ") of map " + std::to_string(dit->second.id),
                    ContentCollection::MAPS, m.id, m.id, e.fromX, e.fromY
                });
            }
        }
    }

    // 2. Unreachable maps & dead ends
    for (const auto& [mid, m] : maps) {
        if (!reachedMaps.contains(mid)) {
            issues.push_back(PlayabilityIssue{
                PlayabilitySeverity::WARNING, "map_unreachable",
                "Map " + std::to_string(m.id) + " (" + m.name + ") cannot be reached from any class start by walking, warps, seams or events",
                ContentCollection::MAPS, m.id, m.id, -1, -1
            });
        }
    }
    std::set<Tile> reportedPockets;
    for (const auto& [mid, m] : maps) {
        for (const auto& e : exits[mid]) {
            auto dit = maps.find(e.toMap);
            if (dit == maps.end() || e.toX < 0 || dit->second.generator.has_value() ||
                !dit->second.isInBounds(e.toX, e.toY) || !isWalkable(dit->second, e.toX, e.toY, obtainable)) continue;
            const Tile landing{dit->second.id, e.toX, e.toY};
            if (!reached.contains(landing) || reportedPockets.contains(landing)) continue;
            const auto pocket = flood(dit->second, e.toX, e.toY, obtainable);
            bool leaves = false;
            for (const auto& x : exits[dit->second.id]) {
                for (const auto& p : pocket) {
                    if (exitUsableFrom(x, Tile{dit->second.id, p.first, p.second}, dit->second)) { leaves = true; break; }
                }
                if (leaves) break;
            }
            bool holdsStart = false;
            for (const auto& st : starts) {
                if (st.mapId == dit->second.id && pocket.contains({st.x, st.y})) { holdsStart = true; break; }
            }
            if (!leaves && !holdsStart) {
                reportedPockets.insert(landing);
                issues.push_back(PlayabilityIssue{
                    PlayabilitySeverity::WARNING, "dead_end",
                    e.kind + " on map " + std::to_string(m.id) + " leads to a pocket of map " + std::to_string(dit->second.id) + " with no way out",
                    ContentCollection::MAPS, dit->second.id, dit->second.id, e.toX, e.toY
                });
            }
        }
    }

    // 3. Unreachable spawns & events
    for (const auto& [mid, m] : maps) {
        if (!reachedMaps.contains(mid) || m.generator.has_value()) continue;
        for (const auto& slot : m.npcSpawns) {
            if (!isNear(reached, mid, slot.spawnX, slot.spawnY)) {
                issues.push_back(PlayabilityIssue{
                    PlayabilitySeverity::WARNING, "spawn_unreachable",
                    "NPC " + std::to_string(slot.npcId) + " (slot " + std::to_string(slot.slotIndex) + ") on map " + std::to_string(mid) + " is unreachable",
                    ContentCollection::MAPS, mid, mid, slot.spawnX, slot.spawnY
                });
            }
        }
        if (auto eit = eventsByMap.find(mid); eit != eventsByMap.end()) {
            for (const auto* ev : eit->second) {
                bool touchOnly = !ev->pages.empty();
                bool tileBound = false;
                for (const auto& p : ev->pages) {
                    if (p.trigger != event::EventTriggerType::PLAYER_TOUCH) touchOnly = false;
                    if (p.trigger == event::EventTriggerType::ACTION_INTERACT || p.trigger == event::EventTriggerType::PLAYER_TOUCH) tileBound = true;
                }
                const bool ok = touchOnly ? reached.contains(Tile{mid, ev->tileX, ev->tileY}) : isNear(reached, mid, ev->tileX, ev->tileY);
                if (tileBound && !ok) {
                    issues.push_back(PlayabilityIssue{
                        PlayabilitySeverity::WARNING, "event_unreachable",
                        "Event " + std::to_string(ev->id) + " (" + ev->name + ") on map " + std::to_string(mid) + " cannot be reached",
                        ContentCollection::EVENTS, ev->id, mid, ev->tileX, ev->tileY
                    });
                }
            }
        }
    }

    // 4. Quests & recipes
    std::set<int> npcsSomewhere;
    std::set<int> resourcesSomewhere;
    for (const auto& [mid, m] : maps) {
        if (!reachedMaps.contains(mid)) continue;
        for (const auto& s : m.npcSpawns) {
            if (m.generator.has_value() || isNear(reached, mid, s.spawnX, s.spawnY)) npcsSomewhere.insert(s.npcId);
        }
        if (m.generator.has_value()) {
            const auto& g = *m.generator;
            for (const auto& x : g.monsters) npcsSomewhere.insert(x.npcId);
            for (const auto& x : g.features) npcsSomewhere.insert(x.npcId);
            if (g.bossNpcId > 0) npcsSomewhere.insert(g.bossNpcId);
            if (g.shrine.has_value()) npcsSomewhere.insert(g.shrine->featureNpcId);
            for (const auto& th : g.themes) {
                if (th.monsters.has_value()) for (const auto& x : *th.monsters) npcsSomewhere.insert(x.npcId);
                if (th.features.has_value()) for (const auto& x : *th.features) npcsSomewhere.insert(x.npcId);
                if (th.bossNpcId.has_value() && *th.bossNpcId > 0) npcsSomewhere.insert(*th.bossNpcId);
            }
        }
        for (int y = 0; y < m.height; ++y) {
            for (int x = 0; x < m.width; ++x) {
                const auto* cell = m.getCell(x, y);
                if (!cell) continue;
                if (const auto* rn = findAttr<map::tile_attr::ResourceNode>(*cell)) {
                    if (isNear(reached, mid, x, y)) resourcesSomewhere.insert(rn->resourceId);
                }
            }
        }
    }
    for (const auto& [qid, q] : catalog.quests) {
        for (size_t i = 0; i < q.objectives.size(); ++i) {
            const auto& o = q.objectives[i];
            std::string prob;
            switch (o.type) {
                case event::QuestObjectiveType::KILL_NPC:
                case event::QuestObjectiveType::TALK_TO_NPC:
                    if (!npcsSomewhere.contains(o.targetId)) prob = "NPC " + std::to_string(o.targetId) + " is not placed anywhere a player can reach";
                    break;
                case event::QuestObjectiveType::COLLECT_ITEM:
                    if (!obtainable.contains(o.targetId)) prob = "item " + std::to_string(o.targetId) + " has no source";
                    break;
                case event::QuestObjectiveType::VISIT_MAP:
                    if (!reachedMaps.contains(o.targetId)) prob = "map " + std::to_string(o.targetId) + " cannot be reached";
                    break;
                case event::QuestObjectiveType::HARVEST_RESOURCE:
                    if (!resourcesSomewhere.contains(o.targetId)) prob = "resource " + std::to_string(o.targetId) + " is not on any reachable tile";
                    break;
                case event::QuestObjectiveType::CRAFT_RECIPE:
                    if (auto rit = catalog.recipes.find(o.targetId); rit != catalog.recipes.end()) {
                        for (const auto& ing : rit->second.ingredients) {
                            if (!obtainable.contains(ing.itemId)) {
                                prob = "recipe " + std::to_string(o.targetId) + " needs item " + std::to_string(ing.itemId) + ", which has no source";
                                break;
                            }
                        }
                    }
                    break;
            }
            if (!prob.empty()) {
                issues.push_back(PlayabilityIssue{
                    PlayabilitySeverity::WARNING, "quest_target_unreachable",
                    "Quest " + std::to_string(q.id) + " (" + q.name + ") objective " + std::to_string(i + 1) + ": " + prob,
                    ContentCollection::QUESTS, qid, 0, -1, -1
                });
            }
        }
    }
    for (const auto& [rid, r] : catalog.recipes) {
        for (const auto& ing : r.ingredients) {
            if (!obtainable.contains(ing.itemId) && catalog.items.contains(ing.itemId)) {
                issues.push_back(PlayabilityIssue{
                    PlayabilitySeverity::WARNING, "recipe_unobtainable",
                    "Recipe " + std::to_string(r.id) + " (" + r.name + ") needs item " + std::to_string(ing.itemId) + ", which has no source",
                    ContentCollection::RECIPES, rid, 0, -1, -1
                });
                break;
            }
        }
    }

    // 5. Seams
    for (const auto& [mid, m] : maps) { (void)mid; seamIssues(m, maps, obtainable, issues); }

    // 6. Monster density and level jumps
    int totalWalkable = 0;
    for (const auto& [mid, m] : maps) {
        if (m.generator.has_value()) continue;
        int openCount = 0;
        for (int y = 0; y < m.height; ++y) {
            for (int x = 0; x < m.width; ++x) if (isWalkable(m, x, y, obtainable)) ++openCount;
        }
        totalWalkable += openCount;
        std::vector<const content::NpcDefinition*> hostiles;
        for (const auto& sp : m.npcSpawns) {
            if (auto nit = catalog.npcs.find(sp.npcId); nit != catalog.npcs.end() &&
                nit->second.behavior == content::NpcBehavior::ATTACK_ON_SIGHT) {
                hostiles.push_back(&nit->second);
            }
        }
        if (hostiles.empty()) continue;
        if (openCount > 0 && static_cast<int64_t>(hostiles.size()) * 100LL > static_cast<int64_t>(options.maxHostilesPer100Tiles) * openCount) {
            issues.push_back(PlayabilityIssue{
                PlayabilitySeverity::WARNING, "spawn_density",
                "Map " + std::to_string(m.id) + " (" + m.name + ") has " + std::to_string(hostiles.size()) + " hostile spawns on " + std::to_string(openCount) + " open tiles",
                ContentCollection::MAPS, mid, mid, -1, -1
            });
        }
        if (auto pit = parentMap.find(mid); pit != parentMap.end()) {
            const auto& parent = maps.at(pit->second);
            int before = -1;
            for (const auto& sp : parent.npcSpawns) {
                if (auto nit = catalog.npcs.find(sp.npcId); nit != catalog.npcs.end() &&
                    nit->second.behavior == content::NpcBehavior::ATTACK_ON_SIGHT) {
                    before = std::max(before, nit->second.level);
                }
            }
            if (before >= 0) {
                int weakest = INT_MAX;
                for (const auto* h : hostiles) weakest = std::min(weakest, h->level);
                if (weakest - before > options.maxLevelJump) {
                    issues.push_back(PlayabilityIssue{
                        PlayabilitySeverity::WARNING, "spawn_level_jump",
                        "Map " + std::to_string(m.id) + " (" + m.name + "): weakest hostile level " + std::to_string(weakest) + " vs parent " + std::to_string(before),
                        ContentCollection::MAPS, mid, mid, -1, -1
                    });
                }
            }
        }
    }

    // 7. Choke points
    int chokeCount = 0;
    if (options.reportChokePoints) {
        for (const auto& [mid, m] : maps) {
            if (m.generator.has_value() || !reachedMaps.contains(mid)) continue;
            std::set<std::pair<int, int>> important;
            for (const auto& e : exits[mid]) if (e.fromX >= 0 && isWalkable(m, e.fromX, e.fromY, obtainable)) important.insert({e.fromX, e.fromY});
            for (const auto& st : starts) if (st.mapId == mid && isWalkable(m, st.x, st.y, obtainable)) important.insert({st.x, st.y});
            for (const auto& [oid, oexits] : exits) {
                (void)oid;
                for (const auto& e : oexits) {
                    if (e.toMap == mid && e.toX >= 0 && isWalkable(m, e.toX, e.toY, obtainable)) important.insert({e.toX, e.toY});
                }
            }
            const auto pts = findChokePoints(m, important, obtainable);
            chokeCount += static_cast<int>(pts.size());
            const size_t limit = std::min(pts.size(), static_cast<size_t>(std::max(0, options.maxChokePointsPerMap)));
            for (size_t i = 0; i < limit; ++i) {
                issues.push_back(PlayabilityIssue{
                    PlayabilitySeverity::INFO, "choke_point",
                    "Map " + std::to_string(m.id) + " (" + m.name + "): blocking tile (" + std::to_string(pts[i].first) + "," + std::to_string(pts[i].second) + ") would cut one entrance or exit off from another",
                    ContentCollection::MAPS, mid, mid, pts[i].first, pts[i].second
                });
            }
        }
    }

    std::sort(issues.begin(), issues.end(), [](const PlayabilityIssue& a, const PlayabilityIssue& b) {
        return std::make_tuple(static_cast<int>(a.severity), a.code, static_cast<int>(a.collection), a.id, a.mapId, a.y, a.x) <
               std::make_tuple(static_cast<int>(b.severity), b.code, static_cast<int>(b.collection), b.id, b.mapId, b.y, b.x);
    });

    int reachedTiles = 0;
    for (const auto& t : reached) if (t.x >= 0) ++reachedTiles;
    bool ok = true;
    for (const auto& i : issues) if (i.severity == PlayabilitySeverity::ERROR) { ok = false; break; }

    return PlayabilityReport{
        ok,
        PlayabilityStats{
            static_cast<int>(maps.size()),
            static_cast<int>(reachedMaps.size()),
            totalWalkable,
            reachedTiles,
            static_cast<int>(obtainable.size()),
            chokeCount
        },
        std::move(issues)
    };
}

} // namespace morgana::domain::validation
