#include "editor/MapPropertiesUi.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <vector>

namespace morgana::editor {

MapPropertiesResult MapPropertiesUi::render(
    MapEditSession& session,
    const world::ContentCatalog& catalog,
    float dispW,
    float dispH,
    bool resetLayout
) {
    MapPropertiesResult res;
    if (!session.hasDraft()) return res;
    auto& map = session.draftMut();
    if (resizeMapId_ != map.id) {
        resizeMapId_ = map.id;
        resizeW_ = map.width;
        resizeH_ = map.height;
    }

    const ImGuiCond layoutCond = resetLayout ? ImGuiCond_Always : ImGuiCond_FirstUseEver;
    ImGui::SetNextWindowPos(ImVec2(std::max(320.0f, dispW - 312.0f), 48.0f), layoutCond);
    ImGui::SetNextWindowSize(ImVec2(300.0f, std::clamp(dispH * 0.62f, 360.0f, 540.0f)), layoutCond);
    if (!ImGui::Begin("Map Properties & Lights")) {
        ImGui::End();
        return res;
    }

    ImGui::Text("Map #%d (%dx%d)", map.id, map.width, map.height);
    char nameBuf[96]{};
    std::snprintf(nameBuf, sizeof(nameBuf), "%s", map.name.c_str());
    if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf))) {
        map.name = nameBuf;
        res.draftModified = true;
    }

    constexpr const char* kMorals[4] = {"SAFE_ZONE", "OPEN_PVP", "ARENA", "INSTANCED_DUNGEON"};
    int mIdx = 0;
    for (int i = 0; i < 4; ++i) {
        if (map.moral == kMorals[i]) { mIdx = i; break; }
    }
    if (ImGui::Combo("Rules (Moral)", &mIdx, kMorals, 4)) {
        map.moral = kMorals[mIdx];
        res.draftModified = true;
    }

    if (ImGui::Checkbox("Indoors", &map.indoors)) res.draftModified = true;
    ImGui::SameLine();
    bool instanced = map.extraFields.is_object() && map.extraFields.value("instanced", false);
    if (ImGui::Checkbox("Instanced", &instanced)) {
        if (!map.extraFields.is_object()) map.extraFields = nlohmann::json::object();
        map.extraFields["instanced"] = instanced;
        res.draftModified = true;
    }

    char bgmBuf[64]{};
    std::snprintf(bgmBuf, sizeof(bgmBuf), "%s", map.bgmTrackId.c_str());
    if (ImGui::InputText("BGM Track", bgmBuf, sizeof(bgmBuf))) {
        map.bgmTrackId = bgmBuf;
        res.draftModified = true;
    }
    char ambientBuf[64]{};
    std::snprintf(ambientBuf, sizeof(ambientBuf), "%s", map.ambientTrackId.c_str());
    if (ImGui::InputText("Ambient Track", ambientBuf, sizeof(ambientBuf))) {
        map.ambientTrackId = ambientBuf;
        res.draftModified = true;
    }

    int wIdx = 0;
    for (int i = 0; i < static_cast<int>(kMapWeatherTypes.size()); ++i) {
        if (map.weather == kMapWeatherTypes[static_cast<std::size_t>(i)]) { wIdx = i; break; }
    }
    if (ImGui::Combo("Weather", &wIdx, kMapWeatherTypes.data(), static_cast<int>(kMapWeatherTypes.size()))) {
        map.weather = kMapWeatherTypes[static_cast<std::size_t>(wIdx)];
        res.draftModified = true;
    }
    if (ImGui::SliderFloat("Weather Int.", &map.weatherIntensity, 0.0f, 1.0f, "%.2f")) {
        res.draftModified = true;
    }
    char ambBuf[16]{};
    std::snprintf(ambBuf, sizeof(ambBuf), "%s", map.ambientLightHex.c_str());
    if (ImGui::InputText("Ambient Hex", ambBuf, sizeof(ambBuf))) {
        map.ambientLightHex = ambBuf;
        res.draftModified = true;
    }

    if (ImGui::CollapsingHeader("Neighbors")) {
        if (!map.extraFields.is_object()) map.extraFields = nlohmann::json::object();
        if (!map.extraFields.contains("neighbors") || !map.extraFields["neighbors"].is_object()) {
            map.extraFields["neighbors"] = nlohmann::json::object();
        }
        auto& neigh = map.extraFields["neighbors"];
        struct NRow { const char* key; const char* lbl; };
        constexpr NRow kDirs[4] = {
            {"northMapId", "North"}, {"southMapId", "South"},
            {"eastMapId", "East"}, {"westMapId", "West"}
        };
        for (const auto& nr : kDirs) {
            int nid = neigh.value(nr.key, 0);
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::InputInt(nr.lbl, &nid)) {
                neigh[nr.key] = std::max(0, nid);
                res.draftModified = true;
            }
        }
    }

    if (ImGui::CollapsingHeader("Resize Map")) {
        ImGui::SetNextItemWidth(75.0f);
        ImGui::InputInt("Width", &resizeW_);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(75.0f);
        ImGui::InputInt("Height", &resizeH_);
        if (ImGui::Button("Apply Resize")) {
            if (session.resize(resizeW_, resizeH_)) {
                res.draftModified = true;
            }
        }
    }

    if (ImGui::CollapsingHeader(("Point Lights (" + std::to_string(map.lights.size()) + ")").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
        int removeIdx = -1;
        for (int li = 0; li < static_cast<int>(map.lights.size()); ++li) {
            ImGui::PushID(li);
            auto& ml = map.lights[static_cast<std::size_t>(li)];
            ImGui::Text("Light %d (%.0f, %.0f)", li + 1, ml.tileX, ml.tileY);
            ImGui::SameLine();
            if (ImGui::SmallButton("Delete")) removeIdx = li;
            if (ImGui::SliderFloat("Rad", &ml.radiusTiles, 0.5f, 12.0f, "%.1f")) res.draftModified = true;
            if (ImGui::SliderFloat("Int", &ml.intensity, 0.0f, 1.5f, "%.2f")) res.draftModified = true;
            if (ImGui::Checkbox("Flicker", &ml.flicker)) res.draftModified = true;
            ImGui::Separator();
            ImGui::PopID();
        }
        if (removeIdx >= 0) {
            map.lights.erase(map.lights.begin() + removeIdx);
            res.draftModified = true;
        }
    }

    auto mapIt = catalog.rawByFolder.find("maps");
    const std::size_t mapCount = (mapIt != catalog.rawByFolder.end()) ? mapIt->second.size() : 0;
    if (ImGui::CollapsingHeader(("Map Switcher (" + std::to_string(mapCount) + ")").c_str())) {
        if (ImGui::Button("+ New Map")) {
            res.createNewMap = true;
        }
        if (mapIt != catalog.rawByFolder.end() && !mapIt->second.empty()) {
            std::vector<std::pair<int, std::string>> sorted;
            for (const auto& [mid, obj] : mapIt->second) {
                sorted.emplace_back(mid, obj.value("name", "Map"));
            }
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& [mid, nm] : sorted) {
                char row[160]{};
                std::snprintf(row, sizeof(row), "#%d %s", mid, nm.c_str());
                if (ImGui::Selectable(row, mid == map.id) && mid != map.id) {
                    res.switchMapId = mid;
                }
            }
        }
    }

    ImGui::End();
    return res;
}

} // namespace morgana::editor
