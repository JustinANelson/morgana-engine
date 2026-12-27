#include "editor/ContentEditorUi.hpp"
#include "editor/ContentSubEditors.hpp"
#include "editor/EditorPickers.hpp"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <vector>

namespace morgana::editor {

namespace {

bool containsInsensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        }
    );
    return it != haystack.end();
}

bool inputTextStd(const char* label, std::string& val, std::size_t bufCap = 256, bool multiline = false, ImVec2 size = ImVec2(0, 0)) {
    std::vector<char> buf(std::max(bufCap, val.size() + 64), '\0');
    std::memcpy(buf.data(), val.data(), std::min(val.size(), buf.size() - 1));
    bool changed = false;
    if (multiline) {
        changed = ImGui::InputTextMultiline(label, buf.data(), buf.size(), size);
    } else {
        changed = ImGui::InputText(label, buf.data(), buf.size());
    }
    if (changed) {
        val = buf.data();
    }
    return changed;
}

} // namespace

void ContentEditorUi::clearRawCache() {
    rawCachedId_ = -1;
    rawJsonBuf_.clear();
    rawJsonError_.clear();
}

ContentEditorActions ContentEditorUi::render(
    bool* pOpen,
    ContentFormSession& session,
    const world::ContentCatalog& catalog,
    const world::GameMetadata& gameMeta,
    assets::AssetStore& assets,
    bool online
) {
    ContentEditorActions actions;
    if (pOpen && !*pOpen) return actions;

    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float centerW = std::clamp(disp.x - 636.0f, 520.0f, 780.0f);
    const float centerH = std::clamp(disp.y - 72.0f, 460.0f, 680.0f);
    ImGui::SetNextWindowPos(ImVec2(316.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(centerW, centerH), ImGuiCond_FirstUseEver);

    std::string title = "Content & Rules Editor";
    if (session.hasDraft() && session.isDirty()) title += " *";
    title += "###ContentEditorWindow";

    if (!ImGui::Begin(title.c_str(), pOpen)) {
        ImGui::End();
        return actions;
    }

    // Category selector buttons (wrapping cleanly)
    const auto& kinds = allContentKinds();
    const float availW = ImGui::GetContentRegionAvail().x;
    float lineX = 0.0f;
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const auto& m = kinds[i];
        const float btnW = ImGui::CalcTextSize(m.displayName).x + 18.0f;
        if (i > 0 && lineX + btnW < availW) {
            ImGui::SameLine();
        } else {
            lineX = 0.0f;
        }
        lineX += btnW + ImGui::GetStyle().ItemSpacing.x;

        const bool active = (activeKind_ == m.kind);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.52f, 0.22f, 1.0f));
        if (ImGui::Button(m.displayName)) {
            activeKind_ = m.kind;
            actions.selectKind = m.kind;
            clearRawCache();
        }
        if (active) ImGui::PopStyleColor();
    }

    ImGui::Separator();

    const auto& meta = contentKindMeta(activeKind_);

    if (!meta.isSingleton) {
        ImGui::BeginChild("ContentListPane", ImVec2(215.0f, 0.0f), true);
        inputTextStd("##ContentFilter", filterText_, 64);
        if (ImGui::Button("+ New")) {
            actions.selectKind = activeKind_;
            actions.createNew = true;
            clearRawCache();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!session.hasDraft() || session.kind() != activeKind_);
        if (ImGui::Button("Dup")) {
            actions.duplicateCurrent = true;
            clearRawCache();
        }
        ImGui::EndDisabled();
        ImGui::Separator();

        auto mapIt = catalog.rawByFolder.find(meta.folderKey);
        std::vector<std::pair<int, const nlohmann::json*>> sorted;
        if (mapIt != catalog.rawByFolder.end()) {
            sorted.reserve(mapIt->second.size());
            for (const auto& [id, obj] : mapIt->second) {
                const std::string name = obj.value("name", "");
                if (!filterText_.empty() &&
                    !containsInsensitive(name, filterText_) &&
                    !containsInsensitive(std::to_string(id), filterText_)) {
                    continue;
                }
                sorted.emplace_back(id, &obj);
            }
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        }

        ImGui::BeginChild("ContentListScroll", ImVec2(0.0f, 0.0f), false);
        for (const auto& [id, obj] : sorted) {
            const bool sel = session.hasDraft() && session.kind() == activeKind_ && session.draftId() == id;
            char lbl[160]{};
            std::snprintf(lbl, sizeof(lbl), "[%d] %s", id, obj->value("name", meta.displayName).c_str());
            if (ImGui::Selectable(lbl, sel)) {
                actions.selectKind = activeKind_;
                actions.selectId = id;
                clearRawCache();
            }
        }
        ImGui::EndChild();
        ImGui::EndChild();

        ImGui::SameLine();
    }

    ImGui::BeginChild("ContentFormPane", ImVec2(0.0f, 0.0f), true);
    if (!session.hasDraft() || session.kind() != activeKind_) {
        if (meta.isSingleton) {
            actions.selectKind = activeKind_;
        }
        ImGui::TextWrapped("Select a %s entry from the list or click '+ New' to create one.", meta.displayName);
        ImGui::EndChild();
        ImGui::End();
        return actions;
    }

    // Header bar
    ImGui::BeginDisabled(!online || session.savePending);
    if (ImGui::Button(session.savePending ? "Saving..." : "Save Server")) actions.saveServer = true;
    ImGui::EndDisabled();
    if (!session.lastSaveError.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", session.lastSaveError.c_str());
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(activeKind_ == ContentKind::MODULES);
    if (ImGui::Button("Save Local")) actions.saveLocal = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!session.canUndo());
    if (ImGui::Button("Undo")) {
        session.undo();
        clearRawCache();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!session.canRedo());
    if (ImGui::Button("Redo")) {
        session.redo();
        clearRawCache();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Revert")) {
        actions.revert = true;
        clearRawCache();
    }

    ImGui::Separator();

    if (activeKind_ == ContentKind::MODULES) {
        renderGroupedModulesEditor(session, customModuleKey_);
    } else {
        if (!meta.isSingleton) {
            ImGui::Text("%s #%d", meta.displayName, session.draftId());
        } else {
            ImGui::Text("%s", meta.displayName);
        }

        const auto& d = session.draft();
        for (const auto& f : fieldsForKind(activeKind_)) {
            ImGui::PushID(f.key);
            const std::string fk(f.key);
            if (f.type == FieldType::INT && fk == "iconId") {
                nlohmann::json copy = d;
                if (pickers::iconPickerField(f.label, copy, f.key, assets, catalog, f.defaultInt)) {
                    session.setField(f.key, copy[f.key]);
                }
            } else if (f.type == FieldType::INT && (fk == "spriteId" || fk == "intactSpriteId" || fk == "depletedSpriteId")) {
                nlohmann::json copy = d;
                if (pickers::spritePickerField(f.label, copy, f.key, assets, catalog, f.defaultInt)) {
                    session.setField(f.key, copy[f.key]);
                }
            } else if (f.type == FieldType::INT && (fk == "shopId" || fk == "eventId" || fk == "animationId" ||
                       fk == "outputItemId" || fk == "rewardItemId" || fk == "currencyItemId" ||
                       fk == "teachSpellId" || fk == "nextTierItemId" || fk == "requiredAmmoItemId")) {
                const char* folder =
                    fk == "shopId" ? "shops" :
                    fk == "eventId" ? "events" :
                    fk == "animationId" ? "animations" :
                    fk == "teachSpellId" ? "spells" : "items";
                nlohmann::json copy = d;
                if (pickers::folderCatalogCombo(f.label, copy, f.key, catalog, folder, true, f.defaultInt)) {
                    session.setField(f.key, copy[f.key]);
                }
            } else {
                switch (f.type) {
                    case FieldType::STRING: {
                        std::string v = (d.contains(f.key) && d[f.key].is_string()) ? d[f.key].get<std::string>() : std::string(f.defaultStr ? f.defaultStr : "");
                        if (inputTextStd(f.label, v, 256)) {
                            session.setField(f.key, v);
                        }
                        break;
                    }
                    case FieldType::MULTILINE: {
                        std::string v = (d.contains(f.key) && d[f.key].is_string()) ? d[f.key].get<std::string>() : std::string(f.defaultStr ? f.defaultStr : "");
                        if (inputTextStd(f.label, v, 1024, true, ImVec2(0.0f, 54.0f))) {
                            session.setField(f.key, v);
                        }
                        break;
                    }
                    case FieldType::INT: {
                        int v = (d.contains(f.key) && d[f.key].is_number_integer()) ? d[f.key].get<int>() : f.defaultInt;
                        if (ImGui::InputInt(f.label, &v)) {
                            session.setField(f.key, v);
                        }
                        break;
                    }
                    case FieldType::FLOAT: {
                        float v = (d.contains(f.key) && d[f.key].is_number()) ? d[f.key].get<float>() : f.defaultFloat;
                        if (ImGui::InputFloat(f.label, &v, 0.1f, 1.0f, "%.2f")) {
                            session.setField(f.key, v);
                        }
                        break;
                    }
                    case FieldType::BOOL: {
                        bool v = (d.contains(f.key) && d[f.key].is_boolean()) ? d[f.key].get<bool>() : f.defaultBool;
                        if (ImGui::Checkbox(f.label, &v)) {
                            session.setField(f.key, v);
                        }
                        break;
                    }
                    case FieldType::ENUM: {
                        const std::string cur = (d.contains(f.key) && d[f.key].is_string()) ? d[f.key].get<std::string>() : std::string(f.defaultStr ? f.defaultStr : "");
                        int idx = 0;
                        for (int i = 0; i < static_cast<int>(f.enumOptions.size()); ++i) {
                            if (cur == f.enumOptions[static_cast<std::size_t>(i)]) { idx = i; break; }
                        }
                        if (!f.enumOptions.empty() && ImGui::Combo(f.label, &idx, f.enumOptions.data(), static_cast<int>(f.enumOptions.size()))) {
                            session.setField(f.key, std::string(f.enumOptions[static_cast<std::size_t>(idx)]));
                        }
                        break;
                    }
                }
            }
            ImGui::PopID();
        }

        renderDynamicGameMaps(session, gameMeta);
        renderContentArraySubEditors(session, catalog);
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Raw JSON")) {
        const int curId = session.draftId();
        if (rawCachedKind_ != activeKind_ || rawCachedId_ != curId || rawJsonBuf_.empty()) {
            rawCachedKind_ = activeKind_;
            rawCachedId_ = curId;
            rawJsonBuf_ = session.draft().dump(2);
            rawJsonError_.clear();
        }
        inputTextStd("##ContentRawJson", rawJsonBuf_, 4096, true, ImVec2(-1.0f, 160.0f));
        if (ImGui::Button("Apply Raw JSON")) {
            try {
                nlohmann::json parsed = nlohmann::json::parse(rawJsonBuf_);
                if (!parsed.is_object()) {
                    rawJsonError_ = "Document must be a JSON object.";
                } else {
                    session.pushUndoSnapshot();
                    session.draftMut() = std::move(parsed);
                    rawJsonError_.clear();
                }
            } catch (const std::exception& ex) {
                rawJsonError_ = ex.what();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Refresh JSON")) {
            rawJsonBuf_ = session.draft().dump(2);
            rawJsonError_.clear();
        }
        if (!rawJsonError_.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", rawJsonError_.c_str());
        }
    }

    ImGui::EndChild();
    ImGui::End();
    return actions;
}

