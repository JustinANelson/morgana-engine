#include "morgana/domain/script/ScriptTiles.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <stdexcept>
#include <type_traits>
#include <variant>

namespace morgana::domain::script {

namespace {

std::string toLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

std::string_view vitalTypeName(map::VitalType v) noexcept {
    switch (v) {
        case map::VitalType::HP: return "HP";
        case map::VitalType::MP: return "MP";
        case map::VitalType::SP: return "SP";
    }
    return "HP";
}

std::optional<spatial::Direction> parseDirectionOpt(std::string_view raw) noexcept {
    const std::string low = toLowerAscii(raw);
    if (low == "up") return spatial::Direction::UP;
    if (low == "down") return spatial::Direction::DOWN;
    if (low == "left") return spatial::Direction::LEFT;
    if (low == "right") return spatial::Direction::RIGHT;
    if (low == "up_left") return spatial::Direction::UP_LEFT;
    if (low == "up_right") return spatial::Direction::UP_RIGHT;
    if (low == "down_left") return spatial::Direction::DOWN_LEFT;
    if (low == "down_right") return spatial::Direction::DOWN_RIGHT;
    return std::nullopt;
}

std::optional<map::VitalType> parseVitalTypeOpt(std::string_view raw) noexcept {
    const std::string low = toLowerAscii(raw);
    if (low == "hp") return map::VitalType::HP;
    if (low == "mp") return map::VitalType::MP;
    if (low == "sp") return map::VitalType::SP;
    return std::nullopt;
}

} // namespace

ScriptTileSnapshot ScriptTileSnapshot::of(
    int mapId,
    int x,
    int y,
    const map::MapCell& cell,
    bool edited,
    const std::function<std::optional<map::ResolvedTileProperties>(const map::TilePlacement&)>& propertiesOf
) {
    std::set<std::string> tags;
    std::string material;
    bool blocks = false;

    std::vector<map::MapLayer> layersOrdered;
    layersOrdered.reserve(cell.layers.size());
    for (const auto& [layer, _] : cell.layers) layersOrdered.push_back(layer);
    std::sort(layersOrdered.begin(), layersOrdered.end(), [](map::MapLayer a, map::MapLayer b) {
        return map::mapLayerRenderOrder(a) > map::mapLayerRenderOrder(b);
    });

    for (map::MapLayer layer : layersOrdered) {
        auto it = cell.layers.find(layer);
        if (it == cell.layers.end()) continue;
        const auto props = propertiesOf(it->second);
        if (!props.has_value()) continue;
        tags.insert(props->tags.begin(), props->tags.end());
        if (material.empty() && !props->material.empty()) material = props->material;
        if (props->blocks) blocks = true;
    }

    return ScriptTileSnapshot{
        mapId, x, y, cell.layers, cell.attribute, std::move(tags),
        std::move(material), blocks, edited, cell.extraAttributes
    };
}

bool ScriptTileAttributes::isNotSettable(std::string_view type) noexcept {
    return type == "item_spawn" || type == "resource_node";
}

std::string_view ScriptTileAttributes::typeOf(const map::TileAttribute& attribute) noexcept {
    return std::visit([](const auto& a) noexcept -> std::string_view {
        return std::decay_t<decltype(a)>::kType;
    }, attribute.data);
}

nlohmann::json ScriptTileAttributes::toTree(const map::TileAttribute& attribute) {
    nlohmann::json obj = nlohmann::json::object();
    obj["type"] = std::string(typeOf(attribute));
    std::visit([&](const auto& a) {
        using T = std::decay_t<decltype(a)>;
        if constexpr (std::is_same_v<T, map::tile_attr::DirectionalBlock>) {
            obj["blockUp"] = a.blockUp;
            obj["blockDown"] = a.blockDown;
            obj["blockLeft"] = a.blockLeft;
            obj["blockRight"] = a.blockRight;
        } else if constexpr (std::is_same_v<T, map::tile_attr::Warp>) {
            obj["targetMapId"] = a.targetMapId;
            obj["targetX"] = a.targetX;
            obj["targetY"] = a.targetY;
            if (a.targetDirection.has_value()) {
                obj["targetDirection"] = std::string(spatial::directionName(*a.targetDirection));
            }
        } else if constexpr (std::is_same_v<T, map::tile_attr::ItemSpawn>) {
            obj["itemId"] = a.itemId;
            obj["amount"] = a.amount;
            obj["respawnTicks"] = a.respawnTicks;
        } else if constexpr (std::is_same_v<T, map::tile_attr::KeyDoor>) {
            obj["keyItemId"] = a.keyItemId;
            obj["consumeKey"] = a.consumeKey;
            obj["unlockDurationTicks"] = a.unlockDurationTicks;
        } else if constexpr (std::is_same_v<T, map::tile_attr::ResourceNode>) {
            obj["resourceId"] = a.resourceId;
        } else if constexpr (std::is_same_v<T, map::tile_attr::ShopTile>) {
            obj["shopId"] = a.shopId;
        } else if constexpr (std::is_same_v<T, map::tile_attr::HealTrap>) {
            obj["vitalType"] = std::string(vitalTypeName(a.vitalType));
            obj["amount"] = a.amount;
            obj["isTrapDamage"] = a.isTrapDamage;
            obj["intervalTicks"] = a.intervalTicks;
            obj["animationId"] = a.animationId;
        } else if constexpr (std::is_same_v<T, map::tile_attr::Slide>) {
            obj["direction"] = std::string(spatial::directionName(a.direction));
        } else if constexpr (std::is_same_v<T, map::tile_attr::LightSource>) {
            obj["radiusPixels"] = static_cast<double>(a.radiusPixels);
            obj["colorHex"] = a.colorHex;
            obj["intensity"] = static_cast<double>(a.intensity);
            obj["flicker"] = a.flicker;
        } else if constexpr (std::is_same_v<T, map::tile_attr::SoundEmitter>) {
            obj["soundId"] = a.soundId;
            obj["radiusTiles"] = a.radiusTiles;
            obj["intervalTicks"] = a.intervalTicks;
        } else if constexpr (std::is_same_v<T, map::tile_attr::ZGateway>) {
            obj["targetZ"] = a.targetZ;
            if (a.direction.has_value()) {
                obj["direction"] = std::string(spatial::directionName(*a.direction));
            }
        } else if constexpr (std::is_same_v<T, map::tile_attr::ZBlock>) {
            obj["zLevel"] = a.zLevel;
        } else if constexpr (std::is_same_v<T, map::tile_attr::TallGrass>) {
            obj["colorHex"] = a.colorHex;
            obj["tipColorHex"] = a.tipColorHex;
            obj["swayStrength"] = static_cast<double>(a.swayStrength);
            obj["rustleSoundId"] = a.rustleSoundId;
        } else if constexpr (std::is_same_v<T, map::tile_attr::ShallowWater>) {
            obj["colorHex"] = a.colorHex;
            obj["foamColorHex"] = a.foamColorHex;
            obj["rippleStrength"] = static_cast<double>(a.rippleStrength);
            obj["splashSoundId"] = a.splashSoundId;
        }
    }, attribute.data);
    return obj;
}

map::TileAttribute ScriptTileAttributes::fromTree(const nlohmann::json& tree) {
    if (tree.is_null()) return map::TileAttribute{map::tile_attr::None{}};
    nlohmann::json fields;
    if (tree.is_string()) {
        fields = nlohmann::json{{"type", tree.get<std::string>()}};
    } else if (tree.is_object()) {
        fields = tree;
    } else {
        throw std::invalid_argument("a tile attribute is a name such as \"blocked\" or a table with a type");
    }

    std::string type;
    if (fields.contains("type") && !fields["type"].is_null()) {
        type = toLowerAscii(fields["type"].is_string() ? fields["type"].get<std::string>() : fields["type"].dump());
    } else if (fields.contains("_type") && !fields["_type"].is_null()) {
        type = toLowerAscii(fields["_type"].is_string() ? fields["_type"].get<std::string>() : fields["_type"].dump());
    } else {
        throw std::invalid_argument("a tile attribute table needs a type, such as type = \"warp\"");
    }

    auto getInt = [&](const char* name, std::optional<int> def = std::nullopt) -> int {
        auto it = fields.find(name);
        if (it == fields.end() || it->is_null()) {
            if (def.has_value()) return *def;
            throw std::invalid_argument(type + " needs " + name);
        }
        if (!it->is_number()) throw std::invalid_argument(type + ": " + name + " must be a number");
        return it->get<int>();
    };
    auto getBool = [&](const char* name, bool def) -> bool {
        auto it = fields.find(name);
        if (it == fields.end() || it->is_null()) return def;
        if (!it->is_boolean()) throw std::invalid_argument(type + ": " + name + " must be true or false");
        return it->get<bool>();
    };
    auto getFloat = [&](const char* name, float def) -> float {
        auto it = fields.find(name);
        if (it == fields.end() || it->is_null()) return def;
        if (!it->is_number()) throw std::invalid_argument(type + ": " + name + " must be a number");
        return it->get<float>();
    };
    auto getStr = [&](const char* name, std::optional<std::string> def = std::nullopt) -> std::string {
        auto it = fields.find(name);
        if (it == fields.end() || it->is_null()) {
            if (def.has_value()) return *def;
            throw std::invalid_argument(type + " needs " + name);
        }
        return it->is_string() ? it->get<std::string>() : it->dump();
    };
    auto getDir = [&](const char* name, bool required) -> std::optional<spatial::Direction> {
        auto it = fields.find(name);
        if (it == fields.end() || it->is_null()) {
            if (required) throw std::invalid_argument(type + " needs " + name);
            return std::nullopt;
        }
        const std::string raw = it->is_string() ? it->get<std::string>() : it->dump();
        const auto d = parseDirectionOpt(raw);
        if (!d.has_value()) {
            throw std::invalid_argument(type + ": " + name + " must be a valid direction");
        }
        return d;
    };

    if (type == "none") return map::tile_attr::None{};
    if (type == "blocked") return map::tile_attr::Blocked{};
    if (type == "npc_avoid") return map::tile_attr::NpcAvoid{};
    if (type == "bank") return map::tile_attr::BankTile{};
    if (type == "grapple_anchor") return map::tile_attr::GrappleAnchor{};
    if (type == "one_way_platform") return map::tile_attr::OneWayPlatform{};
    if (type == "ladder") return map::tile_attr::Ladder{};
    if (type == "dir_block") {
        return map::tile_attr::DirectionalBlock{
            getBool("blockUp", false), getBool("blockDown", false),
            getBool("blockLeft", false), getBool("blockRight", false)
        };
    }
    if (type == "warp") {
        return map::tile_attr::Warp{
            getInt("targetMapId"), getInt("targetX"), getInt("targetY"),
            getDir("targetDirection", false)
        };
    }
    if (type == "item_spawn") {
        return map::tile_attr::ItemSpawn{getInt("itemId"), getInt("amount", 1), getInt("respawnTicks", 200)};
    }
    if (type == "key_door") {
        return map::tile_attr::KeyDoor{
            getInt("keyItemId"), getBool("consumeKey", false), getInt("unlockDurationTicks", 100)
        };
    }
    if (type == "resource_node") return map::tile_attr::ResourceNode{getInt("resourceId")};
    if (type == "shop") return map::tile_attr::ShopTile{getInt("shopId")};
    if (type == "heal_trap") {
        const std::string vitalRaw = getStr("vitalType", std::string("HP"));
        const auto vital = parseVitalTypeOpt(vitalRaw);
        if (!vital.has_value()) {
            throw std::invalid_argument("heal_trap: vitalType must be one of HP, MP, SP");
        }
        return map::tile_attr::HealTrap{
            *vital, getInt("amount", 10), getBool("isTrapDamage", false),
            getInt("intervalTicks", 20), getInt("animationId", 0)
        };
    }
    if (type == "slide") return map::tile_attr::Slide{*getDir("direction", true)};
    if (type == "light_source") {
        return map::tile_attr::LightSource{
            getFloat("radiusPixels", 128.0f), getStr("colorHex", std::string("#FFAA44")),
            getFloat("intensity", 0.85f), getBool("flicker", true)
        };
    }
    if (type == "sound_emitter") {
        return map::tile_attr::SoundEmitter{getStr("soundId"), getInt("radiusTiles", 8), getInt("intervalTicks", 60)};
    }
    if (type == "z_gateway") return map::tile_attr::ZGateway{getInt("targetZ", 1), getDir("direction", false)};
    if (type == "z_block") return map::tile_attr::ZBlock{getInt("zLevel", 0)};
    if (type == "tall_grass") {
        return map::tile_attr::TallGrass{
            getStr("colorHex", std::string("#3E8E41")), getStr("tipColorHex", std::string("#74C365")),
            getFloat("swayStrength", 1.0f), getStr("rustleSoundId", std::string(""))
        };
    }
    if (type == "shallow_water") {
        return map::tile_attr::ShallowWater{
            getStr("colorHex", std::string("#3A8EC2")), getStr("foamColorHex", std::string("#BCE8FF")),
            getFloat("rippleStrength", 1.0f), getStr("splashSoundId", std::string(""))
        };
    }
    throw std::invalid_argument("unknown tile attribute type '" + type + "'");
}

std::optional<std::vector<spatial::TileCoord>> ScriptTileQueries::findPath(
    const map::MapDefinition& map,
    int fromX,
    int fromY,
    int toX,
    int toY,
    int maxNodes,
    const std::function<bool(const spatial::TileCoord&, const spatial::TileCoord&, spatial::Direction)>& canStep
) {
    if (!map.isInBounds(fromX, fromY) || !map.isInBounds(toX, toY)) return std::nullopt;
    if (fromX == toX && fromY == toY) return std::vector<spatial::TileCoord>{};

    const int limit = std::clamp(maxNodes, 1, kMaxPathNodes);
    const int start = map.cellIndex(fromX, fromY);
    const int goal = map.cellIndex(toX, toY);
    std::vector<int> cameFrom(static_cast<size_t>(map.width * map.height), -1);
    cameFrom[static_cast<size_t>(start)] = start;
    std::deque<int> queue;
    queue.push_back(start);

    constexpr std::array<spatial::Direction, 4> kSteps = {
        spatial::Direction::UP, spatial::Direction::DOWN,
        spatial::Direction::LEFT, spatial::Direction::RIGHT
    };

    int searched = 0;
    while (!queue.empty()) {
        const int current = queue.front();
        queue.pop_front();
        if (current == goal) break;
        if (++searched > limit) return std::nullopt;
        const spatial::TileCoord here{current % map.width, current / map.width};
        for (spatial::Direction dir : kSteps) {
            const spatial::TileCoord next = here.step(dir);
            if (!map.isInBounds(next)) continue;
            const int idx = map.cellIndex(next.x, next.y);
            if (cameFrom[static_cast<size_t>(idx)] != -1 || !canStep(here, next, dir)) continue;
            cameFrom[static_cast<size_t>(idx)] = current;
            queue.push_back(idx);
        }
    }

    if (cameFrom[static_cast<size_t>(goal)] == -1) return std::nullopt;
    std::vector<spatial::TileCoord> path;
    int at = goal;
    while (at != start) {
        path.push_back(spatial::TileCoord{at % map.width, at / map.width});
        at = cameFrom[static_cast<size_t>(at)];
    }
    std::reverse(path.begin(), path.end());
    return path;
}

bool ScriptTileQueries::lineOfSight(
    const map::MapDefinition& map,
    int x0,
    int y0,
    int x1,
    int y1,
    const std::function<bool(int, int)>& opaqueAt
) {
    if (!map.isInBounds(x0, y0) || !map.isInBounds(x1, y1)) return false;
    int ax = x0, ay = y0, bx = x1, by = y1;
    if (!(x0 < x1 || (x0 == x1 && y0 <= y1))) {
        std::swap(ax, bx);
        std::swap(ay, by);
    }
    const int dx = std::abs(bx - ax);
    const int dy = -std::abs(by - ay);
    const int sx = ax < bx ? 1 : -1;
    const int sy = ay < by ? 1 : -1;
    int err = dx + dy;
    int x = ax;
    int y = ay;
    while (true) {
        if (x == bx && y == by) return true;
        if (!(x == ax && y == ay) && opaqueAt(x, y)) return false;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
    }
}

} // namespace morgana::domain::script
