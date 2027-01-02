#include "morgana/server/AreaOfInterest.hpp"

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

namespace morgana::server {

namespace {

constexpr int kIndexBits = 21;
constexpr uint64_t kIndexMask = (1ULL << kIndexBits) - 1ULL;
constexpr int64_t kMaxDistanceKey = (1LL << 40) - 1LL;

int floorDivInt(int a, int b) noexcept {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

} // namespace

AreaOfInterest::AreaOfInterest(int cellTiles, int radiusCells, int maxVisiblePlayers)
    : cellTiles_(cellTiles), radiusCells_(radiusCells), maxVisiblePlayers_(maxVisiblePlayers) {
    if (cellTiles_ < 1) throw std::invalid_argument("cellTiles must be at least 1");
    if (radiusCells_ < 0) throw std::invalid_argument("radiusCells must not be negative");
    if (maxVisiblePlayers_ < 0) throw std::invalid_argument("maxVisiblePlayers must not be negative");
}

std::optional<std::set<std::string>> AreaOfInterest::pickVisible(
    int viewerX,
    int viewerY,
    const std::vector<Candidate>& candidates,
    const std::set<std::string>& sticky
) const {
    if (maxVisiblePlayers_ <= 0 || static_cast<int>(candidates.size()) <= maxVisiblePlayers_) {
        return std::nullopt;
    }
    if (candidates.size() >= (1ULL << kIndexBits)) {
        throw std::invalid_argument("too many candidates");
    }

    std::vector<uint64_t> keys;
    keys.reserve(candidates.size());
    for (size_t i = 0; i < candidates.size(); ++i) {
        const auto& c = candidates[i];
        const int64_t dx = static_cast<int64_t>(c.tileX) - static_cast<int64_t>(viewerX);
        const int64_t dy = static_cast<int64_t>(c.tileY) - static_cast<int64_t>(viewerY);
        int64_t d = (dx * dx + dy * dy) * 16LL;
        if (sticky.contains(c.id)) {
            d = (d * 9LL) / 16LL;
        }
        if (d > kMaxDistanceKey) d = kMaxDistanceKey;
        const uint64_t group = c.companion ? 0ULL : 1ULL;
        const uint64_t key = (group << 62) | (static_cast<uint64_t>(d) << kIndexBits) | static_cast<uint64_t>(i);
        keys.push_back(key);
    }
    std::sort(keys.begin(), keys.end());

    std::set<std::string> out;
    for (int k = 0; k < maxVisiblePlayers_; ++k) {
        out.insert(candidates[static_cast<size_t>(keys[static_cast<size_t>(k)] & kIndexMask)].id);
    }
    return out;
}

int AreaOfInterest::cell(int tile) const noexcept {
    return floorDivInt(tile, cellTiles_);
}

bool AreaOfInterest::sees(int viewerX, int viewerY, int entityX, int entityY) const noexcept {
    return std::abs(cell(viewerX) - cell(entityX)) <= radiusCells_ &&
           std::abs(cell(viewerY) - cell(entityY)) <= radiusCells_;
}

bool AreaOfInterest::cellChanged(int oldX, int oldY, int newX, int newY) const noexcept {
    return cell(oldX) != cell(newX) || cell(oldY) != cell(newY);
}

bool AreaOfInterest::newlyCovered(int oldX, int oldY, int newX, int newY, int entityX, int entityY) const noexcept {
    return sees(newX, newY, entityX, entityY) && !sees(oldX, oldY, entityX, entityY);
}

} // namespace morgana::server
