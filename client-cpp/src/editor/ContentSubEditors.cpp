#include "editor/ContentSubEditors.hpp"
#include "editor/EditorPickers.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace morgana::editor {

namespace {

bool inputTextStdLocal(const char* label, std::string& val, std::size_t bufCap = 256) {
    std::vector<char> buf(std::max(bufCap, val.size() + 64), '\0');
    std::memcpy(buf.data(), val.data(), std::min(val.size(), buf.size() - 1));
    if (ImGui::InputText(label, buf.data(), buf.size())) {
        val = buf.data();
        return true;
    }
    return false;
}

const char* questObjectiveFolder(const std::string& type) {
    if (type == "KILL_NPC" || type == "TALK_TO_NPC") return "npcs";
    if (type == "COLLECT_ITEM") return "items";
    if (type == "HARVEST_RESOURCE") return "resources";
    if (type == "CRAFT_RECIPE") return "recipes";
    if (type == "VISIT_MAP") return "maps";
    return "items";
}

void renderIntIdListEditor(
    const char* headerLabel,
    nlohmann::json& ownerObj,
    const char* arrayKey,
    const char* itemLabel,
    const char* addBtnLabel,
    const world::ContentCatalog& catalog,
    const char* folderKey,
    ContentFormSession& session
) {
    if (!ImGui::CollapsingHeader(headerLabel)) return;
    if (!ownerObj.contains(arrayKey) || !ownerObj[arrayKey].is_array()) {
        ownerObj[arrayKey] = nlohmann::json::array();
    }
    auto& arr = ownerObj[arrayKey];
    int removeIdx = -1;
    for (int i = 0; i < static_cast<int>(arr.size()); ++i) {
        ImGui::PushID(i);
        nlohmann::json wrap = {{"id", arr[static_cast<std::size_t>(i)].is_number_integer() ? arr[static_cast<std::size_t>(i)].get<int>() : 1}};
        if (folderKey && *folderKey) {
            if (pickers::folderCatalogCombo(itemLabel, wrap, "id", catalog, folderKey, false, 1)) {
                session.pushUndoSnapshot();
                arr[static_cast<std::size_t>(i)] = wrap["id"];
            }
        } else {
            int val = wrap["id"].get<int>();
            ImGui::SetNextItemWidth(90.0f);
            if (ImGui::InputInt(itemLabel, &val)) {
                session.pushUndoSnapshot();
                arr[static_cast<std::size_t>(i)] = std::max(1, val);
            }
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) removeIdx = i;
        ImGui::PopID();
    }
    if (removeIdx >= 0) {
        session.pushUndoSnapshot();
        arr.erase(arr.begin() + removeIdx);
    }
    if (ImGui::SmallButton(addBtnLabel)) {
        session.pushUndoSnapshot();
        arr.push_back(1);
    }
}

void renderItemAmountListEditor(
    const char* headerLabel,
    nlohmann::json& ownerObj,
    const char* arrayKey,
    const char* addBtnLabel,
    const world::ContentCatalog& catalog,
    ContentFormSession& session,
    bool defaultOpen = false
) {
    const ImGuiTreeNodeFlags flags = defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0;
    if (!ImGui::CollapsingHeader(headerLabel, flags)) return;
    if (!ownerObj.contains(arrayKey) || !ownerObj[arrayKey].is_array()) {
        ownerObj[arrayKey] = nlohmann::json::array();
    }
    auto& arr = ownerObj[arrayKey];
    int removeIdx = -1;
    for (int i = 0; i < static_cast<int>(arr.size()); ++i) {
        ImGui::PushID(i);
        auto& entry = arr[static_cast<std::size_t>(i)];
        if (pickers::folderCatalogCombo("Item", entry, "itemId", catalog, "items", false, 1)) {
            session.pushUndoSnapshot();
        }
        int amt = entry.value("amount", 1);
        ImGui::SetNextItemWidth(75.0f);
        if (ImGui::InputInt("Amt", &amt)) {
            session.pushUndoSnapshot();
            entry["amount"] = std::max(1, amt);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("X")) removeIdx = i;
        ImGui::PopID();
    }
    if (removeIdx >= 0) {
        session.pushUndoSnapshot();
        arr.erase(arr.begin() + removeIdx);
    }
    if (ImGui::SmallButton(addBtnLabel)) {
        session.pushUndoSnapshot();
        arr.push_back({{"itemId", 1}, {"amount", 1}});
    }
}

std::vector<std::string> splitCsv(const char* csv) {
    std::vector<std::string> out;
    if (!csv || !*csv) return out;
    std::stringstream ss(csv);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) out.push_back(tok);
    }
    return out;
}

} // namespace

