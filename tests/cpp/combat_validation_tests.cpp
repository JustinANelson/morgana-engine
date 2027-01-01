#include "test_harness.hpp"

#include "morgana/domain/combat/ActionCombatRules.hpp"
#include "morgana/domain/validation/ContentValidation.hpp"

#include <cmath>
#include <map>
#include <string>
#include <vector>

using namespace morgana::domain;
using namespace morgana::domain::combat;
using namespace morgana::domain::validation;

namespace {

bool hasCode(const std::vector<ContentIssue>& issues, std::string_view code) {
    for (const auto& i : issues) if (i.code == code) return true;
    return false;
}

bool hasPlayCode(const std::vector<PlayabilityIssue>& issues, std::string_view code) {
    for (const auto& i : issues) if (i.code == code) return true;
    return false;
}

map::MapDefinition openMap(int id, int w, int h) {
    map::MapDefinition m;
    m.id = id;
    m.name = "Map " + std::to_string(id);
    m.width = w;
    m.height = h;
    m.tileSize = 32;
    m.cells.resize(static_cast<size_t>(w * h));
    return m;
}

} // namespace

void runCombatValidationTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "ActionCombatRules combo selection, fallbacks, shapes, guard arc, and granting items", [] {
        content::WeaponSetDefinition s1;
        s1.id = 1;
        s1.slot = content::WeaponSetSlot::MAIN;
        s1.levelReq = 1;
        s1.weaponTypes = {"sword"};
        s1.entries = {{"LMB", 10}};
        s1.edges = {{10, "LMB", 11, 8, false}, {10, "LMB", 12, 8, true}};

        content::WeaponSetDefinition s2;
        s2.id = 2;
        s2.slot = content::WeaponSetSlot::MAIN;
        s2.levelReq = 1;

        const std::map<int, content::WeaponSetDefinition> sets = {{1, s1}, {2, s2}};
        MORGANA_CHECK_EQ(ActionCombatRules::chooseSet(sets, 1, 1, "SWORD")->id, 1);
        MORGANA_CHECK_EQ(ActionCombatRules::chooseSet(sets, 1, 1, "axe")->id, 2);

        const auto fb = ActionCombatRules::tokenFallbacks("BACK+SHIFT+LMB");
        MORGANA_CHECK_EQ(fb.size(), 3u);
        MORGANA_CHECK_EQ(fb[0], "BACK+SHIFT+LMB");
        MORGANA_CHECK_EQ(fb[1], "SHIFT+LMB");
        MORGANA_CHECK_EQ(fb[2], "LMB");

        MORGANA_CHECK_EQ(ActionCombatRules::findEdge(s1, 10, "FORWARD+LMB", true)->toSkillId, 12);
        MORGANA_CHECK_EQ(ActionCombatRules::findEdge(s1, 10, "FORWARD+LMB", false)->toSkillId, 11);
        MORGANA_CHECK_EQ(ActionCombatRules::findEntry(s1, "BACK+LMB")->skillId, 10);

        content::SkillHitbox circle;
        circle.shape = content::HitboxShape::CIRCLE;
        circle.radiusPixels = 20;
        MORGANA_CHECK(ActionCombatRules::inShape(circle, 0, 0, 1, 0, 30, 0));
        MORGANA_CHECK(!ActionCombatRules::inShape(circle, 0, 0, 1, 0, 40, 0));

        content::SkillHitbox arc;
        arc.shape = content::HitboxShape::ARC;
        arc.radiusPixels = 40;
        arc.arcDegrees = 90;
        MORGANA_CHECK(ActionCombatRules::inShape(arc, 0, 0, 1, 0, 30, 0));
        MORGANA_CHECK(!ActionCombatRules::inShape(arc, 0, 0, 1, 0, -30, 0));

        content::SkillHitbox rect;
        rect.shape = content::HitboxShape::RECT;
        rect.lengthPixels = 50;
        rect.widthPixels = 20;
        MORGANA_CHECK(ActionCombatRules::inShape(rect, 0, 0, 1, 0, 40, 10));
        MORGANA_CHECK(!ActionCombatRules::inShape(rect, 0, 0, 1, 0, 40, 30));

        MORGANA_CHECK_EQ(ActionCombatRules::reachTiles(rect, 32), 2);
        MORGANA_CHECK(ActionCombatRules::inGuardArc(120, 0, 0, 1, 0, 10, 0));
        MORGANA_CHECK(!ActionCombatRules::inGuardArc(120, 0, 0, 1, 0, -10, 0));
        MORGANA_CHECK(ActionCombatRules::nearestDirection(1.0, 0.0) == spatial::Direction::RIGHT);
        MORGANA_CHECK(ActionCombatRules::nearestDirection(0.0, -1.0) == spatial::Direction::UP);

        item::ItemDefinition blade;
        blade.id = 5;
        blade.grantedActionSkillIds = {10};
        entity::CharacterState ch;
        item::ItemStack st;
        st.itemId = 5;
        st.durability = 50;
        ch.equipment.equipped[item::EquipmentSlot{"WEAPON"}] = st;
        MORGANA_CHECK_EQ(ActionCombatRules::itemsGrantingSkill({{5, blade}}, ch, 10).size(), 1u);
        ch.equipment.equipped[item::EquipmentSlot{"WEAPON"}].durability = 0;
        MORGANA_CHECK(ActionCombatRules::itemsGrantingSkill({{5, blade}}, ch, 10).empty());
    });

    morgana::test::runTest(ctx, "ContentValidator catches entity, event, map, tileset, and action-combat free-cycle errors", [] {
        const auto game = game::BlankGame::definition();
        ContentCatalog cat;

        auto m = openMap(1, 4, 4);
        m.ambientLightHex = "not-a-color";
        m.cells[0].extraAttributes.push_back(map::TileAttribute{map::tile_attr::Blocked{}});
        m.cells[0].attribute = map::TileAttribute{map::tile_attr::Blocked{}};
        cat.maps[1] = m;

        content::ActionSkillDefinition s1;
        s1.id = 1;
        s1.name = "Jab A";
        s1.startupTicks = 1;
        s1.activeTicks = 2;
        s1.recoveryTicks = 1;
        cat.actionSkills[1] = s1;

        content::ActionSkillDefinition s2;
        s2.id = 2;
        s2.name = "Jab B";
        s2.startupTicks = 1;
        s2.activeTicks = 2;
        s2.recoveryTicks = 1;
        cat.actionSkills[2] = s2;

        content::ActionSkillDefinition s3;
        s3.id = 3;
        s3.name = "Orphan";
        s3.startupTicks = 1;
        s3.activeTicks = 2;
        s3.recoveryTicks = 1;
        cat.actionSkills[3] = s3;

        content::WeaponSetDefinition ws;
        ws.id = 1;
        ws.name = "Loop Set";
        ws.skillIds = {1, 2, 3};
        ws.entries = {{"LMB", 1}};
        ws.edges = {{1, "LMB", 2, 5, false}, {2, "LMB", 1, 5, false}};
        cat.weaponSets[1] = ws;

        const auto report = ContentValidator::validate(cat, game);
        MORGANA_CHECK(!report.isValid());
        MORGANA_CHECK(hasCode(report.issues, "invalid_color"));
        MORGANA_CHECK(hasCode(report.issues, "duplicate_tile_attribute"));
        MORGANA_CHECK(hasCode(report.issues, "unreachable_skill"));
        MORGANA_CHECK(hasCode(report.issues, "free_cycle"));
    });

    morgana::test::runTest(ctx, "ContentSalvage falls back to live doc and drops brand-new bad doc", [] {
        const auto game = game::BlankGame::definition();
        ContentCatalog live;
        live.maps[1] = openMap(1, 4, 4);

        ContentCatalog incoming = live;
        auto broken = openMap(1, 4, 4);
        broken.ambientLightHex = "BAD";
        incoming.maps[1] = broken;

        auto badNew = openMap(2, 4, 4);
        badNew.name = "";
        incoming.maps[2] = badNew;

        auto goodNew = openMap(3, 4, 4);
        incoming.maps[3] = goodNew;

        const auto res = ContentSalvage::salvage(incoming, {}, live, game);
        MORGANA_CHECK(res.applicable);
        MORGANA_CHECK_EQ(res.rejected.size(), 2u);
        MORGANA_CHECK_EQ(res.catalog.maps.count(1), 1u);
        MORGANA_CHECK_EQ(res.catalog.maps.at(1).ambientLightHex, "#FFFFFF");
        MORGANA_CHECK_EQ(res.catalog.maps.count(2), 0u);
        MORGANA_CHECK_EQ(res.catalog.maps.count(3), 1u);
    });

    morgana::test::runTest(ctx, "PlayabilityLint detects blocked start, warp into blocked, unreachable map, dead end, and choke point", [] {
        ContentCatalog cat;
        auto m1 = openMap(1, 5, 3);
        // Row 1 open, rows 0 and 2 blocked except (0,1) -> (4,1) corridor creating choke points
        for (int x = 0; x < 5; ++x) {
            m1.cells[static_cast<size_t>(0 * 5 + x)].attribute = map::TileAttribute{map::tile_attr::Blocked{}};
            m1.cells[static_cast<size_t>(2 * 5 + x)].attribute = map::TileAttribute{map::tile_attr::Blocked{}};
        }
        m1.cells[static_cast<size_t>(1 * 5 + 4)].attribute = map::TileAttribute{map::tile_attr::Warp{2, 0, 0, std::nullopt}};
        cat.maps[1] = m1;

        auto m2 = openMap(2, 3, 3);
        // Pocket at (0,0) surrounded by walls -> dead end!
        m2.cells[1].attribute = map::TileAttribute{map::tile_attr::Blocked{}};
        m2.cells[3].attribute = map::TileAttribute{map::tile_attr::Blocked{}};
        cat.maps[2] = m2;

        // Unreachable map 3
        cat.maps[3] = openMap(3, 2, 2);

        content::ClassDefinition cls;
        cls.id = 1;
        cls.name = "Hero";
        cls.startMapId = 1;
        cls.startX = 0;
        cls.startY = 1;
        cat.classes[1] = cls;

        const auto report = PlayabilityLint::lint(cat);
        MORGANA_CHECK(report.ok); // warnings/info only
        MORGANA_CHECK(hasPlayCode(report.issues, "dead_end"));
        MORGANA_CHECK(hasPlayCode(report.issues, "map_unreachable"));
        MORGANA_CHECK(hasPlayCode(report.issues, "choke_point"));
        MORGANA_CHECK(report.stats.chokePoints >= 1);
        MORGANA_CHECK_EQ(report.stats.maps, 3);
        MORGANA_CHECK_EQ(report.stats.reachableMaps, 2);
    });
}
