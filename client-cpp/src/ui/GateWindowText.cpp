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
        } else if (startsWith(line, "Element: ", &rest)) {
            g.element = rest;
        } else if (startsWith(line, "Matrix: ", &rest)) {
            g.matrix = rest;
        }
    }
    return g;
}

namespace {
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}
std::string capitalized(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = static_cast<char>(s[0] - 'a' + 'A');
    return s;
}
GatePipTone parseToneChar(char c) {
    switch (c) {
        case 'B': case 'b': return GatePipTone::Neutral;
        case 'G': case 'g': return GatePipTone::Positive;
        case 'P': case 'p': case 'R': case 'r': return GatePipTone::Hazard;
        default: return GatePipTone::None;
    }
}
bool parseMatrixSpec(const std::string& spec, GatePipTone out[6][3]) {
    if (spec.empty()) return false;
    int row = 0;
    int col = 0;
    for (char c : spec) {
        if (c == ' ' || c == '\t') continue;
        if (c == ',') {
            if (col != 3) return false;
            ++row;
            col = 0;
            continue;
        }
        if (row >= 6 || col >= 3) return false;
        if (c != '.' && c != 'B' && c != 'b' && c != 'G' && c != 'g' && c != 'P' && c != 'p' && c != 'R' && c != 'r') {
            return false;
        }
        out[row][col++] = parseToneChar(c);
    }
    return row == 5 && col == 3;
}
} // namespace

