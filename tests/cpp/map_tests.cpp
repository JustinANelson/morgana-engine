#include "test_harness.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/domain/map/MapDefinition.hpp"
#include "morgana/domain/map/MapExtras.hpp"
#include "morgana/domain/map/MapPatch.hpp"
#include "morgana/domain/map/MapSummary.hpp"
#include "morgana/domain/map/QuestGuides.hpp"
#include "morgana/domain/map/TileModels.hpp"
#include "morgana/domain/map/TilesetAndAutotile.hpp"
#include "morgana/domain/map/WorldLayoutAndTownGates.hpp"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace {

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::domain::map;
using namespace morgana::domain::schema;

MapDefinition makeMap(int id, int w, int h, const std::string& name = "Test") {
    MapDefinition m;
    m.id = id;
    m.name = name;
    m.width = w;
    m.height = h;
    m.cells.assign(static_cast<size_t>(w * h), MapCell{});
    return m;
}

void testTileTransformAndAnimation() {
    for (int bits = 0; bits < 8; ++bits) {
        const int64_t gid = ((bits & 4) ? TileTransform::kTiledFlipH : 0LL) |
                            ((bits & 2) ? TileTransform::kTiledFlipV : 0LL) |
                            ((bits & 1) ? TileTransform::kTiledFlipD : 0LL);
        const auto s = TileTransform::fromTiledFlags(gid);
        TilePlacement p;
        p.flipX = s.flipX;
        p.rotation = s.rotation;
        MORGANA_CHECK_EQ(TileTransform::fromTiledFlags(TileTransform::tiledFlags(p)).flipX, s.flipX);
        MORGANA_CHECK_EQ(TileTransform::fromTiledFlags(TileTransform::tiledFlags(p)).rotation, s.rotation);
    }

    TilePlacement bothFlips;
    bothFlips.flipX = true;
    bothFlips.flipY = true;
    auto norm = TileTransform::normalized(bothFlips);
    MORGANA_CHECK(!norm.flipX);
    MORGANA_CHECK(!norm.flipY);
    MORGANA_CHECK_EQ(norm.rotation, 180);

    TilePlacement anim;
    anim.srcTileX = 2;
    anim.srcTileY = 3;
    anim.animationFrames = 4;
    anim.animationSpeedMs = 100;
    anim.animationFrameStep = 2;
    MORGANA_CHECK(TileAnimation::isAnimated(anim));
    MORGANA_CHECK_EQ(TileAnimation::frameAt(anim, 250), 2);
    MORGANA_CHECK_EQ(TileAnimation::frameAt(anim, -50), 3);
    MORGANA_CHECK_EQ(TileAnimation::sourceAt(anim, 250).first, 6);
    MORGANA_CHECK_EQ(TileAnimation::lastFrameColumn(anim), 8);
}

void testTileAttributeSchemaAndBlankMap() {
    TileAttribute warp = tile_attr::Warp{2, 4, 5, spatial::Direction::RIGHT};
    auto back = fromCbor<TileAttribute>(toCbor(warp));
    MORGANA_CHECK(back == warp);
    MORGANA_CHECK_EQ(std::string(back.typeName()), "warp");
    MORGANA_CHECK_THROWS(std::runtime_error, fromJson<TileAttribute>(json{{"_type", "unknown_attr"}}));

    const json schemaDoc = emitJsonSchema<MapDefinition>("MapDefinition");
    MORGANA_CHECK_EQ(schemaDoc["$defs"]["com.morgana.domain.map.TileAttribute"]["oneOf"].size(), size_t(21));

    const std::filesystem::path root = MORGANA_REPO_ROOT;
    std::ifstream ifs(root / "games/blank/data/maps/map_001.json");
    MORGANA_CHECK(ifs.good());
    json j;
    ifs >> j;
    auto map = fromJson<MapDefinition>(j);
    map.validate();
    MORGANA_CHECK_EQ(map.id, 1);
    auto round = fromJson<MapDefinition>(toJson(map));
    MORGANA_CHECK(round == map);
}

