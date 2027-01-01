#include "morgana/domain/game/GameHudAndUi.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace morgana::domain::game {

namespace {

bool containsStr(const std::vector<std::string>& list, std::string_view value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}

std::string trimView(std::string_view sv) {
    size_t start = 0;
    while (start < sv.size() && std::isspace(static_cast<unsigned char>(sv[start]))) ++start;
    size_t end = sv.size();
    while (end > start && std::isspace(static_cast<unsigned char>(sv[end - 1]))) --end;
    return std::string(sv.substr(start, end - start));
}

std::string toLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string toUpperAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool isAllDigitsOptionalSign(std::string_view sv, int64_t& out) {
    if (sv.empty()) return false;
    size_t i = 0;
    bool neg = false;
    if (sv[0] == '-') {
        neg = true;
        i = 1;
    } else if (sv[0] == '+') {
        i = 1;
    }
    if (i >= sv.size()) return false;
    uint64_t acc = 0;
    constexpr uint64_t maxPos = static_cast<uint64_t>(INT64_MAX);
    constexpr uint64_t maxNeg = maxPos + 1ULL;
    const uint64_t limit = neg ? maxNeg : maxPos;
    for (; i < sv.size(); ++i) {
        if (sv[i] < '0' || sv[i] > '9') return false;
        const uint64_t d = static_cast<uint64_t>(sv[i] - '0');
        if (acc > (limit - d) / 10ULL) return false;
        acc = acc * 10ULL + d;
    }
    if (neg) {
        out = (acc == maxNeg) ? INT64_MIN : -static_cast<int64_t>(acc);
    } else {
        out = static_cast<int64_t>(acc);
    }
    return true;
}

bool parseStrictInt(std::string_view sv, int& out) {
    int64_t v = 0;
    if (!isAllDigitsOptionalSign(sv, v) || v < INT32_MIN || v > INT32_MAX) return false;
    out = static_cast<int>(v);
    return true;
}

bool isHexColour(std::string_view sv) {
    if (sv.size() != 7 || sv[0] != '#') return false;
    for (size_t i = 1; i < 7; ++i) {
        const unsigned char c = static_cast<unsigned char>(sv[i]);
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

std::string joinList(const std::vector<std::string>& items) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) out += ", ";
        out += items[i];
    }
    return out;
}

} // namespace

const std::vector<std::string>& HudBuiltin::names() {
    static const std::vector<std::string> v = {
        kStatus, kMenuDock, kCornerButtons, kMenuButton, kHotbar, kActionRing, kTouchButtons, kMinimap, kChat,
        kTargetFrame, kQuestTracker, kPartyFrames, kDungeonHud, kGmBar, kToasts, kTips, kLinkQuality,
        kLowHpWarning, kMovementStick, kAllPieces
    };
    return v;
}

const std::vector<std::string>& HudBuiltin::menuPieces() {
    static const std::vector<std::string> v = {kMenuDock, kCornerButtons, kMenuButton};
    return v;
}

const std::vector<std::string>& HudAnchor::all() {
    static const std::vector<std::string> v = {
        kTopLeft, kTop, kTopRight, kLeft, kCenter, kRight, kBottomLeft, kBottom, kBottomRight, kUnitFrame
    };
    return v;
}

const std::vector<std::string>& HudButtonShape::all() {
    static const std::vector<std::string> v = {kRect, kRound};
    return v;
}

const std::vector<std::string>& HudFlow::all() {
    static const std::vector<std::string> v = {kRow, kColumn};
    return v;
}

const std::vector<std::string>& HudPlatform::names() {
    static const std::vector<std::string> v = {kAll, kDesktop, kTouch};
    return v;
}

const std::vector<std::string>& HudStyleName::all() {
    static const std::vector<std::string> v = {kText, kBar, kPips, kGauge};
    return v;
}

const std::vector<std::string>& HudSource::plain() {
    static const std::vector<std::string> v = {
        "level", "xp", "points", "name", "map", "position", "ping", "fps", "combat", "town"
    };
    return v;
}

const std::vector<std::string>& HudSource::named() {
    static const std::vector<std::string> v = {
        "vital", "attribute", "var", "switch", "text", "item", "spell", "clock"
    };
    return v;
}

const std::vector<std::string>& HudSource::clockParts() {
    static const std::vector<std::string> v = {
        "date", "season", "day", "year", "time", "hour", "phase", "light", "night"
    };
    return v;
}

