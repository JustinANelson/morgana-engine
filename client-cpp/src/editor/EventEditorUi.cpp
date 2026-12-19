#include "editor/EventEditorUi.hpp"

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

template <int N>
bool enumCombo(const char* label, nlohmann::json& obj, const char* key, const char* const (&options)[N], const char* defaultVal) {
    const std::string cur = obj.contains(key) && obj[key].is_string() ? obj[key].get<std::string>() : std::string(defaultVal);
    int idx = 0;
    for (int i = 0; i < N; ++i) {
        if (cur == options[i]) { idx = i; break; }
    }
    if (ImGui::Combo(label, &idx, options, N)) {
        obj[key] = options[idx];
        return true;
    }
    return false;
}

bool editJsonString(const char* label, nlohmann::json& obj, const char* key, const char* fallback = "", std::size_t cap = 256, bool multiline = false, ImVec2 size = ImVec2(0, 0)) {
    std::string val = (obj.contains(key) && obj[key].is_string()) ? obj[key].get<std::string>() : std::string(fallback);
    if (inputTextStd(label, val, cap, multiline, size)) {
        obj[key] = val;
        return true;
    }
    return false;
}

bool editJsonNullableString(const char* label, nlohmann::json& obj, const char* key) {
    std::string val = (obj.contains(key) && obj[key].is_string()) ? obj[key].get<std::string>() : std::string();
    if (inputTextStd(label, val, 128)) {
        if (val.empty()) obj[key] = nullptr;
        else obj[key] = val;
        return true;
    }
    return false;
}

bool editJsonInt(const char* label, nlohmann::json& obj, const char* key, int fallback = 0) {
    int val = (obj.contains(key) && obj[key].is_number_integer()) ? obj[key].get<int>() : fallback;
    if (ImGui::InputInt(label, &val)) {
        obj[key] = val;
        return true;
    }
    return false;
}

bool editJsonBool(const char* label, nlohmann::json& obj, const char* key, bool fallback = false) {
    bool val = (obj.contains(key) && obj[key].is_boolean()) ? obj[key].get<bool>() : fallback;
    if (ImGui::Checkbox(label, &val)) {
        obj[key] = val;
        return true;
    }
    return false;
}

