#include "morgana/protocol/PackedMap.hpp"
#include "morgana/domain/SchemaReflect.hpp"

#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace morgana::protocol {

namespace {

using namespace morgana::domain;
using nlohmann::json;

[[noreturn]] void badPackedMap(int id, const std::string& why) {
    throw std::runtime_error("Invalid packed map " + std::to_string(id) + ": " + why);
}

template <typename T>
T readRequired(const json& j, const char* key, int id) {
    auto it = j.find(key);
    if (it == j.end()) badPackedMap(id, std::string("missing field '") + key + "'");
    return schema::fromJson<T>(*it);
}

template <typename T>
T readOptional(const json& j, const char* key, T def) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return def;
    return schema::fromJson<T>(*it);
}

template <typename T>
std::optional<T> readNullable(const json& j, const char* key) {
    auto it = j.find(key);
    if (it == j.end() || it->is_null()) return std::nullopt;
    return schema::fromJson<T>(*it);
}

} // namespace

json PackedMap::pack(const map::MapDefinition& m) {
    std::vector<json> palette;
    std::map<std::string, int> indexOf;
    std::vector<int> runs;
    int previous = -1;

    for (const auto& cell : m.cells) {
        json cellJson = schema::toJson(cell);
        const std::string key = cellJson.dump();
        int idx = 0;
        auto it = indexOf.find(key);
        if (it == indexOf.end()) {
            idx = static_cast<int>(palette.size());
            indexOf.emplace(key, idx);
            palette.push_back(std::move(cellJson));
        } else {
            idx = it->second;
        }
        if (idx == previous) {
            runs[runs.size() - 2] += 1;
        } else {
            runs.push_back(1);
            runs.push_back(idx);
            previous = idx;
        }
    }

    json out = json::object();
    out["id"] = m.id;
    out["name"] = m.name;
    out["revision"] = m.revision;
    out["width"] = m.width;
    out["height"] = m.height;
    out["tileSize"] = m.tileSize;
    out["moral"] = schema::toJson(m.moral);
    out["bgmTrackId"] = m.bgmTrackId;
    out["ambientTrackId"] = m.ambientTrackId;
    out["regions"] = schema::toJson(m.regions);
    out["weather"] = schema::toJson(m.weather);
    out["weatherIntensity"] = m.weatherIntensity;
    out["ambientLightHex"] = m.ambientLightHex;
    out["isIndoors"] = m.isIndoors;
    out["zoneId"] = m.zoneId;
    out["instanced"] = m.instanced;
    out["neighbors"] = schema::toJson(m.neighbors);
    out["palette"] = palette;
    out["runs"] = runs;
    out["npcSpawns"] = schema::toJson(m.npcSpawns);
    out["eventIds"] = m.eventIds;
    out["schemaVersion"] = m.schemaVersion;
    out["generator"] = m.generator.has_value() ? schema::toJson(*m.generator) : json(nullptr);
    out["instanceOwner"] = schema::toJson(m.instanceOwner);
    out["scaling"] = m.scaling.has_value() ? schema::toJson(*m.scaling) : json(nullptr);
    out["worldX"] = m.worldX.has_value() ? json(*m.worldX) : json(nullptr);
    out["worldY"] = m.worldY.has_value() ? json(*m.worldY) : json(nullptr);
    out["walls"] = m.walls.has_value() ? schema::toJson(*m.walls) : json(nullptr);
    out["motes"] = m.motes.has_value() ? schema::toJson(*m.motes) : json(nullptr);
    out["island"] = m.island.has_value() ? schema::toJson(*m.island) : json(nullptr);
    out["grade"] = m.grade.has_value() ? schema::toJson(*m.grade) : json(nullptr);
    out["parallax"] = schema::toJson(m.parallax);
    out["projection"] = schema::toJson(m.projection);
    return out;
}

