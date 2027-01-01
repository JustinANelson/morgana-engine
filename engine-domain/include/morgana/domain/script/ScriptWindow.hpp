#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::script {

struct ScriptWindowCanvasNode {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowCanvasNode"; }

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

    bool operator==(const ScriptWindowCanvasNode&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScriptWindowCanvasNode::id),
            schema::field("kind", &ScriptWindowCanvasNode::kind),
            schema::field("x", &ScriptWindowCanvasNode::x),
            schema::field("y", &ScriptWindowCanvasNode::y),
            schema::field("w", &ScriptWindowCanvasNode::w),
            schema::field("h", &ScriptWindowCanvasNode::h),
            schema::field("zIndex", &ScriptWindowCanvasNode::zIndex),
            schema::field("alpha", &ScriptWindowCanvasNode::alpha),
            schema::field("rotationDeg", &ScriptWindowCanvasNode::rotationDeg),
            schema::field("text", &ScriptWindowCanvasNode::text),
            schema::field("subtitle", &ScriptWindowCanvasNode::subtitle),
            schema::field("color", &ScriptWindowCanvasNode::color),
            schema::field("bgColor", &ScriptWindowCanvasNode::bgColor),
            schema::field("picture", &ScriptWindowCanvasNode::picture),
            schema::field("iconId", &ScriptWindowCanvasNode::iconId),
            schema::field("spriteId", &ScriptWindowCanvasNode::spriteId),
            schema::field("barValue", &ScriptWindowCanvasNode::barValue),
            schema::field("barMax", &ScriptWindowCanvasNode::barMax),
            schema::field("badge", &ScriptWindowCanvasNode::badge),
            schema::field("badgeColor", &ScriptWindowCanvasNode::badgeColor),
            schema::field("action", &ScriptWindowCanvasNode::action),
            schema::field("draggable", &ScriptWindowCanvasNode::draggable),
            schema::field("dragGroup", &ScriptWindowCanvasNode::dragGroup),
            schema::field("dropTarget", &ScriptWindowCanvasNode::dropTarget),
            schema::field("acceptGroup", &ScriptWindowCanvasNode::acceptGroup),
            schema::field("dropAction", &ScriptWindowCanvasNode::dropAction),
            schema::field("tweenMs", &ScriptWindowCanvasNode::tweenMs),
            schema::field("easing", &ScriptWindowCanvasNode::easing),
            schema::field("hoverScale", &ScriptWindowCanvasNode::hoverScale),
            schema::field("enabled", &ScriptWindowCanvasNode::enabled),
            schema::field("selected", &ScriptWindowCanvasNode::selected)
        );
    }
};

struct ScriptWindowTab {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowTab"; }

    std::string id;
    std::string label;
    bool active = false;

    bool operator==(const ScriptWindowTab&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScriptWindowTab::id),
            schema::field("label", &ScriptWindowTab::label),
            schema::field("active", &ScriptWindowTab::active)
        );
    }
};

struct ScriptWindowBar {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowBar"; }

    std::string label;
    int value = 0;
    int max = 100;
    std::string color;
    std::string text;

    bool operator==(const ScriptWindowBar&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("label", &ScriptWindowBar::label),
            schema::field("value", &ScriptWindowBar::value),
            schema::field("max", &ScriptWindowBar::max),
            schema::field("color", &ScriptWindowBar::color),
            schema::field("text", &ScriptWindowBar::text)
        );
    }
};

struct ScriptWindowCard {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowCard"; }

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

    bool operator==(const ScriptWindowCard&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScriptWindowCard::id),
            schema::field("title", &ScriptWindowCard::title),
            schema::field("subtitle", &ScriptWindowCard::subtitle),
            schema::field("badge", &ScriptWindowCard::badge),
            schema::field("badgeColor", &ScriptWindowCard::badgeColor),
            schema::field("iconId", &ScriptWindowCard::iconId),
            schema::field("spriteId", &ScriptWindowCard::spriteId),
            schema::field("barValue", &ScriptWindowCard::barValue),
            schema::field("barMax", &ScriptWindowCard::barMax),
            schema::field("barColor", &ScriptWindowCard::barColor),
            schema::field("color", &ScriptWindowCard::color),
            schema::field("action", &ScriptWindowCard::action),
            schema::field("selected", &ScriptWindowCard::selected),
            schema::field("enabled", &ScriptWindowCard::enabled)
        );
    }
};

struct ScriptWindowRow {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowRow"; }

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

