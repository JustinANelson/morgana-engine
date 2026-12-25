#include "ui/PluginWindowLayout.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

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
    float x = 0.0f;
    float w = 0.0f;     // 0 means full content width
    std::vector<PwText> texts; // y relative to the item's top
    std::string action;        // non-empty: a tappable row box
    std::optional<PwBarItem> bar;
    std::optional<PwCardItem> card;
    std::optional<PwRowItem> row;
};

bool isRichRow(const protocol::PluginWindowRow& row) {
    return !row.action.empty() || row.iconId > 0 || row.spriteId > 0 || row.barValue >= 0 || !row.badge.empty() || !row.color.empty();
}

std::vector<Item> buildItems(const protocol::PluginWindowDto& w, float width, const TextMeasure& measure, float& total) {
    std::vector<Item> items;
    float y = 0.0f;

    // 1. Bars
    const int nBars = std::min(kPwMaxBars, static_cast<int>(w.bars.size()));
    for (int i = 0; i < nBars; ++i) {
        const auto& b = w.bars[static_cast<std::size_t>(i)];
        Item it;
        it.top = y;
        it.height = 22.0f;
        it.bar = PwBarItem{PwRect{0.0f, 0.0f, width, it.height}, b.label, b.text, b.value, b.max, b.color};
        items.push_back(std::move(it));
        y += 28.0f;
    }
    if (nBars > 0 && (!w.lines.empty() || !w.cards.empty() || !w.rows.empty())) y += 4.0f;

    // 2. Lines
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
    if (!w.lines.empty() && (!w.cards.empty() || !w.rows.empty())) y += 6.0f;

    // 3. Cards grid
    const int nCards = std::min(kPwMaxCards, static_cast<int>(w.cards.size()));
    if (nCards > 0) {
        constexpr float kGap = 8.0f;
        int cols = 1;
        if (w.cardColumns > 0) {
            cols = std::clamp(w.cardColumns, 1, std::min(kPwMaxCardColumns, nCards));
        } else {
            const int fit = std::max(1, static_cast<int>(std::floor((width + kGap) / (140.0f + kGap))));
            cols = std::clamp(std::min(nCards, fit), 1, 4);
        }
        const bool compact = w.layout == "compact";
        // Upright cards need room for a word or two per line; on a narrow phone they become a list instead.
        const bool tall = compact && (width - static_cast<float>(cols - 1) * kGap) / static_cast<float>(cols) >= 118.0f;
        if (compact && !tall) cols = 1;
        const float cardW = std::max(72.0f, (width - static_cast<float>(cols - 1) * kGap) / static_cast<float>(cols));
        bool anySub = false, anyBar = false;
        for (int i = 0; i < nCards; ++i) {
            const auto& c = w.cards[static_cast<std::size_t>(i)];
            if (!c.subtitle.empty()) anySub = true;
            if (c.barValue >= 0 && c.barMax > 0) anyBar = true;
        }
        float cardH = (anySub && anyBar) ? 94.0f : (anySub || anyBar) ? 84.0f : 70.0f;
        if (compact && !tall) cardH = 48.0f + (anyBar ? 12.0f : 0.0f);
        std::vector<std::vector<std::string>> titles, subs;
        if (tall) {
            std::size_t mostT = 1, mostS = 0;
            for (int i = 0; i < nCards; ++i) {
                const auto& c = w.cards[static_cast<std::size_t>(i)];
                titles.push_back(wrapText(c.title, cardW - 20.0f, measure));
                subs.push_back(c.subtitle.empty() ? std::vector<std::string>{} : wrapText(c.subtitle, cardW - 20.0f, measure));
                if (titles.back().size() > 2) titles.back().resize(2);
                if (subs.back().size() > 3) subs.back().resize(3);
                mostT = std::max(mostT, titles.back().size());
                mostS = std::max(mostS, subs.back().size());
            }
            cardH = kPwTallCardText + static_cast<float>(mostT + mostS) * kPwLineHeight + 16.0f + (anyBar ? 12.0f : 0.0f);
        }
        for (int i = 0; i < nCards; ++i) {
            const auto& c = w.cards[static_cast<std::size_t>(i)];
            const int r = i / cols;
            const int col = i % cols;
            Item it;
            it.x = static_cast<float>(col) * (cardW + kGap);
            it.w = cardW;
            it.top = y + static_cast<float>(r) * (cardH + kGap);
            it.height = cardH;
            PwCardItem ci;
            ci.rect = PwRect{it.x, 0.0f, cardW, cardH};
            ci.index = i;
            ci.id = c.id;
            ci.title = c.title;
            ci.subtitle = c.subtitle;
            ci.badge = c.badge;
            ci.badgeColor = c.badgeColor;
            ci.iconId = c.iconId;
            ci.spriteId = c.spriteId;
            ci.barValue = c.barValue;
            ci.barMax = c.barMax;
            ci.barColor = c.barColor;
            ci.color = c.color;
            ci.action = c.action;
            ci.selected = c.selected;
            ci.enabled = c.enabled;
            ci.tall = tall;
            if (tall) {
                ci.titleLines = titles[static_cast<std::size_t>(i)];
                ci.subtitleLines = subs[static_cast<std::size_t>(i)];
            }
            it.card = std::move(ci);
            items.push_back(std::move(it));
        }
        const int cardRows = (nCards + cols - 1) / cols;
        y += static_cast<float>(cardRows) * cardH + static_cast<float>(cardRows - 1) * kGap + 8.0f;
    }

    // 4. Rows
    for (std::size_t ri = 0; ri < w.rows.size(); ++ri) {
        const auto& row = w.rows[ri];
        Item it;
        it.top = y;
        if (isRichRow(row)) {
            const bool hasArt = row.iconId > 0 || row.spriteId > 0;
            const float textPadLeft = hasArt ? 38.0f : 8.0f;
            const float textWidth = std::max(40.0f, width - textPadLeft - 8.0f);
            auto label = wrapText(row.label, textWidth, measure);
            auto value = row.value.empty() ? std::vector<std::string>{} : wrapText(row.value, textWidth, measure);
            if (label.size() > 2) label.resize(2);
            if (value.size() > 2) value.resize(2);
            float ty = 5.0f;
            const PwTextKind lk = !row.action.empty() ? PwTextKind::ACTION_LABEL : PwTextKind::ROW_LABEL;
            const PwTextKind vk = !row.action.empty() ? PwTextKind::ACTION_VALUE : PwTextKind::ROW_VALUE;
            for (const auto& l : label) {
                it.texts.push_back(PwText{textPadLeft, ty, l, lk});
                ty += kPwLineHeight;
            }
            for (const auto& v : value) {
                it.texts.push_back(PwText{textPadLeft, ty, v, vk});
                ty += kPwLineHeight;
            }
            if (row.barValue >= 0 && row.barMax > 0) ty += 10.0f;
            const float rawH = ty + 5.0f;
            const float minH = !row.action.empty() ? 40.0f : (hasArt ? 34.0f : 26.0f);
            it.height = std::max(minH, rawH);
            if (it.height > rawH) {
                const float pad = (it.height - rawH) * 0.5f;
                for (auto& txt : it.texts) txt.y += pad;
            }
            it.action = row.action;
            it.row = PwRowItem{
                PwRect{0.0f, 0.0f, width, it.height}, static_cast<int>(ri),
                row.label, row.value, row.action, row.iconId, row.spriteId,
                row.barValue, row.barMax, row.barColor, row.badge, row.badgeColor, row.color
            };
            y += it.height + (!row.action.empty() ? 6.0f : 4.0f);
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
    L.closable = w.closable;
    float W = 560.0f, H = 560.0f;
    if (w.layout == "fullscreen") {
        W = std::max(160.0f, sw - 24.0f);
        H = std::max(160.0f, sh - 24.0f);
        L.fullscreen = true;
    } else if (w.layout == "wide") {
        W = std::max(160.0f, std::min(840.0f, sw - 16.0f));
        H = std::max(160.0f, std::min(580.0f, sh - 16.0f));
    } else if (w.layout == "compact") {
        // As tall as what it holds, so a short choice is not a big empty box.
        W = std::max(160.0f, std::min(600.0f, sw - 16.0f));
        float total = 0.0f;
        buildItems(w, W - 32.0f, measure, total);
        const int nb = std::min(kPwMaxButtons, static_cast<int>(w.buttons.size()));
        const int ni = std::min(kPwMaxInputs, static_cast<int>(w.inputs.size()));
        const int perRow = std::max(1, static_cast<int>(std::floor((W - 32.0f + 8.0f) / (96.0f + 8.0f))));
        const int btnRows = nb > 0 ? (nb + std::min(nb, perRow) - 1) / std::min(nb, perRow) : 0;
        const float need = (w.tabs.empty() ? 46.0f : 80.0f) + total + 14.0f + static_cast<float>(btnRows) * 48.0f + static_cast<float>(ni) * 42.0f + (ni > 0 ? 2.0f : 0.0f);
        H = std::max(110.0f, std::min(need, sh - 16.0f));
    } else {
        W = std::max(160.0f, std::min(560.0f, sw - 16.0f));
        H = std::max(160.0f, std::min(560.0f, sh - 16.0f));
    }
    L.window = PwRect{(sw - W) * 0.5f, (sh - H) * 0.5f, W, H};
    L.close = w.closable ? PwRect{L.window.x + W - 80.0f, L.window.y + 6.0f, 72.0f, 34.0f} : PwRect{0.0f, 0.0f, 0.0f, 0.0f};

    // Optional top tab bar (stays pinned above the scrollable content area).
    const int nt = std::min(kPwMaxTabs, static_cast<int>(w.tabs.size()));
    if (nt > 0) {
        const float inner = W - 32.0f;
        const float gap = 4.0f;
        const float tw = (inner - static_cast<float>(nt - 1) * gap) / static_cast<float>(nt);
        for (int i = 0; i < nt; ++i) {
            const auto& tab = w.tabs[static_cast<std::size_t>(i)];
            L.tabs.push_back(PwTabItem{
                PwRect{L.window.x + 16.0f + static_cast<float>(i) * (tw + gap), L.window.y + 44.0f, tw, 30.0f},
                tab.id, tab.label, tab.active
            });
        }
    }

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
    const float contentTop = L.window.y + (nt > 0 ? 80.0f : 46.0f);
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
        const bool whollyVisible = (top >= viewTop - 0.5f && top + it.height <= viewBottom + 0.5f);
        if (it.bar.has_value() && whollyVisible) {
            PwBarItem bi = *it.bar;
            bi.rect = PwRect{L.content.x + it.x, top, it.w > 0.0f ? it.w : L.content.w, it.height};
            L.bars.push_back(std::move(bi));
        }
        if (it.card.has_value() && whollyVisible) {
            PwCardItem ci = *it.card;
            ci.rect = PwRect{L.content.x + it.x, top, it.w > 0.0f ? it.w : L.content.w, it.height};
            L.cards.push_back(std::move(ci));
        }
        if (it.row.has_value() && whollyVisible) {
            PwRowItem ri = *it.row;
            ri.rect = PwRect{L.content.x + it.x, top, it.w > 0.0f ? it.w : L.content.w, it.height};
            L.rows.push_back(std::move(ri));
        }
        if (!it.action.empty() && whollyVisible) {
            L.tapRows.push_back(PwTapRow{PwRect{L.content.x, top, L.content.w, it.height}, it.action});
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
