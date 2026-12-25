#include "world/MapData.hpp"
#include "world/MapDataHelpers.hpp"

namespace morgana::world {

using namespace detail;

nlohmann::json serializeMapDefinition(const MapDefinition& map, const char* attrDiscriminator) {
    static constexpr const char* kLayerNames[5] = {"GROUND", "MASK_1", "MASK_2", "FRINGE_1", "FRINGE_2"};

    nlohmann::json j = map.extraFields.is_object() ? map.extraFields : nlohmann::json::object();
    j["id"] = map.id;
    j["revision"] = map.revision;
    j["name"] = map.name;
    j["width"] = map.width;
    j["height"] = map.height;
    j["tileSize"] = map.tileSize;
    j["bgmTrackId"] = map.bgmTrackId;
    j["ambientTrackId"] = map.ambientTrackId;
    if (!map.regions.empty()) {
        nlohmann::json jr = nlohmann::json::array();
        for (const auto& reg : map.regions) {
            jr.push_back({
                {"id", reg.id},
                {"name", reg.name},
                {"x", reg.x},
                {"y", reg.y},
                {"width", reg.width},
                {"height", reg.height},
                {"tags", reg.tags},
                {"bgmTrackId", reg.bgmTrackId},
                {"ambientTrackId", reg.ambientTrackId},
                {"weather", reg.weather}
            });
        }
        j["regions"] = std::move(jr);
    }
    j["weather"] = map.weather;
    j["weatherIntensity"] = map.weatherIntensity;
    j["ambientLightHex"] = map.ambientLightHex;
    j["moral"] = map.moral;
    if (map.wallFaceRows > 0) j["walls"] = {{"faceRows", map.wallFaceRows}};
    if (map.island) {
        j["island"] = {{"soilHex", map.islandSoilHex}, {"rockHex", map.islandRockHex}, {"depthTiles", map.islandDepthTiles}};
    }
    if (map.grade) {
        j["grade"] = {{"keyHex", map.gradeKeyHex}, {"shadowHex", map.gradeShadowHex}, {"strength", map.gradeStrength},
                      {"lightFrom", map.gradeLightFrom}, {"vignette", map.gradeVignette}, {"shadows", map.gradeShadows},
                      {"shadowLength", map.gradeShadowLength}};
    }
    if (!map.motesStyle.empty()) {
        j["motes"] = {{"style", map.motesStyle}, {"colorHex", map.motesColorHex}, {"density", map.motesDensity}};
    }
    if (map.indoors) j["isIndoors"] = true;
    if (!map.projection.empty() && map.projection != "orthogonal") j["projection"] = map.projection;

    if (!map.lights.empty()) {
        nlohmann::json jLights = nlohmann::json::array();
        for (const auto& ml : map.lights) {
            bool backedByCellAttr = false;
            if (map.width > 0 && map.height > 0) {
                const int tx = static_cast<int>(std::round(ml.tileX));
                const int ty = static_cast<int>(std::round(ml.tileY));
                if (const auto* c = map.cellAt(tx, ty)) {
                    for (const auto& a : c->attributes) {
                        if (attributeTypeOf(a) == "light_source") {
                            backedByCellAttr = true;
                            break;
                        }
                    }
                }
            }
            if (backedByCellAttr) continue;
            jLights.push_back({
                {"tileX", ml.tileX},
                {"tileY", ml.tileY},
                {"radiusTiles", ml.radiusTiles},
                {"colorHex", ml.colorHex},
                {"intensity", ml.intensity},
                {"flicker", ml.flicker}
            });
        }
        if (!jLights.empty()) {
            j["lights"] = std::move(jLights);
        }
    }

    auto cellToJson = [&](const MapCell& c) -> nlohmann::json {
        nlohmann::json jc = nlohmann::json::object();
        std::vector<nlohmann::json> attrs = c.attributes;
        if (attrs.empty() && c.blocked) {
            attrs.push_back(nlohmann::json{{"_type", "blocked"}});
        }
        if (!attrs.empty()) {
            jc["attribute"] = normalizeAttribute(attrs[0], attrDiscriminator);
            if (attrs.size() > 1) {
                nlohmann::json extras = nlohmann::json::array();
                for (std::size_t ai = 1; ai < attrs.size(); ++ai) {
                    extras.push_back(normalizeAttribute(attrs[ai], attrDiscriminator));
                }
                jc["extraAttributes"] = std::move(extras);
            }
        }
        nlohmann::json jLayers = nlohmann::json::object();
        for (int li = 0; li < 5; ++li) {
            if (!c.layers[static_cast<std::size_t>(li)].has_value()) continue;
            const auto& t = *c.layers[static_cast<std::size_t>(li)];
            nlohmann::json jt{
                {"tilesetId", t.tilesetId},
                {"srcTileX", t.srcTileX},
                {"srcTileY", t.srcTileY}
            };
            if (t.animationFrames > 1) {
                jt["animationFrames"] = t.animationFrames;
                jt["animationSpeedMs"] = t.animationSpeedMs;
                jt["animationFrameStep"] = t.animationFrameStep;
            }
            jLayers[kLayerNames[li]] = std::move(jt);
        }
        if (!jLayers.empty()) {
            jc["layers"] = std::move(jLayers);
        }
        if (c.elevation > 0) jc["elevation"] = c.elevation;
        return jc;
    };

    std::vector<MapCell> palette;
    std::vector<int> indices;
    indices.reserve(map.cells.size());
    for (const auto& c : map.cells) {
        int found = -1;
        for (int pi = 0; pi < static_cast<int>(palette.size()); ++pi) {
            if (palette[static_cast<std::size_t>(pi)] == c) {
                found = pi;
                break;
            }
        }
        if (found < 0) {
            found = static_cast<int>(palette.size());
            palette.push_back(c);
        }
        indices.push_back(found);
    }

    nlohmann::json jPalette = nlohmann::json::array();
    for (const auto& pc : palette) {
        jPalette.push_back(cellToJson(pc));
    }
    j["palette"] = std::move(jPalette);

    nlohmann::json jRuns = nlohmann::json::array();
    std::size_t i = 0;
    while (i < indices.size()) {
        const int val = indices[i];
        std::size_t runLen = 1;
        while (i + runLen < indices.size() && indices[i + runLen] == val) {
            ++runLen;
        }
        jRuns.push_back(static_cast<int>(runLen));
        jRuns.push_back(val);
        i += runLen;
    }
    j["runs"] = std::move(jRuns);
    return j;
}

} // namespace morgana::world
