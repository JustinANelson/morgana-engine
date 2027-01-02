#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::protocol {

struct PluginWindowCanvasNode {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowCanvasNode"; }
    std::string id;
    std::string kind = "panel";
    float x = 0.0f;
    float y = 0.0f;
    float w = 120.0f;
    float h = 80.0f;
    int zIndex = 0;
    float alpha = 1.0f;
    float rotationDeg = 0.0f;
    std::string text;
    std::string subtitle;
    std::string color;
    std::string bgColor;
    std::string picture;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string badge;
    std::string badgeColor;
    std::string action;
    bool draggable = false;
    std::string dragGroup;
    bool dropTarget = false;
    std::string acceptGroup;
    std::string dropAction;
    int tweenMs = 0;
    std::string easing = "ease_out";
    float hoverScale = 1.0f;
    bool enabled = true;
    bool selected = false;
    bool operator==(const PluginWindowCanvasNode&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginWindowCanvasNode::id),
            domain::schema::field("kind", &PluginWindowCanvasNode::kind),
            domain::schema::field("x", &PluginWindowCanvasNode::x),
            domain::schema::field("y", &PluginWindowCanvasNode::y),
            domain::schema::field("w", &PluginWindowCanvasNode::w),
            domain::schema::field("h", &PluginWindowCanvasNode::h),
            domain::schema::field("zIndex", &PluginWindowCanvasNode::zIndex),
            domain::schema::field("alpha", &PluginWindowCanvasNode::alpha),
            domain::schema::field("rotationDeg", &PluginWindowCanvasNode::rotationDeg),
            domain::schema::field("text", &PluginWindowCanvasNode::text),
            domain::schema::field("subtitle", &PluginWindowCanvasNode::subtitle),
            domain::schema::field("color", &PluginWindowCanvasNode::color),
            domain::schema::field("bgColor", &PluginWindowCanvasNode::bgColor),
            domain::schema::field("picture", &PluginWindowCanvasNode::picture),
            domain::schema::field("iconId", &PluginWindowCanvasNode::iconId),
            domain::schema::field("spriteId", &PluginWindowCanvasNode::spriteId),
            domain::schema::field("barValue", &PluginWindowCanvasNode::barValue),
            domain::schema::field("barMax", &PluginWindowCanvasNode::barMax),
            domain::schema::field("badge", &PluginWindowCanvasNode::badge),
            domain::schema::field("badgeColor", &PluginWindowCanvasNode::badgeColor),
            domain::schema::field("action", &PluginWindowCanvasNode::action),
            domain::schema::field("draggable", &PluginWindowCanvasNode::draggable),
            domain::schema::field("dragGroup", &PluginWindowCanvasNode::dragGroup),
            domain::schema::field("dropTarget", &PluginWindowCanvasNode::dropTarget),
            domain::schema::field("acceptGroup", &PluginWindowCanvasNode::acceptGroup),
            domain::schema::field("dropAction", &PluginWindowCanvasNode::dropAction),
            domain::schema::field("tweenMs", &PluginWindowCanvasNode::tweenMs),
            domain::schema::field("easing", &PluginWindowCanvasNode::easing),
            domain::schema::field("hoverScale", &PluginWindowCanvasNode::hoverScale),
            domain::schema::field("enabled", &PluginWindowCanvasNode::enabled),
            domain::schema::field("selected", &PluginWindowCanvasNode::selected)
        );
    }
};

struct PluginWindowTab {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowTab"; }
    std::string id;
    std::string label;
    bool active = false;
    bool operator==(const PluginWindowTab&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginWindowTab::id),
            domain::schema::field("label", &PluginWindowTab::label),
            domain::schema::field("active", &PluginWindowTab::active)
        );
    }
};

struct PluginWindowBar {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowBar"; }
    std::string label;
    int value = 0;
    int max = 100;
    std::string color;
    std::string text;
    bool operator==(const PluginWindowBar&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("label", &PluginWindowBar::label),
            domain::schema::field("value", &PluginWindowBar::value),
            domain::schema::field("max", &PluginWindowBar::max),
            domain::schema::field("color", &PluginWindowBar::color),
            domain::schema::field("text", &PluginWindowBar::text)
        );
    }
};

struct PluginWindowCard {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowCard"; }
    std::string id;
    std::string title;
    std::string subtitle;
    std::string badge;
    std::string badgeColor;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string barColor;
    std::string color;
    std::string action;
    bool selected = false;
    bool enabled = true;
    bool operator==(const PluginWindowCard&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginWindowCard::id),
            domain::schema::field("title", &PluginWindowCard::title),
            domain::schema::field("subtitle", &PluginWindowCard::subtitle),
            domain::schema::field("badge", &PluginWindowCard::badge),
            domain::schema::field("badgeColor", &PluginWindowCard::badgeColor),
            domain::schema::field("iconId", &PluginWindowCard::iconId),
            domain::schema::field("spriteId", &PluginWindowCard::spriteId),
            domain::schema::field("barValue", &PluginWindowCard::barValue),
            domain::schema::field("barMax", &PluginWindowCard::barMax),
            domain::schema::field("barColor", &PluginWindowCard::barColor),
            domain::schema::field("color", &PluginWindowCard::color),
            domain::schema::field("action", &PluginWindowCard::action),
            domain::schema::field("selected", &PluginWindowCard::selected),
            domain::schema::field("enabled", &PluginWindowCard::enabled)
        );
    }
};

