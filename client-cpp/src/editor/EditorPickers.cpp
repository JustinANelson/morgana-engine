#include "editor/EditorPickers.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>

namespace morgana::editor::pickers {

namespace {

bool containsCI(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    auto it = std::search(hay.begin(), hay.end(), needle.begin(), needle.end(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
    return it != hay.end();
}

} // namespace

bool iconPickerField(
    const char* label,
    nlohmann::json& doc,
    const char* key,
    assets::AssetStore& assets,
    const world::ContentCatalog& catalog,
    int defaultVal
) {
    bool changed = false;
    int val = (doc.contains(key) && doc[key].is_number_integer()) ? doc[key].get<int>() : defaultVal;
    ImGui::PushID(key);
    if (SDL_Texture* tex = val > 0 ? assets.getIcon(val) : nullptr) {
        ImGui::Image(reinterpret_cast<ImTextureID>(tex), ImVec2(22.0f, 22.0f));
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(95.0f);
    if (ImGui::InputInt(label, &val)) {
        val = std::max(0, val);
        doc[key] = val;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Pick...")) {
        ImGui::OpenPopup("##IconGridPopup");
    }
    if (ImGui::BeginPopup("##IconGridPopup")) {
        ImGui::TextDisabled("Select Icon (0 = None)");
        if (ImGui::SmallButton("0 (None)")) {
            doc[key] = 0;
            changed = true;
            ImGui::CloseCurrentPopup();
        }
        std::set<int> candidateIds;
        for (int i = 1; i <= 64; ++i) candidateIds.insert(i);
        for (const auto& [_, it] : catalog.items) {
            if (it.iconId > 0) candidateIds.insert(it.iconId);
        }
        int col = 0;
        for (int cid : candidateIds) {
            SDL_Texture* t = assets.getIcon(cid);
            if (!t) continue;
            if (col > 0 && col % 6 != 0) ImGui::SameLine();
            ImGui::PushID(cid);
            const bool selected = (cid == val);
            if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.75f, 0.58f, 0.26f, 1.0f));
            if (ImGui::ImageButton("##ico", reinterpret_cast<ImTextureID>(t), ImVec2(28.0f, 28.0f))) {
                doc[key] = cid;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Icon #%d", cid);
            if (selected) ImGui::PopStyleColor();
            ImGui::PopID();
            col++;
        }
        if (col == 0) ImGui::TextDisabled("No icon PNGs loaded.");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

bool folderCatalogCombo(
    const char* label,
    nlohmann::json& doc,
    const char* key,
    const world::ContentCatalog& catalog,
    const char* folderKey,
    bool allowZero,
    int defaultVal
) {
    bool changed = false;
    int curId = (doc.contains(key) && doc[key].is_number_integer()) ? doc[key].get<int>() : defaultVal;
    ImGui::PushID(key);
    ImGui::SetNextItemWidth(90.0f);
    if (ImGui::InputInt("##id", &curId)) {
        curId = std::max(allowZero ? 0 : 1, curId);
        doc[key] = curId;
        changed = true;
    }

    auto folderIt = catalog.rawByFolder.find(folderKey);
    if (folderIt != catalog.rawByFolder.end() && !folderIt->second.empty()) {
        ImGui::SameLine();
        std::string preview = curId == 0 ? "(None)" : ("#" + std::to_string(curId));
        if (auto recIt = folderIt->second.find(curId); recIt != folderIt->second.end()) {
            preview = "#" + std::to_string(curId) + " " + recIt->second.value("name", "");
        }
        static char searchBuf[64]{};
        if (ImGui::BeginCombo(label, preview.c_str())) {
            ImGui::InputTextWithHint("##search", "Filter...", searchBuf, sizeof(searchBuf));
            if (allowZero && ImGui::Selectable("0 (None)", curId == 0)) {
                doc[key] = 0;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            std::vector<std::pair<int, std::string>> entries;
            entries.reserve(folderIt->second.size());
            for (const auto& [rid, obj] : folderIt->second) {
                std::string nm = obj.value("name", "");
                if (!containsCI(nm, searchBuf) && !containsCI(std::to_string(rid), searchBuf)) continue;
                entries.emplace_back(rid, std::move(nm));
            }
            std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& [rid, nm] : entries) {
                char row[160]{};
                std::snprintf(row, sizeof(row), "#%d %s", rid, nm.c_str());
                const bool sel = (rid == curId);
                if (ImGui::Selectable(row, sel)) {
                    doc[key] = rid;
                    changed = true;
                    searchBuf[0] = '\0';
                    ImGui::CloseCurrentPopup();
                }
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    } else {
        ImGui::SameLine();
        ImGui::TextUnformatted(label);
    }
    ImGui::PopID();
    return changed;
}

bool dynamicIntMapEditor(
    const char* headerLabel,
    nlohmann::json& doc,
    const char* mapKey,
    const std::vector<std::pair<std::string, std::string>>& definedKeys,
    ContentFormSession& session
) {
    if (definedKeys.empty()) return false;
    bool changed = false;
    if (!ImGui::CollapsingHeader(headerLabel)) return false;
    ImGui::PushID(mapKey);
    const nlohmann::json existing = (doc.contains(mapKey) && doc[mapKey].is_object())
        ? doc[mapKey]
        : nlohmann::json::object();

    for (const auto& [k, label] : definedKeys) {
        int val = existing.contains(k) && existing[k].is_number_integer() ? existing[k].get<int>() : 0;
        std::string rowLabel = label + " (" + k + ")";
        ImGui::SetNextItemWidth(100.0f);
        if (ImGui::InputInt(rowLabel.c_str(), &val)) {
            session.pushUndoSnapshot();
            if (!doc.contains(mapKey) || !doc[mapKey].is_object()) doc[mapKey] = nlohmann::json::object();
            if (val == 0) doc[mapKey].erase(k);
            else doc[mapKey][k] = val;
            changed = true;
        }
    }

    // Show preserved unknown keys so nothing authored outside game.json is hidden or dropped.
    int extraCount = 0;
    if (doc.contains(mapKey) && doc[mapKey].is_object()) {
        for (const auto& [ek, _] : doc[mapKey].items()) {
            bool known = false;
            for (const auto& [dk, __] : definedKeys) {
                if (dk == ek) { known = true; break; }
            }
            if (!known) extraCount++;
        }
    }
    if (extraCount > 0) {
        ImGui::TextDisabled("(+%d custom key(s) preserved in JSON)", extraCount);
    }
    ImGui::PopID();
    return changed;
}

} // namespace morgana::editor::pickers