std::optional<HudSource> HudSource::parse(std::string_view text) {
    const size_t colon = text.find(':');
    const std::string_view kind = colon == std::string_view::npos ? text : text.substr(0, colon);
    const std::string_view name = colon == std::string_view::npos ? std::string_view{} : text.substr(colon + 1);
    if (colon == std::string_view::npos && containsStr(plain(), kind)) {
        return HudSource{std::string(kind), ""};
    }
    if (containsStr(named(), kind) && !trimView(name).empty()) {
        if (kind == "item" || kind == "spell") {
            int parsed = 0;
            if (!parseStrictInt(name, parsed)) return std::nullopt;
        } else if (kind == "clock") {
            if (!containsStr(clockParts(), name)) return std::nullopt;
        }
        return HudSource{std::string(kind), std::string(name)};
    }
    return std::nullopt;
}

const std::vector<std::string>& HudCondition::operators() {
    static const std::vector<std::string> v = {">=", "<=", "==", "!=", ">", "<"};
    return v;
}

std::optional<HudCondition> HudCondition::parse(std::string_view text) {
    for (const auto& op : operators()) {
        const size_t at = text.find(op);
        if (at == std::string_view::npos || at == 0) continue;
        const auto src = HudSource::parse(trimView(text.substr(0, at)));
        if (!src.has_value()) return std::nullopt;
        int64_t num = 0;
        if (!isAllDigitsOptionalSign(trimView(text.substr(at + op.size())), num)) return std::nullopt;
        return HudCondition{*src, op, num};
    }
    if (auto src = HudSource::parse(trimView(text)); src.has_value()) {
        return HudCondition{*src, ">", 0};
    }
    return std::nullopt;
}

const std::vector<std::string>& HudAction::doVerbs() {
    static const std::vector<std::string> v = {
        "attack", "interact", "pickup", "jump", "run", "potion", "target", "stance", "more"
    };
    return v;
}

const std::vector<std::string>& HudAction::openWindows() {
    static const std::vector<std::string> v = {
        "menu", "character", "inventory", "spells", "quests", "crafting", "party", "guild", "friends",
        "mail", "market", "mastery", "bestiary", "pets", "minimap", "world_map", "settings", "controls", "chat"
    };
    return v;
}

const std::vector<std::string>& HudAction::inputs() {
    static const std::vector<std::string> v = {"LMB", "RMB", "SPACE", "Q", "TAB", "F"};
    return v;
}

const std::vector<std::string>& HudAction::kinds() {
    static const std::vector<std::string> v = {"command", "do", "open", "spell", "item", "hotbar", "input"};
    return v;
}

std::optional<HudAction> HudAction::parse(std::string_view text) {
    const size_t colon = text.find(':');
    const std::string_view kind = colon == std::string_view::npos ? text : text.substr(0, colon);
    const std::string_view arg = colon == std::string_view::npos ? std::string_view{} : text.substr(colon + 1);
    bool ok = false;
    if (kind == "command") {
        ok = !arg.empty() && arg[0] == '/' && arg.size() >= 2 && arg.size() <= static_cast<size_t>(kMaxCommand) &&
             arg.find('\n') == std::string_view::npos;
    } else if (kind == "do") {
        ok = containsStr(doVerbs(), arg);
    } else if (kind == "open") {
        ok = containsStr(openWindows(), arg);
    } else if (kind == "spell" || kind == "item") {
        int id = 0;
        ok = parseStrictInt(arg, id) && id > 0;
    } else if (kind == "hotbar") {
        int slot = 0;
        ok = parseStrictInt(arg, slot) && slot >= 1 && slot <= 10;
    } else if (kind == "input") {
        ok = containsStr(inputs(), arg);
    }
    if (!ok) return std::nullopt;
    return HudAction{std::string(kind), std::string(arg)};
}

const std::vector<std::string>& HudKeys::names() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> out;
        for (char c = 'A'; c <= 'Z'; ++c) out.emplace_back(1, c);
        for (char c = '0'; c <= '9'; ++c) out.emplace_back(1, c);
        for (int i = 2; i <= 12; ++i) out.push_back("F" + std::to_string(i));
        for (const char* k : {
            "SPACE", "TAB", "ENTER", "BACKSPACE", "INSERT", "DELETE", "HOME", "END",
            "PAGE_UP", "PAGE_DOWN", "MINUS", "EQUALS", "COMMA", "PERIOD", "SLASH", "SEMICOLON"
        }) {
            out.emplace_back(k);
        }
        return out;
    }();
    return v;
}

