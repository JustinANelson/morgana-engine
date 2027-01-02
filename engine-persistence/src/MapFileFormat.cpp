#include "morgana/persistence/MapFileFormat.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;
using nlohmann::json;

constexpr int kMaxSide = 4096;

std::string_view trimWs(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

bool isNoneAttr(const json& attr) {
    if (attr.is_null()) return true;
    if (attr.is_string()) return attr.get<std::string>() == "none";
    if (attr.is_object() && attr.size() == 1) {
        auto it = attr.find("_type");
        if (it == attr.end()) it = attr.find("type");
        if (it != attr.end() && it->is_string() && it->get<std::string>() == "none") return true;
    }
    return false;
}

json compactPlacement(const json& placement, const json& defaults) {
    if (!placement.is_object()) return placement;
    json out = json::object();
    for (auto it = placement.begin(); it != placement.end(); ++it) {
        const auto& k = it.key();
        const bool alwaysKept = (k == "tilesetId" || k == "srcTileX" || k == "srcTileY");
        auto dit = defaults.find(k);
        if (alwaysKept || dit == defaults.end() || *dit != it.value()) {
            out[k] = it.value();
        }
    }
    return out;
}

json makeRows(const std::vector<std::string>& entries, int width) {
    const int w = std::max(width, 1);
    json arr = json::array();
    for (size_t start = 0; start < entries.size(); start += static_cast<size_t>(w)) {
        const size_t end = std::min(start + static_cast<size_t>(w), entries.size());
        std::string row;
        for (size_t i = start; i < end; ++i) {
            if (i > start) row.push_back(',');
            row += entries[i];
        }
        arr.push_back(std::move(row));
    }
    return arr;
}

json encodeTiles(const json& cells, int width) {
    const json defaults = schema::toJson(map::TilePlacement{});
    const size_t n = cells.size();

    json palette = json::array();
    std::map<std::string, int> paletteIndex;
    json attributes = json::array();
    std::map<std::string, int> attributeIndex;

    std::array<std::vector<int>, map::kAllMapLayers.size()> layerGrids;
    for (auto& g : layerGrids) g.assign(n, 0);
    std::vector<std::string> attrEntries(n, "0");
    std::array<bool, map::kAllMapLayers.size()> used{};

    auto layerIdxOf = [](const std::string& name) -> int {
        for (size_t i = 0; i < map::kAllMapLayers.size(); ++i) {
            if (schema::toJson(map::kAllMapLayers[i]).get<std::string>() == name) return static_cast<int>(i);
        }
        return -1;
    };

    auto internAttr = [&](const json& a) -> int {
        const std::string key = a.dump();
        auto it = attributeIndex.find(key);
        if (it != attributeIndex.end()) return it->second;
        attributes.push_back(a);
        const int id = static_cast<int>(attributes.size()); // 1-based
        attributeIndex.emplace(key, id);
        return id;
    };

    for (size_t i = 0; i < n; ++i) {
        const json& cell = cells[i];
        if (!cell.is_object()) throw std::runtime_error("cell " + std::to_string(i) + " is not an object");
        if (auto lit = cell.find("layers"); lit != cell.end() && lit->is_object()) {
            for (auto it = lit->begin(); it != lit->end(); ++it) {
                const int li = layerIdxOf(it.key());
                if (li < 0) throw std::runtime_error("cell " + std::to_string(i) + " has unknown layer '" + it.key() + "'");
                const json compact = compactPlacement(it.value(), defaults);
                const std::string key = compact.dump();
                int num = 0;
                auto pit = paletteIndex.find(key);
                if (pit != paletteIndex.end()) {
                    num = pit->second;
                } else {
                    palette.push_back(compact);
                    num = static_cast<int>(palette.size()); // 1-based
                    paletteIndex.emplace(key, num);
                }
                layerGrids[static_cast<size_t>(li)][i] = num;
                used[static_cast<size_t>(li)] = true;
            }
        }
        int mainAttr = 0;
        if (auto ait = cell.find("attribute"); ait != cell.end() && !isNoneAttr(*ait)) {
            mainAttr = internAttr(*ait);
        }
        std::vector<int> extras;
        if (auto eit = cell.find("extraAttributes"); eit != cell.end() && eit->is_array()) {
            for (const auto& ex : *eit) extras.push_back(internAttr(ex));
        }
        if (extras.empty()) {
            attrEntries[i] = std::to_string(mainAttr);
        } else {
            std::string s = std::to_string(mainAttr);
            for (int ex : extras) {
                s.push_back('+');
                s += std::to_string(ex);
            }
            attrEntries[i] = std::move(s);
        }
    }

    json out = json::object();
    out["palette"] = std::move(palette);
    json layersOut = json::object();
    for (size_t li = 0; li < map::kAllMapLayers.size(); ++li) {
        if (!used[li]) continue;
        std::vector<std::string> nums;
        nums.reserve(n);
        for (int v : layerGrids[li]) nums.push_back(std::to_string(v));
        layersOut[schema::toJson(map::kAllMapLayers[li]).get<std::string>()] = makeRows(nums, width);
    }
    out["layers"] = std::move(layersOut);
    if (!attributes.empty()) {
        out["attributes"] = std::move(attributes);
        out["attributeRows"] = makeRows(attrEntries, width);
    }
    return out;
}

int parseGridNumber(const std::string& where, int x, int y, std::string_view text, int paletteSize) {
    text = trimWs(text);
    int v = 0;
    const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (text.empty() || ec != std::errc{} || ptr != text.data() + text.size()) {
        throw std::runtime_error("'" + where + "' row " + std::to_string(y + 1) + ", column " +
                                 std::to_string(x + 1) + ": '" + std::string(text) + "' is not a number");
    }
    if (v < 0 || v > paletteSize) {
        throw std::runtime_error("'" + where + "' row " + std::to_string(y + 1) + ", column " +
                                 std::to_string(x + 1) + ": " + std::to_string(v) + " is not 0 or a number from 1 to " +
                                 std::to_string(paletteSize));
    }
    return v;
}

std::vector<std::string_view> splitChar(std::string_view s, char delim) {
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (true) {
        const size_t p = s.find(delim, start);
        if (p == std::string_view::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return parts;
}

template <typename Fn>
void forEachGridEntry(const std::string& where, const json& rowsEl, int width, int height, Fn&& fn) {
    if (!rowsEl.is_array()) throw std::runtime_error("'" + where + "' must be a list of row strings");
    if (static_cast<int>(rowsEl.size()) != height) {
        throw std::runtime_error("'" + where + "' has " + std::to_string(rowsEl.size()) +
                                 " rows; the map is " + std::to_string(height) + " tall");
    }
    for (int y = 0; y < height; ++y) {
        const json& rowEl = rowsEl[static_cast<size_t>(y)];
        if (!rowEl.is_string()) {
            throw std::runtime_error("'" + where + "' row " + std::to_string(y + 1) +
                                     " must be a string of comma-separated numbers");
        }
        const std::string rowStr = rowEl.get<std::string>();
        const auto parts = splitChar(rowStr, ',');
        if (static_cast<int>(parts.size()) != width) {
            throw std::runtime_error("'" + where + "' row " + std::to_string(y + 1) + " has " +
                                     std::to_string(parts.size()) + " numbers; the map is " +
                                     std::to_string(width) + " wide");
        }
        for (int x = 0; x < width; ++x) {
            fn(static_cast<size_t>(y * width + x), x, y, trimWs(parts[static_cast<size_t>(x)]));
        }
    }
}

json decodeTiles(const json& tiles, int width, int height) {
    const json emptyArr = json::array();
    const json emptyObj = json::object();
    const json& palette = tiles.contains("palette") ? tiles["palette"] : emptyArr;
    const json& attributes = tiles.contains("attributes") ? tiles["attributes"] : emptyArr;
    const json& layers = tiles.contains("layers") ? tiles["layers"] : emptyObj;

    if (!palette.is_array()) throw std::runtime_error("'tiles.palette' must be a list");
    if (!attributes.is_array()) throw std::runtime_error("'tiles.attributes' must be a list");
    if (!layers.is_object()) throw std::runtime_error("'tiles.layers' must be an object");

    const size_t total = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<std::string> layerNames;
    std::vector<std::vector<int>> layerGrids;
    for (auto it = layers.begin(); it != layers.end(); ++it) {
        std::vector<int> grid(total, 0);
        forEachGridEntry("tiles.layers." + it.key(), it.value(), width, height,
                         [&](size_t idx, int x, int y, std::string_view text) {
                             grid[idx] = parseGridNumber("tiles.layers." + it.key(), x, y, text,
                                                         static_cast<int>(palette.size()));
                         });
        layerNames.push_back(it.key());
        layerGrids.push_back(std::move(grid));
    }

    const bool hasAttrRows = tiles.contains("attributeRows");
    if (!hasAttrRows && !attributes.empty()) {
        throw std::runtime_error("'tiles.attributes' without 'tiles.attributeRows'");
    }
    std::vector<std::vector<int>> attrGrids;
    if (hasAttrRows) {
        attrGrids.resize(total);
        forEachGridEntry("tiles.attributeRows", tiles["attributeRows"], width, height,
                         [&](size_t idx, int x, int y, std::string_view text) {
                             const auto parts = splitChar(text, '+');
                             std::vector<int> nums;
                             nums.reserve(parts.size());
                             for (size_t k = 0; k < parts.size(); ++k) {
                                 const int n = parseGridNumber("tiles.attributeRows", x, y, parts[k],
                                                               static_cast<int>(attributes.size()));
                                 if (k >= 1 && n == 0) {
                                     throw std::runtime_error("'tiles.attributeRows' row " + std::to_string(y + 1) +
                                                              ", column " + std::to_string(x + 1) +
                                                              ": an extra attribute after '+' cannot be 0");
                                 }
                                 nums.push_back(n);
                             }
                             attrGrids[idx] = std::move(nums);
                         });
    }

    json cells = json::array();
    for (size_t i = 0; i < total; ++i) {
        json placed = json::object();
        for (size_t l = 0; l < layerNames.size(); ++l) {
            const int n = layerGrids[l][i];
            if (n > 0) placed[layerNames[l]] = palette[static_cast<size_t>(n - 1)];
        }
        json cell = json::object();
        cell["layers"] = std::move(placed);
        if (hasAttrRows && !attrGrids[i].empty()) {
            const auto& st = attrGrids[i];
            if (st[0] > 0) cell["attribute"] = attributes[static_cast<size_t>(st[0] - 1)];
            if (st.size() > 1) {
                json extras = json::array();
                for (size_t k = 1; k < st.size(); ++k) extras.push_back(attributes[static_cast<size_t>(st[k] - 1)]);
                cell["extraAttributes"] = std::move(extras);
            }
        }
        cells.push_back(std::move(cell));
    }
    return cells;
}

} // namespace

json MapFileSerializer::toJson(const map::MapDefinition& map) {
    const json raw = schema::toJson(map);
    const int width = raw.value("width", 24);
    json out = json::object();
    for (auto it = raw.begin(); it != raw.end(); ++it) {
        if (it.key() == "cells") {
            out["tiles"] = encodeTiles(it.value(), width);
        } else {
            out[it.key()] = it.value();
        }
    }
    return out;
}

map::MapDefinition MapFileSerializer::fromJson(const json& j, bool strict) {
    if (!j.is_object()) throw std::runtime_error("Expected JSON object for MapDefinition");
    if (!j.contains("tiles")) {
        return strict ? schema::fromJsonStrict<map::MapDefinition>(j) : schema::fromJson<map::MapDefinition>(j);
    }
    if (j.contains("cells")) {
        throw std::runtime_error("a map file has both 'cells' and 'tiles'; keep one");
    }
    if (!j["tiles"].is_object()) throw std::runtime_error("'tiles' must be an object");
    const int width = j.value("width", 24);
    const int height = j.value("height", 18);
    if (width < 1 || width > kMaxSide || height < 1 || height > kMaxSide) {
        throw std::runtime_error("map size " + std::to_string(width) + "x" + std::to_string(height) + " is out of range");
    }
    json expanded = json::object();
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.key() == "tiles") {
            expanded["cells"] = decodeTiles(it.value(), width, height);
        } else {
            expanded[it.key()] = it.value();
        }
    }
    return strict ? schema::fromJsonStrict<map::MapDefinition>(expanded) : schema::fromJson<map::MapDefinition>(expanded);
}

