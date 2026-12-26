#include "ui/SettingsLayout.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::ui {

namespace {
constexpr float kPad = 16.0f;
constexpr float kGap = 14.0f;
constexpr float kButtonW = 146.0f;
constexpr float kTop = 52.0f;
constexpr float kTallWindowH = 534.0f;
constexpr int kButtons = SettingsLayout::kLanguage - SettingsLayout::kFirstButton;
constexpr int kMaxColumns = 4;
} // namespace

SettingsLayout layoutSettings(float screenW, float screenH) {
    SettingsLayout out;
    const float maxW = std::max(200.0f, screenW - 16.0f);
    const float maxH = std::max(160.0f, screenH - 16.0f);
    if (maxH < kTallWindowH) {
        const int fit = static_cast<int>((maxW - 2.0f * kPad + kGap) / (kButtonW + kGap));
        out.columns = std::clamp(fit, 2, kMaxColumns);
    }
    const int cols = out.columns;
    const int rows = (kButtons + cols - 1) / cols;
    const bool wide = cols > 2;

    const float w = std::min(maxW, 2.0f * kPad + static_cast<float>(cols) * kButtonW + static_cast<float>(cols - 1) * kGap);
    const float inner = w - 2.0f * kPad;
    const float colW = (inner - static_cast<float>(cols - 1) * kGap) / static_cast<float>(cols);

    // Rows: the volumes (side by side when wide), the buttons, then language and log out (side by side when wide).
    const int lines = (wide ? 1 : 2) + rows + (wide ? 1 : 2);
    const float step = std::clamp((maxH - kTop - 8.0f) / static_cast<float>(lines), 24.0f, 38.0f);
    const float buttonH = std::min(30.0f, step - 4.0f);
    const float h = std::min(maxH, kTop + step * static_cast<float>(lines) + 8.0f);
    out.window = {std::floor((screenW - w) * 0.5f), std::floor(std::max(8.0f, (screenH - h) * 0.5f)), w, h};

    const float left = out.window.x + kPad;
    float y = out.window.y + kTop;
    const float half = (inner - kGap) * 0.5f;
    for (int i = 0; i < 2; ++i) {
        const auto n = static_cast<std::size_t>(i);
        SettingsRect& row = out.items[n];
        row = wide ? SettingsRect{left + static_cast<float>(i) * (half + kGap), y, half, buttonH}
                   : SettingsRect{left, y + static_cast<float>(i) * step, inner, buttonH};
        out.plus[n] = {row.x + row.w - 34.0f, row.y, 34.0f, buttonH};
        out.minus[n] = {out.plus[n].x - 92.0f, row.y, 34.0f, buttonH};
    }
    y += step * (wide ? 1.0f : 2.0f);
    for (int i = 0; i < kButtons; ++i) {
        out.items[static_cast<std::size_t>(SettingsLayout::kFirstButton + i)] = {
            left + static_cast<float>(i % cols) * (colW + kGap), y + static_cast<float>(i / cols) * step, colW, buttonH};
    }
    y += step * static_cast<float>(rows);
    out.items[SettingsLayout::kLanguage] = {left, y, wide ? half : inner, buttonH};
    out.items[SettingsLayout::kLogOut] =
        wide ? SettingsRect{left + half + kGap, y, half, buttonH} : SettingsRect{left, y + step, inner, buttonH};
    return out;
}

int SettingsLayout::neighbour(int from, int dx, int dy) const {
    if (from < 0 || from >= kItems || (dx == 0 && dy == 0)) return from;
    const auto& a = items[static_cast<std::size_t>(from)];
    const float ax = a.x + a.w * 0.5f, ay = a.y + a.h * 0.5f;
    int best = from;
    float bestScore = 1.0e9f;
    for (int i = 0; i < kItems; ++i) {
        if (i == from) continue;
        const auto& b = items[static_cast<std::size_t>(i)];
        const float bx = b.x + b.w * 0.5f - ax, by = b.y + b.h * 0.5f - ay;
        const float along = dx != 0 ? bx * static_cast<float>(dx) : by * static_cast<float>(dy);
        const float across = dx != 0 ? std::abs(by) : std::abs(bx);
        if (along < 1.0f || (dx != 0 && across > a.h * 0.5f)) continue;
        // Rows first: the nearest line in that direction, then the item closest to straight ahead.
        const float score = dx != 0 ? along : along * 1000.0f + across;
        if (score < bestScore) {
            bestScore = score;
            best = i;
        }
    }
    return best;
}

} // namespace morgana::ui
