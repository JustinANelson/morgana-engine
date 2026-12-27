#include "core_tests_decls.hpp"

#include "core/CameraYawFollow.hpp"
#include "core/SkillAim.hpp"
#include "core/TwinStickState.hpp"
#include "world/MapData.hpp"
#include "world/UiRules.hpp"

#include <cassert>
#include <cmath>

using namespace morgana;

namespace {

bool approx(float a, float b) { return std::abs(a - b) < 0.001f; }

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
        "buttonLabels": {"attack": "HIT"}, "buttonIcons": {"talk": 907, "shop": "x", "use": -1},
        "menu": {"hide": ["market"], "labels": {"items": "Satchel"}, "marketOn": "town"},
        "commandWheel": {"label": "ORD", "key": "C", "showWhen": "combat", "needsCompanion": true, "badgeVariable": "mode",
            "badges": ["A", "B"], "commands": [{"label": "Hold!", "command": "/hold"}, {"label": "Go", "short": "G", "command": "/go"}, {"label": "x"}]},
        "desktop": {"stageVariable": "stage", "objectives": ["First"], "threads": [{"id": "t1", "title": "Hi", "posts": [{"author": "Bo", "text": "Yo"}]}]}
    })"));
    assert(!ui.menuShows("social") && !ui.menuShows("skills") && !ui.menuShows("market") && ui.menuShows("commands"));
    assert(ui.menuLabel("items", "Items") == "Satchel" && ui.buttonLabel("attack", "ATK") == "HIT");
    assert(ui.buttonIcon("talk") == 907 && ui.buttonIcon("shop") == 0 && ui.buttonIcon("use") == 0);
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

void testCameraYawFollow() {
    const auto def = world::parseUiRules(nlohmann::json::parse(R"({})"));
    assert(def.cameraYawFollow == "none");
    assert(std::abs(def.cameraYawFollowSpeed - 1.8f) < 0.001f);
    assert(world::parseUiRules(nlohmann::json::parse(R"({"cameraYawFollow":"move","cameraYawFollowSpeed":3.2})")).cameraYawFollow == "move");
    assert(world::parseUiRules(nlohmann::json::parse(R"({"cameraYawFollow":"aim"})")).cameraYawFollow == "aim");
    assert(world::parseUiRules(nlohmann::json::parse(R"({"cameraYawFollow":"hybrid","cameraYawFollowSpeed":50.0})")).cameraYawFollowSpeed == 10.0f);
    assert(world::parseUiRules(nlohmann::json::parse(R"({"cameraYawFollow":"bogus","cameraYawFollowSpeed":0.01})")).cameraYawFollow == "none");
    assert(world::parseUiRules(nlohmann::json::parse(R"({"cameraYawFollowSpeed":0.01})")).cameraYawFollowSpeed == 0.2f);

    constexpr float kHalfPi = 1.57079632679f;
    const auto r0 = core::rotateStickByCameraYaw(0.0f, -1.0f, 0.0f);
    assert(approx(r0.x, 0.0f) && approx(r0.y, -1.0f));
    const auto rPos = core::rotateStickByCameraYaw(0.0f, -1.0f, kHalfPi);
    assert(approx(rPos.x, 1.0f) && approx(rPos.y, 0.0f));
    const auto rNeg = core::rotateStickByCameraYaw(0.0f, -1.0f, -kHalfPi);
    assert(approx(rNeg.x, -1.0f) && approx(rNeg.y, 0.0f));
    const auto rPi = core::rotateStickByCameraYaw(0.0f, -1.0f, 3.14159265f);
    assert(approx(rPi.x, 0.0f) && approx(rPi.y, 1.0f));

    core::AutoYawInput in;
    in.dt = 0.1f;
    in.followSpeedRadPerSec = 2.0f;
    in.mode = "none";
    in.hasMoveInput = true; in.moveInputX = 1.0f; in.moveInputY = 0.0f;
    assert(approx(core::computeAutoYawDelta(in), 0.0f));

    in.mode = "move";
    assert(core::computeAutoYawDelta(in) > 0.0f);
    in.moveInputX = -1.0f;
    assert(core::computeAutoYawDelta(in) < 0.0f);
    // Deadzone forward & straight-back damping
    in.moveInputX = 0.0f; in.moveInputY = -1.0f;
    assert(approx(core::computeAutoYawDelta(in), 0.0f));
    in.moveInputX = 0.0f; in.moveInputY = 1.0f;
    assert(approx(core::computeAutoYawDelta(in), 0.0f));

    // Aim mode ignores move and follows right stick (with forward deadzone & straight-back damping)
    in.mode = "aim";
    in.moveInputX = 1.0f; in.moveInputY = 0.0f;
    in.hasAimStick = false;
    assert(approx(core::computeAutoYawDelta(in), 0.0f));
    in.hasAimStick = true; in.aimStickX = -1.0f; in.aimStickY = 0.0f;
    assert(core::computeAutoYawDelta(in) < 0.0f);
    in.aimStickX = 0.0f; in.aimStickY = -1.0f;
    assert(approx(core::computeAutoYawDelta(in), 0.0f));
    in.aimStickX = 0.0f; in.aimStickY = 1.0f;
    assert(approx(core::computeAutoYawDelta(in), 0.0f));

    // Hybrid prioritizes aim over move, and falls back to move when not aiming
    in.mode = "hybrid";
    in.moveInputX = 1.0f; in.moveInputY = 0.0f;
    in.hasAimStick = true; in.aimStickX = -1.0f; in.aimStickY = 0.0f;
    assert(core::computeAutoYawDelta(in) < 0.0f);
    in.hasAimStick = false;
    assert(core::computeAutoYawDelta(in) > 0.0f);
}

