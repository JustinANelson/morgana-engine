#pragma once

#include "state/WorldState.hpp"
#include <algorithm>
#include <cmath>

namespace morgana::state::detail {

inline void pushToast(std::deque<ToastEntry>& toasts, ToastEntry entry) {
    for (auto& existing : toasts) {
        if (existing.title == entry.title && existing.text == entry.text && existing.kind == entry.kind) {
            existing.ageSec = 0.0f;
            existing.durationSec = std::max(existing.durationSec, entry.durationSec);
            return;
        }
    }
    toasts.push_back(std::move(entry));
    while (toasts.size() > 3) toasts.pop_front();
}

inline float posToTileX(const protocol::WorldPosition& p) {
    return p.subPixel ? (p.pixelX / 32.0f) : static_cast<float>(p.tileX);
}

inline float posToTileY(const protocol::WorldPosition& p) {
    return p.subPixel ? (p.pixelY / 32.0f) : static_cast<float>(p.tileY);
}

} // namespace morgana::state::detail
