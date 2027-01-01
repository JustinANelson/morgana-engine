#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace morgana::domain::game {

struct HudBuiltin {
    static constexpr const char* kStatus = "status";
    static constexpr const char* kMenuDock = "menu_dock";
    static constexpr const char* kCornerButtons = "corner_buttons";
    static constexpr const char* kMenuButton = "menu_button";
    static constexpr const char* kHotbar = "hotbar";
    static constexpr const char* kActionRing = "action_ring";
    static constexpr const char* kTouchButtons = "touch_buttons";
    static constexpr const char* kMinimap = "minimap";
    static constexpr const char* kChat = "chat";
    static constexpr const char* kTargetFrame = "target_frame";
    static constexpr const char* kQuestTracker = "quest_tracker";
    static constexpr const char* kPartyFrames = "party_frames";
    static constexpr const char* kDungeonHud = "dungeon_hud";
    static constexpr const char* kGmBar = "gm_bar";
    static constexpr const char* kToasts = "toasts";
    static constexpr const char* kTips = "tips";
    static constexpr const char* kLinkQuality = "link_quality";
    static constexpr const char* kLowHpWarning = "low_hp_warning";
    static constexpr const char* kMovementStick = "movement_stick";
    static constexpr const char* kAllPieces = "all";

    static const std::vector<std::string>& names();
    static const std::vector<std::string>& menuPieces();
};

struct HudAnchor {
    static constexpr const char* kTopLeft = "top_left";
    static constexpr const char* kTop = "top";
    static constexpr const char* kTopRight = "top_right";
    static constexpr const char* kLeft = "left";
    static constexpr const char* kCenter = "center";
    static constexpr const char* kRight = "right";
    static constexpr const char* kBottomLeft = "bottom_left";
    static constexpr const char* kBottom = "bottom";
    static constexpr const char* kBottomRight = "bottom_right";
    static constexpr const char* kUnitFrame = "unit_frame";

    static const std::vector<std::string>& all();
};

struct HudButtonShape {
    static constexpr const char* kRect = "rect";
    static constexpr const char* kRound = "round";

    static const std::vector<std::string>& all();
};

struct HudFlow {
    static constexpr const char* kRow = "row";
    static constexpr const char* kColumn = "column";

    static const std::vector<std::string>& all();
};

struct HudPlatform {
    static constexpr const char* kAll = "all";
    static constexpr const char* kDesktop = "desktop";
    static constexpr const char* kTouch = "touch";

    static const std::vector<std::string>& names();
};

struct HudStyleName {
    static constexpr const char* kText = "text";
    static constexpr const char* kBar = "bar";
    static constexpr const char* kPips = "pips";
    static constexpr const char* kGauge = "gauge";

    static const std::vector<std::string>& all();
};

struct HudSource {
    std::string kind;
    std::string name;

    bool operator==(const HudSource&) const = default;

    static const std::vector<std::string>& plain();
    static const std::vector<std::string>& named();
    static const std::vector<std::string>& clockParts();
    static std::optional<HudSource> parse(std::string_view text);
};

struct HudCondition {
    HudSource source;
    std::string op;
    int64_t value = 0;

    bool operator==(const HudCondition&) const = default;

    static const std::vector<std::string>& operators();
    static std::optional<HudCondition> parse(std::string_view text);
};

struct HudAction {
    static constexpr int kMaxCommand = 300;
    std::string kind;
    std::string argument;

    bool operator==(const HudAction&) const = default;

    static const std::vector<std::string>& doVerbs();
    static const std::vector<std::string>& openWindows();
    static const std::vector<std::string>& inputs();
    static const std::vector<std::string>& kinds();
    static std::optional<HudAction> parse(std::string_view text);
};

struct HudKeys {
    static const std::vector<std::string>& names();
    static std::optional<std::string> canonical(std::string_view text);
};

struct HudPanel {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.HudPanel"; }

