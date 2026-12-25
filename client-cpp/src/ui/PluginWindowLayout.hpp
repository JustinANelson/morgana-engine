#pragma once

// Layout of a plugin window (a window a server plugin or a Lua script describes with data: title, lines, rows, inputs,
// buttons). Pure geometry, so it can be tested without a renderer: lines and long rows are word-wrapped to the window,
// the text area scrolls when it does not fit, buttons form a grid of up to 12, and a row with an action is a box the
// player can tap.

#include "protocol/Packets.hpp"

#include <functional>
#include <string>
#include <vector>

namespace morgana::ui {

struct PwRect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
};

enum class PwTextKind { LINE, ROW_LABEL, ROW_VALUE, ACTION_LABEL, ACTION_VALUE };

struct PwText {
    float x = 0.0f, y = 0.0f;
    std::string text;
    PwTextKind kind = PwTextKind::LINE;
};

/** A row with an action, as a tappable box (only rows that are wholly inside the text area are listed). */
struct PwTapRow {
    PwRect rect;
    std::string action;
};

struct PwTabItem {
    PwRect rect;
    std::string id;
    std::string label;
    bool active = false;
};

struct PwBarItem {
    PwRect rect;
    std::string label;
    std::string text;
    int value = 0;
    int max = 100;
    std::string color;
};

struct PwCardItem {
    PwRect rect;
    int index = 0;
    std::string id;
    std::string title;
    std::string subtitle;
    std::string badge;
    std::string badgeColor;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string barColor;
    std::string color;
    std::string action;
    bool selected = false;
    bool enabled = true;
    /** A "compact" window's cards stand upright: art on top, then the wrapped title and text, all centred. */
    bool tall = false;
    std::vector<std::string> titleLines;
    std::vector<std::string> subtitleLines;
};

struct PwRowItem {
    PwRect rect;
    int index = 0;
    std::string label;
    std::string value;
    std::string action;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string barColor;
    std::string badge;
    std::string badgeColor;
    std::string color;
};

struct PluginWindowLayout {
    PwRect window, close, content, scrollUp, scrollDown;
    bool closable = true;
    bool fullscreen = false;
    bool scrollable = false;
    float scroll = 0.0f;      // the scroll asked for, clamped to [0, maxScroll]
    float maxScroll = 0.0f;
    float contentHeight = 0.0f;
    std::vector<PwTabItem> tabs;   // top tab bar (outside scrollable content)
    std::vector<PwBarItem> bars;   // visible bars inside content
    std::vector<PwCardItem> cards; // visible cards inside content
    std::vector<PwRowItem> rows;   // visible rich/action rows inside content
    std::vector<PwText> texts;     // visible plain text, in draw order
    std::vector<PwTapRow> tapRows; // visible tappable rows (backward compat)
    std::vector<PwRect> inputs;    // one per input shown, by input index
    std::vector<PwRect> buttons;   // one per button shown, by button index
};

/** Width of a string in pixels, as the UI font draws it. */
using TextMeasure = std::function<float(const std::string&)>;

constexpr float kPwLineHeight = 16.0f;
constexpr float kPwScrollStep = 48.0f;
constexpr float kPwTallCardText = 66.0f; // where an upright card's text starts: 44 px of art and its margins
constexpr int kPwMaxButtons = 12;
constexpr int kPwMaxInputs = 6;
constexpr int kPwMaxTabs = 8;
constexpr int kPwMaxBars = 6;
constexpr int kPwMaxCards = 24;
constexpr int kPwMaxCardColumns = 6;

/** Greedy word wrap to [maxWidth]; a word wider than the line is broken by characters. Empty text gives one empty line. */
std::vector<std::string> wrapText(const std::string& text, float maxWidth, const TextMeasure& measure);

/** Returns "S", "A", "B", or "C" when [title] contains "RANK S/A/B/C" (case-insensitive), else "". */
std::string extractRankBadge(const std::string& title);

/** Lays out [w] on a [sw] x [sh] screen with the text area scrolled by [scroll] pixels (clamped). */
PluginWindowLayout layoutPluginWindow(const protocol::PluginWindowDto& w, float sw, float sh, float scroll, const TextMeasure& measure);

} // namespace morgana::ui
