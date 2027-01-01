#include "morgana/domain/script/ScriptWindow.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace morgana::domain::script {

namespace {

std::string takeUtf8Codepoints(std::string_view s, size_t maxUnits) {
    // Kotlin's String.take(n) slices by UTF-16 code units; for ASCII/BMP this matches codepoints.
    std::string out;
    out.reserve(std::min(s.size(), maxUnits * 3));
    size_t i = 0;
    size_t units = 0;
    while (i < s.size() && units < maxUnits) {
        const unsigned char b = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        size_t utf16 = 1;
        if ((b & 0x80u) == 0) {
            len = 1;
        } else if ((b & 0xE0u) == 0xC0u) {
            len = 2;
        } else if ((b & 0xF0u) == 0xE0u) {
            len = 3;
        } else if ((b & 0xF8u) == 0xF0u) {
            len = 4;
            utf16 = 2;
        }
        if (i + len > s.size()) break;
        if (units + utf16 > maxUnits) break;
        out.append(s.substr(i, len));
        i += len;
        units += utf16;
    }
    return out;
}

bool isBlank(std::string_view s) noexcept {
    for (unsigned char c : s) {
        if (!std::isspace(c)) return false;
    }
    return true;
}

bool isHexDigit(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool isAsciiAlnum(char c) noexcept {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isPictureChar(char c) noexcept {
    return isAsciiAlnum(c) || c == '_' || c == '.' || c == '/' || c == '-';
}

float clampFinite(float v, float lo, float hi, float fallback) noexcept {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

} // namespace

bool ScriptWindow::isValidLayout(std::string_view s) noexcept {
    return s == "modal" || s == "wide" || s == "compact" || s == "fullscreen";
}

bool ScriptWindow::isValidBackdrop(std::string_view s) noexcept {
    return s == "window" || s == "transparent";
}

bool ScriptWindow::isValidCanvasKind(std::string_view s) noexcept {
    return s == "panel" || s == "rect" || s == "text" || s == "picture" ||
           s == "icon" || s == "sprite" || s == "card" || s == "bar" || s == "drop_zone";
}

bool ScriptWindow::isValidEasing(std::string_view s) noexcept {
    return s == "linear" || s == "ease_out" || s == "ease_in_out";
}

std::string ScriptWindow::safeName(std::string_view raw) {
    const std::string sliced = takeUtf8Codepoints(raw, kMaxName);
    std::string out;
    out.reserve(sliced.size());
    for (size_t i = 0; i < sliced.size();) {
        const unsigned char b = static_cast<unsigned char>(sliced[i]);
        if (b < 128) {
            const char c = static_cast<char>(b);
            out.push_back((isAsciiAlnum(c) || c == '_' || c == '-') ? c : '_');
            ++i;
        } else {
            size_t len = 1;
            if ((b & 0xE0u) == 0xC0u) len = 2;
            else if ((b & 0xF0u) == 0xE0u) len = 3;
            else if ((b & 0xF8u) == 0xF0u) len = 4;
            out.push_back('_');
            i += std::min(len, sliced.size() - i);
        }
    }
    return out.empty() ? "window" : out;
}

std::string ScriptWindow::safeColor(std::string_view raw) {
    if (raw.size() != 7 || raw[0] != '#') return "";
    for (size_t i = 1; i < 7; ++i) {
        if (!isHexDigit(raw[i])) return "";
    }
    return std::string(raw);
}

std::string ScriptWindow::safePicturePath(std::string_view raw) {
    if (raw.empty() || raw.size() > static_cast<size_t>(kMaxPicturePath)) return "";
    if (raw.front() == '/') return "";
    if (raw.find("..") != std::string_view::npos) return "";
    if (raw.find('\\') != std::string_view::npos) return "";
    for (char c : raw) {
        if (!isPictureChar(c)) return "";
    }
    return std::string(raw);
}

ScriptWindow ScriptWindow::clipped() const {
    ScriptWindow out;
    out.name = safeName(name);
    out.title = takeUtf8Codepoints(title, kMaxTitle);

    const size_t lineCount = std::min(lines.size(), static_cast<size_t>(kMaxLines));
    out.lines.reserve(lineCount);
    for (size_t i = 0; i < lineCount; ++i) {
        out.lines.push_back(takeUtf8Codepoints(lines[i], kMaxLine));
    }

    const size_t rowCount = std::min(rows.size(), static_cast<size_t>(kMaxRows));
    out.rows.reserve(rowCount);
    for (size_t i = 0; i < rowCount; ++i) {
        const auto& r = rows[i];
        out.rows.push_back(ScriptWindowRow{
            takeUtf8Codepoints(r.label, kMaxCell),
            takeUtf8Codepoints(r.value, kMaxCell),
            takeUtf8Codepoints(r.action, kMaxId),
            std::max(0, r.iconId),
            std::max(0, r.spriteId),
            std::max(-1, r.barValue),
            std::max(0, r.barMax),
            safeColor(r.barColor),
            takeUtf8Codepoints(r.badge, kMaxBadge),
            safeColor(r.badgeColor),
            safeColor(r.color)
        });
    }

    {
        std::set<std::string> seen;
        for (const auto& b : buttons) {
            if (isBlank(b.id)) continue;
            std::string cid = takeUtf8Codepoints(b.id, kMaxId);
            if (!seen.insert(cid).second) continue;
            out.buttons.push_back(ScriptWindowButton{
                std::move(cid),
                takeUtf8Codepoints(b.label, kMaxLabel),
                b.enabled,
                safeColor(b.color),
                std::max(0, b.iconId)
            });
            if (out.buttons.size() >= static_cast<size_t>(kMaxButtons)) break;
        }
    }

    {
        std::set<std::string> seen;
        for (const auto& inp : inputs) {
            if (isBlank(inp.id)) continue;
            std::string cid = takeUtf8Codepoints(inp.id, kMaxId);
            if (!seen.insert(cid).second) continue;
            out.inputs.push_back(ScriptWindowInput{
                std::move(cid),
                takeUtf8Codepoints(inp.label, kMaxLabel),
                takeUtf8Codepoints(inp.hint, kMaxLabel),
                takeUtf8Codepoints(inp.initial, kMaxInputText),
                std::clamp(inp.maxLength, 1, kMaxInputText)
            });
            if (out.inputs.size() >= static_cast<size_t>(kMaxInputs)) break;
        }
    }

    out.hook = takeUtf8Codepoints(hook, kMaxId);
    out.layout = isValidLayout(layout) ? layout : "modal";
    out.closable = closable;

    {
        std::set<std::string> seen;
        for (const auto& t : tabs) {
            if (isBlank(t.id)) continue;
            std::string cid = takeUtf8Codepoints(t.id, kMaxId);
            if (!seen.insert(cid).second) continue;
            out.tabs.push_back(ScriptWindowTab{
                std::move(cid),
                takeUtf8Codepoints(t.label, kMaxLabel),
                t.active
            });
            if (out.tabs.size() >= static_cast<size_t>(kMaxTabs)) break;
        }
    }

    const size_t barCount = std::min(bars.size(), static_cast<size_t>(kMaxBars));
    out.bars.reserve(barCount);
    for (size_t i = 0; i < barCount; ++i) {
        const auto& b = bars[i];
        out.bars.push_back(ScriptWindowBar{
            takeUtf8Codepoints(b.label, kMaxLabel),
            std::max(0, b.value),
            std::max(0, b.max),
            safeColor(b.color),
            takeUtf8Codepoints(b.text, kMaxLabel)
        });
    }

    {
        std::set<std::string> seen;
        for (const auto& c : cards) {
            if (isBlank(c.id)) continue;
            std::string cid = takeUtf8Codepoints(c.id, kMaxId);
            if (!seen.insert(cid).second) continue;
            out.cards.push_back(ScriptWindowCard{
                std::move(cid),
                takeUtf8Codepoints(c.title, kMaxLabel),
                takeUtf8Codepoints(c.subtitle, kMaxSubtitle),
                takeUtf8Codepoints(c.badge, kMaxBadge),
                safeColor(c.badgeColor),
                std::max(0, c.iconId),
                std::max(0, c.spriteId),
                std::max(-1, c.barValue),
                std::max(0, c.barMax),
                safeColor(c.barColor),
                safeColor(c.color),
                takeUtf8Codepoints(c.action, kMaxId),
                c.selected,
                c.enabled
            });
            if (out.cards.size() >= static_cast<size_t>(kMaxCards)) break;
        }
    }

    out.cardColumns = std::clamp(cardColumns, 0, kMaxCardColumns);

    {
        std::set<std::string> seen;
        for (const auto& n : canvasNodes) {
            if (isBlank(n.id)) continue;
            std::string cid = takeUtf8Codepoints(n.id, kMaxId);
            if (!seen.insert(cid).second) continue;
            out.canvasNodes.push_back(ScriptWindowCanvasNode{
                std::move(cid),
                isValidCanvasKind(n.kind) ? n.kind : "panel",
                clampFinite(n.x, -4096.0f, 8192.0f, 0.0f),
                clampFinite(n.y, -4096.0f, 8192.0f, 0.0f),
                clampFinite(n.w, 1.0f, 4096.0f, 120.0f),
                clampFinite(n.h, 1.0f, 4096.0f, 80.0f),
                std::clamp(n.zIndex, -100, 1000),
                clampFinite(n.alpha, 0.0f, 1.0f, 1.0f),
                clampFinite(n.rotationDeg, -360.0f, 360.0f, 0.0f),
                takeUtf8Codepoints(n.text, kMaxLine),
                takeUtf8Codepoints(n.subtitle, kMaxSubtitle),
                safeColor(n.color),
                safeColor(n.bgColor),
                safePicturePath(n.picture),
                std::max(0, n.iconId),
                std::max(0, n.spriteId),
                std::max(-1, n.barValue),
                std::max(0, n.barMax),
                takeUtf8Codepoints(n.badge, kMaxBadge),
                safeColor(n.badgeColor),
                takeUtf8Codepoints(n.action, kMaxId),
                n.draggable,
                takeUtf8Codepoints(n.dragGroup, kMaxId),
                n.dropTarget,
                takeUtf8Codepoints(n.acceptGroup, kMaxId),
                takeUtf8Codepoints(n.dropAction, kMaxId),
                std::clamp(n.tweenMs, 0, kMaxTweenMs),
                isValidEasing(n.easing) ? n.easing : "ease_out",
                clampFinite(n.hoverScale, 0.5f, 2.0f, 1.0f),
                n.enabled,
                n.selected
            });
            if (out.canvasNodes.size() >= static_cast<size_t>(kMaxCanvasNodes)) break;
        }
    }

    out.canvasWidth = std::clamp(canvasWidth, kMinCanvasDim, kMaxCanvasDim);
    out.canvasHeight = std::clamp(canvasHeight, kMinCanvasDim, kMaxCanvasDim);
    out.backdrop = isValidBackdrop(backdrop) ? backdrop : "window";
    return out;
}

} // namespace morgana::domain::script