void testTraversalAndInstanceScaling() {
    auto m = makeMap(1, 10, 10);
    m.cells[static_cast<size_t>(m.cellIndex(2, 2))].attribute = tile_attr::Blocked{};
    m.cells[static_cast<size_t>(m.cellIndex(3, 2))].attribute = tile_attr::DirectionalBlock{false, false, true, false};
    m.cells[static_cast<size_t>(m.cellIndex(4, 2))].attribute = tile_attr::NpcAvoid{};
    m.cells[static_cast<size_t>(m.cellIndex(5, 2))].attribute = tile_attr::KeyDoor{99, false, 100};
    m.cells[static_cast<size_t>(m.cellIndex(6, 2))].attribute = tile_attr::ZBlock{0};

    MORGANA_CHECK(!m.canTraverse({1, 2}, {2, 2}, spatial::Direction::RIGHT));
    MORGANA_CHECK(!m.canTraverse({2, 2}, {3, 2}, spatial::Direction::RIGHT));
    MORGANA_CHECK(m.canTraverse({4, 1}, {4, 2}, spatial::Direction::DOWN, false));
    MORGANA_CHECK(!m.canTraverse({4, 1}, {4, 2}, spatial::Direction::DOWN, true));
    MORGANA_CHECK(!m.canTraverse({5, 1}, {5, 2}, spatial::Direction::DOWN, false, {}));
    MORGANA_CHECK(m.canTraverse({5, 1}, {5, 2}, spatial::Direction::DOWN, false, {{5, 2}}));
    MORGANA_CHECK(!m.canTraverse({6, 1}, {6, 2}, spatial::Direction::DOWN, false, {}, {}, 0, true));
    MORGANA_CHECK(m.canTraverse({6, 1}, {6, 2}, spatial::Direction::DOWN, false, {}, {}, 1, true));
    MORGANA_CHECK(m.supportsZLevel({6, 2}, 1));

    InstanceScaling sc;
    sc.levelFollowsMembers = true;
    sc.percentPerDepth = 10;
    sc.tiers = {{"Normal", 100, 100, 100, 100, 1}, {"Heroic", 150, 130, 125, 140, 10}};
    MORGANA_CHECK_EQ(sc.tierFor(1, 5), 0);
    MORGANA_CHECK_EQ(sc.tierFor(1, 12), 1);
    auto ns = sc.scaleFor(3, 12, 10, 1, 2);
    MORGANA_CHECK_EQ(ns.hpPercent, 357);
    MORGANA_CHECK_EQ(ns.attackPercent, 192);
    MORGANA_CHECK_EQ(ns.dropRatePercent, 140);
}

void testTilesetsAutotilingWorldLayoutTownGates() {
    TilesetDefinition ts;
    ts.id = 1;
    ts.name = "Basic";
    TileProperties grass;
    grass.x = 0; grass.y = 0; grass.width = 4; grass.height = 4; grass.material = "grass";
    grass.tags = {"road"}; grass.moveCost = 3;
    ts.tiles.push_back(grass);
    AutotileDefinition card;
    card.name = "path";
    card.layout = AutotileLayout::CARDINAL_16;
    card.x = 0; card.y = 0; card.columns = 4; card.edgesJoin = false;
    ts.autotiles.push_back(card);
    MORGANA_CHECK(Autotiler::problems(card).empty());

    TilesetCatalog cat({ts});
    auto m = makeMap(1, 6, 6);
    m.cells[static_cast<size_t>(m.cellIndex(2, 2))].layers[MapLayer::GROUND] = TilePlacement{1, 0, 0};
    m.cells[static_cast<size_t>(m.cellIndex(3, 2))].layers[MapLayer::GROUND] = TilePlacement{1, 0, 0};
    MORGANA_CHECK_EQ(cat.moveCost(m.cells[static_cast<size_t>(m.cellIndex(2, 2))]), 3);
    MORGANA_CHECK_EQ(cat.moveCost(m.cells[static_cast<size_t>(m.cellIndex(2, 2))], {{"road", 2}}), 2);
    auto retiled = Autotiler::retileAll(m, cat);
    MORGANA_CHECK_EQ(retiled.getCell(2, 2)->layers.at(MapLayer::GROUND).srcTileX, 2);
    MORGANA_CHECK_EQ(retiled.getCell(3, 2)->layers.at(MapLayer::GROUND).srcTileX, 0);
    MORGANA_CHECK_EQ(retiled.getCell(3, 2)->layers.at(MapLayer::GROUND).srcTileY, 2);

    auto m1 = makeMap(1, 10, 10, "West"); m1.worldX = 0; m1.worldY = 0;
    auto m2 = makeMap(2, 10, 10, "East"); m2.worldX = 10; m2.worldY = 0;
    m2.cells[static_cast<size_t>(m2.cellIndex(0, 4))].attribute = tile_attr::Blocked{};
    WorldLayout wl({m1, m2});
    MORGANA_CHECK(wl.overlaps().empty());
    auto cx = wl.crossing(m1, 10, 2);
    MORGANA_CHECK(cx.has_value() && cx->map->id == 2 && cx->tileX == 0 && cx->tileY == 2);
    MORGANA_CHECK_EQ(wl.linksOf(m1).eastMapId, 2);
    MORGANA_CHECK_EQ(wl.mismatchedBorderTiles(m1, m2).size(), size_t(1));

    m1.neighbors.eastMapId = 2;
    auto m3 = makeMap(3, 10, 10, "Town");
    m2.neighbors.eastMapId = 3;
    std::map<int, MapDefinition> allMaps = {{1, m1}, {2, m2}, {3, m3}};
    auto nearest = TownGates::nearest(allMaps, 1, {{"Home", 3, 5, 5}});
    MORGANA_CHECK(nearest.has_value() && nearest->mapId == 3);
}

