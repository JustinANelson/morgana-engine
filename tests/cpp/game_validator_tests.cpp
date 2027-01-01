#include "test_harness.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/game/GameDefinitionValidator.hpp"

#include <fstream>
#include <string>

using namespace morgana::domain;
using namespace morgana::domain::game;

namespace {

bool hasPointer(const std::vector<GameIssue>& issues, std::string_view ptr) {
    for (const auto& i : issues) {
        if (i.pointer == ptr) return true;
    }
    return false;
}

} // namespace

void runGameValidatorTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "validator accepts BlankGame and games/blank/game.json", [] {
        const auto blank = BlankGame::definition();
        const auto blankIssues = GameDefinitionValidator::validate(blank);
        MORGANA_CHECK(blankIssues.empty());
        const auto compiledBlank = CompiledGame::compile(blank);
        MORGANA_CHECK_EQ(compiledBlank.lifeVitalId(), "hp");

        const std::string path = std::string(MORGANA_REPO_ROOT) + "/games/blank/game.json";
        std::ifstream ifs(path);
        MORGANA_CHECK(ifs.is_open());
        nlohmann::json j;
        ifs >> j;
        const auto loaded = schema::fromJson<GameDefinition>(j);
        MORGANA_CHECK(GameDefinitionValidator::validate(loaded).empty());
    });

    morgana::test::runTest(ctx, "validator rejects header, combat, turns, swarm, simulation, physics, lighting, caps", [] {
        auto d = BlankGame::definition();
        d.schemaVersion = 99;
        d.engineApi = "99";
        d.id = "BadId";
        d.name = "";
        d.description = std::string(401, 'a');
        d.inventorySlots = 4;
        d.combat.module = "bogus";
        d.combat.defaultAttackSpeedTicks = 0;
        d.combat.pvpDamagePercent = 2000;
        d.combat.npcs.pathfindMaxNodes = 4;
        d.combat.npcs.threatSwitchPercent = 50;
        d.turns = TurnRulesDefinition{};
        d.turns->turnDurationTicks = 2;
        d.turns->phases = {"a", "a"};
        d.swarm = SwarmRulesDefinition{};
        d.swarm->maxEntitiesPerMap = 9000;
        d.simulation = SimulationDefinition{25};
        d.physics = PhysicsDefinition{};
        d.physics->gravityPxPerSec2 = 10.0f;
        d.lighting = LightingProfile{};
        d.lighting->bloomIntensity = 2.0f;
        d.capabilities = std::set<std::string>{"nonexistent_cap"};

        const auto issues = GameDefinitionValidator::validate(d);
        MORGANA_CHECK(hasPointer(issues, "/schemaVersion"));
        MORGANA_CHECK(hasPointer(issues, "/engineApi"));
        MORGANA_CHECK(hasPointer(issues, "/id"));
        MORGANA_CHECK(hasPointer(issues, "/name"));
        MORGANA_CHECK(hasPointer(issues, "/description"));
        MORGANA_CHECK(hasPointer(issues, "/inventorySlots"));
        MORGANA_CHECK(hasPointer(issues, "/combat/module"));
        MORGANA_CHECK(hasPointer(issues, "/combat/defaultAttackSpeedTicks"));
        MORGANA_CHECK(hasPointer(issues, "/combat/pvpDamagePercent"));
        MORGANA_CHECK(hasPointer(issues, "/combat/npcs/pathfindMaxNodes"));
        MORGANA_CHECK(hasPointer(issues, "/combat/npcs/threatSwitchPercent"));
        MORGANA_CHECK(hasPointer(issues, "/turns/turnDurationTicks"));
        MORGANA_CHECK(hasPointer(issues, "/turns/phases"));
        MORGANA_CHECK(hasPointer(issues, "/swarm/maxEntitiesPerMap"));
        MORGANA_CHECK(hasPointer(issues, "/simulation/tickRateHz"));
        MORGANA_CHECK(hasPointer(issues, "/physics/gravityPxPerSec2"));
        MORGANA_CHECK(hasPointer(issues, "/lighting/bloomIntensity"));
        MORGANA_CHECK(hasPointer(issues, "/capabilities"));
        MORGANA_CHECK_THROWS(GameDefinitionException, CompiledGame::compile(d));
    });

    morgana::test::runTest(ctx, "validator catches formula parse, unknown var, reserved step, and trial div-by-zero", [] {
        auto d = BlankGame::definition();
        d.combat.melee = "a.str +"; // parse error
        d.combat.ranged = "a.missing_attr + 1"; // unknown var
        d.combat.spell = "level = 5; level"; // reserved step name
        d.combat.critChanceBp = "100 / (a.agi - 1)"; // div by zero when a.agi == 1 (floor)
        d.vitals[0].role = std::nullopt; // no life vital
        d.progression.xpTable = {100, 200}; // both xpTable and xpExpr

        const auto issues = GameDefinitionValidator::validate(d);
        MORGANA_CHECK(hasPointer(issues, "/combat/melee"));
        MORGANA_CHECK(hasPointer(issues, "/combat/ranged"));
        MORGANA_CHECK(hasPointer(issues, "/combat/spell"));
        MORGANA_CHECK(hasPointer(issues, "/combat/critChanceBp"));
        MORGANA_CHECK(hasPointer(issues, "/vitals"));
        MORGANA_CHECK(hasPointer(issues, "/progression"));
    });

    morgana::test::runTest(ctx, "validator catches ui, hud, sprites, onboarding, farming, housing, loot, and systems", [] {
        auto d = BlankGame::definition();
        d.ui = UiProfile{};
        d.ui->skin = "neon";
        d.ui->ghostReturnButton = "missing_btn";

        HudDefinition hud;
        hud.hide.insert("menu_button");
        HudPanel mainPanel;
        mainPanel.id = "main";
        hud.panels.push_back(mainPanel);
        HudReadout badSrc;
        badSrc.id = "bad_src";
        badSrc.panel = "main";
        badSrc.source = "vital:missing";
        hud.readouts.push_back(badSrc);
        HudButton badAct;
        badAct.id = "bad_act";
        badAct.panel = "main";
        badAct.label = "Go";
        badAct.action = "nope:foo";
        hud.buttons.push_back(badAct);
        d.hud = hud;

        SpriteProfile sp;
        sp.cellWidth = 2;
        sp.directions = 6;
        d.sprites = sp;

        onboarding::OnboardingConfig ob;
        ob.tips.push_back(onboarding::TipDefinition{"custom_blank", onboarding::TipTrigger::WELCOME, "T", "", 0});
        d.onboarding = ob;

        FarmingDefinition farm;
        farm.soilKind = "missing_soil";
        d.farming = farm;

        HousingDefinition house;
        house.furnitureKinds.push_back("missing_chair");
        d.housing = house;

        WorldObjectsDefinition wo;
        WorldObjectKind k;
        k.id = "wall";
        k.maxHp = 0;
        wo.kinds.push_back(k);
        d.worldObjects = wo;

        item::LootRules loot;
        item::RarityDefinition rar;
        rar.id = "common";
        rar.name = "Common";
        rar.color = "#ffffff";
        rar.minItemLevel = 5;
        rar.affixesMax = 1;
        loot.rarities.push_back(rar);
        d.loot = loot;

        SkillTreeDefinition tree;
        SkillNodeDefinition n;
        n.id = "a";
        n.name = "A";
        n.requiresNodes.insert("a");
        tree.nodes.push_back(n);
        d.skillTree = tree;

        d.equipmentSlots = {EquipmentSlotDefinition{"SHIELD", "Shield"}};
        d.dualWield = DualWieldDefinition{true, {}, 50, 50};
        d.paragon = ParagonDefinition{true, "BadVar", 0, 0, 0, 0};

        const auto issues = GameDefinitionValidator::validate(d);
        MORGANA_CHECK(hasPointer(issues, "/ui/skin"));
        MORGANA_CHECK(hasPointer(issues, "/ui/ghostReturnButton"));
        MORGANA_CHECK(hasPointer(issues, "/hud/readouts/0/source"));
        MORGANA_CHECK(hasPointer(issues, "/hud/buttons/0/action"));
        MORGANA_CHECK(hasPointer(issues, "/hud/hide"));
        MORGANA_CHECK(hasPointer(issues, "/sprites/cellWidth"));
        MORGANA_CHECK(hasPointer(issues, "/sprites/directions"));
        MORGANA_CHECK(hasPointer(issues, "/onboarding/tips/0/text"));
        MORGANA_CHECK(hasPointer(issues, "/farming/soilKind"));
        MORGANA_CHECK(hasPointer(issues, "/housing/furnitureKinds/0"));
        MORGANA_CHECK(hasPointer(issues, "/worldObjects/kinds/0/maxHp"));
        MORGANA_CHECK(hasPointer(issues, "/loot/rarities/0/affixesMax"));
        MORGANA_CHECK(hasPointer(issues, "/loot/rarities"));
        MORGANA_CHECK(hasPointer(issues, "/skillTree/nodes/0/requires"));
        MORGANA_CHECK(hasPointer(issues, "/equipmentSlots"));
        MORGANA_CHECK(hasPointer(issues, "/paragon/variable"));
    });
}
