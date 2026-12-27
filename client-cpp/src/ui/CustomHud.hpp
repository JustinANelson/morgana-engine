#pragma once

#include "world/GameClock.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace morgana::ui {

// The game's own HUD (`hud` in game.json, `HudDefinition` in core-domain; format: docs/GAME_DEFINITION.md section 12).
// Pure rules only: parsing, reading sources, and placing panels. main.cpp draws the widgets and runs the actions.

struct HudPanelDef {
    std::string id;
    std::string anchor = "top_left";
    float x = 8.0f;
    float y = 8.0f;
    std::string direction = "column";
    int wrap = 0;
    float spacing = 4.0f;
    bool background = true;
    std::string showOn = "all";
};

struct HudReadoutDef {
    std::string id;
    std::string panel;
    std::string source;
    std::string label;
    std::string style = "text";
    int max = 0;
    std::string maxSource;
    std::string color;
    float width = 160.0f;
    float height = 16.0f;
    std::string showWhen;
    int warnAt = -1;
    std::string warnEffect;
    std::string tooltip;
    /** Words a `text` readout shows for the numbers 0, 1, 2... */
    std::vector<std::string> valueNames;
};

struct HudButtonDef {
    std::string id;
    std::string panel;
    std::string label;
    std::string action;
    std::string key;
    int icon = 0;
    std::string badge;
    std::string showWhen;
    std::string enableWhen;
    float width = 64.0f;
    float height = 44.0f;
    std::string color;
    std::string shape = "rect"; // "round": a disc as wide as the smaller side
    bool menu = false; // on touch: a row in the Menu instead of a drawn button
    std::string tooltip;
};

struct HudDef {
    std::vector<HudPanelDef> panels;
    std::vector<HudReadoutDef> readouts;
    std::vector<HudButtonDef> buttons;
    std::vector<std::string> hide;
    bool empty() const { return readouts.empty() && buttons.empty(); }
    bool hides(const std::string& builtin) const;
};

/** Reads the `hud` object of a game definition; a missing or malformed section gives an empty HUD. */
HudDef parseHud(const nlohmann::json& hud);

/** What the sources read from: the local character, filled in each frame by main.cpp. */
struct HudSourceState {
    /** Id of a button a window shows right now (the fallen player's way back up); its panel leaves it out. */
    std::string shownElsewhere;
    int level = 1;
    long long xp = 0;
    long long xpToNext = 0;
    int points = 0;
    std::string name;
    std::string map;
    std::string position;
    bool combat = false; // the `combat` source (1 on a map for fighting), `town` its opposite
    int pingMs = 0;
    int fps = 0;
    struct Vital { int cur = 0; int max = 0; };
    std::unordered_map<std::string, Vital> vitals;
    std::unordered_map<std::string, int> attributes;
    std::unordered_map<std::string, int> variables;
    std::unordered_map<std::string, bool> switches;
    std::unordered_map<std::string, std::string> stringVariables;
    std::function<int(int itemId)> itemCount;
    std::function<bool(int spellId)> knowsSpell;
    /** The game clock now, for `clock:` sources; `hasClock` false (no `clock` section, or no server tick yet) reads them as 0 / empty. */
    bool hasClock = false;
    world::ClockTime clock;
};

/** A source's number (`switch:` is 1 or 0, text sources 0). */
long long sourceValue(const std::string& source, const HudSourceState& s);
/** A source as text: numbers in decimal, `name`/`map`/`position`/`text:` as they are. */
std::string sourceText(const std::string& source, const HudSourceState& s);
/**
 * A `showWhen`/`enableWhen` condition: empty holds; a bare source holds while it is above zero, on, or non-empty text;
 * `source<op>number` (op one of >= <= == != > <, as in `var:link>=100`) holds while the comparison does.
 */
bool conditionHolds(const std::string& condition, const HudSourceState& s);
/** What a `text` readout shows after its label: the word for its number when the game gives one, else the source's own text. */
std::string readoutText(const HudReadoutDef& r, const HudSourceState& s);

/** The full value of a bar or pips: `max`, else `maxSource`, else the source's own maximum (a vital, `xp`); 0 = none. */
long long readoutMax(const HudReadoutDef& r, const HudSourceState& s);

enum class HudWidgetKind { READOUT, BUTTON };

/** One placed widget, in interface units (the same space the built-in HUD draws in). */
struct HudWidget {
    HudWidgetKind kind = HudWidgetKind::READOUT;
    int index = 0;  // into HudDef::readouts or ::buttons
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool enabled = true;
};

struct HudPanelLayout {
    int panelIndex = 0;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    std::vector<HudWidget> widgets;
};

/**
 * The top of a `w` x `h` box wanted at (`x`, `y`) once it is lifted over the panels it would cover. Only panels in the
 * lower half of the screen push it up: it is meant for boxes that sit at the bottom edge, such as the chat log.
 */
inline float liftedOverPanels(const std::vector<HudPanelLayout>& panels, float x, float y, float w, float h, float screenH) {
    constexpr float kGap = 6.0f;
    float top = y;
    for (const auto& p : panels) {
        if (p.y < screenH * 0.5f || p.x >= x + w || p.x + p.w <= x || p.y >= y + h || p.y + p.h <= y) continue;
        top = std::min(top, p.y - kGap - h);
    }
    return top;
}

/**
 * Places every visible panel on a `screenW` x `screenH` interface. A panel lists its readouts, then its buttons, each in
 * file order, along `direction`, wrapping every `wrap` widgets. Hidden widgets (`showWhen`) take no room; panels whose
 * `showOn` does not match `touch` and panels with nothing visible are left out. Offsets point from the anchor towards the
 * middle of the screen; on a centred axis a positive offset moves right or up.
 */
/** Where `unit_frame` panels go: the left edge and bottom of the player's status frame (the first one starts there). */
struct HudUnitFrameSpot {
    float x = 10.0f;
    float y = 80.0f;
};

/** A part of the screen that the client's own touch pieces use. */
struct HudKeepClear {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

std::vector<HudPanelLayout> layoutHud(
    const HudDef& def,
    const HudSourceState& state,
    float screenW,
    float screenH,
    bool touch,
    HudUnitFrameSpot unitFrame = {},
    /** Panels anchored `right` move left past any of these they would cover (a phone held sideways is short). */
    const std::vector<HudKeepClear>& keepClear = {}
);

/** The height `unit_frame` panels take in [layout] below [spot] (0 when there are none), with a gap after them. */
float unitFramePanelsHeight(const HudDef& def, const std::vector<HudPanelLayout>& layout, HudUnitFrameSpot spot);

/** The buttons (indexes into HudDef::buttons) that are rows of the touch Menu right now: `menu` set and `showWhen` holding. */
std::vector<int> menuButtons(const HudDef& def, const HudSourceState& state);

/** Padding between a panel's frame and its widgets. */
inline constexpr float kHudPanelPadding = 6.0f;
/** The line a bar or pips readout's label takes above it. */
inline constexpr float kHudLabelLine = 14.0f;

/** The SDL key name a HUD `key` stands for ("G", "F5", "SPACE" -> "Space", "PAGE_UP" -> "PageUp"), or empty. */
std::string sdlKeyName(const std::string& hudKey);

/** Parses `#RRGGBB` (or `#RRGGBBAA`) into r, g, b, a; false when it is not a colour. */
bool parseColor(const std::string& hex, unsigned char& r, unsigned char& g, unsigned char& b, unsigned char& a);

} // namespace morgana::ui
