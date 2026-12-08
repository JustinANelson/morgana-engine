#include "ui/GateWindowText.hpp"

namespace morgana::ui {

namespace {
bool startsWith(const std::string& s, const char* prefix, std::string* rest) {
    const std::string p(prefix);
    if (s.rfind(p, 0) != 0) return false;
    if (rest != nullptr) *rest = s.substr(p.size());
    return true;
}
} // namespace

GateWindowText parseGateWindowLines(const std::vector<std::string>& lines) {
    GateWindowText g;
    for (const auto& line : lines) {
        std::string rest;
        if (startsWith(line, "ADDRESS", nullptr)) {
            if (g.address.empty()) g.address = line;
            if (line.find("[CLEARED]") != std::string::npos) g.cleared = true;
        } else if (startsWith(line, "Theme: ", &rest)) {
            g.theme = rest;
        } else if (startsWith(line, "Shape: ", &rest)) {
            g.shape = rest;
        } else if (startsWith(line, "Danger: ", &rest)) {
            g.danger = rest;
        } else if (startsWith(line, "Depth: ", &rest)) {
            g.depth = rest;
        } else if (startsWith(line, "Event today: ", &rest)) {
            g.eventToday = rest;
        } else if (startsWith(line, "Party:", nullptr)) {
            g.party = line;
        }
    }
    return g;
}

std::vector<GateStatusEntry> gateStatusEntries(const GateWindowText& g) {
    std::vector<GateStatusEntry> out;
    if (!g.theme.empty()) out.push_back({"Theme", g.theme});
    if (!g.shape.empty()) out.push_back({"Shape", g.shape});
    if (!g.danger.empty()) out.push_back({"Danger", g.danger});
    if (!g.depth.empty()) out.push_back({"Depth", g.depth});
    return out;
}

std::string gateHelperText(const GateWindowText& g, int activePart, bool partFilled[3]) {
    if (partFilled[0] && partFilled[1] && partFilled[2]) {
        return g.cleared ? "Address ready (cleared before). Tap Gate In to open it." : "Address ready. Tap Gate In to open it.";
    }
    static const char* kParts[3] = {"Part A: pick a Theme word.", "Part B: pick a Shape word.", "Part C: pick a Danger word."};
    if (activePart < 0 || activePart > 2) activePart = 0;
    if (!partFilled[activePart]) return kParts[activePart];
    for (int p = 0; p < 3; ++p) {
        if (!partFilled[p]) return kParts[p];
    }
    return kParts[activePart];
}

} // namespace morgana::ui
