#pragma once

#include <optional>
#include <vector>

namespace morgana::ui {

// Where the names over characters go, so they never sit on top of each other. Pure rules: MapRenderer draws them.

struct NameLabelRequest {
    float centerX = 0.0f; // the label's middle, in screen units
    float y = 0.0f;       // its preferred top
    float w = 0.0f;
    float h = 0.0f;
    int priority = 0;     // lower is placed first (yourself, then your target, your party, other players, the rest)
    bool mustShow = false; // drawn even when there is no free spot (at its preferred place)
};

/**
 * Places labels in priority order (ties keep their order): each takes its preferred spot, or the first free one up to
 * [maxSteps] steps of [step] above it. A label with no free spot is left out (nullopt) unless it must show.
 * Returns the chosen top for each request, in the order given.
 */
std::vector<std::optional<float>> placeNameLabels(const std::vector<NameLabelRequest>& requests, float step, int maxSteps);

/**
 * How visible a name [distTiles] from the player is, 0..1: fully within [rangeTiles], fading out over the next two tiles.
 * [rangeTiles] 0 or less, or [always] (yourself, your target, your party, a quest marker): always 1.
 */
float nameLabelFade(float distTiles, int rangeTiles, bool always);

} // namespace morgana::ui