    std::string id;
    std::string anchor = HudAnchor::kTopLeft;
    int x = 8;
    int y = 8;
    std::string direction = HudFlow::kColumn;
    int wrap = 0;
    int spacing = 4;
    bool background = true;
    std::string showOn = HudPlatform::kAll;

    bool operator==(const HudPanel&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &HudPanel::id),
            schema::field("anchor", &HudPanel::anchor),
            schema::field("x", &HudPanel::x),
            schema::field("y", &HudPanel::y),
            schema::field("direction", &HudPanel::direction),
            schema::field("wrap", &HudPanel::wrap),
            schema::field("spacing", &HudPanel::spacing),
            schema::field("background", &HudPanel::background),
            schema::field("showOn", &HudPanel::showOn)
        );
    }
};

struct HudReadout {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.HudReadout"; }

    std::string id;
    std::string panel;
    std::string source;
    std::string label;
    std::string style = HudStyleName::kText;
    std::optional<int> max = std::nullopt;
    std::string maxSource;
    std::string color;
    int width = 160;
    int height = 16;
    std::string showWhen;
    std::optional<int> warnAt = std::nullopt;
    std::string warnEffect;
    std::string tooltip;
    std::vector<std::string> valueNames;

    bool operator==(const HudReadout&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &HudReadout::id),
            schema::field("panel", &HudReadout::panel),
            schema::field("source", &HudReadout::source),
            schema::field("label", &HudReadout::label),
            schema::field("style", &HudReadout::style),
            schema::field("max", &HudReadout::max),
            schema::field("maxSource", &HudReadout::maxSource),
            schema::field("color", &HudReadout::color),
            schema::field("width", &HudReadout::width),
            schema::field("height", &HudReadout::height),
            schema::field("showWhen", &HudReadout::showWhen),
            schema::field("warnAt", &HudReadout::warnAt),
            schema::field("warnEffect", &HudReadout::warnEffect),
            schema::field("tooltip", &HudReadout::tooltip),
            schema::field("valueNames", &HudReadout::valueNames)
        );
    }
};

struct HudButton {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.HudButton"; }

    std::string id;
    std::string panel;
    std::string label;
    std::string action;
    std::string key;
    int icon = 0;
    std::string badge;
    std::string showWhen;
    std::string enableWhen;
    int width = 64;
    int height = 44;
    std::string color;
    std::string shape = HudButtonShape::kRect;
    bool menu = false;
    std::string tooltip;

    bool operator==(const HudButton&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &HudButton::id),
            schema::field("panel", &HudButton::panel),
            schema::field("label", &HudButton::label),
            schema::field("action", &HudButton::action),
            schema::field("key", &HudButton::key),
            schema::field("icon", &HudButton::icon),
            schema::field("badge", &HudButton::badge),
            schema::field("showWhen", &HudButton::showWhen),
            schema::field("enableWhen", &HudButton::enableWhen),
            schema::field("width", &HudButton::width),
            schema::field("height", &HudButton::height),
            schema::field("color", &HudButton::color),
            schema::field("shape", &HudButton::shape),
            schema::field("menu", &HudButton::menu),
            schema::field("tooltip", &HudButton::tooltip)
        );
    }
};

struct HudDefinition {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.HudDefinition"; }

    std::set<std::string> hide;
    std::vector<HudPanel> panels;
    std::vector<HudReadout> readouts;
    std::vector<HudButton> buttons;

    bool hides(std::string_view name) const noexcept;

    bool operator==(const HudDefinition&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("hide", &HudDefinition::hide),
            schema::field("panels", &HudDefinition::panels),
            schema::field("readouts", &HudDefinition::readouts),
            schema::field("buttons", &HudDefinition::buttons)
        );
    }
};

struct UiMapArea {
    static constexpr const char* kEverywhere = "everywhere";
    static constexpr const char* kTown = "town";
    static constexpr const char* kWilds = "wilds";
    static constexpr const char* kNever = "never";
    static constexpr const char* kNearEnemies = "near_enemies";

    static const std::vector<std::string>& places();
    static const std::vector<std::string>& fight();
};

