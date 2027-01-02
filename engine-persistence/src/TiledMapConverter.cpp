#include "morgana/persistence/TiledMapConverter.hpp"
#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/protocol/Base64Codec.hpp"

#include <miniz.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;
using nlohmann::json;

constexpr uint64_t kGidFlags = 0xF0000000ULL;
constexpr const char* kPropTilesetId = "morganaTilesetId";
constexpr const char* kPropExtras = "morganaTileExtras";
constexpr const char* kPropAttributes = "morganaAttributes";

std::string toUpperAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

std::string trimWs(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return std::string(s);
}

std::optional<int> parseStrictInt(std::string_view s) noexcept {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    return v;
}

std::optional<int> tilesetIdOf(const TiledTilesetRef& ts) {
    for (const auto& p : ts.properties) {
        if (p.name == kPropTilesetId && p.value.is_number_integer()) {
            return p.value.get<int>();
        }
    }
    if (ts.name.rfind("morgana_", 0) == 0) {
        if (auto id = parseStrictInt(std::string_view(ts.name).substr(8)); id.has_value()) return id;
    }
    auto stemFromPath = [](const std::optional<std::string>& path) -> std::optional<int> {
        if (!path.has_value()) return std::nullopt;
        std::string s = *path;
        const size_t slash = s.find_last_of("/\\");
        if (slash != std::string::npos) s = s.substr(slash + 1);
        const size_t dot = s.rfind('.');
        if (dot != std::string::npos) s = s.substr(0, dot);
        return parseStrictInt(s);
    };
    if (auto id = stemFromPath(ts.image); id.has_value()) return id;
    if (auto id = stemFromPath(ts.source); id.has_value()) return id;
    return std::nullopt;
}

bool isPlainPlacement(const map::TilePlacement& p) {
    map::TilePlacement stripped = p;
    stripped.flipX = false;
    stripped.flipY = false;
    stripped.rotation = 0;
    map::TilePlacement base;
    base.tilesetId = p.tilesetId;
    base.srcTileX = p.srcTileX;
    base.srcTileY = p.srcTileY;
    return stripped == base;
}

map::TileAttribute simpleAttribute(int code) {
    map::TileAttribute a;
    if (code == 1) a.data = map::tile_attr::Blocked{};
    else if (code == 6) a.data = map::tile_attr::BankTile{};
    else a.data = map::tile_attr::None{};
    return a;
}

std::string layerToString(map::MapLayer l) {
    return schema::toJson(l).get<std::string>();
}

std::optional<map::MapLayer> layerFromString(std::string_view s) {
    const std::string up = toUpperAscii(s);
    for (auto l : map::kAllMapLayers) {
        if (layerToString(l) == up) return l;
    }
    return std::nullopt;
}

std::vector<uint8_t> decompressZlib(const std::vector<uint8_t>& input) {
    size_t outLen = 0;
    void* buf = tinfl_decompress_mem_to_heap(input.data(), input.size(), &outLen, TINFL_FLAG_PARSE_ZLIB_HEADER);
    if (!buf) throw std::runtime_error("Failed to decompress zlib Tiled layer data");
    std::vector<uint8_t> out(static_cast<const uint8_t*>(buf), static_cast<const uint8_t*>(buf) + outLen);
    std::free(buf);
    return out;
}

std::vector<uint8_t> decompressGzip(const std::vector<uint8_t>& input) {
    if (input.size() < 18 || input[0] != 0x1F || input[1] != 0x8B || input[2] != 8) {
        throw std::runtime_error("Invalid gzip header in Tiled layer data");
    }
    const uint8_t flags = input[3];
    size_t pos = 10;
    if (flags & 0x04) { // FEXTRA
        if (pos + 2 > input.size()) throw std::runtime_error("Truncated gzip FEXTRA");
        const uint16_t xlen = static_cast<uint16_t>(input[pos] | (input[pos + 1] << 8));
        pos += 2 + xlen;
    }
    if (flags & 0x08) { // FNAME
        while (pos < input.size() && input[pos] != 0) ++pos;
        ++pos;
    }
    if (flags & 0x10) { // FCOMMENT
        while (pos < input.size() && input[pos] != 0) ++pos;
        ++pos;
    }
    if (flags & 0x02) pos += 2; // FHCRC
    if (pos + 8 > input.size()) throw std::runtime_error("Truncated gzip stream");

    const size_t bodyLen = input.size() - 8 - pos;
    size_t outLen = 0;
    void* buf = tinfl_decompress_mem_to_heap(input.data() + pos, bodyLen, &outLen, 0);
    if (!buf) throw std::runtime_error("Failed to decompress gzip Tiled layer data");
    std::vector<uint8_t> out(static_cast<const uint8_t*>(buf), static_cast<const uint8_t*>(buf) + outLen);
    std::free(buf);
    return out;
}

