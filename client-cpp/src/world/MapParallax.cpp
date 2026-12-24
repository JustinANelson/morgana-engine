#include "world/MapData.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::world {

void parseParallaxLayers(const nlohmann::json& j, std::vector<MapParallaxLayer>& out) {
    out.clear();
    if (!j.contains("parallax") || !j["parallax"].is_array()) return;
    for (const auto& jl : j["parallax"]) {
        if (!jl.is_object() || out.size() >= 8) continue;
        MapParallaxLayer layer;
        layer.asset = jl.value("asset", std::string(""));
        if (layer.asset.empty()) continue;
        auto clampFinite = [](float v, float lo, float hi, float fb) {
            return std::isfinite(v) ? std::clamp(v, lo, hi) : fb;
        };
        layer.scrollX = clampFinite(jl.value("scrollX", 0.5f), -4.0f, 4.0f, 0.5f);
        layer.scrollY = clampFinite(jl.value("scrollY", 0.5f), -4.0f, 4.0f, 0.5f);
        layer.driftX = clampFinite(jl.value("driftX", 0.0f), -512.0f, 512.0f, 0.0f);
        layer.driftY = clampFinite(jl.value("driftY", 0.0f), -512.0f, 512.0f, 0.0f);
        layer.alpha = clampFinite(jl.value("alpha", 1.0f), 0.0f, 1.0f, 1.0f);
        layer.above = jl.value("above", false);
        layer.repeatX = jl.value("repeatX", true);
        layer.repeatY = jl.value("repeatY", true);
        out.push_back(std::move(layer));
    }
}

} // namespace morgana::world