struct UiZoom {
    static constexpr const char* kAuto = "auto";
    static const std::vector<std::string>& all();
};

struct UiButtonName {
    static const std::vector<std::string>& all();
    static const std::vector<std::string>& context();
};

struct UiMenu {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiMenu"; }

    std::set<std::string> hide;
    std::map<std::string, std::string> labels;
    std::string marketOn = UiMapArea::kEverywhere;

    static const std::vector<std::string>& entries();
    static const std::vector<std::string>& headings();
    static const std::vector<std::string>& labelKeys();

    bool operator==(const UiMenu&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("hide", &UiMenu::hide),
            schema::field("labels", &UiMenu::labels),
            schema::field("marketOn", &UiMenu::marketOn)
        );
    }
};

struct UiCommand {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiCommand"; }

    std::string label;
    std::string command;
    std::string shortLabel;
    std::string color;

    bool operator==(const UiCommand&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("label", &UiCommand::label),
            schema::field("command", &UiCommand::command),
            schema::field("short", &UiCommand::shortLabel),
            schema::field("color", &UiCommand::color)
        );
    }
};

struct UiCommandWheel {
    static constexpr int kMax = 6;
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiCommandWheel"; }

    std::string label = "CMD";
    std::string key;
    std::string showWhen;
    bool needsCompanion = false;
    std::string badgeVariable;
    std::vector<std::string> badges;
    std::vector<UiCommand> commands;

    bool operator==(const UiCommandWheel&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("label", &UiCommandWheel::label),
            schema::field("key", &UiCommandWheel::key),
            schema::field("showWhen", &UiCommandWheel::showWhen),
            schema::field("needsCompanion", &UiCommandWheel::needsCompanion),
            schema::field("badgeVariable", &UiCommandWheel::badgeVariable),
            schema::field("badges", &UiCommandWheel::badges),
            schema::field("commands", &UiCommandWheel::commands)
        );
    }
};

struct UiDesktopNews {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiDesktopNews"; }

    std::string title;
    std::string body;
    int stage = 0;

    bool operator==(const UiDesktopNews&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("title", &UiDesktopNews::title),
            schema::field("body", &UiDesktopNews::body),
            schema::field("stage", &UiDesktopNews::stage)
        );
    }
};

struct UiDesktopPost {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiDesktopPost"; }

    std::string author;
    std::string text;
    std::string color;

    bool operator==(const UiDesktopPost&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("author", &UiDesktopPost::author),
            schema::field("text", &UiDesktopPost::text),
            schema::field("color", &UiDesktopPost::color)
        );
    }
};

struct UiDesktopThread {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiDesktopThread"; }

    std::string id;
    std::string title;
    std::string category;
    std::string color;
    int stage = 0;
    std::vector<UiDesktopPost> posts;

    bool operator==(const UiDesktopThread&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("id", &UiDesktopThread::id),
            schema::field("title", &UiDesktopThread::title),
            schema::field("category", &UiDesktopThread::category),
            schema::field("color", &UiDesktopThread::color),
            schema::field("stage", &UiDesktopThread::stage),
            schema::field("posts", &UiDesktopThread::posts)
        );
    }
};

struct UiMailReply {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiMailReply"; }

    std::string sender;
    std::string topic;
    std::string label;
    std::string subject;

    bool operator==(const UiMailReply&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("sender", &UiMailReply::sender),
            schema::field("topic", &UiMailReply::topic),
            schema::field("label", &UiMailReply::label),
            schema::field("subject", &UiMailReply::subject)
        );
    }
};

struct UiDesktopCounter {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiDesktopCounter"; }

    std::string label;
    int itemId = 0;

    bool operator==(const UiDesktopCounter&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("label", &UiDesktopCounter::label),
            schema::field("itemId", &UiDesktopCounter::itemId)
        );
    }
};

struct UiDesktop {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiDesktop"; }

