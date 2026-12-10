#include "ui/PluginWindowLayout.hpp"

#include <algorithm>
#include <cmath>

namespace morgana::ui {

std::vector<std::string> wrapText(const std::string& text, float maxWidth, const TextMeasure& measure) {
    std::vector<std::string> out;
    std::string line;
    auto flush = [&]() {
        out.push_back(line);
        line.clear();
    };
    std::size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '\n') {
            flush();
            ++i;
            continue;
        }
        if (text[i] == ' ') {
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\n') ++j;
        std::string word = text.substr(i, j - i);
        i = j;
        const std::string joined = line.empty() ? word : line + " " + word;
        if (measure(joined) <= maxWidth) {
            line = joined;
            continue;
        }
        if (!line.empty()) flush();
        // A word that is wider than a whole line is cut into pieces that fit.
        while (measure(word) > maxWidth && word.size() > 1) {
            std::size_t n = word.size() - 1;
            while (n > 1 && measure(word.substr(0, n)) > maxWidth) --n;
            out.push_back(word.substr(0, n));
            word = word.substr(n);
        }
        line = word;
    }
    if (!line.empty() || out.empty()) out.push_back(line);
    return out;
}

namespace {

struct Item {
    float top = 0.0f;   // relative to the start of the text area, before scrolling
    float height = 0.0f;
    std::vector<PwText> texts; // y relative to the item's top
    std::string action;        // non-empty: a tappable row box
};

std::vector<Item> buildItems(const protocol::PluginWindowDto& w, float width, const TextMeasure& measure, float& total) {
    std::vector<Item> items;
    float y = 0.0f;
    for (const auto& raw : w.lines) {
        for (const auto& ln : wrapText(raw, width, measure)) {
            Item it;
            it.top = y;
            it.height = kPwLineHeight;
            it.texts.push_back(PwText{0.0f, 0.0f, ln, PwTextKind::LINE});
            items.push_back(std::move(it));
            y += kPwLineHeight;
        }
    }
    if (!w.lines.empty() && !w.rows.empty()) y += 6.0f;
    for (const auto& row : w.rows) {
        Item it;
        it.top = y;
        if (!row.action.empty()) {
            auto label = wrapText(row.label, width - 16.0f, measure);
            auto value = row.value.empty() ? std::vector<std::string>{} : wrapText(row.value, width - 16.0f, measure);
            if (label.size() > 2) label.resize(2);
            if (value.size() > 2) value.resize(2);
            float ty = 5.0f;
            for (const auto& l : label) {
                it.texts.push_back(PwText{8.0f, ty, l, PwTextKind::ACTION_LABEL});
                ty += kPwLineHeight;
            }
            for (const auto& v : value) {
                it.texts.push_back(PwText{8.0f, ty, v, PwTextKind::ACTION_VALUE});
                ty += kPwLineHeight;
            }
            const float rawH = ty + 5.0f;
            it.height = std::max(40.0f, rawH);
            if (it.height > rawH) {
                const float pad = (it.height - rawH) * 0.5f;
                for (auto& txt : it.texts) txt.y += pad;
            }
            it.action = row.action;
            y += it.height + 6.0f;
        } else if (measure(row.label) <= width * 0.45f && measure(row.value) <= width * 0.5f) {
            it.texts.push_back(PwText{0.0f, 0.0f, row.label, PwTextKind::ROW_LABEL});
            if (!row.value.empty()) it.texts.push_back(PwText{width * 0.48f, 0.0f, row.value, PwTextKind::ROW_VALUE});
            it.height = kPwLineHeight;
            y += it.height + 4.0f;
        } else {
            float ty = 0.0f;
            for (const auto& l : wrapText(row.label, width, measure)) {
                it.texts.push_back(PwText{0.0f, ty, l, PwTextKind::ROW_LABEL});
                ty += kPwLineHeight;
            }
            if (!row.value.empty()) {
                for (const auto& v : wrapText(row.value, width - 8.0f, measure)) {
                    it.texts.push_back(PwText{8.0f, ty, v, PwTextKind::ROW_VALUE});
                    ty += kPwLineHeight;
                }
            }
            it.height = ty;
            y += it.height + 4.0f;
        }
        items.push_back(std::move(it));
    }
    total = y;
    return items;
}

} // namespace

