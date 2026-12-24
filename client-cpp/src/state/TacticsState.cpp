#include "state/TacticsState.hpp"
#include "state/CameraFxState.hpp"

#include <algorithm>

namespace morgana::state {

void TacticsState::clearForMap() {
    turn = TurnStateView{};
    highlightsByGroup.clear();
    flatHighlights.clear();
    selectedIds.clear();
    marqueePending = false;
    marqueeActive = false;
}

void TacticsState::applyTurnState(const protocol::TurnStateUpdatePacket& pkt) {
    turn.active = pkt.active;
    turn.mapId = pkt.mapId;
    turn.round = std::max(1, pkt.round);
    turn.phase = pkt.phase;
    turn.activeParticipantId = pkt.activeParticipantId;
    turn.ticksRemaining = std::max(0, pkt.ticksRemaining);
}

void TacticsState::applyTileHighlights(const std::string& group, const std::vector<protocol::TileHighlightDto>& tiles) {
    if (group.empty()) {
        highlightsByGroup.clear();
        flatHighlights.clear();
        return;
    }
    if (tiles.empty()) {
        highlightsByGroup.erase(group);
    } else {
        auto& dst = highlightsByGroup[group];
        dst.clear();
        dst.reserve(std::min<std::size_t>(tiles.size(), 256));
        for (const auto& t : tiles) {
            if (dst.size() >= 256) break;
            TileHighlightEntry e;
            e.x = t.x;
            e.y = t.y;
            CameraFxState::parseHexRgb(t.colorHex, e.r, e.g, e.b);
            e.a = static_cast<std::uint8_t>(std::clamp(t.alpha, 0.0f, 1.0f) * 255.0f);
            e.label = t.label;
            dst.push_back(std::move(e));
        }
    }
    rebuildFlatHighlights();
}

void TacticsState::rebuildFlatHighlights() {
    flatHighlights.clear();
    for (const auto& [_, vec] : highlightsByGroup) {
        flatHighlights.insert(flatHighlights.end(), vec.begin(), vec.end());
    }
}

void TacticsState::toggleSelected(const std::string& id, bool additive) {
    if (id.empty()) {
        if (!additive) selectedIds.clear();
        return;
    }
    if (!additive) {
        selectedIds.clear();
        selectedIds.insert(id);
    } else if (!selectedIds.erase(id)) {
        if (selectedIds.size() < 64) selectedIds.insert(id);
    }
}

void TacticsState::setSelected(const std::vector<std::string>& ids, bool additive) {
    if (!additive) selectedIds.clear();
    for (const auto& id : ids) {
        if (id.empty()) continue;
        if (selectedIds.size() >= 64) break;
        selectedIds.insert(id);
    }
}

std::vector<std::string> TacticsState::sortedSelectedIds() const {
    std::vector<std::string> out(selectedIds.begin(), selectedIds.end());
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace morgana::state