void renderContentArraySubEditors(ContentFormSession& session, const world::ContentCatalog& catalog) {
    auto& d = session.draftMut();
    const ContentKind kind = session.kind();

    if (kind == ContentKind::NPC) {
        if (ImGui::CollapsingHeader("Loot Drops", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!d.contains("drops") || !d["drops"].is_array()) d["drops"] = nlohmann::json::array();
            auto& drops = d["drops"];
            int removeIdx = -1;
            for (int i = 0; i < static_cast<int>(drops.size()); ++i) {
                ImGui::PushID(i);
                auto& dr = drops[static_cast<std::size_t>(i)];
                if (pickers::folderCatalogCombo("Item", dr, "itemId", catalog, "items", false, 1)) {
                    session.pushUndoSnapshot();
                }
                int minA = dr.value("minAmount", 1);
                int maxA = dr.value("maxAmount", 1);
                int bps = dr.value("chanceBasisPoints", 5000);
                ImGui::SetNextItemWidth(60.0f);
                if (ImGui::InputInt("Min", &minA)) { session.pushUndoSnapshot(); dr["minAmount"] = std::max(1, minA); }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(60.0f);
                if (ImGui::InputInt("Max", &maxA)) { session.pushUndoSnapshot(); dr["maxAmount"] = std::max(1, maxA); }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(75.0f);
                if (ImGui::InputInt("Bps", &bps)) { session.pushUndoSnapshot(); dr["chanceBasisPoints"] = std::clamp(bps, 0, 10000); }
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeIdx = i;
                ImGui::PopID();
            }
            if (removeIdx >= 0) { session.pushUndoSnapshot(); drops.erase(drops.begin() + removeIdx); }
            if (ImGui::SmallButton("+ Add Drop")) {
                session.pushUndoSnapshot();
                drops.push_back({{"itemId", 1}, {"minAmount", 1}, {"maxAmount", 1}, {"chanceBasisPoints", 5000}});
            }
        }
    } else if (kind == ContentKind::SHOP) {
        if (ImGui::CollapsingHeader("Shop Entries", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!d.contains("entries") || !d["entries"].is_array()) d["entries"] = nlohmann::json::array();
            auto& entries = d["entries"];
            int removeIdx = -1;
            for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
                ImGui::PushID(i);
                auto& e = entries[static_cast<std::size_t>(i)];
                if (pickers::folderCatalogCombo("Item", e, "itemId", catalog, "items", false, 1)) {
                    session.pushUndoSnapshot();
                }
                int amount = e.value("amount", 1);
                int priceOv = e.value("priceOverride", 0);
                ImGui::SetNextItemWidth(65.0f);
                if (ImGui::InputInt("Amt", &amount)) { session.pushUndoSnapshot(); e["amount"] = std::max(1, amount); }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(75.0f);
                if (ImGui::InputInt("Price", &priceOv)) { session.pushUndoSnapshot(); e["priceOverride"] = std::max(0, priceOv); }
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeIdx = i;
                ImGui::PopID();
            }
            if (removeIdx >= 0) { session.pushUndoSnapshot(); entries.erase(entries.begin() + removeIdx); }
            if (ImGui::SmallButton("+ Add Entry")) {
                session.pushUndoSnapshot();
                entries.push_back({{"itemId", 1}, {"amount", 1}, {"currencyItemId", d.value("currencyItemId", 5)}, {"priceOverride", 0}});
            }
        }
    } else if (kind == ContentKind::RECIPE) {
        renderItemAmountListEditor("Recipe Ingredients", d, "ingredients", "+ Add Ingredient", catalog, session, true);
    } else if (kind == ContentKind::QUEST) {
        if (ImGui::CollapsingHeader("Quest Objectives", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!d.contains("objectives") || !d["objectives"].is_array()) d["objectives"] = nlohmann::json::array();
            auto& objs = d["objectives"];
            static constexpr const char* kObjTypes[6] = {"KILL_NPC", "COLLECT_ITEM", "TALK_TO_NPC", "HARVEST_RESOURCE", "CRAFT_RECIPE", "VISIT_MAP"};
            int removeIdx = -1;
            for (int i = 0; i < static_cast<int>(objs.size()); ++i) {
                ImGui::PushID(i);
                auto& o = objs[static_cast<std::size_t>(i)];
                const std::string curT = o.value("type", "KILL_NPC");
                int tIdx = 0;
                for (int k = 0; k < 6; ++k) if (curT == kObjTypes[k]) { tIdx = k; break; }
                ImGui::SetNextItemWidth(145.0f);
                if (ImGui::Combo("Type##ObjType", &tIdx, kObjTypes, 6)) {
                    session.pushUndoSnapshot();
                    o["type"] = kObjTypes[tIdx];
                }
                const char* targetFolder = questObjectiveFolder(o.value("type", "KILL_NPC"));
                if (pickers::folderCatalogCombo("Target", o, "targetId", catalog, targetFolder, false, 1)) {
                    session.pushUndoSnapshot();
                }
                int req = o.value("requiredCount", 1);
                ImGui::SetNextItemWidth(70.0f);
                if (ImGui::InputInt("Count", &req)) { session.pushUndoSnapshot(); o["requiredCount"] = std::max(1, req); }
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeIdx = i;
                std::string desc = o.value("description", "");
                if (inputTextStdLocal("Desc", desc, 192)) { session.pushUndoSnapshot(); o["description"] = desc; }
                ImGui::Separator();
                ImGui::PopID();
            }
            if (removeIdx >= 0) { session.pushUndoSnapshot(); objs.erase(objs.begin() + removeIdx); }
            if (ImGui::SmallButton("+ Add Objective")) {
                session.pushUndoSnapshot();
                objs.push_back({{"type", "KILL_NPC"}, {"targetId", 1}, {"requiredCount", 1}, {"description", ""}});
            }
        }

        if (ImGui::CollapsingHeader("Quest Rewards", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!d.contains("reward") || !d["reward"].is_object()) {
                d["reward"] = {{"xp", 0}, {"currencyAmount", 0}, {"items", nlohmann::json::array()}, {"teachSpellId", 0}};
            }
            auto& rw = d["reward"];
            int xp = rw.value("xp", 0);
            int curAmt = rw.value("currencyAmount", 0);
            ImGui::SetNextItemWidth(100.0f);
            if (ImGui::InputInt("XP Reward", &xp)) { session.pushUndoSnapshot(); rw["xp"] = std::max(0, xp); }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(100.0f);
            if (ImGui::InputInt("Currency", &curAmt)) { session.pushUndoSnapshot(); rw["currencyAmount"] = std::max(0, curAmt); }
            if (pickers::folderCatalogCombo("Teach Spell", rw, "teachSpellId", catalog, "spells", true, 0)) {
                session.pushUndoSnapshot();
            }
            renderItemAmountListEditor("Reward Items", rw, "items", "+ Add Reward Item", catalog, session, false);
        }

        renderIntIdListEditor("Prerequisite Quests", d, "prerequisiteQuestIds", "Quest", "+ Add Prerequisite", catalog, "quests", session);
    } else if (kind == ContentKind::CLASS) {
        renderItemAmountListEditor("Starting Items", d, "startingItems", "+ Add Starting Item", catalog, session, true);
        renderIntIdListEditor("Starting Spells", d, "startingSpellIds", "Spell", "+ Add Starting Spell", catalog, "spells", session);
        renderIntIdListEditor("Allowed Sprite IDs", d, "spriteIds", "Sprite ID", "+ Add Sprite", catalog, "", session);
    } else if (kind == ContentKind::WEAPON_SET) {
        if (ImGui::CollapsingHeader("Weapon Set Bindings", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (!d.contains("entries") || !d["entries"].is_array()) d["entries"] = nlohmann::json::array();
            auto& entries = d["entries"];
            static constexpr const char* kInputs[6] = {"LMB", "RMB", "Q", "E", "R", "SPACE"};
            int removeIdx = -1;
            for (int i = 0; i < static_cast<int>(entries.size()); ++i) {
                ImGui::PushID(i);
                auto& e = entries[static_cast<std::size_t>(i)];
                const std::string curIn = e.value("input", "LMB");
                int inIdx = 0;
                for (int k = 0; k < 6; ++k) if (curIn == kInputs[k]) { inIdx = k; break; }
                ImGui::SetNextItemWidth(90.0f);
                if (ImGui::Combo("Input", &inIdx, kInputs, 6)) {
                    session.pushUndoSnapshot();
                    e["input"] = kInputs[inIdx];
                }
                if (pickers::folderCatalogCombo("Skill", e, "skillId", catalog, "action_skills", false, 1)) {
                    session.pushUndoSnapshot();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("X")) removeIdx = i;
                ImGui::PopID();
            }
            if (removeIdx >= 0) { session.pushUndoSnapshot(); entries.erase(entries.begin() + removeIdx); }
            if (ImGui::SmallButton("+ Add Binding")) {
                session.pushUndoSnapshot();
                entries.push_back({{"input", "LMB"}, {"skillId", 1}});
            }
        }
    }
}