json decodeLayerData(const json& layer) {
    auto dit = layer.find("data");
    if (dit == layer.end() || !dit->is_string()) return layer;
    const std::string encoding = layer.value("encoding", std::string());
    if (encoding != "base64") {
        throw std::invalid_argument("layer " + layer.value("name", std::string()) +
                                    ": unsupported encoding '" + encoding + "'");
    }
    auto decoded = protocol::Base64Codec::decodeOrNull(trimWs(dit->get<std::string>()));
    if (!decoded.has_value()) {
        throw std::invalid_argument("layer " + layer.value("name", std::string()) + ": invalid base64 data");
    }
    const std::string compression = layer.value("compression", std::string());
    std::vector<uint8_t> bytes = std::move(*decoded);
    if (compression == "zlib") {
        bytes = decompressZlib(bytes);
    } else if (compression == "gzip") {
        bytes = decompressGzip(bytes);
    } else if (!compression.empty()) {
        throw std::invalid_argument("layer " + layer.value("name", std::string()) + ": compression '" +
                                    compression + "' is not supported; use CSV, base64, zlib or gzip in Tiled");
    }

    json gids = json::array();
    for (size_t i = 0; i + 3 < bytes.size(); i += 4) {
        const uint32_t v = static_cast<uint32_t>(bytes[i]) |
                           (static_cast<uint32_t>(bytes[i + 1]) << 8) |
                           (static_cast<uint32_t>(bytes[i + 2]) << 16) |
                           (static_cast<uint32_t>(bytes[i + 3]) << 24);
        gids.push_back(static_cast<int64_t>(v));
    }
    json out = layer;
    out.erase("encoding");
    out.erase("compression");
    out["data"] = std::move(gids);
    return out;
}

json flattenLayers(const json& layers) {
    json out = json::array();
    for (const auto& el : layers) {
        if (el.value("type", std::string()) == "group") {
            const auto git = el.find("layers");
            if (git != el.end() && git->is_array()) {
                for (auto& sub : flattenLayers(*git)) out.push_back(std::move(sub));
            }
        } else {
            out.push_back(decodeLayerData(el));
        }
    }
    return out;
}

json propToJson(const TiledProperty& p) {
    return json{{"name", p.name}, {"type", p.type}, {"value", p.value}};
}

TiledProperty propFromJson(const json& j) {
    return TiledProperty{j.value("name", std::string()), j.value("type", std::string("string")),
                         j.contains("value") ? j["value"] : json(nullptr)};
}

json docToJson(const TiledMapDocument& doc) {
    json layers = json::array();
    for (const auto& l : doc.layers) {
        json lo = {
            {"id", l.id}, {"name", l.name}, {"type", l.type},
            {"width", l.width}, {"height", l.height},
            {"x", l.x}, {"y", l.y}, {"opacity", l.opacity}, {"visible", l.visible}
        };
        if (l.data.has_value()) lo["data"] = *l.data;
        layers.push_back(std::move(lo));
    }
    json tilesets = json::array();
    for (const auto& ts : doc.tilesets) {
        json to = {
            {"firstgid", ts.firstgid}, {"name", ts.name},
            {"tilewidth", ts.tilewidth}, {"tileheight", ts.tileheight},
            {"columns", ts.columns}, {"tilecount", ts.tilecount},
            {"imagewidth", ts.imagewidth}, {"imageheight", ts.imageheight},
            {"margin", ts.margin}, {"spacing", ts.spacing}
        };
        if (ts.image.has_value()) to["image"] = *ts.image;
        if (ts.source.has_value()) to["source"] = *ts.source;
        json props = json::array();
        for (const auto& p : ts.properties) props.push_back(propToJson(p));
        to["properties"] = std::move(props);
        tilesets.push_back(std::move(to));
    }
    json props = json::array();
    for (const auto& p : doc.properties) props.push_back(propToJson(p));
    return json{
        {"width", doc.width}, {"height", doc.height},
        {"tilewidth", doc.tilewidth}, {"tileheight", doc.tileheight},
        {"orientation", doc.orientation}, {"renderorder", doc.renderorder},
        {"type", doc.type}, {"version", doc.version}, {"infinite", doc.infinite},
        {"layers", std::move(layers)}, {"tilesets", std::move(tilesets)}, {"properties", std::move(props)}
    };
}

