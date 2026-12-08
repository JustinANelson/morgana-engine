#pragma once

// Reads the text lines of a "gate" script window (the Chaos Gate keyword terminal) for its custom layout in main.cpp.
// The script sends plain lines such as "ADDRESS > Static Labyrinth of the Abyss [UNEXPLORED]", "Theme: ...",
// "Shape: ...", "Danger: ...", "Depth: ...", "Event today: ..." and "Party: ..."; this splits them into the fields the
// STATUS panel shows. Pure, so it is tested without a renderer.

#include <string>
#include <vector>

namespace morgana::ui {

struct GateWindowText {
    std::string address;   // the first "ADDRESS >" line, as sent
    std::string theme;     // text after "Theme: ", empty until a theme word is picked
    std::string shape;     // text after "Shape: "
    std::string danger;    // text after "Danger: "
    std::string depth;     // text after "Depth: " (floors and area level; sent once a shape and a danger are picked)
    std::string eventToday;
    std::string party;     // the whole "Party: ..." line
    bool cleared = false;  // the address carries "[CLEARED]"
};

GateWindowText parseGateWindowLines(const std::vector<std::string>& lines);

/** One STATUS panel entry: a short label and the script's text for it. */
struct GateStatusEntry {
    std::string label;
    std::string text;
};

/** The STATUS panel's entries in order (Theme, Shape, Danger, Depth), only those the script sent. */
std::vector<GateStatusEntry> gateStatusEntries(const GateWindowText& g);

/** The hint under the panels: what to pick in the active part (0 Theme, 1 Shape, 2 Danger), or that the address is ready. */
std::string gateHelperText(const GateWindowText& g, int activePart, bool partFilled[3]);

} // namespace morgana::ui
