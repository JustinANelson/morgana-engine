#include "core_tests_decls.hpp"

#include "world/MapData.hpp"
#include "world/UiRules.hpp"

#include <cassert>

using namespace morgana;

namespace {

void testPlainDefaults() {
    // A game that says nothing about its interface gets none of another game's extras.
    const auto meta = world::parseGameMetadata(nlohmann::json::parse(R"({"id": "plain", "name": "Plain", "ui": null})"));
    const auto& ui = meta.ui;
    assert(!ui.commandWheel.present());
    assert(ui.desktop.is_null());
    assert(ui.menuShows("market") && ui.menuShows("social") && ui.menuShows("skills") && !ui.menuShows("commands"));
    assert(ui.buttonLabel("attack", "ATK") == "ATK");
    assert(ui.menuLabel("heading_world", "World") == "World");
    assert(ui.townLabel.empty() && ui.wildsLabel.empty() && ui.ghostTitle.empty() && ui.ghostText.empty());
    assert(ui.minimapSightTiles == 0 && ui.minimapRevealVariable.empty() && ui.ghostReturnButton.empty());
    assert(ui.chatOn == "everywhere" && ui.defaultZoom == 0 && ui.sceneMode == "world");
    assert(meta.defaultCameraTilt == 0 && !meta.cameraLock && meta.uiSkin == "classic" && meta.mapTransition == "none");
    assert(world::parseUiRules(nlohmann::json::parse(R"({"sceneMode": "ui_only"})")).sceneMode == "ui_only");
    assert(world::parseUiRules(nlohmann::json::parse(R"({"sceneMode": "unknown"})")).sceneMode == "world");
}

void testAreas() {
    assert(world::areaAllows("everywhere", true) && world::areaAllows("everywhere", false));
    assert(world::areaAllows("town", false) && !world::areaAllows("town", true));
    assert(world::areaAllows("wilds", true) && !world::areaAllows("wilds", false, true));
    assert(world::areaAllows("near_enemies", true) && world::areaAllows("near_enemies", false, true));
    assert(!world::areaAllows("near_enemies", false) && !world::areaAllows("never", true, true));
}

void testGameWording() {
    const auto ui = world::parseUiRules(nlohmann::json::parse(R"({
        "party": false, "spells": false, "zoom": "2x", "fightOn": "near_enemies", "fightRangeTiles": 99, "chatOn": "town",
        "minimapSightTiles": 9, "minimapRevealVariable": "seen_map",
        "buttonLabels": {"attack": "HIT"},
        "menu": {"hide": ["market"], "labels": {"items": "Satchel"}, "marketOn": "town"},
        "commandWheel": {"label": "ORD", "key": "C", "showWhen": "combat", "needsCompanion": true, "badgeVariable": "mode",
            "badges": ["A", "B"], "commands": [{"label": "Hold!", "command": "/hold"}, {"label": "Go", "short": "G", "command": "/go"}, {"label": "x"}]},
        "desktop": {"stageVariable": "stage", "objectives": ["First"], "threads": [{"id": "t1", "title": "Hi", "posts": [{"author": "Bo", "text": "Yo"}]}]}
    })"));
    assert(!ui.menuShows("social") && !ui.menuShows("skills") && !ui.menuShows("market") && ui.menuShows("commands"));
    assert(ui.menuLabel("items", "Items") == "Satchel" && ui.buttonLabel("attack", "ATK") == "HIT");
    assert(ui.defaultZoom == 2 && ui.fightRangeTiles == 32 && ui.marketOn == "town");
    const auto& w = ui.commandWheel;
    assert(w.commands.size() == 2 && w.commands[0].shortLabel == "Hold!" && w.commands[1].shortLabel == "G");
    assert(w.badge(1) == "B" && w.badge(5) == "C");

    auto desk = ui.desktop;
    int seen = 0;
    world::forEachDesktopText(desk, [&](std::string& s) { ++seen; s += "!"; });
    assert(seen == 3);
    assert(desk["objectives"][0] == "First!" && desk["threads"][0]["posts"][0]["text"] == "Yo!");
    assert(desk["stageVariable"] == "stage" && desk["threads"][0]["id"] == "t1" && desk["threads"][0]["posts"][0]["author"] == "Bo");
}

void testSettingsStayWithTheirGame() {
    core::ClientSettings s;
    s.bgmVolume = 0.5f;
    s.games["one"].cameraTilt = 1;
    s.games["one"].zoom = 3;
    s.games["one"].minimapVisible = false;
    s.games["two"].autoPotionThresholdPercent = 35;
    const auto back = core::parseClientSettings(core::serializeClientSettings(s));
    assert(back.games.size() == 2 && back.games.at("one") == s.games.at("one") && back.games.at("two") == s.games.at("two"));
    assert(!back.games.at("two").cameraTilt.has_value() && !back.games.at("two").zoom.has_value());
    // The old single set for every game (a camera picked in one turned up in the next) is not carried into any game.
    const auto old = core::parseClientSettings(R"({"cameraTilt": 1, "cameraTiltChosen": true, "zoomSetting": 3, "bgmVolume": 0.5})");
    assert(old.games.empty() && old.bgmVolume == 0.5f);
}

} // namespace

void testUiRules() {
    testPlainDefaults();
    testAreas();
    testGameWording();
    testSettingsStayWithTheirGame();
}
