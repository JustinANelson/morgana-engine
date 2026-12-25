#include "core_tests_decls.hpp"

void testTickRateSupport() {
    // Default, valid (20, 30, 60), and invalid fallback parsing in parseGameMetadata.
    const auto defMeta = world::parseGameMetadata(nlohmann::json::object());
    assert(defMeta.tickRateHz == 20);

    const auto m20 = world::parseGameMetadata(nlohmann::json{{"simulation", {{"tickRateHz", 20}}}});
    assert(m20.tickRateHz == 20);

    const auto m30 = world::parseGameMetadata(nlohmann::json{{"simulation", {{"tickRateHz", 30}}}});
    assert(m30.tickRateHz == 30);

    const auto m60 = world::parseGameMetadata(nlohmann::json{{"simulation", {{"tickRateHz", 60}}}});
    assert(m60.tickRateHz == 60);

    const auto mBad = world::parseGameMetadata(nlohmann::json{{"simulation", {{"tickRateHz", 45}}}});
    assert(mBad.tickRateHz == 20);

    // WorldState::stepInterpolation scales free-projectile motion by tickRateHz.
    state::WorldState ws20;
    ws20.tickRateHz = 20;
    ws20.projectiles["p1"] = protocol::MapProjectile{"p1", 0, 0, 1, protocol::Direction::RIGHT, true, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f};
    ws20.stepInterpolation(1.0f);
    assert(std::abs(ws20.projectiles["p1"].px - 40.0f) < 0.01f);

    state::WorldState ws60;
    ws60.tickRateHz = 60;
    ws60.projectiles["p1"] = protocol::MapProjectile{"p1", 0, 0, 1, protocol::Direction::RIGHT, true, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f};
    ws60.stepInterpolation(1.0f);
    assert(std::abs(ws60.projectiles["p1"].px - 120.0f) < 0.01f);
}