std::vector<GateMatrixRow> gateMatrixRows(const GateWindowText& g, const std::string partWords[3]) {
    // Theme: "overgrowth: Briar Hen, Thicket Sprite, Mossfur" -> mood and monsters.
    std::string mood, monsters;
    if (!g.theme.empty()) {
        const auto colon = g.theme.find(": ");
        mood = trim(colon == std::string::npos ? g.theme : g.theme.substr(0, colon));
        if (colon != std::string::npos) monsters = trim(g.theme.substr(colon + 2));
    }
    // Shape: "catacombs, 2 floors; guardian: the Hall Sentinel" -> "catacombs, 2 floors".
    std::string layout;
    if (!g.shape.empty()) layout = trim(g.shape.substr(0, g.shape.find(';')));
    // Danger: "Nightmare. Brutal: Monsters hit a quarter harder." -> tier "Nightmare", trait "Brutal".
    std::string tier, trait;
    if (!g.danger.empty()) {
        const auto dot = g.danger.find('.');
        tier = trim(dot == std::string::npos ? g.danger : g.danger.substr(0, dot));
        if (dot != std::string::npos) {
            const std::string rest = g.danger.substr(dot + 1);
            const auto colon = rest.find(':');
            if (colon != std::string::npos) trait = trim(rest.substr(0, colon));
        }
    }
    // Depth: "3 floors. Area level 6+ (you: 8). ..." -> "6+".
    std::string level;
    if (const auto at = g.depth.find("Area level "); at != std::string::npos) {
        const auto start = at + 11;
        auto end = g.depth.find_first_of(" .(", start);
        level = g.depth.substr(start, end == std::string::npos ? std::string::npos : end - start);
    }
    if (level.empty() && !tier.empty()) level = tier;

    auto named = [&](int part, const std::string& detail) {
        if (partWords[part].empty()) return std::string();
        return detail.empty() ? capitalized(partWords[part]) : capitalized(partWords[part]) + " (" + detail + ")";
    };

    std::string cache;
    auto appendCache = [&](const std::string& tag) {
        if (tag.empty()) return;
        if (!cache.empty()) cache += ", ";
        cache += tag;
    };
    if (!partWords[0].empty() && g.theme.find("[Plentiful]") != std::string::npos) appendCache("Plentiful");
    if (!partWords[1].empty()) {
        if (g.shape.find("[Treasury]") != std::string::npos) appendCache("Treasury");
        else if (g.shape.find("[Stockpile]") != std::string::npos) appendCache("Stockpile");
        else if (g.shape.find("[Sanctuary]") != std::string::npos) appendCache("Sanctuary");
    }
    if (!partWords[2].empty() && (trait == "Rich" || trait == "Learned" || trait == "Gilded" || trait == "Bountiful")) {
        appendCache(trait);
    }
    if (cache.empty() && !partWords[2].empty()) cache = "Standard";

    std::string danger = tier.empty() ? std::string() : (trait.empty() ? tier : tier + ", " + trait);

    std::vector<GateMatrixRow> rows = {
        {"Field Type", "Field", named(0, mood), {true, false, false}},
        {"Dungeon", "Dungeon", named(1, layout), {false, true, false}},
        {"Area Level", "Level", level, {false, false, true}},
        {"Monsters", "Monsters", partWords[0].empty() ? std::string() : monsters, {true, false, true}},
        {"Items / Cache", "Cache", cache, {false, true, true}},
        {"Danger / Trait", "Danger", danger, {false, false, true}},
    };

    GatePipTone parsed[6][3]{};
    if (parseMatrixSpec(g.matrix, parsed)) {
        for (std::size_t ri = 0; ri < rows.size(); ++ri) {
            for (int c = 0; c < 3; ++c) {
                rows[ri].tones[c] = partWords[c].empty() ? GatePipTone::None : parsed[ri][c];
                rows[ri].parts[c] = (rows[ri].tones[c] != GatePipTone::None);
            }
        }
        return rows;
    }

    // Fallback tone computation when no explicit Matrix line was provided.
    const bool themeHazard = g.theme.find("[Savage]") != std::string::npos;
    const bool themePos = g.theme.find("[Plentiful]") != std::string::npos;
    const bool shapeHazard = g.shape.find("[Swarm]") != std::string::npos;
    const bool shapePos = g.shape.find("[Treasury]") != std::string::npos
        || g.shape.find("[Stockpile]") != std::string::npos
        || g.shape.find("[Sanctuary]") != std::string::npos;
    const bool dangerPos = (trait == "Calm" || trait == "Rich" || trait == "Learned" || trait == "Gilded"
        || trait == "Bountiful" || trait == "Purified");
    const bool dangerHazard = (tier == "Nightmare" || trait == "Brutal" || trait == "Volatile"
        || trait == "Swift" || trait == "Haunted" || trait == "Frenzied");

    rows[0].tones[0] = themeHazard ? GatePipTone::Hazard : (themePos ? GatePipTone::Positive : GatePipTone::Neutral);
    rows[1].tones[1] = shapeHazard ? GatePipTone::Hazard : (shapePos ? GatePipTone::Positive : GatePipTone::Neutral);
    rows[2].tones[2] = (tier == "Nightmare") ? GatePipTone::Hazard : (tier == "Normal" ? GatePipTone::Positive : GatePipTone::Neutral);
    rows[3].tones[0] = themeHazard ? GatePipTone::Hazard : GatePipTone::Neutral;
    rows[3].tones[2] = (trait == "Calm") ? GatePipTone::Positive : (dangerHazard ? GatePipTone::Hazard : GatePipTone::Neutral);
    rows[4].tones[1] = shapePos ? GatePipTone::Positive : GatePipTone::Neutral;
    rows[4].tones[2] = (trait == "Rich" || trait == "Learned" || trait == "Gilded" || trait == "Bountiful" || trait == "Volatile")
        ? GatePipTone::Positive : GatePipTone::Neutral;
    rows[5].tones[2] = dangerPos ? GatePipTone::Positive : (dangerHazard ? GatePipTone::Hazard : GatePipTone::Neutral);

    for (auto& r : rows) {
        for (int c = 0; c < 3; ++c) {
            if (!r.parts[c] || partWords[c].empty()) r.tones[c] = GatePipTone::None;
            r.parts[c] = (r.tones[c] != GatePipTone::None);
        }
    }
    return rows;
}

std::string gateHelperText(const GateWindowText& g, int activePart, bool partFilled[3]) {
    if (partFilled[0] && partFilled[1] && partFilled[2]) {
        // The danger word's trait, in full ("Brutal: Monsters hit a quarter harder."), since the matrix shows only its name.
        std::string trait;
        if (const auto dot = g.danger.find(". "); dot != std::string::npos && g.danger.find(':', dot) != std::string::npos) {
            trait = g.danger.substr(dot + 2) + " ";
        }
        return trait + (g.cleared ? "Cleared before. Tap Gate In to open it." : "Tap Gate In to open it.");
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
