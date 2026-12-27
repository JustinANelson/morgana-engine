#include "editor/EventEditorUi.hpp"
#include "editor/EventEditorUiHelpers.hpp"

namespace morgana::editor {

using namespace detail;


void EventEditorUi::clearSelection() {
    hasSelection_ = false;
    selectedBranch_.clear();
    selectedIndex_ = -1;
    rawJsonBranch_.clear();
    rawJsonIndex_ = -1;
    rawJsonBuf_.clear();
    rawJsonError_.clear();
}

EventEditorActions EventEditorUi::render(
    bool* pOpen,
    EventEditSession& session,
    const world::ContentCatalog& catalog,
    int currentMapId,
    bool online
) {
    EventEditorActions actions;
    if (pOpen && !*pOpen) return actions;

    const ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float centerW = std::clamp(disp.x - 636.0f, 520.0f, 760.0f);
    const float centerH = std::clamp(disp.y - 72.0f, 460.0f, 680.0f);
    ImGui::SetNextWindowPos(ImVec2(316.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(centerW, centerH), ImGuiCond_FirstUseEver);

    std::string title = "Event & Common Event Editor";
    if (session.hasDraft() && session.isDirty()) title += " *";
    title += "###EventEditorWindow";

    if (!ImGui::Begin(title.c_str(), pOpen)) {
        ImGui::End();
        return actions;
    }

    // Top-level split: Left list (210px), Right inspector
    ImGui::BeginChild("EventListPane", ImVec2(215.0f, 0.0f), true);
    if (ImGui::BeginTabBar("EventListTabs")) {
        if (ImGui::BeginTabItem("Map Events")) {
            ImGui::Checkbox("Current Map Only", &currentMapOnly_);
            inputTextStd("##EvFilter", filterText_, 64);
            ImGui::SameLine();
            if (ImGui::Button("+ New")) {
                actions.createEventAtMap = true;
                clearSelection();
            }
            ImGui::Separator();

            std::vector<std::pair<int, const nlohmann::json*>> sorted;
            sorted.reserve(catalog.events.size());
            for (const auto& [id, ev] : catalog.events) {
                if (currentMapOnly_ && ev.value("mapId", 0) != currentMapId) continue;
                const std::string name = ev.value("name", "");
                if (!filterText_.empty() &&
                    !containsInsensitive(name, filterText_) &&
                    !containsInsensitive(std::to_string(id), filterText_)) {
                    continue;
                }
                sorted.emplace_back(id, &ev);
            }
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

            ImGui::BeginChild("EvScroll", ImVec2(0, 0), false);
            for (const auto& [id, ev] : sorted) {
                const bool sel = session.hasDraft() && !session.isCommonEvent() && session.draftId() == id;
                char lbl[160]{};
                std::snprintf(lbl, sizeof(lbl), "[%d] %s (%d,%d)",
                              id,
                              ev->value("name", "Event").c_str(),
                              ev->value("tileX", 0),
                              ev->value("tileY", 0));
                if (ImGui::Selectable(lbl, sel)) {
                    actions.selectEventId = id;
                    clearSelection();
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Common Events")) {
            inputTextStd("##CeFilter", filterText_, 64);
            ImGui::SameLine();
            if (ImGui::Button("+ New##CE")) {
                actions.createCommonEvent = true;
                clearSelection();
            }
            ImGui::Separator();

            std::vector<std::pair<int, const nlohmann::json*>> sorted;
            sorted.reserve(catalog.commonEvents.size());
            for (const auto& [id, ce] : catalog.commonEvents) {
                const std::string name = ce.value("name", "");
                if (!filterText_.empty() &&
                    !containsInsensitive(name, filterText_) &&
                    !containsInsensitive(std::to_string(id), filterText_)) {
                    continue;
                }
                sorted.emplace_back(id, &ce);
            }
            std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

            ImGui::BeginChild("CeScroll", ImVec2(0, 0), false);
            for (const auto& [id, ce] : sorted) {
                const bool sel = session.hasDraft() && session.isCommonEvent() && session.draftId() == id;
                char lbl[160]{};
                std::snprintf(lbl, sizeof(lbl), "[%d] %s [%s]",
                              id,
                              ce->value("name", "Common Event").c_str(),
                              ce->value("trigger", "MANUAL").c_str());
                if (ImGui::Selectable(lbl, sel)) {
                    actions.selectCommonEventId = id;
                    clearSelection();
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    // Right inspector pane
    ImGui::BeginChild("EventInspectorPane", ImVec2(0.0f, 0.0f), true);
    if (!session.hasDraft()) {
        ImGui::TextWrapped("Select an event or common event from the left list, click a tile with the Event tool, or click '+ New'.");
        ImGui::EndChild();
        ImGui::End();
        return actions;
    }

    // Header action bar
    ImGui::BeginDisabled(!online || session.savePending);
    if (ImGui::Button(session.savePending ? "Saving..." : "Save Server")) actions.saveServer = true;
    ImGui::SameLine();
    if (ImGui::Button("Test Run")) actions.testRun = true;
    ImGui::EndDisabled();
    if (!session.lastSaveError.empty()) {
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", session.lastSaveError.c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Local")) actions.saveLocal = true;
    ImGui::SameLine();
    ImGui::BeginDisabled(!session.canUndo());
    if (ImGui::Button("Undo")) {
        session.undo();
        clearSelection();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(!session.canRedo());
    if (ImGui::Button("Redo")) {
        session.redo();
        clearSelection();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Revert")) {
        actions.revert = true;
        clearSelection();
    }

    ImGui::Separator();
    {
        constexpr const char* kTemplateLabels[5] = {
            "Simple Dialogue",
            "Shopkeeper (Ref=Shop ID)",
            "Quest Giver (Ref=Quest ID)",
            "Healer / Inn",
            "Teleporter (Ref=Map ID)"
        };
        ImGui::SetNextItemWidth(190.0f);
        ImGui::Combo("Template##EvTpl", &templateIdx_, kTemplateLabels, 5);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f);
        ImGui::InputInt("Ref##EvTplRef", &templateRefId_);
        ImGui::SameLine();
        if (ImGui::Button("Apply Template")) {
            if (session.applyTemplate(static_cast<EventTemplateKind>(templateIdx_), templateRefId_)) {
                clearSelection();
            }
        }
    }

    {
        const auto issues = session.validate(&catalog);
        if (issues.empty()) {
            ImGui::TextColored(ImVec4(0.45f, 0.90f, 0.55f, 1.0f), "Valid event");
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.78f, 0.35f, 1.0f));
            char hdr[48]{};
            std::snprintf(hdr, sizeof(hdr), "Validation Issues (%zu)##EvIssues", issues.size());
            const bool open = ImGui::TreeNode(hdr);
            ImGui::PopStyleColor();
            if (open) {
                for (const auto& msg : issues) {
                    ImGui::BulletText("%s", msg.c_str());
                }
                ImGui::TreePop();
            }
        }
    }

    ImGui::Separator();

    // Draft metadata
    auto& d = session.draftMut();
    if (!session.isCommonEvent()) {
        ImGui::Text("Map Event #%d", session.draftId());
        std::string nameVal = d.value("name", "");
        if (inputTextStd("Name##EvName", nameVal, 128)) {
            session.pushUndoSnapshot();
            d["name"] = nameVal;
        }
        ImGui::SetNextItemWidth(90.0f);
        int mapId = d.value("mapId", currentMapId);
        if (ImGui::InputInt("Map", &mapId)) {
            session.pushUndoSnapshot();
            d["mapId"] = mapId;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        int tx = d.value("tileX", 0);
        if (ImGui::InputInt("X", &tx)) {
            session.pushUndoSnapshot();
            d["tileX"] = tx;
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(90.0f);
        int ty = d.value("tileY", 0);
        if (ImGui::InputInt("Y", &ty)) {
            session.pushUndoSnapshot();
            d["tileY"] = ty;
        }

        // Page selector bar
        ImGui::Separator();
        const int pCount = session.pageCount();
        for (int p = 0; p < pCount; ++p) {
            if (p > 0) ImGui::SameLine();
            const bool active = (p == session.activePageIndex());
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.52f, 0.22f, 1.0f));
            char pLbl[24]{};
            std::snprintf(pLbl, sizeof(pLbl), "Page %d", p + 1);
            if (ImGui::Button(pLbl)) {
                session.setActivePageIndex(p);
                clearSelection();
            }
            if (active) ImGui::PopStyleColor();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("+Page")) {
            session.addPage();
            clearSelection();
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("DupPage")) {
            session.duplicatePage(session.activePageIndex());
            clearSelection();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(pCount <= 1);
        if (ImGui::SmallButton("-Page")) {
            session.removePage(session.activePageIndex());
            clearSelection();
        }
        ImGui::EndDisabled();

        if (d.contains("pages") && d["pages"].is_array() && session.activePageIndex() < static_cast<int>(d["pages"].size())) {
            auto& page = d["pages"][static_cast<std::size_t>(session.activePageIndex())];
            static constexpr const char* kTriggers[3] = {"ACTION_INTERACT", "PLAYER_TOUCH", "AUTORUN_ON_ENTER"};
            ImGui::SetNextItemWidth(175.0f);
            nlohmann::json pageCopy = page;
            if (enumCombo("Trigger", pageCopy, "trigger", kTriggers, "ACTION_INTERACT")) {
                session.pushUndoSnapshot();
                page["trigger"] = pageCopy["trigger"];
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(95.0f);
            int spriteId = page.value("spriteId", 0);
            if (ImGui::InputInt("Sprite", &spriteId)) {
                session.pushUndoSnapshot();
                page["spriteId"] = std::max(0, spriteId);
            }

            if (ImGui::CollapsingHeader("Page Preconditions")) {
                if (!page.contains("condition") || !page["condition"].is_object()) {
                    page["condition"] = EventEditSession::makeDefaultPage(0)["condition"];
                }
                nlohmann::json condCopy = page["condition"];
                bool condChanged = false;
                static constexpr const char* kScopes[2] = {"PLAYER", "WORLD"};
                static constexpr const char* kQuestStatuses[3] = {"(Any)", "IN_PROGRESS", "COMPLETED"};

                condChanged |= editJsonNullableString("Req Switch", condCopy, "requiredSwitchId");
                condChanged |= editJsonBool("Switch Value", condCopy, "requiredSwitchValue", true);
                condChanged |= enumCombo("Switch Scope", condCopy, "switchScope", kScopes, "PLAYER");
                condChanged |= editJsonNullableString("Req Variable", condCopy, "variableId");
                condChanged |= editJsonInt("Min Var Value", condCopy, "minVariableValue", 0);
                condChanged |= enumCombo("Var Scope", condCopy, "variableScope", kScopes, "PLAYER");
                condChanged |= editJsonInt("Req Quest ID", condCopy, "requiredQuestId", 0);

                const std::string curQs = (condCopy.contains("requiredQuestStatus") && condCopy["requiredQuestStatus"].is_string())
                    ? condCopy["requiredQuestStatus"].get<std::string>()
                    : "(Any)";
                int qsIdx = 0;
                for (int i = 0; i < 3; ++i) {
                    if (curQs == kQuestStatuses[i]) { qsIdx = i; break; }
                }
                if (ImGui::Combo("Req Quest Status", &qsIdx, kQuestStatuses, 3)) {
                    if (qsIdx == 0) condCopy["requiredQuestStatus"] = nullptr;
                    else condCopy["requiredQuestStatus"] = kQuestStatuses[qsIdx];
                    condChanged = true;
                }
                condChanged |= editJsonInt("Req Item ID", condCopy, "requiredItemId", 0);
                condChanged |= editJsonInt("Min Level", condCopy, "minPlayerLevel", 1);

                if (condChanged) {
                    session.pushUndoSnapshot();
                    page["condition"] = std::move(condCopy);
                }
            }
        }
    } else {
        ImGui::Text("Common Event #%d", session.draftId());
        std::string nameVal = d.value("name", "");
        if (inputTextStd("Name##CeName", nameVal, 128)) {
            session.pushUndoSnapshot();
            d["name"] = nameVal;
        }
        std::string descVal = d.value("description", "");
        if (inputTextStd("Description", descVal, 256)) {
            session.pushUndoSnapshot();
            d["description"] = descVal;
        }
        static constexpr const char* kCeTriggers[9] = {
            "MANUAL", "ON_TIMER", "ON_LOGIN", "ON_LEVEL_UP",
            "ON_ENTER_TILE", "ON_KILL_NPC", "ON_USE_ITEM", "ON_DEATH", "ON_QUEST_COMPLETE"
        };
        nlohmann::json dCopy = d;
        if (enumCombo("Trigger", dCopy, "trigger", kCeTriggers, "MANUAL")) {
            session.pushUndoSnapshot();
            d["trigger"] = dCopy["trigger"];
        }
        const std::string ceTrig = d.value("trigger", "MANUAL");
        if (ceTrig == "ON_TIMER") {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0f);
            int ticks = d.value("intervalTicks", 200);
            if (ImGui::InputInt("Ticks", &ticks)) {
                session.pushUndoSnapshot();
                d["intervalTicks"] = std::max(1, ticks);
            }
        } else if (ceTrig == "ON_ENTER_TILE" || ceTrig == "ON_KILL_NPC" ||
                   ceTrig == "ON_USE_ITEM" || ceTrig == "ON_QUEST_COMPLETE") {
            std::string filt = d.value("triggerFilter", "");
            if (inputTextStd("Filter (ID/tag)", filt, 64)) {
                session.pushUndoSnapshot();
                d["triggerFilter"] = filt;
            }
        }
    }

    ImGui::Separator();

    // Command Tree + Selected Command Inspector split vertically
    const float availH = ImGui::GetContentRegionAvail().y;
    const float treeH = std::max(140.0f, availH * 0.52f);
    ImGui::BeginChild("CommandTreePane", ImVec2(0.0f, treeH), true);
    ImGui::TextDisabled("Command Steps:");
    renderCommandBranch(session, {}, "root", 0);
    ImGui::EndChild();

    ImGui::BeginChild("CommandInspectorPane", ImVec2(0.0f, 0.0f), true);
    renderSelectedCommandInspector(session, catalog);
    ImGui::EndChild();

    ImGui::EndChild();
    ImGui::End();
    return actions;
}

} // namespace morgana::editor