std::string MapFileSerializer::encode(const map::MapDefinition& map, int indent) {
    return toJson(map).dump(indent);
}

map::MapDefinition MapFileSerializer::decode(std::string_view text, bool strict) {
    return fromJson(json::parse(text), strict);
}

MapFileMigrationResult MapFileMigration::migrateDirectory(const std::filesystem::path& mapsDir, bool dryRun) {
    MapFileMigrationResult result;
    if (!std::filesystem::is_directory(mapsDir)) return result;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::directory_iterator(mapsDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());

    for (const auto& file : files) {
        const std::string text = detail::readAllText(file);
        json tree;
        try {
            tree = json::parse(text);
        } catch (const std::exception& e) {
            result.failed[file] = e.what();
            continue;
        }
        if (!tree.is_object() || !tree.contains("cells")) {
            result.alreadyCompact.push_back(file);
            continue;
        }
        try {
            const auto map = MapFileSerializer::fromJson(tree, false);
            const std::string written = MapFileSerializer::encode(map, 2);
            const auto back = MapFileSerializer::decode(written, false);
            if (!(back == map)) {
                result.failed[file] = "the compact form did not read back identically";
                continue;
            }
            if (!dryRun) {
                detail::atomicWriteText(file, written);
            }
            result.migrated.push_back(file);
        } catch (const std::exception& e) {
            result.failed[file] = e.what();
        }
    }
    return result;
}

} // namespace morgana::persistence
