#pragma once

#include "protocol/ServerPackets.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

namespace morgana::state {

struct TileHighlightEntry {
    int x = 0;
    int y = 0;
    std::uint8_t r = 56;
    std::uint8_t g = 189;
    std::uint8_t b = 248;
    std::uint8_t a = 90;
    std::string label;
};

struct TurnStateView {
    bool active = false;
    int mapId = 0;
    int round = 1;
    std::string phase;
    std::string activeParticipantId;
    int ticksRemaining = 0;
};

/**
 * Pure headless tactical state: turn/phase banner view, grouped tile highlights,
 * multi-unit selection set, and marquee drag rectangle.
 */
struct TacticsState {
    TurnStateView turn;
    std::map<std::string, std::vector<TileHighlightEntry>> highlightsByGroup;
    std::vector<TileHighlightEntry> flatHighlights;
    std::unordered_set<std::string> selectedIds;

    bool marqueePending = false;
    bool marqueeActive = false;
    float marqueeStartX = 0.0f;
    float marqueeStartY = 0.0f;
    float marqueeEndX = 0.0f;
    float marqueeEndY = 0.0f;

    float endTurnBtnX = 0.0f;
    float endTurnBtnY = 0.0f;
    float endTurnBtnW = 0.0f;
    float endTurnBtnH = 0.0f;

    void clearForMap();
    void applyTurnState(const protocol::TurnStateUpdatePacket& pkt);
    void applyTileHighlights(const std::string& group, const std::vector<protocol::TileHighlightDto>& tiles);
    void rebuildFlatHighlights();
    void toggleSelected(const std::string& id, bool additive);
    void setSelected(const std::vector<std::string>& ids, bool additive);
    bool isSelected(const std::string& id) const { return selectedIds.count(id) > 0; }
    std::vector<std::string> sortedSelectedIds() const;
};

} // namespace morgana::state
