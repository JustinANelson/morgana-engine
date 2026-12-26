#include "ui/TipText.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::ui {

namespace {

struct KeyName {
    const char* action;
    const char* desktop;
    const char* touch;
};

// The desktop keys are the C++ client's own bindings (main.cpp key handling).
constexpr KeyName kKeys[] = {
    {"INTERACT", "E", "USE"},
    {"ACTION", "E", "USE"},
    {"PICK_UP", "E", "LOOT"},
    {"ATTACK", "Ctrl", "ATK"},
    {"INVENTORY", "I", "Menu > Items"},
    {"CHARACTER", "P", "Menu > Status"},
    {"SPELLBOOK", "U", "Menu > Skills"},
    {"QUESTS", "J", "Menu > Quests"},
    {"CRAFTING", "K", "Menu > Crafting"},
    {"SOCIAL", "L", "Menu > Party & Social"},
    {"MAP", "M", "Menu > Map"},
    {"SETTINGS", "O", "Menu > Settings"},
    {"CONTROLS", "O (Settings)", "Menu > Settings"},
};

std::string plainWords(std::string action) {
    for (char& c : action) c = c == '_' ? ' ' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return "the " + action + " key";
}

} // namespace

std::string fillTipText(const std::string& text, bool touch) {
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        if (text.compare(i, 5, "{key:") == 0) {
            const auto close = text.find('}', i);
            if (close != std::string::npos) {
                const std::string action = text.substr(i + 5, close - i - 5);
                const auto it = std::find_if(std::begin(kKeys), std::end(kKeys), [&](const KeyName& k) { return action == k.action; });
                out += it != std::end(kKeys) ? (touch ? it->touch : it->desktop) : plainWords(action);
                i = close + 1;
                continue;
            }
        }
        if (text.compare(i, 11, "{abilities}") == 0) {
            out += "skills";
            i += 11;
            continue;
        }
        out += text[i++];
    }
    return out;
}

float tipSeconds(const std::string& title, const std::string& text) {
    const float chars = static_cast<float>(title.size() + text.size());
    return std::clamp(5.5f + chars / 20.0f, 5.5f, 20.0f);
}

} // namespace morgana::ui