TiledMapDocument docFromJson(const json& j) {
    TiledMapDocument doc;
    doc.width = j.value("width", 0);
    doc.height = j.value("height", 0);
    doc.tilewidth = j.value("tilewidth", 32);
    doc.tileheight = j.value("tileheight", 32);
    doc.orientation = j.value("orientation", std::string("orthogonal"));
    doc.renderorder = j.value("renderorder", std::string("right-down"));
    doc.type = j.value("type", std::string("map"));
    doc.version = j.value("version", std::string("1.10"));
    doc.infinite = j.value("infinite", false);
    if (auto lit = j.find("layers"); lit != j.end() && lit->is_array()) {
        for (const auto& lj : *lit) {
            TiledLayer l;
            l.id = lj.value("id", 0);
            l.name = lj.value("name", std::string());
            l.type = lj.value("type", std::string("tilelayer"));
            l.width = lj.value("width", 0);
            l.height = lj.value("height", 0);
            l.x = lj.value("x", 0);
            l.y = lj.value("y", 0);
            l.opacity = lj.value("opacity", 1.0f);
            l.visible = lj.value("visible", true);
            if (auto dit = lj.find("data"); dit != lj.end() && dit->is_array()) {
                l.data = dit->get<std::vector<int64_t>>();
            }
            doc.layers.push_back(std::move(l));
        }
    }
    doc.tilesets.clear();
    if (auto tit = j.find("tilesets"); tit != j.end() && tit->is_array()) {
        for (const auto& tj : *tit) {
            TiledTilesetRef ts;
            ts.firstgid = tj.value("firstgid", 1);
            ts.name = tj.value("name", std::string());
            ts.tilewidth = tj.value("tilewidth", 32);
            ts.tileheight = tj.value("tileheight", 32);
            ts.columns = tj.value("columns", 16);
            ts.tilecount = tj.value("tilecount", 0);
            if (tj.contains("image") && tj["image"].is_string()) ts.image = tj["image"].get<std::string>();
            ts.imagewidth = tj.value("imagewidth", 0);
            ts.imageheight = tj.value("imageheight", 0);
            ts.margin = tj.value("margin", 0);
            ts.spacing = tj.value("spacing", 0);
            if (tj.contains("source") && tj["source"].is_string()) ts.source = tj["source"].get<std::string>();
            if (auto pit = tj.find("properties"); pit != tj.end() && pit->is_array()) {
                for (const auto& pj : *pit) ts.properties.push_back(propFromJson(pj));
            }
            doc.tilesets.push_back(std::move(ts));
        }
    }
    if (auto pit = j.find("properties"); pit != j.end() && pit->is_array()) {
        for (const auto& pj : *pit) doc.properties.push_back(propFromJson(pj));
    }
    return doc;
}

} // namespace

int TiledMapConverter::attributeCode(const map::TileAttribute& attr) noexcept {
    using namespace map::tile_attr;
    return std::visit([](const auto& a) -> int {
        using T = std::decay_t<decltype(a)>;
        if constexpr (std::is_same_v<T, None>) return 0;
        else if constexpr (std::is_same_v<T, Blocked>) return 1;
        else if constexpr (std::is_same_v<T, DirectionalBlock>) return 2;
        else if constexpr (std::is_same_v<T, Warp>) return 3;
        else if constexpr (std::is_same_v<T, ResourceNode>) return 4;
        else if constexpr (std::is_same_v<T, ShopTile>) return 5;
        else if constexpr (std::is_same_v<T, BankTile>) return 6;
        else if constexpr (std::is_same_v<T, HealTrap>) return 7;
        else if constexpr (std::is_same_v<T, Slide>) return 8;
        else if constexpr (std::is_same_v<T, LightSource>) return 9;
        else if constexpr (std::is_same_v<T, KeyDoor>) return 10;
        else return 0;
    }, attr.data);
}

