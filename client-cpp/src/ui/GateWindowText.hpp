#pragma once

// Reads the text lines of a "gate" script window (the Chaos Gate keyword terminal) for its custom layout in main.cpp.
// The script sends plain lines such as "ADDRESS > Static Labyrinth of the Abyss [UNEXPLORED]", "Theme: ...",
// "Shape: ...", "Danger: ...", "Depth: ...", "Event today: ..." and "Party: ..."; this splits them into the fields the
// STATUS panel shows. Pure, so it is tested without a renderer.

#include <cstdint>
#include <string>
#include <vector>

namespace morgana::ui {

enum class GatePipTone : std::uint8_t {
    None = 0,
    Neutral = 1,
    Positive = 2,
    Hazard = 3,
};

struct GateWindowText {
    std::string address;   // the first "ADDRESS >" line, as sent
    std::string theme;     // text after "Theme: ", empty until a theme word is picked
    std::string shape;     // text after "Shape: "
    std::string danger;    // text after "Danger: "
    std::string depth;     // text after "Depth: " (floors and area level; sent once a shape and a danger are picked)
    std::string eventToday;
    std::string party;     // the whole "Party: ..." line
    std::string element;   // text after "Element: " (e.g. "Volt (+30%)")
    std::string matrix;    // optional "Matrix: ..." 6x3 tone grid sent by the script
    bool cleared = false;  // the address carries "[CLEARED]"
};

GateWindowText parseGateWindowLines(const std::vector<std::string>& lines);

/**
 * The six STATUS matrix rows (Field Type, Dungeon, Area Level, Monsters, Items / Cache, Danger / Trait), each with
 * a short value read from the script's lines ("" until the words it depends on are picked) and which of parts A, B
 * and C feed it; a gem shows for each fed part that is picked, colored by tone. [partWords] are the picked words.
 */
struct GateMatrixRow {
    const char* label;
    const char* shortLabel;  // for narrow (phone) panels
    std::string value;
    bool parts[3];
    GatePipTone tones[3] = {GatePipTone::None, GatePipTone::None, GatePipTone::None};
};
std::vector<GateMatrixRow> gateMatrixRows(const GateWindowText& g, const std::string partWords[3]);

/** The hint under the panels: what to pick in the active part (0 Theme, 1 Shape, 2 Danger), or that the address is ready. */
std::string gateHelperText(const GateWindowText& g, int activePart, bool partFilled[3]);

} // namespace morgana::ui