void testMapPatchSummaryAndQuestGuides() {
    auto m1 = makeMap(1, 12, 12, "Hub");
    auto m2 = makeMap(2, 12, 12, "Cave");
    m1.cells[static_cast<size_t>(m1.cellIndex(5, 5))].attribute = tile_attr::Blocked{};
    MapPatch patch;
    patch.description = "build cave link";
    patch.ops = {
        patch_op::CarvePath{1, {{4, 5}, {7, 5}}, 1, MapLayer::GROUND, TilePlacement{1, 1, 0}, true},
        patch_op::LinkWarps{1, 8, 5, 2, 2, 2, false, 0, 1},
        patch_op::PlaceNpc{1, 10, 3, 3, 100},
        patch_op::PutRegion{1, MapRegion{"plaza", "Plaza", 1, 1, 4, 4, {"safe"}, "", "", ""}},
    };
    const json pj = toJson(patch);
    MORGANA_CHECK(fromJson<MapPatch>(pj) == patch);
    MORGANA_CHECK_EQ(emitJsonSchema<MapPatch>("MapPatch")["$defs"]["com.morgana.domain.map.MapPatchOp"]["oneOf"].size(), size_t(11));

    std::map<int, MapDefinition> maps = {{1, m1}, {2, m2}};
    auto res = MapPatcher::apply(maps, patch);
    MORGANA_CHECK(res.ok());
    MORGANA_CHECK_EQ(res.changed.size(), size_t(2));
    MORGANA_CHECK(!res.changed.at(1).getCell(5, 5)->isBlocked());
    auto undone = MapPatcher::apply(res.changed, res.undo);
    MORGANA_CHECK(undone.ok());
    MORGANA_CHECK(undone.changed.at(1) == m1);

    MapSummaryCatalog scat;
    scat.maps = res.changed;
    auto summary = MapSummarizer::summarize(res.changed.at(1), scat, MapSummaryOptions{true});
    MORGANA_CHECK_EQ(summary.ascii.size(), size_t(12));
    MORGANA_CHECK(!summary.landmarks.empty());

    event::EventDefinition ev;
    ev.id = 1; ev.name = "Elder"; ev.mapId = 1; ev.tileX = 3; ev.tileY = 3;
    ev.pages[0].commands = {event::cmd::StartQuest{5}, event::cmd::CompleteQuest{5}};
    event::QuestDefinition qd;
    qd.id = 5; qd.name = "Find Cave"; qd.objectives = {{event::QuestObjectiveType::VISIT_MAP, 2, 1, "Enter Cave"}};
    content::NpcDefinition npc;
    npc.id = 10; npc.name = "Guide"; npc.eventId = 1;
    entity::CharacterState ch;
    ch.id = "c1"; ch.level = 1;
    auto markers = QuestGuides::computeNpcMarkers(ch, res.changed, {{10, npc}}, {{1, ev}}, {{5, qd}});
    MORGANA_CHECK_EQ(markers.at(10), "AVAILABLE");

    std::map<int, event::PlayerQuestState> active = {{5, {5, event::QuestStatus::IN_PROGRESS, {0}, 0}}};
    auto guides = QuestGuides::compute(res.changed, 1, 2, 5, active, {{5, qd}}, {{1, ev}}, {{10, npc}});
    MORGANA_CHECK_EQ(guides.size(), size_t(1));
    MORGANA_CHECK_EQ(guides[0].tileX, 8);
    MORGANA_CHECK_EQ(guides[0].tileY, 5);
}

} // namespace

void runMapTests(morgana::test::TestContext& ctx) {
    using morgana::test::runTest;
    runTest(ctx, "map/tile_transform_and_animation", testTileTransformAndAnimation);
    runTest(ctx, "map/tile_attribute_schema_and_blank_map", testTileAttributeSchemaAndBlankMap);
    runTest(ctx, "map/traversal_and_instance_scaling", testTraversalAndInstanceScaling);
    runTest(ctx, "map/tilesets_autotiling_world_layout_town_gates", testTilesetsAutotilingWorldLayoutTownGates);
    runTest(ctx, "map/patch_summary_and_quest_guides", testMapPatchSummaryAndQuestGuides);
}