template <typename MapT>
bool catalogPickerCombo(const char* label, nlohmann::json& obj, const char* key, const MapT& map, int fallback = 1) {
    bool changed = editJsonInt(label, obj, key, fallback);
    if (map.empty()) return changed;
    const int curId = obj.value(key, fallback);
    std::string preview = "#" + std::to_string(curId);
    if (auto it = map.find(curId); it != map.end()) {
        preview = "#" + std::to_string(it->first) + " " + it->second.name;
    }
    std::string comboId = std::string("Pick ") + label;
    if (ImGui::BeginCombo(comboId.c_str(), preview.c_str())) {
        for (const auto& [id, entry] : map) {
            const bool sel = (id == curId);
            const std::string lbl = "#" + std::to_string(id) + " " + entry.name;
            if (ImGui::Selectable(lbl.c_str(), sel)) {
                obj[key] = id;
                changed = true;
            }
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

void editEventCondition(const char* idPrefix, nlohmann::json& cond, bool& modified) {
    ImGui::PushID(idPrefix);
    static constexpr const char* kCondTypes[9] = {
        "SWITCH", "VARIABLE", "HAS_ITEM", "QUEST", "LEVEL", "CLASS", "KNOWS_SPELL", "CHANCE", "GUILD_HOLDS_AREA"
    };
    static constexpr const char* kComparisons[6] = {
        "EQUAL", "NOT_EQUAL", "AT_LEAST", "AT_MOST", "GREATER", "LESS"
    };
    static constexpr const char* kQuestChecks[4] = {
        "NOT_STARTED", "IN_PROGRESS", "READY_TO_COMPLETE", "COMPLETED"
    };
    static constexpr const char* kScopes[2] = {"PLAYER", "WORLD"};

    modified |= enumCombo("Type", cond, "type", kCondTypes, "SWITCH");
    const std::string ctype = cond.value("type", "SWITCH");
    if (ctype == "SWITCH" || ctype == "VARIABLE") {
        modified |= editJsonString("Key", cond, "key", "");
        modified |= enumCombo("Scope", cond, "scope", kScopes, "PLAYER");
    }
    if (ctype == "HAS_ITEM" || ctype == "QUEST" || ctype == "CLASS" || ctype == "KNOWS_SPELL") {
        modified |= editJsonInt("Target ID", cond, "targetId", 0);
    }
    if (ctype == "QUEST") {
        modified |= enumCombo("Quest State", cond, "quest", kQuestChecks, "COMPLETED");
    } else if (ctype == "SWITCH") {
        bool isOn = cond.value("value", 1) != 0;
        if (ImGui::Checkbox("Switch Is ON", &isOn)) {
            cond["value"] = isOn ? 1 : 0;
            modified = true;
        }
    } else {
        if (ctype == "VARIABLE" || ctype == "LEVEL") {
            modified |= enumCombo("Comparison", cond, "comparison", kComparisons, "AT_LEAST");
        }
        modified |= editJsonInt("Value", cond, "value", 1);
    }
    ImGui::PopID();
}

ImVec4 categoryColor(const std::string& pkt) {
    if (pkt == "dialogue" || pkt == "message" || pkt == "show_picture" || pkt == "text_input") {
        return ImVec4(0.55f, 0.85f, 1.0f, 1.0f);
    }
    if (pkt == "if" || pkt == "loop" || pkt == "break_loop" || pkt == "label" || pkt == "jump_to_label" || pkt == "stop") {
        return ImVec4(1.0f, 0.78f, 0.35f, 1.0f);
    }
    if (pkt == "give_item" || pkt == "take_item" || pkt == "give_xp" || pkt == "teach_spell") {
        return ImVec4(0.55f, 0.95f, 0.62f, 1.0f);
    }
    return ImVec4(0.85f, 0.75f, 1.0f, 1.0f);
}

} // namespace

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
    ImGui::BeginDisabled(!online);
    if (ImGui::Button("Save Server")) actions.saveServer = true;
    ImGui::SameLine();
    if (ImGui::Button("Test Run")) actions.testRun = true;
    ImGui::EndDisabled();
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
        const auto issues = session.validate();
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
        static constexpr const char* kCeTriggers[4] = {"MANUAL", "ON_TIMER", "ON_LOGIN", "ON_LEVEL_UP"};
        nlohmann::json dCopy = d;
        if (enumCombo("Trigger", dCopy, "trigger", kCeTriggers, "MANUAL")) {
            session.pushUndoSnapshot();
            d["trigger"] = dCopy["trigger"];
        }
        if (d.value("trigger", "MANUAL") == "ON_TIMER") {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0f);
            int ticks = d.value("intervalTicks", 200);
            if (ImGui::InputInt("Ticks", &ticks)) {
                session.pushUndoSnapshot();
                d["intervalTicks"] = std::max(1, ticks);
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

void EventEditorUi::renderCommandBranch(
    EventEditSession& session,
    const BranchPath& path,
    const char* branchId,
    int depth
) {
    const nlohmann::json* cmds = session.resolveBranch(path);
    if (!cmds || !cmds->is_array()) return;

    ImGui::PushID(branchId);
    const float indent = static_cast<float>(depth) * 14.0f;
    if (indent > 0.0f) ImGui::Indent(indent);

    const int n = static_cast<int>(cmds->size());
    for (int i = 0; i < n; ++i) {
        const auto& cmd = (*cmds)[static_cast<std::size_t>(i)];
        const std::string pkt = cmd.contains("pkt") && cmd["pkt"].is_string()
            ? cmd["pkt"].get<std::string>()
            : "unknown";
        const bool isSelected = hasSelection_ && selectedBranch_ == path && selectedIndex_ == i;

        ImGui::PushID(i);

        // Compact reorder/dup/delete buttons
        ImGui::BeginDisabled(i == 0);
        if (ImGui::SmallButton("^")) {
            session.moveCommand(path, i, -1);
            if (isSelected) selectedIndex_ = i - 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 >= n);
        if (ImGui::SmallButton("v")) {
            session.moveCommand(path, i, +1);
            if (isSelected) selectedIndex_ = i + 1;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::SmallButton("+")) {
            session.duplicateCommand(path, i);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) {
            session.removeCommand(path, i);
            if (isSelected) clearSelection();
            ImGui::PopID();
            break;
        }
        ImGui::SameLine();

        ImGui::PushStyleColor(ImGuiCol_Text, categoryColor(pkt));
        char rowLbl[192]{};
        std::snprintf(rowLbl, sizeof(rowLbl), "%d. [%s] %s", i + 1, pkt.c_str(), describeCommand(cmd).c_str());
        if (ImGui::Selectable(rowLbl, isSelected)) {
            hasSelection_ = true;
            selectedBranch_ = path;
            selectedIndex_ = i;
        }
        ImGui::PopStyleColor();

        // Render nested branches inline
        if (pkt == "dialogue" && cmd.contains("choices") && cmd["choices"].is_array()) {
            const auto& choices = cmd["choices"];
            for (int ci = 0; ci < static_cast<int>(choices.size()); ++ci) {
                const std::string chLbl = choices[static_cast<std::size_t>(ci)].value("label", "Choice");
                ImGui::Indent(14.0f);
                ImGui::TextColored(ImVec4(0.95f, 0.85f, 0.45f, 1.0f), "Choice %d: \"%s\"", ci + 1, chLbl.c_str());
                ImGui::Unindent(14.0f);
                BranchPath childPath = path;
                childPath.push_back(BranchSegment{i, "choices", ci});
                char bId[32]{};
                std::snprintf(bId, sizeof(bId), "ch_%d", ci);
                renderCommandBranch(session, childPath, bId, depth + 1);
            }
        } else if (pkt == "if") {
            ImGui::Indent(14.0f);
            ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.62f, 1.0f), "Then:");
            ImGui::Unindent(14.0f);
            BranchPath thenPath = path;
            thenPath.push_back(BranchSegment{i, "then", -1});
            renderCommandBranch(session, thenPath, "then", depth + 1);

            ImGui::Indent(14.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.55f, 1.0f), "Otherwise:");
            ImGui::Unindent(14.0f);
            BranchPath elsePath = path;
            elsePath.push_back(BranchSegment{i, "otherwise", -1});
            renderCommandBranch(session, elsePath, "otherwise", depth + 1);
        } else if (pkt == "loop") {
            ImGui::Indent(14.0f);
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "Loop Body:");
            ImGui::Unindent(14.0f);
            BranchPath loopPath = path;
            loopPath.push_back(BranchSegment{i, "commands", -1});
            renderCommandBranch(session, loopPath, "loop", depth + 1);
        }

        ImGui::PopID();
    }

    // "+ Add Step" bar for this branch
    const auto& cat = eventCommandCatalog();
    ImGui::SetNextItemWidth(170.0f);
    const char* preview = (addStepCatalogIdx_ >= 0 && addStepCatalogIdx_ < static_cast<int>(cat.size()))
        ? cat[static_cast<std::size_t>(addStepCatalogIdx_)].label
        : "Select Step";
    if (ImGui::BeginCombo("##AddStepCombo", preview)) {
        for (int k = 0; k < static_cast<int>(cat.size()); ++k) {
            const bool sel = (k == addStepCatalogIdx_);
            char itemLbl[96]{};
            std::snprintf(itemLbl, sizeof(itemLbl), "%s: %s", cat[static_cast<std::size_t>(k)].category, cat[static_cast<std::size_t>(k)].label);
            if (ImGui::Selectable(itemLbl, sel)) {
                addStepCatalogIdx_ = k;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+ Add Step")) {
        if (addStepCatalogIdx_ >= 0 && addStepCatalogIdx_ < static_cast<int>(cat.size())) {
            const nlohmann::json newCmd = makeDefaultCommand(cat[static_cast<std::size_t>(addStepCatalogIdx_)].pktType);
            session.addCommand(path, newCmd);
            hasSelection_ = true;
            selectedBranch_ = path;
            selectedIndex_ = n;
        }
    }
    struct QuickBtn { const char* lbl; const char* pkt; };
    constexpr QuickBtn kQuick[4] = {{"+Dlg", "dialogue"}, {"+If", "if"}, {"+Msg", "message"}, {"+Stop", "stop"}};
    for (const auto& qb : kQuick) {
        ImGui::SameLine();
        if (ImGui::SmallButton(qb.lbl)) {
            session.addCommand(path, makeDefaultCommand(qb.pkt));
            hasSelection_ = true;
            selectedBranch_ = path;
            selectedIndex_ = n;
        }
    }

    if (indent > 0.0f) ImGui::Unindent(indent);
    ImGui::PopID();
}

void EventEditorUi::renderSelectedCommandInspector(
    EventEditSession& session,
    const world::ContentCatalog& catalog
) {
    if (!hasSelection_) {
        ImGui::TextDisabled("Click any command step above to edit its properties.");
        return;
    }
    const nlohmann::json* arr = session.resolveBranch(selectedBranch_);
    if (!arr || selectedIndex_ < 0 || selectedIndex_ >= static_cast<int>(arr->size())) {
        clearSelection();
        return;
    }

    const nlohmann::json orig = (*arr)[static_cast<std::size_t>(selectedIndex_)];
    nlohmann::json edited = orig;
    bool modified = false;
    const std::string pkt = edited.value("pkt", "unknown");

    ImGui::TextColored(categoryColor(pkt), "Step #%d (%s)", selectedIndex_ + 1, pkt.c_str());
    ImGui::Separator();

    static constexpr const char* kScopes[2] = {"PLAYER", "WORLD"};

    if (pkt == "dialogue") {
        modified |= editJsonString("Speaker", edited, "speakerName", "NPC");
        modified |= editJsonString("Text", edited, "text", "", 1024, true, ImVec2(0, 68));
        modified |= editJsonInt("Portrait ID", edited, "portraitId", 0);

        if (!edited.contains("choices") || !edited["choices"].is_array()) {
            edited["choices"] = nlohmann::json::array();
        }
        auto& choices = edited["choices"];
        ImGui::Text("Choices (%zu):", choices.size());
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Add Choice")) {
            session.addDialogueChoice(selectedBranch_, selectedIndex_, "Option " + std::to_string(choices.size() + 1));
            return;
        }
        for (int ci = 0; ci < static_cast<int>(choices.size()); ++ci) {
            ImGui::PushID(ci);
            std::string lbl = choices[static_cast<std::size_t>(ci)].value("label", "Choice");
            ImGui::SetNextItemWidth(180.0f);
            if (inputTextStd("##ChoiceLbl", lbl, 128)) {
                choices[static_cast<std::size_t>(ci)]["label"] = lbl;
                modified = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) {
                session.removeDialogueChoice(selectedBranch_, selectedIndex_, ci);
                ImGui::PopID();
                return;
            }
            ImGui::PopID();
        }
    } else if (pkt == "message") {
        modified |= editJsonString("Message", edited, "text", "", 512, true, ImVec2(0, 56));
    } else if (pkt == "show_picture") {
        modified |= editJsonString("Picture ID", edited, "pictureId", "icon:1");
        modified |= editJsonString("Title", edited, "title", "");
        modified |= editJsonInt("Duration Ticks", edited, "durationTicks", 0);
    } else if (pkt == "text_input") {
        modified |= editJsonString("Prompt", edited, "prompt", "Enter text:");
        modified |= editJsonString("Variable ID", edited, "variableId", "input_text");
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
        modified |= editJsonBool("Numeric Only", edited, "isNumeric", false);
        modified |= editJsonString("Default Value", edited, "defaultValue", "");
        modified |= editJsonInt("Max Length", edited, "maxLength", 64);
    } else if (pkt == "play_sound") {
        modified |= editJsonString("Sound ID", edited, "soundId", "click");
    } else if (pkt == "play_music" || pkt == "play_ambient") {
        modified |= editJsonString("Track ID", edited, "trackId", "");
        modified |= editJsonInt("Fade (ms)", edited, "fadeMs", 1200);
        modified |= editJsonBool("Restore Default", edited, "restoreDefault", false);
    } else if (pkt == "play_animation") {
        modified |= editJsonInt("Animation ID", edited, "animationId", 1);
        const auto it = catalog.animations.find(edited.value("animationId", 0));
        if (it != catalog.animations.end()) ImGui::TextDisabled("Animation: %s", it->second.name.c_str());
    } else if (pkt == "give_item" || pkt == "take_item") {
        modified |= catalogPickerCombo("Item ID", edited, "itemId", catalog.items, 1);
        modified |= editJsonInt("Amount", edited, "amount", 1);
    } else if (pkt == "give_xp") {
        modified |= editJsonInt("XP Amount", edited, "amount", 50);
    } else if (pkt == "teach_spell") {
        modified |= catalogPickerCombo("Spell ID", edited, "spellId", catalog.spells, 1);
    } else if (pkt == "start_quest" || pkt == "complete_quest") {
        modified |= catalogPickerCombo("Quest ID", edited, "questId", catalog.quests, 1);
    } else if (pkt == "open_shop") {
        modified |= catalogPickerCombo("Shop ID", edited, "shopId", catalog.shops, 1);
    } else if (pkt == "open_crafting") {
        static constexpr const char* kStations[6] = {"ANVIL", "ALCHEMY_TABLE", "COOKING_FIRE", "LOOM", "WORKBENCH", "ANYWHERE"};
        modified |= enumCombo("Station", edited, "stationType", kStations, "ANVIL");
    } else if (pkt == "warp_player") {
        modified |= editJsonInt("Map ID", edited, "mapId", 1);
        modified |= editJsonInt("Tile X", edited, "tileX", 10);
        modified |= editJsonInt("Tile Y", edited, "tileY", 10);
    } else if (pkt == "move_npc") {
        modified |= editJsonInt("NPC ID", edited, "npcId", 1);
        static constexpr const char* kDirs[4] = {"UP", "DOWN", "LEFT", "RIGHT"};
        modified |= enumCombo("Direction", edited, "direction", kDirs, "DOWN");
        modified |= editJsonInt("Steps", edited, "steps", 1);
        modified |= editJsonBool("Face Only", edited, "faceOnly", false);
    } else if (pkt == "set_switch") {
        modified |= editJsonString("Switch ID", edited, "switchId", "flag_1");
        modified |= editJsonBool("Value", edited, "value", true);
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
    } else if (pkt == "set_variable") {
        modified |= editJsonString("Variable ID", edited, "variableId", "var_1");
        modified |= editJsonInt("Value", edited, "value", 0);
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
    } else if (pkt == "add_variable") {
        modified |= editJsonString("Variable ID", edited, "variableId", "var_1");
        modified |= editJsonInt("Delta", edited, "delta", 1);
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
    } else if (pkt == "if") {
        if (!edited.contains("condition") || !edited["condition"].is_object()) {
            edited["condition"] = makeDefaultCommand("if")["condition"];
        }
        editEventCondition("MainCond", edited["condition"], modified);
        static constexpr const char* kMatchModes[2] = {"ALL", "ANY"};
        modified |= enumCombo("Match Mode", edited, "matchMode", kMatchModes, "ALL");
    } else if (pkt == "label" || pkt == "jump_to_label") {
        modified |= editJsonString("Label Name", edited, "name", "start");
    } else if (pkt == "wait") {
        modified |= editJsonInt("Ticks (20/sec)", edited, "ticks", 20);
    } else if (pkt == "run_common_event") {
        modified |= editJsonInt("Common Event ID", edited, "commonEventId", 1);
        const auto it = catalog.commonEvents.find(edited.value("commonEventId", 0));
        if (it != catalog.commonEvents.end()) {
            ImGui::TextDisabled("Common Event: %s", it->second.value("name", "").c_str());
        }
    } else if (pkt == "upgrade_gear") {
        static constexpr const char* kKinds[5] = {"ADD_SOCKET", "SOCKET_GEM", "UPGRADE_LEVEL", "UPGRADE_QUALITY", "ENHANCE"};
        static constexpr const char* kSlots[9] = {"WEAPON", "SHIELD", "HELM", "ARMOR", "BOOTS", "RING", "RING2", "AMULET", "GLOVES"};
        modified |= enumCombo("Kind", edited, "kind", kKinds, "ADD_SOCKET");
        modified |= enumCombo("Slot", edited, "slot", kSlots, "WEAPON");
        modified |= editJsonInt("Material Item ID", edited, "materialItemId", 0);
        modified |= editJsonInt("Amount", edited, "amount", 1);
        modified |= editJsonInt("Success %", edited, "successPercent", 100);
    } else if (pkt == "repair_gear") {
        modified |= editJsonInt("Currency Item ID", edited, "currencyItemId", 1);
    } else if (pkt == "respec_attributes") {
        modified |= editJsonInt("Currency Item ID", edited, "currencyItemId", 1);
        modified |= editJsonInt("Price Per Point", edited, "pricePerPoint", 0);
    } else if (pkt == "rebirth") {
        modified |= editJsonInt("Class ID (0=keep)", edited, "classId", 0);
    } else if (pkt == "guild_donate") {
        modified |= editJsonInt("Item ID (0=all)", edited, "itemId", 0);
        modified |= editJsonInt("Amount (0=all)", edited, "amount", 0);
    } else if (pkt == "arena_queue") {
        static constexpr const char* kActions[4] = {"JOIN", "LEAVE", "RATING", "STANDINGS"};
        modified |= enumCombo("Action", edited, "action", kActions, "JOIN");
        modified |= editJsonInt("Team Size (0=default)", edited, "size", 0);
    } else if (pkt == "kotlin_hook") {
        modified |= editJsonString("Hook ID", edited, "hookId", "custom_hook");
    } else if (pkt == "open_bank" || pkt == "heal_player" || pkt == "break_loop" || pkt == "stop" ||
               pkt == "promote" || pkt == "guild_contributions" || pkt == "loop") {
        ImGui::TextDisabled("No additional scalar fields for '%s'.", pkt.c_str());
    }

    if (modified) {
        session.replaceCommand(selectedBranch_, selectedIndex_, edited);
        rawJsonBuf_ = edited.dump(2);
        rawJsonError_.clear();
    }

    if (ImGui::CollapsingHeader("Raw JSON")) {
        if (rawJsonBranch_ != selectedBranch_ || rawJsonIndex_ != selectedIndex_) {
            rawJsonBranch_ = selectedBranch_;
            rawJsonIndex_ = selectedIndex_;
            rawJsonBuf_ = orig.dump(2);
            rawJsonError_.clear();
        }
        inputTextStd("##RawJson", rawJsonBuf_, 2048, true, ImVec2(-1.0f, 110.0f));
        if (ImGui::Button("Apply Raw JSON")) {
            try {
                nlohmann::json parsed = nlohmann::json::parse(rawJsonBuf_);
                if (!parsed.is_object() || !parsed.contains("pkt")) {
                    rawJsonError_ = "JSON must be an object with a \"pkt\" field.";
                } else {
                    session.replaceCommand(selectedBranch_, selectedIndex_, parsed);
                    rawJsonError_.clear();
                }
            } catch (const std::exception& ex) {
                rawJsonError_ = ex.what();
            }
        }
        if (!rawJsonError_.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", rawJsonError_.c_str());
        }
    }
}

} // namespace morgana::editor
