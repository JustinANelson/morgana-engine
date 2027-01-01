#include "test_harness.hpp"

#include "morgana/domain/sim/RandomSource.hpp"
#include "morgana/domain/spatial/GridPathfinder.hpp"
#include "morgana/domain/spatial/GridProjection.hpp"
#include "morgana/domain/spatial/GridVisibility.hpp"
#include "morgana/domain/spatial/SpatialTypes.hpp"

#include <set>

using namespace morgana::domain::sim;
using namespace morgana::domain::spatial;

void runSpatialTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "seeded_rng_determinism_and_zero_seed", []() {
        SeededRandomSource a(42);
        SeededRandomSource b(42);
        for (int i = 0; i < 20; ++i) {
            MORGANA_CHECK_EQ(a.nextInt(1000), b.nextInt(1000));
        }
        MORGANA_CHECK_EQ(a.stateFingerprint(), b.stateFingerprint());

        SeededRandomSource zeroSeed(0);
        MORGANA_CHECK_EQ(static_cast<uint64_t>(zeroSeed.stateFingerprint()), SeededRandomSource::kZeroFallbackSeed);
        MORGANA_CHECK(!zeroSeed.rollBasisPoints(0));
        MORGANA_CHECK(zeroSeed.rollBasisPoints(10'000));
        MORGANA_CHECK(!zeroSeed.rollPerMillion(0));
        MORGANA_CHECK(zeroSeed.rollPerMillion(1'000'000));
        MORGANA_CHECK_EQ(zeroSeed.nextIntInclusive(7, 7), 7);
        MORGANA_CHECK_THROWS(std::invalid_argument, zeroSeed.nextInt(0));
    });

    morgana::test::runTest(ctx, "direction_and_world_position_helpers", []() {
        MORGANA_CHECK_EQ(directionOpposite(Direction::UP_LEFT), Direction::DOWN_RIGHT);
        MORGANA_CHECK_EQ(directionPrimaryCardinal(Direction::DOWN_RIGHT), Direction::DOWN);
        MORGANA_CHECK(directionIsDiagonal(Direction::UP_RIGHT));
        MORGANA_CHECK(!directionIsDiagonal(Direction::LEFT));

        const TileCoord a{2, 3};
        const TileCoord b = a.step(Direction::RIGHT, 2).step(Direction::DOWN, 3);
        MORGANA_CHECK_EQ(a.manhattanDistanceTo(b), 5);
        MORGANA_CHECK_EQ(a.chebyshevDistanceTo(b), 3);

        const WorldPosition p = WorldPosition::fromTile(1, 4, 5, Direction::UP, 32, 1);
        MORGANA_CHECK_EQ(p.pixelX, 128.0f);
        MORGANA_CHECK_EQ(p.pixelY, 160.0f);
        MORGANA_CHECK_EQ(p.zLevel, 1);
        const WorldPosition moved = p.withPixels(100.0f, 64.0f, 32, Direction::RIGHT);
        MORGANA_CHECK_EQ(moved.tileX, 3);
        MORGANA_CHECK_EQ(moved.tileY, 2);
    });

    morgana::test::runTest(ctx, "grid_projection_roundtrip_and_hex_distance", []() {
        for (MapProjection proj : {MapProjection::ORTHOGONAL, MapProjection::ISOMETRIC, MapProjection::HEX}) {
            const auto [wx, wy] = GridProjection::tileToProjected(3.0f, 4.0f, 32.0f, proj);
            const TileCoord back = GridProjection::projectedToTile(wx, wy, 32.0f, proj);
            MORGANA_CHECK_EQ(back, (TileCoord{3, 4}));
        }
        MORGANA_CHECK_EQ(GridProjection::hexDistance({0, 0}, {0, 0}), 0);
        MORGANA_CHECK_EQ(GridProjection::hexDistance({2, 2}, {2, 3}), 1);
        MORGANA_CHECK_EQ(GridProjection::hexDistance({2, 2}, {3, 3}), 2);
        const auto hn = GridProjection::hexNeighbors({2, 2});
        MORGANA_CHECK_EQ(hn.size(), size_t(6));
        for (const auto& nb : hn) {
            MORGANA_CHECK_EQ(GridProjection::hexDistance({2, 2}, nb), 1);
        }
    });

    morgana::test::runTest(ctx, "grid_visibility_raycast_los_fov_cone", []() {
        auto isOpaque = [](int x, int y) { return x == 3 && y >= 1 && y <= 5; };
        const auto hit = GridVisibility::raycast(8, 8, 1, 3, 6, 3, 32, isOpaque);
        MORGANA_CHECK(hit.hit);
        MORGANA_CHECK_EQ(hit.tileX, 3);
        MORGANA_CHECK_EQ(hit.lastOpenX, 2);
        MORGANA_CHECK(!GridVisibility::hasLineOfSight(8, 8, 1, 3, 6, 3, isOpaque));
        MORGANA_CHECK(!GridVisibility::hasLineOfSight(8, 8, 6, 3, 1, 3, isOpaque));
        MORGANA_CHECK(GridVisibility::hasLineOfSight(8, 8, 1, 0, 6, 0, isOpaque));

        const auto full = GridVisibility::visibleTiles(8, 8, 1, 3, 4, isOpaque);
        bool sawBehindWall = false;
        for (const auto& t : full) {
            if (t.x == 5 && t.y == 3) sawBehindWall = true;
        }
        MORGANA_CHECK(!sawBehindWall);
        MORGANA_CHECK(!GridVisibility::inVisionCone(-2, 0, Direction::RIGHT, 45));
        MORGANA_CHECK(GridVisibility::inVisionCone(2, 1, Direction::RIGHT, 45));
    });

    morgana::test::runTest(ctx, "grid_pathfinder_astar_reachable_and_flow_field", []() {
        std::set<TileCoord> walls = {{2, 0}, {2, 1}, {2, 2}, {2, 3}};
        auto canStep = [&](TileCoord, TileCoord to, Direction) { return !walls.contains(to); };
        const auto res = GridPathfinder::findPath(6, 6, {0, 1}, {4, 1}, 256, false, 0, canStep);
        MORGANA_CHECK(res.reachedGoal);
        MORGANA_CHECK_EQ(res.path.front(), (TileCoord{0, 1}));
        MORGANA_CHECK_EQ(res.path.back(), (TileCoord{4, 1}));

        // Diagonal corner blocking: cannot cut diagonally past walls at (1,0) and (0,1).
        std::set<TileCoord> cornerWalls = {{1, 0}, {0, 1}};
        auto diagRes = GridPathfinder::findPath(
            4, 4, {0, 0}, {1, 1}, 256, true, 0,
            [&](TileCoord, TileCoord to, Direction) { return !cornerWalls.contains(to); });
        MORGANA_CHECK(!diagRes.reachedGoal);

        // Weighted reachable tiles.
        auto reach = GridPathfinder::reachableTiles(
            5, 5, {0, 0}, 3, MapProjection::ORTHOGONAL, false, canStep,
            [](TileCoord t) { return t.y == 0 && t.x > 0 ? 2 : 1; });
        MORGANA_CHECK(!reach.empty());
        MORGANA_CHECK_EQ(reach.front().first, (TileCoord{0, 0}));
        MORGANA_CHECK_EQ(reach.front().second, 0);

        // Flow field respecting one-way wall: only allow stepping RIGHT across x=1->2.
        auto ff = GridPathfinder::buildFlowField(
            1, 4, 3, {{3, 1}}, 16,
            [](TileCoord from, TileCoord to, Direction dir) {
                return !(from.x == 2 && to.x == 1 && dir == Direction::LEFT);
            });
        MORGANA_CHECK_EQ(ff.distanceFrom({3, 1}), 0);
        MORGANA_CHECK(ff.distanceFrom({0, 1}) > 0);
        MORGANA_CHECK(ff.stepFrom({0, 1}).has_value());
    });
}