map::MapDefinition PackedMap::unpack(const json& j) {
    if (!j.is_object()) badPackedMap(0, "expected JSON object");
    const int id = readRequired<int>(j, "id", 0);
    const int width = readRequired<int>(j, "width", id);
    const int height = readRequired<int>(j, "height", id);
    if (width < 5 || width > 256 || height < 5 || height > 256) {
        badPackedMap(id, "size " + std::to_string(width) + "x" + std::to_string(height) + " is outside 5..256");
    }

    const int64_t total = static_cast<int64_t>(width) * static_cast<int64_t>(height);
    const auto pit = j.find("palette");
    if (pit == j.end() || !pit->is_array()) badPackedMap(id, "missing or invalid 'palette' array");
    const json& paletteJson = *pit;
    const auto runs = readRequired<std::vector<int>>(j, "runs", id);
    if (runs.size() % 2 != 0) badPackedMap(id, "runs must come in (count, index) pairs");
    if (paletteJson.empty() && total > 0) badPackedMap(id, "empty palette");

    // Validate the full run list before allocating cells.
    int64_t sum = 0;
    for (size_t i = 0; i < runs.size(); i += 2) {
        const int count = runs[i];
        const int idx = runs[i + 1];
        if (count <= 0) badPackedMap(id, "run length " + std::to_string(count) + " must be positive");
        if (idx < 0 || static_cast<size_t>(idx) >= paletteJson.size()) {
            badPackedMap(id, "palette index " + std::to_string(idx) + " out of range 0.." +
                             std::to_string(paletteJson.size() - 1));
        }
        sum += count;
        if (sum > total) {
            badPackedMap(id, "runs cover more than the " + std::to_string(total) + " cells of a " +
                             std::to_string(width) + "x" + std::to_string(height) + " map");
        }
    }
    if (sum != total) {
        badPackedMap(id, "runs cover " + std::to_string(sum) + " cells, expected " + std::to_string(total));
    }

    std::vector<map::MapCell> palette;
    palette.reserve(paletteJson.size());
    for (const auto& pj : paletteJson) {
        palette.push_back(schema::fromJson<map::MapCell>(pj));
    }

    std::vector<map::MapCell> cells;
    cells.reserve(static_cast<size_t>(total));
    for (size_t i = 0; i < runs.size(); i += 2) {
        const auto& cell = palette[static_cast<size_t>(runs[i + 1])];
        cells.insert(cells.end(), static_cast<size_t>(runs[i]), cell);
    }

    map::MapDefinition m;
    m.id = id;
    m.name = readRequired<std::string>(j, "name", id);
    m.revision = readRequired<int>(j, "revision", id);
    m.width = width;
    m.height = height;
    m.tileSize = readRequired<int>(j, "tileSize", id);
    m.moral = readRequired<map::MapMoral>(j, "moral", id);
    m.bgmTrackId = readRequired<std::string>(j, "bgmTrackId", id);
    m.ambientTrackId = readOptional<std::string>(j, "ambientTrackId", "");
    m.regions = readOptional<std::vector<map::MapRegion>>(j, "regions", {});
    m.weather = readRequired<map::WeatherType>(j, "weather", id);
    m.weatherIntensity = readRequired<float>(j, "weatherIntensity", id);
    m.ambientLightHex = readRequired<std::string>(j, "ambientLightHex", id);
    m.isIndoors = readRequired<bool>(j, "isIndoors", id);
    m.zoneId = readOptional<int>(j, "zoneId", 0);
    m.instanced = readOptional<bool>(j, "instanced", false);
    m.neighbors = readRequired<map::MapNeighborLinks>(j, "neighbors", id);
    m.cells = std::move(cells);
    m.npcSpawns = readRequired<std::vector<map::MapNpcSpawnSlot>>(j, "npcSpawns", id);
    m.eventIds = readRequired<std::vector<int>>(j, "eventIds", id);
    m.schemaVersion = readRequired<int>(j, "schemaVersion", id);
    m.generator = readNullable<map::FloorGenerator>(j, "generator");
    m.instanceOwner = readOptional<map::InstanceOwner>(j, "instanceOwner", map::InstanceOwner::PARTY);
    m.scaling = readNullable<map::InstanceScaling>(j, "scaling");
    m.worldX = readNullable<int>(j, "worldX");
    m.worldY = readNullable<int>(j, "worldY");
    m.walls = readNullable<map::MapWalls>(j, "walls");
    m.motes = readNullable<map::MapMotes>(j, "motes");
    m.island = readNullable<map::MapIsland>(j, "island");
    m.grade = readNullable<map::MapGrade>(j, "grade");
    m.parallax = readOptional<std::vector<map::MapParallaxLayer>>(j, "parallax", {});
    m.projection = readOptional<spatial::MapProjection>(j, "projection", spatial::MapProjection::ORTHOGONAL);

    try {
        m.validate();
    } catch (const std::exception& e) {
        badPackedMap(id, e.what());
    }
    return m;
}

} // namespace morgana::protocol