std::optional<std::string> HudKeys::canonical(std::string_view text) {
    const std::string up = toUpperAscii(trimView(text));
    if (containsStr(names(), up)) return up;
    return std::nullopt;
}

bool HudDefinition::hides(std::string_view name) const noexcept {
    if (hide.contains(std::string(name))) return true;
    return hide.contains(HudBuiltin::kAllPieces) && name != HudBuiltin::kMovementStick;
}

const std::vector<std::string>& UiMapArea::places() {
    static const std::vector<std::string> v = {kEverywhere, kTown, kWilds, kNever};
    return v;
}

const std::vector<std::string>& UiMapArea::fight() {
    static const std::vector<std::string> v = {kWilds, kNearEnemies, kEverywhere, kNever};
    return v;
}

const std::vector<std::string>& UiZoom::all() {
    static const std::vector<std::string> v = {kAuto, "fit", "half", "0.75x", "1x", "1.5x", "2x", "2.5x", "3x"};
    return v;
}

const std::vector<std::string>& UiButtonName::all() {
    static const std::vector<std::string> v = {
        "attack", "target", "talk", "open", "shop", "loot", "use", "dash", "ultimate", "locked", "menu"
    };
    return v;
}

const std::vector<std::string>& UiButtonName::context() {
    static const std::vector<std::string> v = {"target", "talk", "open", "shop", "loot", "use"};
    return v;
}

const std::vector<std::string>& UiMenu::entries() {
    static const std::vector<std::string> v = {
        "items", "skills", "status", "quests", "crafting", "social", "market", "map",
        "chat", "commands", "zoom", "mute", "fullscreen", "touch", "unstuck"
    };
    return v;
}

const std::vector<std::string>& UiMenu::headings() {
    static const std::vector<std::string> v = {"heading_character", "heading_world", "heading_system"};
    return v;
}

const std::vector<std::string>& UiMenu::labelKeys() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> out = entries();
        out.insert(out.end(), headings().begin(), headings().end());
        out.emplace_back("settings");
        out.emplace_back("logout");
        out.emplace_back("desktop");
        return out;
    }();
    return v;
}

const std::vector<std::string>& UiDesktop::wallpapers() {
    static const std::vector<std::string> v = {"amber", "cyan", "midnight", "violet"};
    return v;
}

const std::vector<std::string>& UiDesktop::tabs() {
    static const std::vector<std::string> v = {"mail", "news", "board", "wallpaper", "settings", "data"};
    return v;
}

const std::vector<std::string>& UiDesktop::labelKeys() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> out = tabs();
        for (const auto& t : tabs()) out.push_back(t + "_title");
        return out;
    }();
    return v;
}

const std::vector<std::string>& UiCameraYawFollow::all() {
    static const std::vector<std::string> v = {kNone, kMove, kAim, kHybrid};
    return v;
}

const std::vector<std::string>& UiCameraMode::all() {
    static const std::vector<std::string> v = {kFollow, kFreePan};
    return v;
}

const std::vector<std::string>& UiSceneMode::all() {
    static const std::vector<std::string> v = {kWorld, kUiOnly};
    return v;
}

const std::vector<std::string>& UiSkinStyle::all() {
    static const std::vector<std::string> v = {kClassic, kTerminal, kCozy, kTactical};
    return v;
}

const std::vector<std::string>& UiMapTransition::all() {
    static const std::vector<std::string> v = {kNone, kFade, kData};
    return v;
}

const std::vector<std::string>& UiCamera::all() {
    static const std::vector<std::string> v = {kFlat, kTilted, kSteep};
    return v;
}

const std::vector<std::string>& UiLayout::all() {
    static const std::vector<std::string> v = {kClassic, kRing};
    return v;
}

const std::set<std::string>& UiLayout::ringGenres() {
    static const std::set<std::string> s = {"rpg", "roguelike"};
    return s;
}

const std::set<std::string>& UiLayout::ringDefaultTags() {
    static const std::set<std::string> s = {
        "rpg", "orpg", "mmorpg", "roguelike", "dungeon-crawler", "dungeon_crawler", "dungeon"
    };
    return s;
}

std::string UiLayout::defaultForGenre(std::optional<std::string_view> genre) {
    if (genre.has_value() && ringGenres().contains(std::string(*genre))) return kRing;
    return kClassic;
}

