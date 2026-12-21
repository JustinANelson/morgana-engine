#pragma once

#include "world/MapData.hpp"
#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace morgana::editor::detail {

inline bool containsInsensitive(const std::string& haystack, const std::string& needle) {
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

inline bool inputTextStd(const char* label, std::string& val, std::size_t bufCap = 256, bool multiline = false, ImVec2 size = ImVec2(0, 0)) {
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
inline bool enumCombo(const char* label, nlohmann::json& obj, const char* key, const char* const (&options)[N], const char* defaultVal) {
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

inline bool editJsonString(const char* label, nlohmann::json& obj, const char* key, const char* fallback = "", std::size_t cap = 256, bool multiline = false, ImVec2 size = ImVec2(0, 0)) {
    std::string val = (obj.contains(key) && obj[key].is_string()) ? obj[key].get<std::string>() : std::string(fallback);
    if (inputTextStd(label, val, cap, multiline, size)) {
        obj[key] = val;
        return true;
    }
    return false;
}

inline bool editJsonNullableString(const char* label, nlohmann::json& obj, const char* key) {
    std::string val = (obj.contains(key) && obj[key].is_string()) ? obj[key].get<std::string>() : std::string();
    if (inputTextStd(label, val, 128)) {
        if (val.empty()) obj[key] = nullptr;
        else obj[key] = val;
        return true;
    }
    return false;
}

inline bool editJsonInt(const char* label, nlohmann::json& obj, const char* key, int fallback = 0) {
    int val = (obj.contains(key) && obj[key].is_number_integer()) ? obj[key].get<int>() : fallback;
    if (ImGui::InputInt(label, &val)) {
        obj[key] = val;
        return true;
    }
    return false;
}

inline bool editJsonBool(const char* label, nlohmann::json& obj, const char* key, bool fallback = false) {
    bool val = (obj.contains(key) && obj[key].is_boolean()) ? obj[key].get<bool>() : fallback;
    if (ImGui::Checkbox(label, &val)) {
        obj[key] = val;
        return true;
    }
    return false;
}

template <typename MapT>
inline bool catalogPickerCombo(const char* label, nlohmann::json& obj, const char* key, const MapT& map, int fallback = 1) {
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

inline void editEventCondition(const char* idPrefix, nlohmann::json& cond, bool& modified) {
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

inline ImVec4 categoryColor(const std::string& pkt) {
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

} // namespace morgana::editor::detail