    bool operator==(const ScriptWindowRow&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("label", &ScriptWindowRow::label),
            schema::field("value", &ScriptWindowRow::value),
            schema::field("action", &ScriptWindowRow::action),
            schema::field("iconId", &ScriptWindowRow::iconId),
            schema::field("spriteId", &ScriptWindowRow::spriteId),
            schema::field("barValue", &ScriptWindowRow::barValue),
            schema::field("barMax", &ScriptWindowRow::barMax),
            schema::field("barColor", &ScriptWindowRow::barColor),
            schema::field("badge", &ScriptWindowRow::badge),
            schema::field("badgeColor", &ScriptWindowRow::badgeColor),
            schema::field("color", &ScriptWindowRow::color)
        );
    }
};

struct ScriptWindowButton {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowButton"; }

    std::string id;
    std::string label;
    bool enabled = true;
    std::string color;
    int iconId = 0;

    bool operator==(const ScriptWindowButton&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScriptWindowButton::id),
            schema::field("label", &ScriptWindowButton::label),
            schema::field("enabled", &ScriptWindowButton::enabled),
            schema::field("color", &ScriptWindowButton::color),
            schema::field("iconId", &ScriptWindowButton::iconId)
        );
    }
};

struct ScriptWindowInput {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindowInput"; }

    std::string id;
    std::string label;
    std::string hint;
    std::string initial;
    int maxLength = 100;

    bool operator==(const ScriptWindowInput&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &ScriptWindowInput::id),
            schema::field("label", &ScriptWindowInput::label),
            schema::field("hint", &ScriptWindowInput::hint),
            schema::field("initial", &ScriptWindowInput::initial),
            schema::field("maxLength", &ScriptWindowInput::maxLength)
        );
    }
};

struct ScriptWindow {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.script.ScriptWindow"; }

    static constexpr int kMaxName = 40;
    static constexpr int kMaxId = 40;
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
    static constexpr int kDefaultCanvasWidth = 1000;
    static constexpr int kDefaultCanvasHeight = 600;
    static constexpr int kMinCanvasDim = 100;
    static constexpr int kMaxCanvasDim = 4096;
    static constexpr int kMaxTweenMs = 5000;
    static constexpr int kMaxPicturePath = 120;

    std::string name;
    std::string title;
    std::vector<std::string> lines;
    std::vector<ScriptWindowRow> rows;
    std::vector<ScriptWindowButton> buttons;
    std::vector<ScriptWindowInput> inputs;
    std::string hook;
    std::string layout = "modal";
    bool closable = true;
    std::vector<ScriptWindowTab> tabs;
    std::vector<ScriptWindowBar> bars;
    std::vector<ScriptWindowCard> cards;
    int cardColumns = 0;
    std::vector<ScriptWindowCanvasNode> canvasNodes;
    int canvasWidth = kDefaultCanvasWidth;
    int canvasHeight = kDefaultCanvasHeight;
    std::string backdrop = "window";

    static std::string safeName(std::string_view raw);
    static std::string safeColor(std::string_view raw);
    static std::string safePicturePath(std::string_view raw);
    static bool isValidLayout(std::string_view s) noexcept;
    static bool isValidBackdrop(std::string_view s) noexcept;
    static bool isValidCanvasKind(std::string_view s) noexcept;
    static bool isValidEasing(std::string_view s) noexcept;

    ScriptWindow clipped() const;

    bool operator==(const ScriptWindow&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("name", &ScriptWindow::name),
            schema::field("title", &ScriptWindow::title),
            schema::field("lines", &ScriptWindow::lines),
            schema::field("rows", &ScriptWindow::rows),
            schema::field("buttons", &ScriptWindow::buttons),
            schema::field("inputs", &ScriptWindow::inputs),
            schema::field("hook", &ScriptWindow::hook),
            schema::field("layout", &ScriptWindow::layout),
            schema::field("closable", &ScriptWindow::closable),
            schema::field("tabs", &ScriptWindow::tabs),
            schema::field("bars", &ScriptWindow::bars),
            schema::field("cards", &ScriptWindow::cards),
            schema::field("cardColumns", &ScriptWindow::cardColumns),
            schema::field("canvasNodes", &ScriptWindow::canvasNodes),
            schema::field("canvasWidth", &ScriptWindow::canvasWidth),
            schema::field("canvasHeight", &ScriptWindow::canvasHeight),
            schema::field("backdrop", &ScriptWindow::backdrop)
        );
    }
};

} // namespace morgana::domain::script