TiledMapDocument TiledMapConverter::exportToTiled(
    const map::MapDefinition& map,
    int tilesetColumns,
    const std::map<int, TilesetGrid>& tilesets,
    int tileArtSizeIn
) {
    const int tileArtSize = (tileArtSizeIn > 0) ? tileArtSizeIn : map.tileSize;
    std::set<int> usedIds;
    std::map<int, std::pair<int, int>> maxCoords;
    for (const auto& cell : map.cells) {
        for (const auto& [layer, p] : cell.layers) {
            usedIds.insert(p.tilesetId);
            auto& mc = maxCoords[p.tilesetId];
            mc.first = std::max(mc.first, p.srcTileX);
            mc.second = std::max(mc.second, p.srcTileY);
        }
    }
    if (usedIds.empty()) usedIds.insert(1);

    std::map<int, TilesetGrid> grids;
    std::map<int, int> firstGids;
    std::vector<TiledTilesetRef> tiledTilesets;
    int nextGid = 1;
    for (int id : usedIds) {
        auto it = tilesets.find(id);
        TilesetGrid g = (it != tilesets.end())
            ? it->second
            : TilesetGrid(
                  id,
                  std::max(tilesetColumns, maxCoords[id].first + 1),
                  maxCoords[id].second + 1
              );
        firstGids[id] = nextGid;
        tiledTilesets.push_back(TiledTilesetRef{
            nextGid, "morgana_" + std::to_string(id),
            tileArtSize, tileArtSize, g.columns, g.columns * g.rows,
            g.image.value_or(std::to_string(id) + ".png"),
            g.columns * tileArtSize, g.rows * tileArtSize, 0, 0, std::nullopt,
            {TiledProperty{kPropTilesetId, "int", json(id)}}
        });
        nextGid += g.columns * g.rows;
        grids.emplace(id, std::move(g));
    }

    int layerId = 1;
    std::vector<TiledLayer> layers;
    for (auto mapLayer : map::kAllMapLayers) {
        bool hasAny = false;
        for (const auto& cell : map.cells) {
            if (cell.layers.find(mapLayer) != cell.layers.end()) { hasAny = true; break; }
        }
        if (!hasAny && mapLayer != map::MapLayer::GROUND) continue;
        std::vector<int64_t> data;
        data.reserve(map.cells.size());
        for (const auto& cell : map.cells) {
            auto it = cell.layers.find(mapLayer);
            if (it == cell.layers.end()) {
                data.push_back(0);
            } else {
                const auto& p = it->second;
                const auto& g = grids.at(p.tilesetId);
                const int local = p.srcTileY * g.columns + p.srcTileX;
                if (p.srcTileX >= 0 && p.srcTileX < g.columns && local >= 0 && local < g.columns * g.rows) {
                    const int64_t gid = static_cast<int64_t>(firstGids.at(p.tilesetId) + local) |
                                        map::TileTransform::tiledFlags(p);
                    data.push_back(gid);
                } else {
                    data.push_back(0);
                }
            }
        }
        layers.push_back(TiledLayer{
            layerId++, layerToString(mapLayer), "tilelayer",
            map.width, map.height, 0, 0,
            mapLayer == map::MapLayer::ROOF ? 0.85f : 1.0f, true, std::move(data)
        });
    }

    std::vector<int64_t> collision;
    collision.reserve(map.cells.size());
    for (const auto& cell : map.cells) collision.push_back(attributeCode(cell.attribute));
    layers.push_back(TiledLayer{layerId++, "COLLISION", "tilelayer", map.width, map.height, 0, 0, 0.5f, false, std::move(collision)});

    json attrArr = json::array();
    json extrasArr = json::array();
    for (size_t idx = 0; idx < map.cells.size(); ++idx) {
        const int x = static_cast<int>(idx) % map.width;
        const int y = static_cast<int>(idx) / map.width;
        const auto& cell = map.cells[idx];
        if (!cell.attribute.is<map::tile_attr::None>()) {
            attrArr.push_back(json{{"x", x}, {"y", y}, {"attribute", schema::toJson(cell.attribute)}});
        }
        for (const auto& [layer, p] : cell.layers) {
            if (!isPlainPlacement(p)) {
                extrasArr.push_back(json{{"x", x}, {"y", y}, {"layer", layerToString(layer)}, {"placement", schema::toJsonOmitDefaults(p)}});
            }
        }
    }

    std::vector<TiledProperty> props = {
        {"morganaMapId", "int", json(map.id)},
        {"morganaMapName", "string", json(map.name)},
        {"morganaRevision", "int", json(map.revision)},
        {"morganaMoral", "string", schema::toJson(map.moral)},
        {"bgmTrackId", "string", json(map.bgmTrackId)},
        {"ambientTrackId", "string", json(map.ambientTrackId)},
        {"weather", "string", schema::toJson(map.weather)},
        {"ambientLightHex", "string", json(map.ambientLightHex)},
        {"isIndoors", "bool", json(map.isIndoors)},
        {"neighborNorth", "int", json(map.neighbors.northMapId)},
        {"neighborSouth", "int", json(map.neighbors.southMapId)},
        {"neighborEast", "int", json(map.neighbors.eastMapId)},
        {"neighborWest", "int", json(map.neighbors.westMapId)},
        {kPropAttributes, "string", json(attrArr.dump())},
        {kPropExtras, "string", json(extrasArr.dump())},
        {"morganaNpcSpawns", "string", json(schema::toJsonOmitDefaults(map.npcSpawns).dump())},
        {"morganaEventIds", "string", json(schema::toJson(map.eventIds).dump())},
    };

    return TiledMapDocument{
        map.width, map.height, tileArtSize, tileArtSize,
        "orthogonal", "right-down", "map", "1.10", false,
        std::move(layers), std::move(tiledTilesets), std::move(props)
    };
}

