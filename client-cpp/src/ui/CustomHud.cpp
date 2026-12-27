#include "ui/CustomHud.hpp"

#include <algorithm>
#include <cctype>

namespace morgana::ui {

namespace {

std::string str(const nlohmann::json& j, const char* key, const std::string& fallback = "") {
    if (!j.contains(key) || !j[key].is_string()) return fallback;
    return j[key].get<std::string>();
}

float num(const nlohmann::json& j, const char* key, float fallback) {
    if (!j.contains(key) || !j[key].is_number()) return fallback;
    return j[key].get<float>();
}

int integer(const nlohmann::json& j, const char* key, int fallback) {
    if (!j.contains(key) || !j[key].is_number_integer()) return fallback;
    return j[key].get<int>();
}

/** Splits `kind:arg` sources; `arg` is empty for plain ones such as `level`. */
std::pair<std::string, std::string> splitSource(const std::string& source) {
    const auto colon = source.find(':');
    if (colon == std::string::npos) return {source, ""};
    return {source.substr(0, colon), source.substr(colon + 1)};
}

template <typename Map>
auto lookup(const Map& m, const std::string& key, typename Map::mapped_type fallback) {
    const auto it = m.find(key);
    return it == m.end() ? fallback : it->second;
}

bool isTextSource(const std::string& kind) {
    return kind == "name" || kind == "map" || kind == "position" || kind == "text";
}

} // namespace

bool HudDef::hides(const std::string& builtin) const {
    for (const auto& h : hide) {
        if (h == builtin || (h == "all" && builtin != "movement_stick")) return true;
    }
    return false;
}

HudDef parseHud(const nlohmann::json& hud) {
    HudDef def;
    if (!hud.is_object()) return def;
    if (hud.contains("hide") && hud["hide"].is_array()) {
        for (const auto& h : hud["hide"]) if (h.is_string()) def.hide.push_back(h.get<std::string>());
    }
    if (hud.contains("panels") && hud["panels"].is_array()) {
        for (const auto& p : hud["panels"]) {
            if (!p.is_object()) continue;
            HudPanelDef d;
            d.id = str(p, "id");
            d.anchor = str(p, "anchor", d.anchor);
            d.x = num(p, "x", d.x);
            d.y = num(p, "y", d.y);
            d.direction = str(p, "direction", d.direction);
            d.wrap = std::max(0, integer(p, "wrap", 0));
            d.spacing = num(p, "spacing", d.spacing);
            if (p.contains("background") && p["background"].is_boolean()) d.background = p["background"].get<bool>();
            d.showOn = str(p, "showOn", d.showOn);
            def.panels.push_back(std::move(d));
        }
    }
    if (hud.contains("readouts") && hud["readouts"].is_array()) {
        for (const auto& r : hud["readouts"]) {
            if (!r.is_object()) continue;
            HudReadoutDef d;
            d.id = str(r, "id");
            d.panel = str(r, "panel");
            d.source = str(r, "source");
            d.label = str(r, "label");
            d.style = str(r, "style", d.style);
            d.max = integer(r, "max", 0);
            d.maxSource = str(r, "maxSource");
            d.color = str(r, "color");
            d.width = num(r, "width", d.width);
            d.height = num(r, "height", d.height);
            d.showWhen = str(r, "showWhen");
            d.warnAt = integer(r, "warnAt", -1);
            d.warnEffect = str(r, "warnEffect");
            d.tooltip = str(r, "tooltip");
            if (r.contains("valueNames") && r["valueNames"].is_array()) {
                for (const auto& n : r["valueNames"]) d.valueNames.push_back(n.is_string() ? n.get<std::string>() : std::string{});
            }
            def.readouts.push_back(std::move(d));
        }
    }
    if (hud.contains("buttons") && hud["buttons"].is_array()) {
        for (const auto& b : hud["buttons"]) {
            if (!b.is_object()) continue;
            HudButtonDef d;
            d.id = str(b, "id");
            d.panel = str(b, "panel");
            d.label = str(b, "label");
            d.action = str(b, "action");
            d.key = str(b, "key");
            d.icon = integer(b, "icon", 0);
            d.badge = str(b, "badge");
            d.showWhen = str(b, "showWhen");
            d.enableWhen = str(b, "enableWhen");
            d.width = num(b, "width", d.width);
            d.height = num(b, "height", d.height);
            d.color = str(b, "color");
            d.shape = str(b, "shape", d.shape);
            if (b.contains("menu") && b["menu"].is_boolean()) d.menu = b["menu"].get<bool>();
            d.tooltip = str(b, "tooltip");
            def.buttons.push_back(std::move(d));
        }
    }
    return def;
}

long long sourceValue(const std::string& source, const HudSourceState& s) {
    const auto [kind, arg] = splitSource(source);
    if (kind == "level") return s.level;
    if (kind == "xp") return s.xp;
    if (kind == "points") return s.points;
    if (kind == "ping") return s.pingMs;
    if (kind == "fps") return s.fps;
    if (kind == "combat") return s.combat ? 1 : 0;
    if (kind == "town") return s.combat ? 0 : 1;
    if (kind == "vital") return lookup(s.vitals, arg, HudSourceState::Vital{}).cur;
    if (kind == "attribute") return lookup(s.attributes, arg, 0);
    if (kind == "var") return lookup(s.variables, arg, 0);
    if (kind == "switch") return lookup(s.switches, arg, false) ? 1 : 0;
    if (kind == "clock") {
        if (!s.hasClock) return 0;
        const auto& c = s.clock;
        if (arg == "day") return c.dayOfSeason;
        if (arg == "season") return c.seasonIndex + 1;
        if (arg == "year") return c.year + 1;
        if (arg == "hour") return c.timeOfDayPermille * 24 / 1000;
        if (arg == "time") return c.timeOfDayPermille * 24 * 60 / 1000;
        if (arg == "light") return c.light;
        if (arg == "night") return c.phase == "NIGHT" ? 1 : 0;
        return 0;
    }
    if (kind == "item" || kind == "spell") {
        try {
            const int id = std::stoi(arg);
            if (kind == "spell") return s.knowsSpell && s.knowsSpell(id) ? 1 : 0;
            return s.itemCount ? s.itemCount(id) : 0;
        } catch (...) {
            return 0;
        }
    }
    return 0;
}

std::string sourceText(const std::string& source, const HudSourceState& s) {
    const auto [kind, arg] = splitSource(source);
    if (kind == "name") return s.name;
    if (kind == "map") return s.map;
    if (kind == "position") return s.position;
    if (kind == "text") return lookup(s.stringVariables, arg, std::string{});
    if (kind == "switch") return lookup(s.switches, arg, false) ? "On" : "Off";
    if (kind == "clock") {
        if (!s.hasClock) return "";
        if (arg == "season") return s.clock.seasonName;
        if (arg == "time") return s.clock.clockText();
        if (arg == "phase") {
            std::string p = s.clock.phase;
            for (std::size_t i = 1; i < p.size(); ++i) p[i] = static_cast<char>(p[i] - 'A' + 'a');
            return p;
        }
        if (arg == "date") return s.clock.seasonName + " " + std::to_string(s.clock.dayOfSeason);
    }
    return std::to_string(sourceValue(source, s));
}

bool conditionHolds(const std::string& condition, const HudSourceState& s) {
    if (condition.empty()) return true;
    // Two-character operators first, so `>=` is not read as `>`.
    static const char* const kOps[] = {">=", "<=", "==", "!=", ">", "<"};
    for (const char* op : kOps) {
        const auto at = condition.find(op);
        if (at == std::string::npos || at == 0) continue;
        auto trim = [](std::string t) {
            while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
            while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
            return t;
        };
        const std::string source = trim(condition.substr(0, at));
        long long rhs = 0;
        try {
            rhs = std::stoll(trim(condition.substr(at + std::char_traits<char>::length(op))));
        } catch (...) {
            return false;
        }
        const long long v = sourceValue(source, s);
        const std::string o = op;
        if (o == ">=") return v >= rhs;
        if (o == "<=") return v <= rhs;
        if (o == "==") return v == rhs;
        if (o == "!=") return v != rhs;
        if (o == ">") return v > rhs;
        return v < rhs;
    }
    const auto kind = splitSource(condition).first;
    if (isTextSource(kind)) return !sourceText(condition, s).empty();
    return sourceValue(condition, s) > 0;
}

std::string readoutText(const HudReadoutDef& r, const HudSourceState& s) {
    if (!r.valueNames.empty()) {
        const long long v = sourceValue(r.source, s);
        if (v >= 0 && v < static_cast<long long>(r.valueNames.size()) && !r.valueNames[static_cast<std::size_t>(v)].empty()) {
            return r.valueNames[static_cast<std::size_t>(v)];
        }
    }
    return sourceText(r.source, s);
}

long long readoutMax(const HudReadoutDef& r, const HudSourceState& s) {
    if (r.max > 0) return r.max;
    if (!r.maxSource.empty()) return sourceValue(r.maxSource, s);
    const auto [kind, arg] = splitSource(r.source);
    if (kind == "vital") return lookup(s.vitals, arg, HudSourceState::Vital{}).max;
    if (kind == "xp") return s.xpToNext;
    return 0;
}

std::vector<HudPanelLayout> layoutHud(const HudDef& def, const HudSourceState& state, float screenW, float screenH, bool touch, HudUnitFrameSpot unitFrame,
                                      const std::vector<HudKeepClear>& keepClear) {
    std::vector<HudPanelLayout> out;
    float unitFrameY = unitFrame.y; // `unit_frame` panels stack down from the status frame
    for (int pi = 0; pi < static_cast<int>(def.panels.size()); ++pi) {
        const auto& panel = def.panels[static_cast<std::size_t>(pi)];
        if ((panel.showOn == "touch" && !touch) || (panel.showOn == "desktop" && touch)) continue;

        HudPanelLayout layout;
        layout.panelIndex = pi;
        for (int i = 0; i < static_cast<int>(def.readouts.size()); ++i) {
            const auto& r = def.readouts[static_cast<std::size_t>(i)];
            if (r.panel != panel.id || !conditionHolds(r.showWhen, state)) continue;
            const float labelLine = (r.style != "text" && r.style != "gauge" && !r.label.empty()) ? kHudLabelLine : 0.0f;
            layout.widgets.push_back(HudWidget{HudWidgetKind::READOUT, i, 0, 0, r.width, r.height + labelLine, true});
        }
        for (int i = 0; i < static_cast<int>(def.buttons.size()); ++i) {
            const auto& b = def.buttons[static_cast<std::size_t>(i)];
            if (b.panel != panel.id || !conditionHolds(b.showWhen, state)) continue;
            if (touch && b.menu) continue; // a Menu row on touch screens
            if (!state.shownElsewhere.empty() && b.id == state.shownElsewhere) continue;
            const float side = std::min(b.width, b.height);
            const bool round = b.shape == "round";
            layout.widgets.push_back(HudWidget{HudWidgetKind::BUTTON, i, 0, 0, round ? side : b.width, round ? side : b.height, conditionHolds(b.enableWhen, state)});
        }
        if (layout.widgets.empty()) continue;

        // Lines of `wrap` widgets: a column panel stacks down and starts a new column to the right; a row panel the reverse.
        const bool column = panel.direction != "row";
        const int perLine = panel.wrap > 0 ? panel.wrap : static_cast<int>(layout.widgets.size());
        float lineStart = 0.0f;  // across lines
        float contentW = 0.0f, contentH = 0.0f;
        for (std::size_t first = 0; first < layout.widgets.size(); first += static_cast<std::size_t>(perLine)) {
            const std::size_t last = std::min(layout.widgets.size(), first + static_cast<std::size_t>(perLine));
            float along = 0.0f, thickness = 0.0f;
            for (std::size_t i = first; i < last; ++i) {
                auto& w = layout.widgets[i];
                if (i > first) along += panel.spacing;
                if (column) {
                    w.x = lineStart;
                    w.y = along;
                    along += w.h;
                    thickness = std::max(thickness, w.w);
                } else {
                    w.x = along;
                    w.y = lineStart;
                    along += w.w;
                    thickness = std::max(thickness, w.h);
                }
            }
            if (column) {
                contentH = std::max(contentH, along);
                contentW = lineStart + thickness;
            } else {
                contentW = std::max(contentW, along);
                contentH = lineStart + thickness;
            }
            lineStart += thickness + panel.spacing;
        }
        const float pad = panel.background ? kHudPanelPadding : 0.0f;
        layout.w = contentW + pad * 2.0f;
        layout.h = contentH + pad * 2.0f;

        const std::string& a = panel.anchor;
        const bool left = a == "top_left" || a == "left" || a == "bottom_left";
        const bool right = a == "top_right" || a == "right" || a == "bottom_right";
        const bool top = a == "top_left" || a == "top" || a == "top_right";
        const bool bottom = a == "bottom_left" || a == "bottom" || a == "bottom_right";
        layout.x = left ? panel.x : right ? screenW - layout.w - panel.x : (screenW - layout.w) * 0.5f + panel.x;
        layout.y = top ? panel.y : bottom ? screenH - layout.h - panel.y : (screenH - layout.h) * 0.5f - panel.y;
        const bool portraitTouch = touch && screenH > screenW && screenW < 600.0f;
        if (portraitTouch && a == "bottom_right" && panel.x >= 180.0f) {
            // Portrait phones: keep the arc row (Rewrite / Burst / Heal+ / Items) above the right-hand
            // thumb cluster rather than under the bottom-left movement joystick.
            layout.x = screenW - layout.w - 10.0f;
            layout.y = screenH - layout.h - 216.0f;
        }
        if (a == "unit_frame") {
            layout.x = unitFrame.x + panel.x;
            layout.y = unitFrameY + panel.y;
            unitFrameY = layout.y + layout.h + 2.0f;
        }
        if (a == "right") {
            constexpr float kGap = 6.0f;
            float edge = layout.x + layout.w; // the right edge that is clear of everything in the way
            for (const auto& k : keepClear) {
                if (k.y < layout.y + layout.h && k.y + k.h > layout.y && k.x < layout.x + layout.w) edge = std::min(edge, k.x - kGap);
            }
            layout.x = edge - layout.w;
        }
        layout.x = std::clamp(layout.x, 0.0f, std::max(0.0f, screenW - layout.w));
        layout.y = std::clamp(layout.y, 0.0f, std::max(0.0f, screenH - layout.h));
        for (auto& w : layout.widgets) {
            w.x += layout.x + pad;
            w.y += layout.y + pad;
        }
        out.push_back(std::move(layout));
    }
    return out;
}

float unitFramePanelsHeight(const HudDef& def, const std::vector<HudPanelLayout>& layout, HudUnitFrameSpot spot) {
    float bottom = spot.y;
    for (const auto& pl : layout) {
        if (def.panels[static_cast<std::size_t>(pl.panelIndex)].anchor == "unit_frame") bottom = std::max(bottom, pl.y + pl.h + 2.0f);
    }
    return bottom - spot.y;
}

std::vector<int> menuButtons(const HudDef& def, const HudSourceState& state) {
    std::vector<int> out;
    for (int i = 0; i < static_cast<int>(def.buttons.size()); ++i) {
        const auto& b = def.buttons[static_cast<std::size_t>(i)];
        if (b.menu && conditionHolds(b.showWhen, state)) out.push_back(i);
    }
    return out;
}

std::string sdlKeyName(const std::string& hudKey) {
    if (hudKey.empty()) return "";
    if (hudKey.size() == 1 && std::isalnum(static_cast<unsigned char>(hudKey[0]))) {
        return std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(hudKey[0]))));
    }
    if (hudKey.size() >= 2 && hudKey[0] == 'F' && std::all_of(hudKey.begin() + 1, hudKey.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        return hudKey;
    }
    static const std::unordered_map<std::string, std::string> names = {
        {"SPACE", "Space"}, {"TAB", "Tab"}, {"ENTER", "Return"}, {"BACKSPACE", "Backspace"}, {"INSERT", "Insert"},
        {"DELETE", "Delete"}, {"HOME", "Home"}, {"END", "End"}, {"PAGE_UP", "PageUp"}, {"PAGE_DOWN", "PageDown"},
        {"MINUS", "-"}, {"EQUALS", "="}, {"COMMA", ","}, {"PERIOD", "."}, {"SLASH", "/"}, {"SEMICOLON", ";"}
    };
    const auto it = names.find(hudKey);
    return it == names.end() ? "" : it->second;
}

bool parseColor(const std::string& hex, unsigned char& r, unsigned char& g, unsigned char& b, unsigned char& a) {
    if ((hex.size() != 7 && hex.size() != 9) || hex[0] != '#') return false;
    for (std::size_t i = 1; i < hex.size(); ++i) {
        if (!std::isxdigit(static_cast<unsigned char>(hex[i]))) return false;
    }
    const auto byte = [&](std::size_t at) { return static_cast<unsigned char>(std::stoi(hex.substr(at, 2), nullptr, 16)); };
    r = byte(1);
    g = byte(3);
    b = byte(5);
    a = hex.size() == 9 ? byte(7) : 255;
    return true;
}

} // namespace morgana::ui
