#include "editor/EventEditorUi.hpp"
#include "editor/EventEditorUiHelpers.hpp"

namespace morgana::editor {

using namespace detail;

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
        modified |= catalogPickerCombo("Animation ID", edited, "animationId", catalog.animations, 1);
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
        auto mapFolder = catalog.rawByFolder.find("maps");
        if (mapFolder != catalog.rawByFolder.end() && !mapFolder->second.empty()) {
            const int curMap = edited.value("mapId", 1);
            std::string preview = "#" + std::to_string(curMap);
            if (auto it = mapFolder->second.find(curMap); it != mapFolder->second.end()) {
                preview += " " + it->second.value("name", "");
            }
            if (ImGui::BeginCombo("Pick Map", preview.c_str())) {
                for (const auto& [mid, mobj] : mapFolder->second) {
                    const std::string lbl = "#" + std::to_string(mid) + " " + mobj.value("name", "");
                    if (ImGui::Selectable(lbl.c_str(), mid == curMap)) { edited["mapId"] = mid; modified = true; }
                }
                ImGui::EndCombo();
            }
        }
        modified |= editJsonInt("Tile X", edited, "tileX", 10);
        modified |= editJsonInt("Tile Y", edited, "tileY", 10);
    } else if (pkt == "move_npc") {
        modified |= catalogPickerCombo("NPC ID", edited, "npcId", catalog.npcs, 1);
        static constexpr const char* kDirs[4] = {"UP", "DOWN", "LEFT", "RIGHT"};
        modified |= enumCombo("Direction", edited, "direction", kDirs, "DOWN");
        modified |= editJsonInt("Steps", edited, "steps", 1);
        modified |= editJsonBool("Face Only", edited, "faceOnly", false);
    } else if (pkt == "set_switch") {
        modified |= editJsonString("Switch ID", edited, "switchId", "flag_1");
        const auto reg = collectSwitchesAndVariables(catalog);
        if (!reg.switches.empty()) {
            ImGui::SameLine();
            if (ImGui::BeginCombo("##PickSw", "Pick")) {
                for (const auto& k : reg.switches) {
                    if (ImGui::Selectable(k.c_str(), edited.value("switchId", "") == k)) { edited["switchId"] = k; modified = true; }
                }
                ImGui::EndCombo();
            }
        }
        modified |= editJsonBool("Value", edited, "value", true);
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
    } else if (pkt == "set_variable") {
        modified |= editJsonString("Variable ID", edited, "variableId", "var_1");
        const auto reg = collectSwitchesAndVariables(catalog);
        if (!reg.variables.empty()) {
            ImGui::SameLine();
            if (ImGui::BeginCombo("##PickVarSet", "Pick")) {
                for (const auto& k : reg.variables) {
                    if (ImGui::Selectable(k.c_str(), edited.value("variableId", "") == k)) { edited["variableId"] = k; modified = true; }
                }
                ImGui::EndCombo();
            }
        }
        modified |= editJsonInt("Value", edited, "value", 0);
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
    } else if (pkt == "add_variable") {
        modified |= editJsonString("Variable ID", edited, "variableId", "var_1");
        const auto reg = collectSwitchesAndVariables(catalog);
        if (!reg.variables.empty()) {
            ImGui::SameLine();
            if (ImGui::BeginCombo("##PickVarAdd", "Pick")) {
                for (const auto& k : reg.variables) {
                    if (ImGui::Selectable(k.c_str(), edited.value("variableId", "") == k)) { edited["variableId"] = k; modified = true; }
                }
                ImGui::EndCombo();
            }
        }
        modified |= editJsonInt("Delta", edited, "delta", 1);
        modified |= enumCombo("Scope", edited, "scope", kScopes, "PLAYER");
    } else if (pkt == "if") {
        if (!edited.contains("condition") || !edited["condition"].is_object()) {
            edited["condition"] = makeDefaultCommand("if")["condition"];
        }
        editEventCondition("MainCond", edited["condition"], modified);
        static constexpr const char* kMatchModes[2] = {"ALL", "ANY"};
        modified |= enumCombo("Match Mode", edited, "matchMode", kMatchModes, "ALL");

        if (!edited.contains("extraConditions") || !edited["extraConditions"].is_array()) {
            edited["extraConditions"] = nlohmann::json::array();
        }
        auto& extras = edited["extraConditions"];
        int removeCond = -1;
        for (int ci = 0; ci < static_cast<int>(extras.size()); ++ci) {
            ImGui::PushID(ci);
            ImGui::Separator();
            ImGui::Text("Extra Condition #%d", ci + 1);
            ImGui::SameLine();
            if (ImGui::SmallButton("Remove")) removeCond = ci;
            if (extras[static_cast<std::size_t>(ci)].is_object()) {
                editEventCondition("ExtraCond", extras[static_cast<std::size_t>(ci)], modified);
            }
            ImGui::PopID();
        }
        if (removeCond >= 0) {
            extras.erase(extras.begin() + removeCond);
            modified = true;
        }
        if (ImGui::SmallButton("+ Add Condition")) {
            extras.push_back(makeDefaultCommand("if")["condition"]);
            modified = true;
        }
    } else if (pkt == "label" || pkt == "jump_to_label") {
        modified |= editJsonString("Label Name", edited, "name", "start");
    } else if (pkt == "wait") {
        modified |= editJsonInt("Ticks (20/sec)", edited, "ticks", 20);
    } else if (pkt == "run_common_event") {
        modified |= editJsonInt("Common Event ID", edited, "commonEventId", 1);
        if (!catalog.commonEvents.empty()) {
            const int curCe = edited.value("commonEventId", 1);
            std::string preview = "#" + std::to_string(curCe);
            if (auto it = catalog.commonEvents.find(curCe); it != catalog.commonEvents.end()) {
                preview += " " + it->second.value("name", "");
            }
            if (ImGui::BeginCombo("Pick Common Event", preview.c_str())) {
                for (const auto& [cid, cobj] : catalog.commonEvents) {
                    const std::string lbl = "#" + std::to_string(cid) + " " + cobj.value("name", "");
                    if (ImGui::Selectable(lbl.c_str(), cid == curCe)) { edited["commonEventId"] = cid; modified = true; }
                }
                ImGui::EndCombo();
            }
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
    } else if (pkt == "floating_text") {
        modified |= editJsonString("Text", edited, "text", "Alert!");
        modified |= editJsonString("Category", edited, "category", "INFO");
    } else if (pkt == "damage_player") {
        modified |= editJsonInt("Damage Amount", edited, "amount", 10);
        modified |= editJsonString("Source", edited, "source", "Hazard");
    } else if (pkt == "consume_vital") {
        modified |= editJsonString("Vital ID", edited, "vitalId", "mp");
        modified |= editJsonInt("Amount", edited, "amount", 10);
    } else if (pkt == "set_tile") {
        modified |= editJsonInt("Map ID (0=cur)", edited, "mapId", 0);
        modified |= editJsonInt("Tile X", edited, "x", 0);
        modified |= editJsonInt("Tile Y", edited, "y", 0);
        static constexpr const char* kLayers[5] = {"GROUND", "MASK_1", "MASK_2", "FRINGE_1", "FRINGE_2"};
        modified |= enumCombo("Layer", edited, "layer", kLayers, "MASK_1");
        modified |= editJsonInt("Tileset ID", edited, "tilesetId", 1);
        modified |= editJsonInt("Src X", edited, "srcX", 0);
        modified |= editJsonInt("Src Y", edited, "srcY", 0);
    } else if (pkt == "restore_tile") {
        modified |= editJsonInt("Map ID (0=cur)", edited, "mapId", 0);
        modified |= editJsonInt("Tile X", edited, "x", 0);
        modified |= editJsonInt("Tile Y", edited, "y", 0);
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