void renderGroupedModulesEditor(ContentFormSession& session, std::string& customModuleKey) {
    ImGui::TextWrapped("Optional Server Modules (checked = enabled). Use a genre preset or toggle individual systems:");
    struct PresetDef { const char* label; const char* tag; };
    static constexpr PresetDef kPresets[6] = {
        {"All On", "all"},
        {"Online RPG", "rpg"},
        {"Roguelike", "roguelike"},
        {"Farming", "farming"},
        {"Action", "action"},
        {"Role-play", "roleplay"},
    };
    for (int i = 0; i < 6; ++i) {
        if (i > 0) ImGui::SameLine();
        if (ImGui::SmallButton(kPresets[i].label)) {
            applyModuleGenrePreset(session, kPresets[i].tag);
        }
    }
    ImGui::Separator();

    std::vector<std::string> groupOrder;
    std::map<std::string, std::vector<const ModuleInfo*>> grouped;
    std::map<std::string, const char*> nameByKey;
    for (const auto& info : allModuleInfos()) {
        nameByKey[info.key] = info.displayName;
        auto& vec = grouped[info.group];
        if (vec.empty()) groupOrder.push_back(info.group);
        vec.push_back(&info);
    }

    for (const auto& groupName : groupOrder) {
        if (!ImGui::CollapsingHeader(groupName.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;
        for (const auto* info : grouped[groupName]) {
            ImGui::PushID(info->key);
            bool enabled = !session.isModuleDisabled(info->key);
            if (ImGui::Checkbox(info->displayName, &enabled)) {
                session.setModuleDisabled(info->key, !enabled);
            }
            if (ImGui::IsItemHovered()) {
                ImGui::SetTooltip("%s (%s)", info->description, info->key);
            }
            if (enabled && info->requiresCsv && *info->requiresCsv) {
                std::string missing;
                for (const auto& req : splitCsv(info->requiresCsv)) {
                    if (session.isModuleDisabled(req)) {
                        if (!missing.empty()) missing += ", ";
                        auto it = nameByKey.find(req);
                        missing += (it != nameByKey.end()) ? it->second : req;
                    }
                }
                if (!missing.empty()) {
                    ImGui::SameLine();
                    ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.30f, 1.0f), "(needs: %s)", missing.c_str());
                }
            }
            ImGui::PopID();
        }
    }

    ImGui::Separator();
    inputTextStdLocal("Custom Disable Key", customModuleKey, 64);
    ImGui::SameLine();
    if (ImGui::SmallButton("Disable") && !customModuleKey.empty()) {
        session.setModuleDisabled(customModuleKey, true);
        customModuleKey.clear();
    }
}

} // namespace morgana::editor