    std::string watermark;
    bool openOnEnter = false;
    std::string enterLabel;
    std::string wallpaper = "midnight";
    std::map<std::string, std::string> labels;
    std::string stageVariable;
    std::vector<std::string> objectives;
    std::vector<UiDesktopNews> news;
    std::vector<UiDesktopThread> threads;
    std::string postCommand;
    std::vector<UiMailReply> replies;
    std::string replyCommand;
    std::string replyVariablePrefix = "reply_";
    std::vector<UiDesktopCounter> counters;

    static const std::vector<std::string>& wallpapers();
    static const std::vector<std::string>& tabs();
    static const std::vector<std::string>& labelKeys();

    bool operator==(const UiDesktop&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("watermark", &UiDesktop::watermark),
            schema::field("openOnEnter", &UiDesktop::openOnEnter),
            schema::field("enterLabel", &UiDesktop::enterLabel),
            schema::field("wallpaper", &UiDesktop::wallpaper),
            schema::field("labels", &UiDesktop::labels),
            schema::field("stageVariable", &UiDesktop::stageVariable),
            schema::field("objectives", &UiDesktop::objectives),
            schema::field("news", &UiDesktop::news),
            schema::field("threads", &UiDesktop::threads),
            schema::field("postCommand", &UiDesktop::postCommand),
            schema::field("replies", &UiDesktop::replies),
            schema::field("replyCommand", &UiDesktop::replyCommand),
            schema::field("replyVariablePrefix", &UiDesktop::replyVariablePrefix),
            schema::field("counters", &UiDesktop::counters)
        );
    }
};

struct UiCameraYawFollow {
    static constexpr const char* kNone = "none";
    static constexpr const char* kMove = "move";
    static constexpr const char* kAim = "aim";
    static constexpr const char* kHybrid = "hybrid";
    static const std::vector<std::string>& all();
};

struct UiCameraMode {
    static constexpr const char* kFollow = "follow";
    static constexpr const char* kFreePan = "free_pan";
    static const std::vector<std::string>& all();
};

struct UiSceneMode {
    static constexpr const char* kWorld = "world";
    static constexpr const char* kUiOnly = "ui_only";
    static const std::vector<std::string>& all();
};

struct UiSkinStyle {
    static constexpr const char* kClassic = "classic";
    static constexpr const char* kTerminal = "terminal";
    static constexpr const char* kCozy = "cozy";
    static constexpr const char* kTactical = "tactical";
    static const std::vector<std::string>& all();
};

struct UiMapTransition {
    static constexpr const char* kNone = "none";
    static constexpr const char* kFade = "fade";
    static constexpr const char* kData = "data";
    static const std::vector<std::string>& all();
};

struct UiCamera {
    static constexpr const char* kFlat = "flat";
    static constexpr const char* kTilted = "tilted";
    static constexpr const char* kSteep = "steep";
    static const std::vector<std::string>& all();
};

struct UiLayout {
    static constexpr const char* kClassic = "classic";
    static constexpr const char* kRing = "ring";
    static const std::vector<std::string>& all();
    static const std::set<std::string>& ringGenres();
    static const std::set<std::string>& ringDefaultTags();
    static std::string defaultForGenre(std::optional<std::string_view> genre);
    static std::string defaultForTags(const std::vector<std::string>& tags);
};

struct UiProfile {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.game.UiProfile"; }

