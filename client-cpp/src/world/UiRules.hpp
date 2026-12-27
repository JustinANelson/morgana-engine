#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace morgana::world {

// What the connected game says about the client's own controls, menus and optional screens (`ui` in game.json, `UiProfile`
// in core-domain). The client has no game of its own: everything here starts plain, and a game asks for more.

struct UiCommandDef {
    std::string label;
    std::string command;
    std::string shortLabel;
    std::string color;
};

/** `ui.commandWheel`; no commands means the game has none. */
struct UiCommandWheelDef {
    static constexpr std::size_t kMax = 6;
    std::string label = "CMD";
    std::string key;
    std::string showWhen;
    bool needsCompanion = false;
    std::string badgeVariable;
    std::vector<std::string> badges;
    std::vector<UiCommandDef> commands;
    bool present() const { return !commands.empty(); }
    /** The word on the button for the badge variable's [value]; the key when there is none for it. */
    std::string badge(int value) const;
};

struct UiRules {
    bool combat = true;
    bool spells = true;
    bool hotbar = true;
    bool minimap = true;
    bool chat = true;
    bool party = true;
    /** `world` (default) or `ui_only` (dark backdrop, map and world HUD hidden). */
    std::string sceneMode = "world";
    /** `follow` (default) or `free_pan`. */
    std::string cameraMode = "follow";
    float freePanSpeedTilesPerSec = 12.0f;
    /** Enables RTS/tactics marquee box selection and multi-unit `c_unit_order`. */
    bool multiSelect = false;
    /** Enables twin-stick gamepad right-stick aiming and auto-fire on right-stick deflection. */
    bool twinStickAim = false;
    /** Automatic camera yaw following in tilted/steep views: `none`, `move`, `aim`, or `hybrid`. */
    std::string cameraYawFollow = "none";
    /** Maximum automatic camera yaw turn speed in radians per second (`0.2..10.0`). */
    float cameraYawFollowSpeed = 1.8f;
    /** `ui.zoom` as a WorldZoom setting (0 automatic). */
    int defaultZoom = 0;
    std::string fightOn = "wilds";
    int fightRangeTiles = 8;
    std::string chatOn = "everywhere";
    std::string tapToWalkOn = "town";
    int minimapSightTiles = 0;
    std::string minimapRevealVariable;
    /** Empty (these four): the client's own words. */
    std::string townLabel;
    std::string wildsLabel;
    std::string ghostTitle;
    std::string ghostText;
    std::map<std::string, std::string> buttonLabels;
    /** Item icon ids for the touch context button, by what it does (`talk`, `shop`...). */
    std::map<std::string, int> buttonIcons;
    std::set<std::string> menuHide;
    std::map<std::string, std::string> menuLabels;
    std::string marketOn = "everywhere";
    std::string ghostReturnButton;
    UiCommandWheelDef commandWheel;
    /** `ui.desktop` as sent, for the browser page; null when the game has none. */
    nlohmann::json desktop;

    /** The game's word for a built-in button, else [fallback]. */
    std::string buttonLabel(const std::string& id, const std::string& fallback) const;
    /** The game's icon for a built-in button; 0 has none. */
    int buttonIcon(const std::string& id) const;
    std::string menuLabel(const std::string& id, const std::string& fallback) const;
    /** Whether the Menu lists [id], from `menu.hide` and the switches (`party` for social, `spells` for skills...). */
    bool menuShows(const std::string& id) const;
};

/** Reads the `ui` object of a game definition; anything missing keeps its plain default. */
UiRules parseUiRules(const nlohmann::json& ui);

/**
 * Whether a feature set to [area] (`everywhere`, `town`, `wilds`, `never` or `near_enemies`) is on here: [wilds] is a map
 * that is not a safe zone, [enemyNear] a living monster within the game's range.
 */
bool areaAllows(const std::string& area, bool wilds, bool enemyNear = false);

/** Every piece of [desktop] a player reads, for translation; ids, commands, variables and colours are left alone. */
void forEachDesktopText(nlohmann::json& desktop, const std::function<void(std::string&)>& visit);

} // namespace morgana::world
