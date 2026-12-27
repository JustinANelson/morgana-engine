#pragma once

#include "editor/MapEditSession.hpp"
#include "world/MapData.hpp"

#include <array>

namespace morgana::editor {

inline constexpr std::array<const char*, 5> kMapWeatherTypes = {"NONE", "RAIN", "SNOW", "FOG", "ASH"};

struct MapPropertiesResult {
    bool draftModified = false;
    int switchMapId = 0;
    bool createNewMap = false;
};

/**
 * Renders the ImGui Map Properties, Resize, Neighbors, Point Lights,
 * and Map Switcher window.
 */
class MapPropertiesUi {
public:
    MapPropertiesResult render(
        MapEditSession& session,
        const world::ContentCatalog& catalog,
        float dispW,
        float dispH,
        bool resetLayout
    );

private:
    int resizeMapId_ = -1;
    int resizeW_ = 20;
    int resizeH_ = 20;
};

} // namespace morgana::editor