void ContentEditorUi::renderDynamicGameMaps(ContentFormSession& session, const world::GameMetadata& gameMeta) {
    auto& d = session.draftMut();
    std::vector<std::pair<std::string, std::string>> attrKeys;
    for (const auto& a : gameMeta.attributes) {
        attrKeys.emplace_back(a.id, a.name.empty() ? a.id : a.name);
    }
    std::vector<std::pair<std::string, std::string>> vitalKeys;
    for (const auto& v : gameMeta.vitals) {
        vitalKeys.emplace_back(v.id, v.name.empty() ? v.id : v.name);
    }

    if (activeKind_ == ContentKind::ITEM) {
        pickers::dynamicIntMapEditor("Attribute Requirements", d, "attributeReq", attrKeys, session);
        pickers::dynamicIntMapEditor("Attribute Bonuses", d, "attributeBonuses", attrKeys, session);
        pickers::dynamicIntMapEditor("Vital Max Bonuses", d, "vitalMaxBonuses", vitalKeys, session);
        pickers::dynamicIntMapEditor("Restore On Use", d, "restore", vitalKeys, session);
    } else if (activeKind_ == ContentKind::NPC) {
        pickers::dynamicIntMapEditor("NPC Attributes", d, "attributes", attrKeys, session);
        pickers::dynamicIntMapEditor("NPC Vitals", d, "vitals", vitalKeys, session);
    } else if (activeKind_ == ContentKind::SPELL || activeKind_ == ContentKind::ACTION_SKILL) {
        pickers::dynamicIntMapEditor("Vital Costs", d, "costs", vitalKeys, session);
    } else if (activeKind_ == ContentKind::CLASS) {
        pickers::dynamicIntMapEditor("Base Attributes", d, "baseAttributes", attrKeys, session);
    }
}

} // namespace morgana::editor
