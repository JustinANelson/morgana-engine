#include "morgana/domain/map/MapPatch.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <string_view>
#include <type_traits>

namespace morgana::domain::map {

const char* MapPatchOp::typeName() const noexcept {
    return std::visit([](const auto& op) noexcept -> const char* {
        using O = std::decay_t<decltype(op)>;
        return O::kType;
    }, data);
}

int MapPatchOp::mapId() const noexcept {
    return std::visit([](const auto& op) noexcept -> int {
        using O = std::decay_t<decltype(op)>;
        if constexpr (std::is_same_v<O, patch_op::ReplaceMap>) {
            return op.map.id;
        } else {
            return op.mapId;
        }
    }, data);
}

namespace {

std::string trimStr(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

MapCell setMainAttr(const MapCell& c, const TileAttribute& a) {
    MapCell out = c;
    out.attribute = a;
    out.extraAttributes.clear();
    for (const auto& extra : c.extraAttributes) {
        if (extra.typeIndex() != a.typeIndex() && !extra.is<tile_attr::None>()) {
            out.extraAttributes.push_back(extra);
        }
    }
    return out;
}

MapCell withoutBlocked(const MapCell& c) {
    std::vector<TileAttribute> remaining;
    for (const auto& a : c.attributes()) {
        if (!a.is<tile_attr::Blocked>()) remaining.push_back(a);
    }
    MapCell out;
    out.layers = c.layers;
    if (remaining.empty()) {
        out.attribute = tile_attr::None{};
    } else {
        out.attribute = remaining.front();
        out.extraAttributes.assign(remaining.begin() + 1, remaining.end());
    }
    return out;
}

} // namespace

MapPatchResult MapPatcher::apply(const std::map<int, MapDefinition>& maps, const MapPatch& patch) {
    std::map<int, MapDefinition> work;
    std::map<int, std::set<int>> touched;
    std::vector<std::string> problems;

    auto findMap = [&](int id) -> const MapDefinition* {
        auto wit = work.find(id);
        if (wit != work.end()) return &wit->second;
        auto mit = maps.find(id);
        return mit == maps.end() ? nullptr : &mit->second;
    };

    auto updateCell = [&](int mapId, int x, int y, auto&& fn) {
        const MapDefinition* base = findMap(mapId);
        if (!base || !base->isInBounds(x, y)) return;
        const int i = base->cellIndex(x, y);
        const MapCell before = base->cells[static_cast<size_t>(i)];
        const MapCell after = fn(before);
        if (after == before) return;
        auto wit = work.find(mapId);
        if (wit == work.end()) wit = work.emplace(mapId, *base).first;
        wit->second.cells[static_cast<size_t>(i)] = after;
        touched[mapId].insert(i);
    };

    auto applyRect = [&](int mapId, int x, int y, int w, int h, auto&& fn) {
        const MapDefinition* base = findMap(mapId);
        if (!base) return;
        const int x0 = std::max(0, x);
        const int y0 = std::max(0, y);
        const int x1 = std::min(base->width, x + std::max(0, w));
        const int y1 = std::min(base->height, y + std::max(0, h));
        for (int yy = y0; yy < y1; ++yy) {
            for (int xx = x0; xx < x1; ++xx) {
                updateCell(mapId, xx, yy, fn);
            }
        }
    };

    auto replaceWhole = [&](const MapDefinition& next) {
        const MapDefinition* cur = findMap(next.id);
        if (cur && *cur == next) return;
        work[next.id] = next;
        touched[next.id];
    };

    for (size_t idx = 0; idx < patch.ops.size(); ++idx) {
        const auto& op = patch.ops[idx];
        const std::string step = "step " + std::to_string(idx + 1) + " (" + op.typeName() + ")";

        if (const auto* rep = std::get_if<patch_op::ReplaceMap>(&op.data)) {
            if (!findMap(rep->map.id)) {
                work[rep->map.id] = rep->map;
                touched[rep->map.id];
            } else {
                replaceWhole(rep->map);
            }
            continue;
        }

        const int mapId = op.mapId();
        const MapDefinition* m = findMap(mapId);
        if (!m) {
            problems.push_back(step + ": map " + std::to_string(mapId) + " does not exist");
            continue;
        }

        std::visit([&](const auto& o) {
            using O = std::decay_t<decltype(o)>;
            if constexpr (std::is_same_v<O, patch_op::Paint>) {
                applyRect(o.mapId, o.x, o.y, o.w, o.h, [&](const MapCell& c) {
                    MapCell n = c;
                    n.layers[o.layer] = o.tile;
                    return n;
                });
            } else if constexpr (std::is_same_v<O, patch_op::Erase>) {
                applyRect(o.mapId, o.x, o.y, o.w, o.h, [&](const MapCell& c) {
                    MapCell n = c;
                    if (o.layers.empty()) {
                        n.layers.clear();
                    } else {
                        for (MapLayer l : o.layers) n.layers.erase(l);
                    }
                    return n;
                });
            } else if constexpr (std::is_same_v<O, patch_op::SetAttribute>) {
                applyRect(o.mapId, o.x, o.y, o.w, o.h, [&](const MapCell& c) {
                    return setMainAttr(c, o.attribute);
                });
            } else if constexpr (std::is_same_v<O, patch_op::ClearAttributes>) {
                applyRect(o.mapId, o.x, o.y, o.w, o.h, [&](const MapCell& c) {
                    MapCell n = c;
                    n.attribute = tile_attr::None{};
                    n.extraAttributes.clear();
                    return n;
                });
            } else if constexpr (std::is_same_v<O, patch_op::CarvePath>) {
                std::vector<std::pair<int, int>> pts;
                for (const auto& p : o.points) {
                    if (p.size() >= 2) pts.emplace_back(p[0], p[1]);
                }
                if (pts.empty()) {
                    problems.push_back(step + ": a path needs at least one [x, y] point");
                    return;
                }
                const int width = std::max(1, o.width);
                const int half = width / 2;
                const int extra = (width % 2 == 0) ? (half - 1) : half;
                auto stamp = [&](int cx, int cy) {
                    applyRect(o.mapId, cx - half, cy - half, half + extra + 1, half + extra + 1, [&](const MapCell& c) {
                        MapCell n = c;
                        if (o.tile.has_value()) n.layers[o.layer] = *o.tile;
                        if (o.clearBlocked && n.isBlocked()) n = withoutBlocked(n);
                        return n;
                    });
                };
                int x = pts[0].first;
                int y = pts[0].second;
                stamp(x, y);
                for (size_t i = 1; i < pts.size(); ++i) {
                    while (x != pts[i].first) {
                        x += (pts[i].first > x) ? 1 : -1;
                        stamp(x, y);
                    }
                    while (y != pts[i].second) {
                        y += (pts[i].second > y) ? 1 : -1;
                        stamp(x, y);
                    }
                }
            } else if constexpr (std::is_same_v<O, patch_op::PlaceNpc>) {
                const MapDefinition* cur = findMap(o.mapId);
                if (!cur->isInBounds(o.x, o.y)) {
                    problems.push_back(step + ": (" + std::to_string(o.x) + "," + std::to_string(o.y) + ") is outside map " + std::to_string(o.mapId));
                    return;
                }
                int maxSlot = -1;
                for (const auto& s : cur->npcSpawns) maxSlot = std::max(maxSlot, s.slotIndex);
                MapDefinition next = *cur;
                next.npcSpawns.push_back(MapNpcSpawnSlot{maxSlot + 1, o.npcId, o.x, o.y, o.respawnTicks});
                replaceWhole(next);
            } else if constexpr (std::is_same_v<O, patch_op::RemoveNpc>) {
                const MapDefinition* cur = findMap(o.mapId);
                auto it = std::find_if(cur->npcSpawns.begin(), cur->npcSpawns.end(),
                                       [&](const MapNpcSpawnSlot& s) { return s.slotIndex == o.slotIndex; });
                if (it == cur->npcSpawns.end()) {
                    problems.push_back(step + ": map " + std::to_string(o.mapId) + " has no spawn slot " + std::to_string(o.slotIndex));
                    return;
                }
                MapDefinition next = *cur;
                next.npcSpawns.erase(next.npcSpawns.begin() + (it - cur->npcSpawns.begin()));
                replaceWhole(next);
            } else if constexpr (std::is_same_v<O, patch_op::PutRegion>) {
                const MapDefinition* cur = findMap(o.mapId);
                MapDefinition next = *cur;
                auto it = std::find_if(next.regions.begin(), next.regions.end(),
                                       [&](const MapRegion& r) { return r.id == o.region.id; });
                if (it == next.regions.end()) next.regions.push_back(o.region);
                else *it = o.region;
                replaceWhole(next);
            } else if constexpr (std::is_same_v<O, patch_op::RemoveRegion>) {
                const MapDefinition* cur = findMap(o.mapId);
                auto it = std::find_if(cur->regions.begin(), cur->regions.end(),
                                       [&](const MapRegion& r) { return r.id == o.regionId; });
                if (it == cur->regions.end()) {
                    problems.push_back(step + ": map " + std::to_string(o.mapId) + " has no region '" + o.regionId + "'");
                    return;
                }
                MapDefinition next = *cur;
                next.regions.erase(next.regions.begin() + (it - cur->regions.begin()));
                replaceWhole(next);
            } else if constexpr (std::is_same_v<O, patch_op::LinkWarps>) {
                const MapDefinition* src = findMap(o.mapId);
                const MapDefinition* dest = findMap(o.toMapId);
                if (!dest) {
                    problems.push_back(step + ": map " + std::to_string(o.toMapId) + " does not exist");
                    return;
                }
                if (!src->isInBounds(o.x, o.y) || !dest->isInBounds(o.toX, o.toY)) {
                    problems.push_back(step + ": a warp tile is outside its map");
                    return;
                }
                const int destId = dest->id;
                const int srcId = src->id;
                updateCell(srcId, o.x, o.y, [&](const MapCell& c) {
                    return setMainAttr(c, tile_attr::Warp{destId, o.toX + o.arriveDx, o.toY + o.arriveDy});
                });
                if (!o.oneWay) {
                    updateCell(destId, o.toX, o.toY, [&](const MapCell& c) {
                        return setMainAttr(c, tile_attr::Warp{srcId, o.x + o.arriveDx, o.y + o.arriveDy});
                    });
                }
            }
        }, op.data);
    }

    MapPatchResult res;
    res.problems = std::move(problems);
    for (auto& [id, nextMap] : work) {
        auto origIt = maps.find(id);
        if (origIt != maps.end() && origIt->second == nextMap) continue;
        res.changed.emplace(id, std::move(nextMap));
    }
    for (const auto& [id, changedMap] : res.changed) {
        auto tit = touched.find(id);
        if (tit == touched.end() || tit->second.empty()) {
            res.bounds.push_back(MapPatchBounds{id, 0, 0, changedMap.width - 1, changedMap.height - 1, 0});
        } else {
            int minX = changedMap.width, minY = changedMap.height, maxX = -1, maxY = -1;
            for (int cellIdx : tit->second) {
                const int x = cellIdx % changedMap.width;
                const int y = cellIdx / changedMap.width;
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
            res.bounds.push_back(MapPatchBounds{id, minX, minY, maxX, maxY, static_cast<int>(tit->second.size())});
        }
        auto origIt = maps.find(id);
        if (origIt != maps.end()) {
            res.undo.ops.push_back(patch_op::ReplaceMap{origIt->second});
        }
    }
    res.undo.description = trimStr("undo: " + patch.description);
    return res;
}

} // namespace morgana::domain::map

namespace morgana::domain::schema {

namespace {

template <typename Op>
Json serializePatchOp(const Op& value) {
    Json obj = Json::object();
    obj[map::MapPatchOp::kDiscriminator] = Op::kType;
    detail::forEachField(Op::schemaFields(), [&](const auto& f) {
        obj[f.name] = toJson(value.*(f.ptr));
    });
    return obj;
}

template <typename Op>
bool tryDeserializePatchOp(std::string_view type, const Json& j, map::MapPatchOp& out) {
    if (type != Op::kType) return false;
    Op op{};
    detail::forEachField(Op::schemaFields(), [&](const auto& f) {
        auto it = j.find(f.name);
        if (it != j.end()) {
            using FieldType = std::decay_t<decltype(op.*(f.ptr))>;
            op.*(f.ptr) = fromJson<FieldType>(*it);
        }
    });
    out.data = std::move(op);
    return true;
}

template <typename Op>
void appendPatchOpSchema(Json& oneOf, Json& defs) {
    Json def = Json::object();
    def["type"] = "object";
    Json props = Json::object();
    props[map::MapPatchOp::kDiscriminator] = Json{{"const", Op::kType}};
    detail::forEachField(Op::schemaFields(), [&](const auto& f) {
        using FieldType = std::decay_t<decltype(std::declval<Op>().*(f.ptr))>;
        Json prop;
        emitSchemaType(static_cast<const FieldType*>(nullptr), prop, defs);
        props[f.name] = std::move(prop);
    });
    def["properties"] = std::move(props);
    def["required"] = Json::array({map::MapPatchOp::kDiscriminator});
    def["additionalProperties"] = false;
    oneOf.push_back(std::move(def));
}

template <typename Variant, size_t... Is>
map::MapPatchOp deserializePatchVariant(std::string_view type, const Json& j, std::index_sequence<Is...>) {
    map::MapPatchOp out;
    const bool matched = (tryDeserializePatchOp<std::variant_alternative_t<Is, Variant>>(type, j, out) || ...);
    if (!matched) throw std::runtime_error("Unknown MapPatchOp _type: " + std::string(type));
    return out;
}

template <typename Variant, size_t... Is>
void emitPatchVariantSchemas(Json& oneOf, Json& defs, std::index_sequence<Is...>) {
    (appendPatchOpSchema<std::variant_alternative_t<Is, Variant>>(oneOf, defs), ...);
}

} // namespace

Json CustomJsonTraits<map::MapPatchOp>::toJson(const map::MapPatchOp& value) {
    return std::visit([](const auto& op) { return serializePatchOp(op); }, value.data);
}

map::MapPatchOp CustomJsonTraits<map::MapPatchOp>::fromJson(const Json& j) {
    if (!j.is_object()) throw std::runtime_error("Expected object for MapPatchOp");
    auto it = j.find(map::MapPatchOp::kDiscriminator);
    if (it == j.end() || !it->is_string()) it = j.find("pkt");
    if (it == j.end() || !it->is_string()) it = j.find("type");
    if (it == j.end() || !it->is_string()) {
        throw std::runtime_error("Missing or non-string MapPatchOp _type discriminator");
    }
    using V = map::MapPatchOpVariant;
    return deserializePatchVariant<V>(it->get<std::string>(), j, std::make_index_sequence<std::variant_size_v<V>>{});
}

void CustomJsonTraits<map::MapPatchOp>::emitSchema(Json& out, Json& defs) {
    const std::string name = map::MapPatchOp::schemaDefName();
    if (!defs.contains(name)) {
        defs[name] = Json::object();
        Json oneOf = Json::array();
        using V = map::MapPatchOpVariant;
        emitPatchVariantSchemas<V>(oneOf, defs, std::make_index_sequence<std::variant_size_v<V>>{});
        defs[name] = Json{{"oneOf", std::move(oneOf)}};
    }
    out = Json{{"$ref", std::string("#/$defs/") + name}};
}

} // namespace morgana::domain::schema