PluginWindowLayout layoutPluginWindow(const protocol::PluginWindowDto& w, float sw, float sh, float scroll, const TextMeasure& measure) {
    PluginWindowLayout L;
    const float W = std::max(160.0f, std::min(560.0f, sw - 16.0f));
    const float H = std::max(160.0f, std::min(560.0f, sh - 16.0f));
    L.window = PwRect{(sw - W) * 0.5f, (sh - H) * 0.5f, W, H};
    L.close = PwRect{L.window.x + W - 80.0f, L.window.y + 6.0f, 72.0f, 34.0f};

    // Buttons: a grid at the bottom, as many columns as fit at 96 px or more each.
    const int nb = std::min(kPwMaxButtons, static_cast<int>(w.buttons.size()));
    float bottom = L.window.y + H - 12.0f;
    if (nb > 0) {
        const float inner = W - 32.0f;
        const int fit = std::max(1, static_cast<int>(std::floor((inner + 8.0f) / (96.0f + 8.0f))));
        const int cols = std::min(nb, fit);
        const int rows = (nb + cols - 1) / cols;
        const float bw = (inner - static_cast<float>(cols - 1) * 8.0f) / static_cast<float>(cols);
        const float bh = 40.0f;
        const float top = bottom - static_cast<float>(rows) * bh - static_cast<float>(rows - 1) * 8.0f;
        for (int i = 0; i < nb; ++i) {
            const int r = i / cols;
            const int c = i % cols;
            L.buttons.push_back(PwRect{L.window.x + 16.0f + static_cast<float>(c) * (bw + 8.0f), top + static_cast<float>(r) * (bh + 8.0f), bw, bh});
        }
        bottom = top - 8.0f;
    }
    // Inputs: stacked above the buttons.
    const int ni = std::min(kPwMaxInputs, static_cast<int>(w.inputs.size()));
    if (ni > 0) {
        const float top = bottom - static_cast<float>(ni) * 42.0f + 6.0f;
        for (int i = 0; i < ni; ++i) {
            L.inputs.push_back(PwRect{L.window.x + 16.0f, top + static_cast<float>(i) * 42.0f, W - 32.0f, 36.0f});
        }
        bottom = top - 8.0f;
    }
    const float contentTop = L.window.y + 46.0f;
    L.content = PwRect{L.window.x + 16.0f, contentTop, W - 32.0f, std::max(kPwLineHeight, bottom - contentTop)};

    float total = 0.0f;
    std::vector<Item> items = buildItems(w, L.content.w, measure, total);
    if (total > L.content.h + 0.5f) {
        // Too tall: make room for the scroll arrows on the right and lay out again at the narrower width.
        L.scrollable = true;
        L.content.w -= 46.0f;
        items = buildItems(w, L.content.w, measure, total);
        const float ax = L.window.x + W - 16.0f - 40.0f;
        L.scrollUp = PwRect{ax, L.content.y, 40.0f, 40.0f};
        L.scrollDown = PwRect{ax, L.content.y + L.content.h - 40.0f, 40.0f, 40.0f};
    }
    L.contentHeight = total;
    L.maxScroll = std::max(0.0f, total - L.content.h);
    L.scroll = std::clamp(scroll, 0.0f, L.maxScroll);

    const float viewTop = L.content.y;
    const float viewBottom = L.content.y + L.content.h;
    for (const auto& it : items) {
        const float top = L.content.y + it.top - L.scroll;
        if (!it.action.empty()) {
            if (top >= viewTop - 0.5f && top + it.height <= viewBottom + 0.5f) {
                L.tapRows.push_back(PwTapRow{PwRect{L.content.x, top, L.content.w, it.height}, it.action});
            }
        }
        for (const auto& t : it.texts) {
            const float ty = top + t.y;
            if (ty < viewTop - 0.5f || ty + kPwLineHeight > viewBottom + 0.5f) continue;
            L.texts.push_back(PwText{L.content.x + t.x, ty, t.text, t.kind});
        }
    }
    return L;
}

std::string extractRankBadge(const std::string& title) {
    std::string up;
    up.reserve(title.size());
    for (unsigned char c : title) {
        if (c >= 'a' && c <= 'z') up.push_back(static_cast<char>(c - 'a' + 'A'));
        else up.push_back(static_cast<char>(c));
    }
    const auto pos = up.find("RANK ");
    if (pos == std::string::npos || pos + 5 >= up.size()) return {};
    const char g = up[pos + 5];
    if (g == 'S' || g == 'A' || g == 'B' || g == 'C') return std::string(1, g);
    return {};
}

} // namespace morgana::ui
