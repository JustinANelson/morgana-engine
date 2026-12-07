#include "ui/NameLabels.hpp"

#include <algorithm>
#include <numeric>

namespace morgana::ui {

namespace {

struct Box {
    float x0, y0, x1, y1;
};

bool overlaps(const Box& a, const Box& b) {
    constexpr float kGap = 2.0f; // between names side by side; stacked lines may touch
    return a.x0 < b.x1 + kGap && b.x0 < a.x1 + kGap && a.y0 < b.y1 && b.y0 < a.y1;
}

} // namespace

float nameLabelFade(float distTiles, int rangeTiles, bool always) {
    if (always || rangeTiles <= 0) return 1.0f;
    const float over = distTiles - static_cast<float>(rangeTiles);
    if (over <= 0.0f) return 1.0f;
    return over >= 2.0f ? 0.0f : 1.0f - over / 2.0f;
}

std::vector<std::optional<float>> placeNameLabels(const std::vector<NameLabelRequest>& requests, float step, int maxSteps) {
    std::vector<std::optional<float>> out(requests.size());
    std::vector<std::size_t> order(requests.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return requests[a].priority < requests[b].priority;
    });
    std::vector<Box> placed;
    placed.reserve(requests.size());
    for (const std::size_t i : order) {
        const auto& r = requests[i];
        const float x0 = r.centerX - r.w * 0.5f;
        for (int k = 0; k <= std::max(0, maxSteps); ++k) {
            const float y = r.y - static_cast<float>(k) * step;
            const Box box{x0, y, x0 + r.w, y + r.h};
            if (std::none_of(placed.begin(), placed.end(), [&](const Box& p) { return overlaps(box, p); })) {
                out[i] = y;
                placed.push_back(box);
                break;
            }
        }
        if (!out[i] && r.mustShow) {
            out[i] = r.y;
            placed.push_back(Box{x0, r.y, x0 + r.w, r.y + r.h});
        }
    }
    return out;
}

} // namespace morgana::ui