std::string TiledMapConverter::exportToTiledJson(
    const map::MapDefinition& map,
    int tilesetColumns,
    const std::map<int, TilesetGrid>& tilesets,
    int tileArtSize
) {
    return docToJson(exportToTiled(map, tilesetColumns, tilesets, tileArtSize)).dump(2);
}

TiledImportResult TiledMapConverter::importFromTiledDetailed(
    const TiledMapDocument& doc,
    int tilesetColumns,
    const std::map<int, TilesetGrid>& tilesets,
    std::optional<int> expectedTileArtSize
) {
    std::vector<std::string> warnings;
    std::map<std::string, json> propMap;
    for (const auto& p : doc.properties) propMap[p.name] = p.value;

    auto strProp = [&](const char* k) -> std::optional<std::string> {
        auto it = propMap.find(k);
        if (it == propMap.end() || !it->second.is_string()) return std::nullopt;
        return it->second.get<std::string>();
    };
    auto intProp = [&](const char* k) -> std::optional<int> {
        auto it = propMap.find(k);
        if (it == propMap.end() || !it->second.is_number_integer()) return std::nullopt;
        return it->second.get<int>();
    };
    auto boolProp = [&](const char* k) -> bool {
        auto it = propMap.find(k);
        return it != propMap.end() && it->second.is_boolean() && it->second.get<bool>();
    };

    if (doc.infinite) warnings.push_back("the map is infinite in Tiled; only fixed-size maps can be imported (Map > Map Properties > Infinite off)");
    if (doc.orientation != "orthogonal") warnings.push_back("orientation '" + doc.orientation + "' is drawn as orthogonal");
    if (doc.tilewidth != doc.tileheight) warnings.push_back("tiles are " + std::to_string(doc.tilewidth) + "x" + std::to_string(doc.tileheight) + "; Morgana tiles are square");
    if (expectedTileArtSize.has_value() && doc.tilewidth != *expectedTileArtSize) {
        warnings.push_back("the map's tiles are " + std::to_string(doc.tilewidth) + " px but the game's tileArtSize is " + std::to_string(*expectedTileArtSize) + " px");
    }

    struct ResolvedTs { int64_t firstGid; int tilesetId; int columns; };
    std::vector<TiledTilesetRef> sortedTs = doc.tilesets;
    std::stable_sort(sortedTs.begin(), sortedTs.end(), [](const auto& a, const auto& b) { return a.firstgid < b.firstgid; });
    std::vector<ResolvedTs> resolved;
    for (size_t i = 0; i < sortedTs.size(); ++i) {
        const auto& ts = sortedTs[i];
        int tsId = tilesetIdOf(ts).value_or(0);
        if (tsId == 0) {
            tsId = static_cast<int>(i + 1);
            warnings.push_back("tileset '" + ts.source.value_or(ts.name) + "' names no Morgana tileset (add an int property " +
                               kPropTilesetId + "); using " + std::to_string(tsId));
        }
        int cols = tilesetColumns;
        if (!ts.source.has_value() && ts.columns > 0) cols = ts.columns;
        else if (auto git = tilesets.find(tsId); git != tilesets.end()) cols = git->second.columns;
        else warnings.push_back("tileset " + ts.source.value_or(ts.name) + " has no column count; assuming " + std::to_string(tilesetColumns));
        if (ts.margin != 0 || ts.spacing != 0) warnings.push_back("tileset '" + ts.name + "' has margin or spacing; Morgana sheets are packed tiles");
        resolved.push_back(ResolvedTs{ts.firstgid, tsId, cols});
    }

    auto ownerOf = [&](int64_t gid) -> const ResolvedTs* {
        const ResolvedTs* best = nullptr;
        for (const auto& r : resolved) {
            if (r.firstGid <= gid) best = &r;
        }
        return best;
    };

    const int totalCells = doc.width * doc.height;
    std::vector<map::MapCell> cells(static_cast<size_t>(std::max(totalCells, 0)));

    std::map<int, map::TileAttribute> storedAttrs;
    if (auto s = strProp(kPropAttributes); s.has_value()) {
        try {
            for (const auto& el : json::parse(*s)) {
                const int x = el.value("x", -1);
                const int y = el.value("y", -1);
                if (x >= 0 && x < doc.width && y >= 0 && y < doc.height && el.contains("attribute")) {
                    storedAttrs[y * doc.width + x] = schema::fromJson<map::TileAttribute>(el["attribute"]);
                }
            }
        } catch (...) {}
    }

    const auto extrasText = strProp(kPropExtras);
    std::map<std::pair<int, map::MapLayer>, map::TilePlacement> storedExtras;
    if (extrasText.has_value()) {
        try {
            for (const auto& el : json::parse(*extrasText)) {
                const int x = el.value("x", -1);
                const int y = el.value("y", -1);
                auto l = layerFromString(el.value("layer", std::string()));
                if (x >= 0 && x < doc.width && y >= 0 && y < doc.height && l.has_value() && el.contains("placement")) {
                    storedExtras[{y * doc.width + x, *l}] = schema::fromJson<map::TilePlacement>(el["placement"]);
                }
            }
        } catch (...) {}
    }

    bool sawCollision = false;
    for (const auto& layer : doc.layers) {
        if (layer.type != "tilelayer" || !layer.data.has_value()) {
            if (layer.type == "objectgroup") {
                warnings.push_back("object layer '" + layer.name + "' was skipped (warps and spawns travel as morgana* map properties)");
            }
            continue;
        }
        const std::string upper = toUpperAscii(layer.name);
        const auto& data = *layer.data;
        if (upper == "COLLISION") {
            sawCollision = true;
            for (int idx = 0; idx < totalCells; ++idx) {
                const int64_t raw = (static_cast<size_t>(idx) < data.size()) ? data[static_cast<size_t>(idx)] : 0;
                const int code = static_cast<int>(static_cast<uint64_t>(raw) & ~kGidFlags);
                auto sit = storedAttrs.find(idx);
                if (sit != storedAttrs.end() && attributeCode(sit->second) == code) {
                    cells[static_cast<size_t>(idx)].attribute = sit->second;
                } else {
                    cells[static_cast<size_t>(idx)].attribute = simpleAttribute(code);
                }
            }
            continue;
        }
        const auto mapLayer = layerFromString(upper);
        if (!mapLayer.has_value()) {
            warnings.push_back("layer '" + layer.name + "' was skipped: name it one of GROUND, MASK_1, MASK_2, FRINGE_1, FRINGE_2, ROOF or COLLISION");
            continue;
        }
        for (size_t idx = 0; idx < data.size() && static_cast<int>(idx) < totalCells; ++idx) {
            const int64_t raw = data[idx];
            const int64_t gid = static_cast<int64_t>(static_cast<uint64_t>(raw) & ~kGidFlags & 0xFFFFFFFFULL);
            if (gid <= 0) continue;
            const ResolvedTs* ts = ownerOf(gid);
            if (!ts) continue;
            const int local = static_cast<int>(gid - ts->firstGid);
            const auto turn = map::TileTransform::fromTiledFlags(raw);
            map::TilePlacement plain;
            plain.tilesetId = ts->tilesetId;
            plain.srcTileX = local % ts->columns;
            plain.srcTileY = local / ts->columns;
            plain.flipX = turn.flipX;
            plain.rotation = turn.rotation;

            auto eit = storedExtras.find({static_cast<int>(idx), *mapLayer});
            if (eit != storedExtras.end() && eit->second.tilesetId == plain.tilesetId &&
                eit->second.srcTileX == plain.srcTileX && eit->second.srcTileY == plain.srcTileY) {
                auto p = eit->second;
                p.flipX = plain.flipX;
                p.flipY = false;
                p.rotation = plain.rotation;
                cells[idx].layers[*mapLayer] = std::move(p);
            } else if (!extrasText.has_value() && plain.tilesetId == 1 && plain.srcTileX == 3 && plain.srcTileY == 0) {
                plain.autotileMode = map::AutotileMode::ANIMATED_3_FRAME;
                plain.animationFrames = 3;
                cells[idx].layers[*mapLayer] = std::move(plain);
            } else {
                cells[idx].layers[*mapLayer] = std::move(plain);
            }
        }
    }
    if (!sawCollision) {
        for (const auto& [idx, attr] : storedAttrs) cells[static_cast<size_t>(idx)].attribute = attr;
    }

    map::MapDefinition m;
    m.id = intProp("morganaMapId").value_or(1);
    m.name = strProp("morganaMapName").value_or("Imported Tiled Map");
    m.revision = intProp("morganaRevision").value_or(1);
    if (auto ms = strProp("morganaMoral"); ms.has_value()) {
        try { m.moral = schema::fromJson<map::MapMoral>(json(*ms)); } catch (...) { m.moral = map::MapMoral::SAFE_ZONE; }
    } else {
        m.moral = map::MapMoral::SAFE_ZONE;
    }
    m.bgmTrackId = strProp("bgmTrackId").value_or("town_theme");
    m.ambientTrackId = strProp("ambientTrackId").value_or("");
    if (auto ws = strProp("weather"); ws.has_value()) {
        try { m.weather = schema::fromJson<map::WeatherType>(json(*ws)); } catch (...) { m.weather = map::WeatherType::NONE; }
    } else {
        m.weather = map::WeatherType::NONE;
    }
    m.ambientLightHex = strProp("ambientLightHex").value_or("#FFFFFF");
    m.isIndoors = boolProp("isIndoors");
    m.width = doc.width;
    m.height = doc.height;
    m.neighbors.northMapId = intProp("neighborNorth").value_or(0);
    m.neighbors.southMapId = intProp("neighborSouth").value_or(0);
    m.neighbors.eastMapId = intProp("neighborEast").value_or(0);
    m.neighbors.westMapId = intProp("neighborWest").value_or(0);
    m.cells = std::move(cells);
    if (auto ns = strProp("morganaNpcSpawns"); ns.has_value()) {
        try { m.npcSpawns = schema::fromJson<std::vector<map::MapNpcSpawnSlot>>(json::parse(*ns)); } catch (...) {}
    }
    if (auto es = strProp("morganaEventIds"); es.has_value()) {
        try { m.eventIds = schema::fromJson<std::vector<int>>(json::parse(*es)); } catch (...) {}
    }

    return TiledImportResult{std::move(m), std::move(warnings), propMap.find(kPropAttributes) == propMap.end()};
}

map::MapDefinition TiledMapConverter::importFromTiled(const TiledMapDocument& doc, int tilesetColumns) {
    return importFromTiledDetailed(doc, tilesetColumns).map;
}

TiledImportResult TiledMapConverter::importFromTiledJsonDetailed(
    std::string_view jsonStr,
    int tilesetColumns,
    const std::map<int, TilesetGrid>& tilesets,
    std::optional<int> expectedTileArtSize
) {
    json root = json::parse(jsonStr);
    if (root.contains("layers") && root["layers"].is_array()) {
        root["layers"] = flattenLayers(root["layers"]);
    } else {
        root["layers"] = json::array();
    }
    return importFromTiledDetailed(docFromJson(root), tilesetColumns, tilesets, expectedTileArtSize);
}

map::MapDefinition TiledMapConverter::importFromTiledJson(std::string_view jsonStr, int tilesetColumns) {
    return importFromTiledJsonDetailed(jsonStr, tilesetColumns).map;
}

} // namespace morgana::persistence