struct PluginWindowRow {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowRow"; }
    std::string label;
    std::string value;
    std::string action;
    int iconId = 0;
    int spriteId = 0;
    int barValue = -1;
    int barMax = 0;
    std::string barColor;
    std::string badge;
    std::string badgeColor;
    std::string color;
    bool operator==(const PluginWindowRow&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("label", &PluginWindowRow::label),
            domain::schema::field("value", &PluginWindowRow::value),
            domain::schema::field("action", &PluginWindowRow::action),
            domain::schema::field("iconId", &PluginWindowRow::iconId),
            domain::schema::field("spriteId", &PluginWindowRow::spriteId),
            domain::schema::field("barValue", &PluginWindowRow::barValue),
            domain::schema::field("barMax", &PluginWindowRow::barMax),
            domain::schema::field("barColor", &PluginWindowRow::barColor),
            domain::schema::field("badge", &PluginWindowRow::badge),
            domain::schema::field("badgeColor", &PluginWindowRow::badgeColor),
            domain::schema::field("color", &PluginWindowRow::color)
        );
    }
};

struct PluginWindowInput {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowInput"; }
    std::string id;
    std::string label;
    std::string hint;
    std::string initial;
    int maxLength = 100;
    bool operator==(const PluginWindowInput&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginWindowInput::id),
            domain::schema::field("label", &PluginWindowInput::label),
            domain::schema::field("hint", &PluginWindowInput::hint),
            domain::schema::field("initial", &PluginWindowInput::initial),
            domain::schema::field("maxLength", &PluginWindowInput::maxLength)
        );
    }
};

struct PluginWindowButton {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowButton"; }
    std::string id;
    std::string label;
    bool enabled = true;
    std::string color;
    int iconId = 0;
    bool operator==(const PluginWindowButton&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginWindowButton::id),
            domain::schema::field("label", &PluginWindowButton::label),
            domain::schema::field("enabled", &PluginWindowButton::enabled),
            domain::schema::field("color", &PluginWindowButton::color),
            domain::schema::field("iconId", &PluginWindowButton::iconId)
        );
    }
};

struct PluginWindowDto {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.protocol.PluginWindowDto"; }
    static constexpr int kMaxId = 64;
    static constexpr int kMaxTitle = 60;
    static constexpr int kMaxLines = 30;
    static constexpr int kMaxLine = 300;
    static constexpr int kMaxRows = 60;
    static constexpr int kMaxCell = 80;
    static constexpr int kMaxButtons = 12;
    static constexpr int kMaxLabel = 40;
    static constexpr int kMaxInputs = 6;
    static constexpr int kMaxInputText = 500;
    static constexpr int kMaxTabs = 8;
    static constexpr int kMaxBars = 6;
    static constexpr int kMaxCards = 24;
    static constexpr int kMaxSubtitle = 60;
    static constexpr int kMaxBadge = 16;
    static constexpr int kMaxCardColumns = 6;
    static constexpr int kMaxCanvasNodes = 64;
    static constexpr int kMinCanvasDim = 100;
    static constexpr int kMaxCanvasDim = 4096;
    static constexpr int kMaxTweenMs = 5000;
    static constexpr int kMaxPicturePath = 120;

    std::string id;
    std::string title;
    std::vector<std::string> lines;
    std::vector<PluginWindowRow> rows;
    std::vector<PluginWindowButton> buttons;
    std::vector<PluginWindowInput> inputs;
    std::string layout = "modal";
    bool closable = true;
    std::vector<PluginWindowTab> tabs;
    std::vector<PluginWindowBar> bars;
    std::vector<PluginWindowCard> cards;
    int cardColumns = 0;
    std::vector<PluginWindowCanvasNode> canvasNodes;
    int canvasWidth = 1000;
    int canvasHeight = 600;
    std::string backdrop = "window";

    static bool validColor(std::string_view raw) noexcept;
    static bool validPicture(std::string_view raw) noexcept;
    std::optional<std::string> problem() const;

    bool operator==(const PluginWindowDto&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            domain::schema::field("id", &PluginWindowDto::id),
            domain::schema::field("title", &PluginWindowDto::title),
            domain::schema::field("lines", &PluginWindowDto::lines),
            domain::schema::field("rows", &PluginWindowDto::rows),
            domain::schema::field("buttons", &PluginWindowDto::buttons),
            domain::schema::field("inputs", &PluginWindowDto::inputs),
            domain::schema::field("layout", &PluginWindowDto::layout),
            domain::schema::field("closable", &PluginWindowDto::closable),
            domain::schema::field("tabs", &PluginWindowDto::tabs),
            domain::schema::field("bars", &PluginWindowDto::bars),
            domain::schema::field("cards", &PluginWindowDto::cards),
            domain::schema::field("cardColumns", &PluginWindowDto::cardColumns),
            domain::schema::field("canvasNodes", &PluginWindowDto::canvasNodes),
            domain::schema::field("canvasWidth", &PluginWindowDto::canvasWidth),
            domain::schema::field("canvasHeight", &PluginWindowDto::canvasHeight),
            domain::schema::field("backdrop", &PluginWindowDto::backdrop)
        );
    }
};

} // namespace morgana::protocol
