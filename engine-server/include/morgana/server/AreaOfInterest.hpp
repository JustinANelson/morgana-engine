#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../AreaOfInterest.kt.
class AreaOfInterest {
public:
    static constexpr int kDefaultCellTiles = 30;
    static constexpr int kDefaultRadiusCells = 1;

    struct Candidate {
        std::string id;
        int tileX = 0;
        int tileY = 0;
        bool companion = false;
    };

    explicit AreaOfInterest(
        int cellTiles = kDefaultCellTiles,
        int radiusCells = kDefaultRadiusCells,
        int maxVisiblePlayers = 0
    );

    int cellTiles() const noexcept { return cellTiles_; }
    int radiusCells() const noexcept { return radiusCells_; }
    int maxVisiblePlayers() const noexcept { return maxVisiblePlayers_; }

    // Returns nullopt when uncapped or candidates fit within maxVisiblePlayers.
    std::optional<std::set<std::string>> pickVisible(
        int viewerX,
        int viewerY,
        const std::vector<Candidate>& candidates,
        const std::set<std::string>& sticky = {}
    ) const;

    int cell(int tile) const noexcept;
    bool sees(int viewerX, int viewerY, int entityX, int entityY) const noexcept;
    bool cellChanged(int oldX, int oldY, int newX, int newY) const noexcept;
    bool newlyCovered(int oldX, int oldY, int newX, int newY, int entityX, int entityY) const noexcept;

private:
    int cellTiles_;
    int radiusCells_;
    int maxVisiblePlayers_;
};

} // namespace morgana::server