void testAimHoldsFacing() {
    core::TwinStickState s;
    assert(!s.holdsFacing(1000)); // no aim yet: walking decides
    s.recordAimDirection(3.0f, 0.0f, 100.0f, 0.0f, 1000);
    assert(s.holdsFacing(1000) && s.holdsFacing(1300) && !s.holdsFacing(1400));
}

void testArrowAimVector() {
    assert(!core::computeArrowAimVector(false, false, false, false).active);
    assert(!core::computeArrowAimVector(true, true, false, false).active);
    const auto r = core::computeArrowAimVector(false, true, false, false);
    assert(r.active && approx(r.x, 1.0f) && approx(r.y, 0.0f));
    const auto ul = core::computeArrowAimVector(true, false, true, false);
    assert(ul.active && approx(ul.x, -0.70710678f) && approx(ul.y, -0.70710678f));
}

void testSkillAimAssist() {
    const core::AimPoint me{0.0f, 0.0f};
    // Pointed right: the enemy that way is hit at its own distance, not one behind or out of reach.
    auto at = core::aimAssist(me, 1.0f, 0.0f, 300.0f, 35.0f, 0.0f, {{-60.0f, 0.0f}, {220.0f, 40.0f}, {900.0f, 0.0f}});
    assert(at && approx(at->x, 220.0f) && approx(at->y, 40.0f));
    // A blast goes to the middle of the group, even when a lone enemy is closer.
    at = core::aimAssist(me, 1.0f, 0.0f, 300.0f, 35.0f, 96.0f, {{70.0f, 0.0f}, {240.0f, 10.0f}, {260.0f, -10.0f}});
    assert(at && approx(at->x, 250.0f) && approx(at->y, 0.0f));
    // Nobody that way, or no direction: the caller keeps the pointed direction.
    assert(!core::aimAssist(me, 0.0f, 1.0f, 300.0f, 35.0f, 0.0f, {{200.0f, 0.0f}}));
    assert(!core::aimAssist(me, 0.0f, 0.0f, 300.0f, 35.0f, 0.0f, {{200.0f, 0.0f}}));
}

void testGearTotals() {
    const auto game = world::parseGameMetadata(nlohmann::json::parse(R"({"id":"g","name":"G",
        "tuning":{"plusWeaponDamage":2,"plusArmorDefense":1},
        "loot":{"rarities":[{"id":"std","name":"Std"},{"id":"fine","name":"Fine","statPercent":50}]}})"));
    world::ItemSummary visor;
    visor.type = "HELMET";
    visor.armorDefense = 3;
    protocol::InventorySlot stack;
    assert(world::gearTotals(game, visor, stack).defense == 3);
    stack.plus = 4;
    auto t = world::gearTotals(game, visor, stack);
    assert(t.defense == 7 && t.plusDefense == 4 && t.attack == 0);
    world::ItemSummary gun;
    gun.type = "WEAPON";
    gun.attackDamage = 10;
    stack.rarity = "fine";
    stack.affixes.push_back({"a", "ATTACK_DAMAGE", "", 3});
    t = world::gearTotals(game, gun, stack);
    assert(t.attack == 10 + 5 + 8 + 3 && t.plusAttack == 8 && t.defense == 0);
    assert(world::gearBonus(game, 4, stack) == 6); // quality counts, `+` levels do not unless plusAllStats
    // A game that sets nothing has the engine's own values (GearRules in core-domain).
    const auto plain = world::parseGameMetadata(nlohmann::json::parse(R"({"id":"p","name":"P"})"));
    stack = {};
    stack.plus = 2;
    assert(world::gearTotals(plain, gun, stack).attack == 16 && world::gearTotals(plain, visor, stack).defense == 7);
}

void testReadoutNames() {
    const auto hud = ui::parseHud(nlohmann::json::parse(R"({"panels":[{"id":"p"}],
        "readouts":[{"id":"t","panel":"p","source":"var:threat","valueNames":["Normal","Hard"]}]})"));
    ui::HudSourceState s;
    assert(ui::readoutText(hud.readouts.at(0), s) == "Normal"); // a variable never set reads 0
    s.variables["threat"] = 1;
    assert(ui::readoutText(hud.readouts.at(0), s) == "Hard");
    s.variables["threat"] = 7;
    assert(ui::readoutText(hud.readouts.at(0), s) == "7");
}

} // namespace

void testUiRules() {
    testSkillAimAssist();
    testGearTotals();
    testReadoutNames();
    testAimHoldsFacing();
    testArrowAimVector();
    testPlainDefaults();
    testAreas();
    testGameWording();
    testSettingsStayWithTheirGame();
    testCameraYawFollow();
}
