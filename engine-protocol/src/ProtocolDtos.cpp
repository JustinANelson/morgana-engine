#include "morgana/protocol/ProtocolDtos.hpp"

#include <cmath>
#include <set>

namespace morgana::protocol {

namespace {

bool isHexDigit(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool isLayoutValid(std::string_view s) noexcept {
    return s == "modal" || s == "wide" || s == "compact" || s == "fullscreen";
}

bool isBackdropValid(std::string_view s) noexcept {
    return s == "window" || s == "transparent";
}

bool isCanvasKindValid(std::string_view s) noexcept {
    return s == "panel" || s == "rect" || s == "text" || s == "picture" ||
           s == "icon" || s == "sprite" || s == "card" || s == "bar" || s == "drop_zone";
}

bool isEasingValid(std::string_view s) noexcept {
    return s == "linear" || s == "ease_out" || s == "ease_in_out";
}

} // namespace

std::string_view chatChannelPrefix(ChatChannel c) noexcept {
    switch (c) {
        case ChatChannel::MAP: return "Map";
        case ChatChannel::GLOBAL: return "Global";
        case ChatChannel::PARTY: return "Party";
        case ChatChannel::GUILD: return "Guild";
        case ChatChannel::WHISPER: return "Whisper";
        case ChatChannel::EMOTE: return "Emote";
        case ChatChannel::BROADCAST: return "Broadcast";
        case ChatChannel::SYSTEM: return "System";
    }
    return "Map";
}

std::string_view chatChannelColorHex(ChatChannel c) noexcept {
    switch (c) {
        case ChatChannel::MAP: return "#E2E8F0";
        case ChatChannel::GLOBAL: return "#38BDF8";
        case ChatChannel::PARTY: return "#4ADE80";
        case ChatChannel::GUILD: return "#A78BFA";
        case ChatChannel::WHISPER: return "#F472B6";
        case ChatChannel::EMOTE: return "#FDE047";
        case ChatChannel::BROADCAST: return "#FACC15";
        case ChatChannel::SYSTEM: return "#FB923C";
    }
    return "#E2E8F0";
}

std::string_view floatingTextColorHex(FloatingTextCategory c) noexcept {
    switch (c) {
        case FloatingTextCategory::DAMAGE: return "#EF4444";
        case FloatingTextCategory::CRIT_DAMAGE: return "#F97316";
        case FloatingTextCategory::HEAL: return "#22C55E";
        case FloatingTextCategory::MISS_DODGE: return "#94A3B8";
        case FloatingTextCategory::STATUS: return "#C084FC";
        case FloatingTextCategory::XP_GAIN: return "#38BDF8";
        case FloatingTextCategory::LEVEL_UP: return "#FACC15";
        case FloatingTextCategory::RESOURCE: return "#A3E635";
    }
    return "#EF4444";
}

bool PluginWindowDto::validColor(std::string_view raw) noexcept {
    if (raw.empty()) return true;
    if (raw.size() != 7 || raw[0] != '#') return false;
    for (size_t i = 1; i < 7; ++i) {
        if (!isHexDigit(raw[i])) return false;
    }
    return true;
}

bool PluginWindowDto::validPicture(std::string_view raw) noexcept {
    if (raw.empty()) return true;
    if (static_cast<int>(raw.size()) > kMaxPicturePath) return false;
    if (raw.front() == '/') return false;
    if (raw.find("..") != std::string_view::npos) return false;
    if (raw.find('\\') != std::string_view::npos) return false;
    for (char c : raw) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '/' || c == '-';
        if (!ok) return false;
    }
    return true;
}

std::optional<std::string> PluginWindowDto::problem() const {
    if (id.empty() || static_cast<int>(id.size()) > kMaxId) {
        return "window id must be 1-" + std::to_string(kMaxId) + " characters";
    }
    if (static_cast<int>(title.size()) > kMaxTitle) {
        return "title is longer than " + std::to_string(kMaxTitle) + " characters";
    }
    if (!isLayoutValid(layout)) {
        return "layout must be one of modal, wide, fullscreen";
    }
    if (cardColumns < 0 || cardColumns > kMaxCardColumns) {
        return "cardColumns must be 0-" + std::to_string(kMaxCardColumns);
    }
    if (static_cast<int>(lines.size()) > kMaxLines) {
        return "at most " + std::to_string(kMaxLines) + " lines of " + std::to_string(kMaxLine) + " characters";
    }
    for (const auto& line : lines) {
        if (static_cast<int>(line.size()) > kMaxLine) {
            return "at most " + std::to_string(kMaxLines) + " lines of " + std::to_string(kMaxLine) + " characters";
        }
    }
    if (static_cast<int>(rows.size()) > kMaxRows) {
        return "at most " + std::to_string(kMaxRows) + " rows with cells up to " + std::to_string(kMaxCell) + " characters and valid #rrggbb colours";
    }
    for (const auto& r : rows) {
        if (static_cast<int>(r.label.size()) > kMaxCell || static_cast<int>(r.value.size()) > kMaxCell ||
            static_cast<int>(r.action.size()) > kMaxId || static_cast<int>(r.badge.size()) > kMaxBadge ||
            r.iconId < 0 || r.spriteId < 0 || r.barMax < 0 ||
            !validColor(r.barColor) || !validColor(r.badgeColor) || !validColor(r.color)) {
            return "at most " + std::to_string(kMaxRows) + " rows with cells up to " + std::to_string(kMaxCell) + " characters and valid #rrggbb colours";
        }
    }
    if (static_cast<int>(buttons.size()) > kMaxButtons) {
        return "at most " + std::to_string(kMaxButtons) + " buttons with labels up to " + std::to_string(kMaxLabel) + " characters and valid #rrggbb colours";
    }
    std::set<std::string> btnIds;
    for (const auto& b : buttons) {
        if (b.id.empty() || static_cast<int>(b.id.size()) > kMaxId ||
            static_cast<int>(b.label.size()) > kMaxLabel || b.iconId < 0 || !validColor(b.color)) {
            return "at most " + std::to_string(kMaxButtons) + " buttons with labels up to " + std::to_string(kMaxLabel) + " characters and valid #rrggbb colours";
        }
        btnIds.insert(b.id);
    }
    if (btnIds.size() != buttons.size()) return "button ids must be unique";

    if (static_cast<int>(inputs.size()) > kMaxInputs) {
        return "at most " + std::to_string(kMaxInputs) + " inputs, with a text limit between 1 and " + std::to_string(kMaxInputText);
    }
    std::set<std::string> inpIds;
    for (const auto& inp : inputs) {
        if (inp.id.empty() || static_cast<int>(inp.id.size()) > kMaxId ||
            static_cast<int>(inp.label.size()) > kMaxLabel || static_cast<int>(inp.hint.size()) > kMaxLabel ||
            static_cast<int>(inp.initial.size()) > kMaxInputText || inp.maxLength < 1 || inp.maxLength > kMaxInputText) {
            return "at most " + std::to_string(kMaxInputs) + " inputs, with a text limit between 1 and " + std::to_string(kMaxInputText);
        }
        inpIds.insert(inp.id);
    }
    if (inpIds.size() != inputs.size()) return "input ids must be unique";

    if (static_cast<int>(tabs.size()) > kMaxTabs) {
        return "at most " + std::to_string(kMaxTabs) + " tabs with labels up to " + std::to_string(kMaxLabel) + " characters";
    }
    std::set<std::string> tabIds;
    for (const auto& t : tabs) {
        if (t.id.empty() || static_cast<int>(t.id.size()) > kMaxId || static_cast<int>(t.label.size()) > kMaxLabel) {
            return "at most " + std::to_string(kMaxTabs) + " tabs with labels up to " + std::to_string(kMaxLabel) + " characters";
        }
        tabIds.insert(t.id);
    }
    if (tabIds.size() != tabs.size()) return "tab ids must be unique";

    if (static_cast<int>(bars.size()) > kMaxBars) {
        return "at most " + std::to_string(kMaxBars) + " bars with max >= 0 and valid #rrggbb colours";
    }
    for (const auto& bar : bars) {
        if (static_cast<int>(bar.label.size()) > kMaxLabel || static_cast<int>(bar.text.size()) > kMaxLabel ||
            bar.max < 0 || !validColor(bar.color)) {
            return "at most " + std::to_string(kMaxBars) + " bars with max >= 0 and valid #rrggbb colours";
        }
    }

    if (static_cast<int>(cards.size()) > kMaxCards) {
        return "at most " + std::to_string(kMaxCards) + " cards with valid fields and #rrggbb colours";
    }
    std::set<std::string> cardIds;
    for (const auto& c : cards) {
        if (c.id.empty() || static_cast<int>(c.id.size()) > kMaxId ||
            static_cast<int>(c.title.size()) > kMaxLabel || static_cast<int>(c.subtitle.size()) > kMaxSubtitle ||
            static_cast<int>(c.badge.size()) > kMaxBadge || static_cast<int>(c.action.size()) > kMaxId ||
            c.iconId < 0 || c.spriteId < 0 || c.barMax < 0 ||
            !validColor(c.badgeColor) || !validColor(c.barColor) || !validColor(c.color)) {
            return "at most " + std::to_string(kMaxCards) + " cards with valid fields and #rrggbb colours";
        }
        cardIds.insert(c.id);
    }
    if (cardIds.size() != cards.size()) return "card ids must be unique";

    if (canvasWidth < kMinCanvasDim || canvasWidth > kMaxCanvasDim ||
        canvasHeight < kMinCanvasDim || canvasHeight > kMaxCanvasDim) {
        return "canvas dimensions must be " + std::to_string(kMinCanvasDim) + "-" + std::to_string(kMaxCanvasDim);
    }
    if (!isBackdropValid(backdrop)) {
        return "backdrop must be one of window, transparent";
    }

    if (static_cast<int>(canvasNodes.size()) > kMaxCanvasNodes) {
        return "at most " + std::to_string(kMaxCanvasNodes) +
               " valid canvasNodes with allowed kinds, easings, ranges, picture paths and #rrggbb colours";
    }
    std::set<std::string> nodeIds;
    for (const auto& n : canvasNodes) {
        if (n.id.empty() || static_cast<int>(n.id.size()) > kMaxId ||
            !isCanvasKindValid(n.kind) || !isEasingValid(n.easing) ||
            !std::isfinite(n.x) || !std::isfinite(n.y) || !std::isfinite(n.w) || !std::isfinite(n.h) ||
            n.w < 1.0f || n.h < 1.0f ||
            !std::isfinite(n.alpha) || n.alpha < 0.0f || n.alpha > 1.0f ||
            !std::isfinite(n.rotationDeg) || n.rotationDeg < -360.0f || n.rotationDeg > 360.0f ||
            n.tweenMs < 0 || n.tweenMs > kMaxTweenMs ||
            !std::isfinite(n.hoverScale) || n.hoverScale < 0.5f || n.hoverScale > 2.0f ||
            static_cast<int>(n.text.size()) > kMaxLine || static_cast<int>(n.subtitle.size()) > kMaxSubtitle ||
            static_cast<int>(n.badge.size()) > kMaxBadge || static_cast<int>(n.action.size()) > kMaxId ||
            static_cast<int>(n.dragGroup.size()) > kMaxId || static_cast<int>(n.acceptGroup.size()) > kMaxId ||
            static_cast<int>(n.dropAction.size()) > kMaxId ||
            n.iconId < 0 || n.spriteId < 0 || n.barMax < 0 ||
            !validColor(n.color) || !validColor(n.bgColor) || !validColor(n.badgeColor) ||
            !validPicture(n.picture)) {
            return "at most " + std::to_string(kMaxCanvasNodes) +
                   " valid canvasNodes with allowed kinds, easings, ranges, picture paths and #rrggbb colours";
        }
        nodeIds.insert(n.id);
    }
    if (nodeIds.size() != canvasNodes.size()) return "canvasNode ids must be unique";

    return std::nullopt;
}

} // namespace morgana::protocol