    bool combat = true;
    bool spells = true;
    bool hotbar = true;
    bool minimap = true;
    bool chat = true;
    bool party = true;
    bool xpOrbs = false;
    std::string layout = UiLayout::kClassic;
    std::string camera = UiCamera::kFlat;
    double cameraYawDeg = 0.0;
    int cameraPerspective = 100;
    double cameraYawSnapDeg = 0.0;
    std::string backdropHex;
    bool cameraLock = false;
    std::string mapTransition = UiMapTransition::kNone;
    int nameRangeTiles = 0;
    std::string skin = UiSkinStyle::kClassic;
    std::string zoom = UiZoom::kAuto;
    std::string fightOn = UiMapArea::kWilds;
    int fightRangeTiles = 8;
    std::string chatOn = UiMapArea::kEverywhere;
    std::string tapToWalkOn = UiMapArea::kTown;
    int minimapSightTiles = 0;
    std::string minimapRevealVariable;
    std::string townLabel;
    std::string wildsLabel;
    std::string ghostTitle;
    std::string ghostText;
    std::map<std::string, std::string> buttonLabels;
    std::map<std::string, int> buttonIcons;
    UiMenu menu;
    std::optional<UiCommandWheel> commandWheel = std::nullopt;
    std::optional<UiDesktop> desktop = std::nullopt;
    std::string ghostReturnButton;
    std::string sceneMode = UiSceneMode::kWorld;
    std::string cameraMode = UiCameraMode::kFollow;
    float freePanSpeedTilesPerSec = 12.0f;
    bool multiSelect = false;
    bool twinStickAim = false;
    std::string cameraYawFollow = UiCameraYawFollow::kNone;
    float cameraYawFollowSpeed = 1.8f;

    bool operator==(const UiProfile&) const = default;
    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("combat", &UiProfile::combat),
            schema::field("spells", &UiProfile::spells),
            schema::field("hotbar", &UiProfile::hotbar),
            schema::field("minimap", &UiProfile::minimap),
            schema::field("chat", &UiProfile::chat),
            schema::field("party", &UiProfile::party),
            schema::field("xpOrbs", &UiProfile::xpOrbs),
            schema::field("layout", &UiProfile::layout),
            schema::field("camera", &UiProfile::camera),
            schema::field("cameraYawDeg", &UiProfile::cameraYawDeg),
            schema::field("cameraPerspective", &UiProfile::cameraPerspective),
            schema::field("cameraYawSnapDeg", &UiProfile::cameraYawSnapDeg),
            schema::field("backdropHex", &UiProfile::backdropHex),
            schema::field("cameraLock", &UiProfile::cameraLock),
            schema::field("mapTransition", &UiProfile::mapTransition),
            schema::field("nameRangeTiles", &UiProfile::nameRangeTiles),
            schema::field("skin", &UiProfile::skin),
            schema::field("zoom", &UiProfile::zoom),
            schema::field("fightOn", &UiProfile::fightOn),
            schema::field("fightRangeTiles", &UiProfile::fightRangeTiles),
            schema::field("chatOn", &UiProfile::chatOn),
            schema::field("tapToWalkOn", &UiProfile::tapToWalkOn),
            schema::field("minimapSightTiles", &UiProfile::minimapSightTiles),
            schema::field("minimapRevealVariable", &UiProfile::minimapRevealVariable),
            schema::field("townLabel", &UiProfile::townLabel),
            schema::field("wildsLabel", &UiProfile::wildsLabel),
            schema::field("ghostTitle", &UiProfile::ghostTitle),
            schema::field("ghostText", &UiProfile::ghostText),
            schema::field("buttonLabels", &UiProfile::buttonLabels),
            schema::field("buttonIcons", &UiProfile::buttonIcons),
            schema::field("menu", &UiProfile::menu),
            schema::field("commandWheel", &UiProfile::commandWheel),
            schema::field("desktop", &UiProfile::desktop),
            schema::field("ghostReturnButton", &UiProfile::ghostReturnButton),
            schema::field("sceneMode", &UiProfile::sceneMode),
            schema::field("cameraMode", &UiProfile::cameraMode),
            schema::field("freePanSpeedTilesPerSec", &UiProfile::freePanSpeedTilesPerSec),
            schema::field("multiSelect", &UiProfile::multiSelect),
            schema::field("twinStickAim", &UiProfile::twinStickAim),
            schema::field("cameraYawFollow", &UiProfile::cameraYawFollow),
            schema::field("cameraYawFollowSpeed", &UiProfile::cameraYawFollowSpeed)
        );
    }
};

void validateUiProfile(const UiProfile& ui,
                       const HudDefinition* hud,
                       const std::function<void(const std::string&, const std::string&)>& error);

} // namespace morgana::domain::game