std::string UiLayout::defaultForTags(const std::vector<std::string>& tags) {
    for (const auto& t : tags) {
        if (ringDefaultTags().contains(toLowerAscii(t))) return kRing;
    }
    return kClassic;
}

void validateUiProfile(const UiProfile& ui,
                       const HudDefinition* hud,
                       const std::function<void(const std::string&, const std::string&)>& error) {
    auto oneOf = [&](const std::string& pointer, const std::string& value, const std::vector<std::string>& allowed) {
        if (!containsStr(allowed, value)) {
            error(pointer, "'" + value + "' must be one of " + joinList(allowed));
        }
    };
    auto command = [&](const std::string& pointer, const std::string& text) {
        if (!HudAction::parse("command:" + text).has_value()) {
            error(pointer, "'" + text + "' must be a slash command, such as '/wave'");
        }
    };
    auto colour = [&](const std::string& pointer, const std::string& text) {
        if (!text.empty() && !isHexColour(text)) {
            error(pointer, "'" + text + "' must be a colour like #38bdf8");
        }
    };

    oneOf("/ui/layout", ui.layout, UiLayout::all());
    oneOf("/ui/sceneMode", ui.sceneMode, UiSceneMode::all());
    oneOf("/ui/cameraMode", ui.cameraMode, UiCameraMode::all());
    if (!std::isfinite(ui.freePanSpeedTilesPerSec) || ui.freePanSpeedTilesPerSec < 1.0f || ui.freePanSpeedTilesPerSec > 64.0f) {
        std::ostringstream oss;
        oss << "must be between 1 and 64 (got " << ui.freePanSpeedTilesPerSec << ")";
        error("/ui/freePanSpeedTilesPerSec", oss.str());
    }
    oneOf("/ui/camera", ui.camera, UiCamera::all());
    if (!std::isfinite(ui.cameraYawDeg) || ui.cameraYawDeg < -180.0 || ui.cameraYawDeg > 180.0) {
        std::ostringstream oss;
        oss << "must be between -180 and 180 degrees (got " << ui.cameraYawDeg << ")";
        error("/ui/cameraYawDeg", oss.str());
    }
    if (!std::isfinite(ui.cameraYawSnapDeg) || ui.cameraYawSnapDeg < 0.0 || ui.cameraYawSnapDeg > 180.0) {
        std::ostringstream oss;
        oss << "must be 0 (never) to 180 degrees (got " << ui.cameraYawSnapDeg << ")";
        error("/ui/cameraYawSnapDeg", oss.str());
    }
    if (ui.cameraPerspective < 0 || ui.cameraPerspective > 100) {
        error("/ui/cameraPerspective", "must be 0 (none) to 100 percent (got " + std::to_string(ui.cameraPerspective) + ")");
    }
    if (!ui.backdropHex.empty() && !isHexColour(ui.backdropHex)) {
        error("/ui/backdropHex", "'" + ui.backdropHex + "' must be a colour like #7fc257");
    }
    oneOf("/ui/cameraYawFollow", ui.cameraYawFollow, UiCameraYawFollow::all());
    if (!std::isfinite(ui.cameraYawFollowSpeed) || ui.cameraYawFollowSpeed < 0.2f || ui.cameraYawFollowSpeed > 10.0f) {
        std::ostringstream oss;
        oss << "must be between 0.2 and 10.0 (got " << ui.cameraYawFollowSpeed << ")";
        error("/ui/cameraYawFollowSpeed", oss.str());
    }
    oneOf("/ui/mapTransition", ui.mapTransition, UiMapTransition::all());
    if (ui.nameRangeTiles < 0 || ui.nameRangeTiles > 64) {
        error("/ui/nameRangeTiles", "must be 0 (every name) to 64 (got " + std::to_string(ui.nameRangeTiles) + ")");
    }
    oneOf("/ui/skin", ui.skin, UiSkinStyle::all());
    oneOf("/ui/zoom", ui.zoom, UiZoom::all());
    oneOf("/ui/fightOn", ui.fightOn, UiMapArea::fight());
    if (ui.fightRangeTiles < 1 || ui.fightRangeTiles > 32) {
        error("/ui/fightRangeTiles", "must be 1 to 32 (got " + std::to_string(ui.fightRangeTiles) + ")");
    }
    oneOf("/ui/chatOn", ui.chatOn, UiMapArea::places());
    oneOf("/ui/tapToWalkOn", ui.tapToWalkOn, UiMapArea::places());
    if (ui.minimapSightTiles < 0 || ui.minimapSightTiles > 64) {
        error("/ui/minimapSightTiles", "must be 0 (everything) to 64 (got " + std::to_string(ui.minimapSightTiles) + ")");
    }
    for (const auto& [k, v] : ui.buttonLabels) {
        (void)v;
        oneOf("/ui/buttonLabels/" + k, k, UiButtonName::all());
    }
    for (const auto& [name, icon] : ui.buttonIcons) {
        oneOf("/ui/buttonIcons/" + name, name, UiButtonName::context());
        if (icon < 1) {
            error("/ui/buttonIcons/" + name, "must be an item icon id, 1 or more (got " + std::to_string(icon) + ")");
        }
    }
    for (const auto& h : ui.menu.hide) oneOf("/ui/menu/hide", h, UiMenu::entries());
    for (const auto& [k, v] : ui.menu.labels) {
        (void)v;
        oneOf("/ui/menu/labels/" + k, k, UiMenu::labelKeys());
    }
    oneOf("/ui/menu/marketOn", ui.menu.marketOn, UiMapArea::places());
    if (!ui.ghostReturnButton.empty()) {
        bool found = false;
        if (hud) {
            for (const auto& b : hud->buttons) {
                if (b.id == ui.ghostReturnButton) {
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            error("/ui/ghostReturnButton", "'" + ui.ghostReturnButton + "' is not the id of a hud button");
        }
    }
    if (ui.commandWheel.has_value()) {
        const auto& wheel = *ui.commandWheel;
        if (wheel.commands.empty() || wheel.commands.size() > static_cast<size_t>(UiCommandWheel::kMax)) {
            error("/ui/commandWheel/commands",
                  "must list 1 to " + std::to_string(UiCommandWheel::kMax) + " commands (got " +
                      std::to_string(wheel.commands.size()) + ")");
        }
        for (size_t i = 0; i < wheel.commands.size(); ++i) {
            const auto& c = wheel.commands[i];
            const std::string pfx = "/ui/commandWheel/commands/" + std::to_string(i);
            if (trimView(c.label).empty()) error(pfx + "/label", "must not be blank");
            command(pfx + "/command", c.command);
            colour(pfx + "/color", c.color);
        }
        if (!wheel.key.empty() && (wheel.key.size() != 1 || wheel.key[0] < 'A' || wheel.key[0] > 'Z')) {
            error("/ui/commandWheel/key", "'" + wheel.key + "' must be a letter from A to Z");
        }
        if (!wheel.showWhen.empty() && !HudCondition::parse(wheel.showWhen).has_value()) {
            error("/ui/commandWheel/showWhen", "'" + wheel.showWhen + "' is not a condition");
        }
    }
    if (ui.desktop.has_value()) {
        const auto& desk = *ui.desktop;
        oneOf("/ui/desktop/wallpaper", desk.wallpaper, UiDesktop::wallpapers());
        for (const auto& [k, v] : desk.labels) {
            (void)v;
            oneOf("/ui/desktop/labels/" + k, k, UiDesktop::labelKeys());
        }
        if (!desk.postCommand.empty()) command("/ui/desktop/postCommand", desk.postCommand);
        if (!desk.replies.empty()) command("/ui/desktop/replyCommand", desk.replyCommand);
        std::set<std::string> ids;
        for (const auto& t : desk.threads) ids.insert(t.id);
        if (ids.size() != desk.threads.size()) {
            error("/ui/desktop/threads", "thread ids must be unique");
        }
        bool hasStage = desk.objectives.size() > 1;
        for (const auto& n : desk.news) {
            if (n.stage > 0) hasStage = true;
        }
        for (size_t i = 0; i < desk.threads.size(); ++i) {
            const auto& t = desk.threads[i];
            if (t.stage > 0) hasStage = true;
            const std::string tp = "/ui/desktop/threads/" + std::to_string(i);
            colour(tp + "/color", t.color);
            for (size_t p = 0; p < t.posts.size(); ++p) {
                colour(tp + "/posts/" + std::to_string(p) + "/color", t.posts[p].color);
            }
        }
        if (hasStage && trimView(desk.stageVariable).empty()) {
            error("/ui/desktop/stageVariable", "is needed by objectives, news or threads with a stage");
        }
    }
}

} // namespace morgana::domain::game
