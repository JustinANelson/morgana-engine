#include "test_harness.hpp"

#include "morgana/domain/replay/ReplayModels.hpp"
#include "morgana/domain/script/ScriptBudget.hpp"
#include "morgana/domain/script/ScriptCapability.hpp"
#include "morgana/domain/script/ScriptContentTree.hpp"
#include "morgana/domain/script/ScriptEffect.hpp"
#include "morgana/domain/script/ScriptRegistry.hpp"
#include "morgana/domain/script/ScriptRuntime.hpp"
#include "morgana/domain/script/ScriptSystemHooks.hpp"
#include "morgana/domain/script/ScriptTiles.hpp"
#include "morgana/domain/script/ScriptVillagers.hpp"
#include "morgana/domain/script/ScriptWindow.hpp"
#include "morgana/domain/sim/KinematicBody.hpp"

#include <limits>
#include <map>
#include <string>
#include <vector>

using namespace morgana::domain;
using namespace morgana::domain::script;
using namespace morgana::domain::replay;

namespace {

class DummyWorldView final : public ScriptWorldView {
public:
    int64_t currentTick() const override { return 42; }
    int random(int minVal, int /*maxVal*/) override { return minVal; }
    std::optional<ScriptPlayerSnapshot> getPlayer(std::string_view) const override { return std::nullopt; }
    std::optional<ScriptNpcSnapshot> getNpc(int, std::string_view) const override { return std::nullopt; }
    std::optional<ScriptMapSnapshot> getMap(int) const override { return std::nullopt; }
    std::optional<item::ItemDefinition> getItem(int) const override { return std::nullopt; }
    std::optional<content::SpellDefinition> getSpell(int) const override { return std::nullopt; }
    std::vector<ScriptEntitySnapshot> getEntitiesInRange(int, int, int, int) const override { return {}; }
};

} // namespace

void runScriptReplayTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "ScriptWindow sanitization and clipped() dedup/limits", [] {
        MORGANA_CHECK_EQ(ScriptWindow::safeName(""), "window");
        MORGANA_CHECK_EQ(ScriptWindow::safeName("hello world!"), "hello_world_");
        MORGANA_CHECK_EQ(ScriptWindow::safeName("abc-123_Z"), "abc-123_Z");
        MORGANA_CHECK_EQ(ScriptWindow::safeColor("#1a2B3c"), "#1a2B3c");
        MORGANA_CHECK_EQ(ScriptWindow::safeColor("#12345"), "");
        MORGANA_CHECK_EQ(ScriptWindow::safeColor("123456"), "");
        MORGANA_CHECK_EQ(ScriptWindow::safePicturePath("ui/banner_1.png"), "ui/banner_1.png");
        MORGANA_CHECK_EQ(ScriptWindow::safePicturePath("/abs.png"), "");
        MORGANA_CHECK_EQ(ScriptWindow::safePicturePath("a/../b.png"), "");
        MORGANA_CHECK_EQ(ScriptWindow::safePicturePath("a\\b.png"), "");

        ScriptWindow w;
        w.name = "my panel!";
        w.layout = "invalid";
        w.backdrop = "blur";
        w.cardColumns = 99;
        w.canvasWidth = 10;
        w.canvasHeight = 99999;
        w.buttons.push_back(ScriptWindowButton{"  ", "Skip", true, "", 0});
        w.buttons.push_back(ScriptWindowButton{"ok", "OK", true, "#ABCDEF", -3});
        w.buttons.push_back(ScriptWindowButton{"ok", "Dup", true, "", 0});
        ScriptWindowCanvasNode node;
        node.id = "n1";
        node.kind = "bogus";
        node.x = std::numeric_limits<float>::quiet_NaN();
        node.w = 0.0f;
        node.alpha = 5.0f;
        node.picture = "../evil.png";
        node.easing = "bounce";
        w.canvasNodes.push_back(node);

        const ScriptWindow c = w.clipped();
        MORGANA_CHECK_EQ(c.name, "my_panel_");
        MORGANA_CHECK_EQ(c.layout, "modal");
        MORGANA_CHECK_EQ(c.backdrop, "window");
        MORGANA_CHECK_EQ(c.cardColumns, ScriptWindow::kMaxCardColumns);
        MORGANA_CHECK_EQ(c.canvasWidth, ScriptWindow::kMinCanvasDim);
        MORGANA_CHECK_EQ(c.canvasHeight, ScriptWindow::kMaxCanvasDim);
        MORGANA_CHECK_EQ(c.buttons.size(), 1u);
        MORGANA_CHECK_EQ(c.buttons[0].iconId, 0);
        MORGANA_CHECK_EQ(c.canvasNodes[0].kind, "panel");
        MORGANA_CHECK_EQ(c.canvasNodes[0].x, 0.0f);
        MORGANA_CHECK_EQ(c.canvasNodes[0].w, 1.0f);
        MORGANA_CHECK_EQ(c.canvasNodes[0].alpha, 1.0f);
        MORGANA_CHECK_EQ(c.canvasNodes[0].picture, "");
        MORGANA_CHECK_EQ(c.canvasNodes[0].easing, "ease_out");
    });

    morgana::test::runTest(ctx, "ScriptTileAttributes round-trip and ScriptTileQueries BFS/LOS symmetry", [] {
        const std::vector<map::TileAttribute> samples = {
            map::tile_attr::None{},
            map::tile_attr::Blocked{},
            map::tile_attr::DirectionalBlock{true, false, true, false},
            map::tile_attr::Warp{2, 4, 7, spatial::Direction::UP},
            map::tile_attr::ItemSpawn{9, 3, 120},
            map::tile_attr::KeyDoor{5, true, 50},
            map::tile_attr::ResourceNode{11},
            map::tile_attr::ShopTile{3},
            map::tile_attr::HealTrap{map::VitalType::MP, 15, true, 10, 4},
            map::tile_attr::Slide{spatial::Direction::RIGHT},
            map::tile_attr::LightSource{96.0f, "#FFAA44", 0.5f, false},
            map::tile_attr::SoundEmitter{"wind", 6, 30},
            map::tile_attr::ZGateway{2, spatial::Direction::DOWN},
            map::tile_attr::ZBlock{1},
            map::tile_attr::GrappleAnchor{},
            map::tile_attr::TallGrass{"#3E8E41", "#74C365", 1.25f, "rustle"},
            map::tile_attr::ShallowWater{"#3A8EC2", "#BCE8FF", 0.75f, "splash"},
            map::tile_attr::OneWayPlatform{},
            map::tile_attr::Ladder{},
        };
        for (const auto& attr : samples) {
            const auto tree = ScriptTileAttributes::toTree(attr);
            const auto back = ScriptTileAttributes::fromTree(tree);
            MORGANA_CHECK(back == attr);
        }
        MORGANA_CHECK(ScriptTileAttributes::fromTree("blocked") == map::TileAttribute{map::tile_attr::Blocked{}});
        MORGANA_CHECK(ScriptTileAttributes::fromTree(nullptr) == map::TileAttribute{map::tile_attr::None{}});
        MORGANA_CHECK(ScriptTileAttributes::isNotSettable("item_spawn"));
        MORGANA_CHECK(ScriptTileAttributes::isNotSettable("resource_node"));
        MORGANA_CHECK(!ScriptTileAttributes::isNotSettable("warp"));
        MORGANA_CHECK_THROWS(std::invalid_argument, ScriptTileAttributes::fromTree(nlohmann::json{{"type", "nope"}}));

        map::MapDefinition m;
        m.id = 1;
        m.width = 6;
        m.height = 6;
        m.cells.resize(36);
        m.cells[static_cast<size_t>(1 * 6 + 2)].attribute = map::tile_attr::Blocked{};
        m.cells[static_cast<size_t>(2 * 6 + 2)].attribute = map::tile_attr::Blocked{};
        auto path = ScriptTileQueries::findPath(m, 0, 1, 4, 1, 100, [&](const spatial::TileCoord&, const spatial::TileCoord& to, spatial::Direction) {
            const auto* c = m.getCell(to);
            return c && !c->attribute.is<map::tile_attr::Blocked>();
        });
        MORGANA_CHECK(path.has_value());
        MORGANA_CHECK_EQ(path->back(), (spatial::TileCoord{4, 1}));

        auto opaque = [&](int x, int y) {
            const auto* c = m.getCell(x, y);
            return c && c->attribute.is<map::tile_attr::Blocked>();
        };
        MORGANA_CHECK(!ScriptTileQueries::lineOfSight(m, 0, 1, 4, 1, opaque));
        MORGANA_CHECK(!ScriptTileQueries::lineOfSight(m, 4, 1, 0, 1, opaque));
        MORGANA_CHECK(ScriptTileQueries::lineOfSight(m, 0, 4, 5, 4, opaque));
    });

    morgana::test::runTest(ctx, "ScriptCapability, ScriptEffect/SimInput/ReplayLog JSON round-trip, and ScriptContentTree", [] {
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::DamagePlayer{"p1", 5}), "damage");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::HealNpc{1, "n1", 3}), "heal");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::GiveGift{"p1", 2, 3}), "inventory");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::EnterHome{"p1", "p2"}), "teleport");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::StunNpc{1, "n1", 10}), "status");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::OpenWindow{"p1", ScriptWindow{}}), "message");
        effect::SetTileHighlights th; th.characterId = "p1"; th.mapId = 1;
        effect::SpawnBulletPattern bp; bp.mapId = 1;
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(th), "visual");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(bp), "projectile");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::SetRunSeed{"p1", 7}), "progression");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::ConsumeVital{"p1", "mp", 4}), "vital");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::SetTileAttribute{1, 2, 3, map::tile_attr::Blocked{}}), "tiles");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::RunEventCommands{"p1", {}}), "events");
        MORGANA_CHECK_EQ(ScriptCapability::requiredCapability(effect::PhysicsImpulse{"p:1", 2.0f, -3.0f}), "state");

        ScriptEffect eff = effect::ScheduleOnce{"s1", 123456, "Raid", {60, 10}, {{"k", "v"}}};
        const auto effJson = schema::toJson(eff);
        const auto effBack = schema::fromJson<ScriptEffect>(effJson);
        MORGANA_CHECK(effBack == eff);

        ReplayLog log;
        log.seed = 999;
        log.contentFingerprint = "abc123";
        log.inputs.push_back(input::Tick{50});
        log.inputs.push_back(input::Move{"p1", spatial::Direction::RIGHT, spatial::MovementMode::SUB_TILE, 1.5f, -0.5f});
        log.inputs.push_back(input::ExecuteScriptEffect{eff});
        log.inputs.push_back(input::UnitOrder{"p1", {"u1", "u2"}, "attack", 3, 4, "n1"});
        log.checkpoints.push_back(ReplayCheckpoint{10, "deadbeef"});
        const auto logJson = schema::toJson(log);
        const auto logBack = schema::fromJson<ReplayLog>(logJson);
        MORGANA_CHECK(logBack == log);

        const auto tree = ScriptContentTree::of(effect::DamagePlayer{"p1", 5, "hp", std::nullopt});
        MORGANA_CHECK(tree.contains("targetId"));
        MORGANA_CHECK(!tree.contains("sourceId"));

        const sim::KinematicBody kb{1.0f, -2.0f, 3.0f, false, false, 4, 2, 1, 0, 1.0f, 0.0f, 3};
        MORGANA_CHECK(schema::fromJson<sim::KinematicBody>(schema::toJson(kb)) == kb);
    });

    morgana::test::runTest(ctx, "ScriptRegistry normalization, plugin replacement flag, and NoOpScriptRuntime", [] {
        ScriptRegistry reg;
        DummyWorldView world;

        reg.registerCommand(ScriptCommandDefinition{"HealMe", "heals", 0, [](const ScriptPlayerSnapshot&, const std::vector<std::string>&, ScriptWorldView&) {
            return ScriptCommandResult{true, "ok", {}};
        }});
        MORGANA_CHECK(reg.getCommand("healme") != nullptr);
        MORGANA_CHECK(reg.getCommand("HEALME") != nullptr);

        reg.registerAction("DashStrike", [](std::string_view, const std::map<std::string, std::string>&, ScriptWorldView&) {
            return std::vector<ScriptEffect>{effect::ResetMap{1}};
        });
        MORGANA_CHECK(reg.hasAction("dashstrike"));
        MORGANA_CHECK_EQ(reg.executeAction("p1", "DASHSTRIKE", {}, world)->size(), 1u);

        MORGANA_CHECK(!reg.hasReplacements());
        reg.registerPlugin(ScriptPluginManifest{"modA", "a", "Mod A", "1.0", "", {"parties"}, {"arena"}});
        MORGANA_CHECK(reg.hasReplacements());
        reg.registerPlugin(ScriptPluginManifest{"modA", "a", "Mod A v2", "2.0", "", {}, {}});
        MORGANA_CHECK(!reg.hasReplacements());
        MORGANA_CHECK_EQ(reg.pluginOf("modA")->version, "2.0");

        NoOpScriptRuntime rt;
        MORGANA_CHECK(std::holds_alternative<ScriptCompileSuccess>(rt.loadModule("m1", "return 1", world)));
        MORGANA_CHECK(rt.hasModule("m1"));
        rt.reset();
        MORGANA_CHECK(!rt.hasModule("m1"));
    });
}
