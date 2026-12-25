#include "core_tests_decls.hpp"
#include "protocol/ServerPacketParsers.hpp"
#include "state/ProjectileKinematics.hpp"

void testBulletPatterns() {
    // Default parseProjectile keeps backward-compatible values.
    const auto base = protocol::detail::parseProjectile(nlohmann::json{
        {"projectileId", "p1"}, {"free", true}, {"px", 10.0f}, {"py", 20.0f},
        {"vx", 4.0f}, {"vy", 0.0f}, {"remainingPixels", 100.0f}
    });
    assert(base.isFromPlayer);
    assert(base.accel == 0.0f);
    assert(base.turnRateRad == 0.0f);
    assert(base.waveAmp == 0.0f);
    assert(base.waveFreq == 0.0f);
    assert(base.ageTicks == 0.0f);
    assert(base.hitRadiusPx == 0.0f);

    // Non-default curved fields parse cleanly.
    const auto curved = protocol::detail::parseProjectile(nlohmann::json{
        {"projectileId", "b1"}, {"free", true}, {"isFromPlayer", false},
        {"px", 0.0f}, {"py", 0.0f}, {"vx", 5.0f}, {"vy", 0.0f},
        {"remainingPixels", 50.0f}, {"accel", 0.5f}, {"turnRateRad", 0.1f},
        {"waveAmp", 2.0f}, {"waveFreq", 0.4f}, {"ageTicks", 3}, {"hitRadiusPx", 12.0f}
    });
    assert(!curved.isFromPlayer);
    assert(std::abs(curved.accel - 0.5f) < 0.001f);
    assert(std::abs(curved.turnRateRad - 0.1f) < 0.001f);
    assert(std::abs(curved.waveAmp - 2.0f) < 0.001f);
    assert(std::abs(curved.waveFreq - 0.4f) < 0.001f);
    assert(std::abs(curved.ageTicks - 3.0f) < 0.001f);
    assert(std::abs(curved.hitRadiusPx - 12.0f) < 0.001f);

    // Straight shot advances linearly and expires when remainingPixels runs out.
    auto lin = base;
    assert(state::stepFreeProjectileLocal(lin, 0.1f, 20)); // 2 ticks -> +8 px
    assert(std::abs(lin.px - 18.0f) < 0.01f);
    assert(std::abs(lin.remainingPixels - 92.0f) < 0.01f);
    assert(!state::stepFreeProjectileLocal(lin, 2.0f, 20));

    // Accelerating + turning shot increases speed and rotates heading.
    protocol::MapProjectile arc;
    arc.free = true;
    arc.px = 0.0f;
    arc.py = 0.0f;
    arc.vx = 4.0f;
    arc.vy = 0.0f;
    arc.remainingPixels = 500.0f;
    arc.accel = 1.0f;
    arc.turnRateRad = 0.25f;
    assert(state::stepFreeProjectileLocal(arc, 0.1f, 20)); // 2 ticks
    assert(std::hypot(arc.vx, arc.vy) > 5.5f);
    assert(arc.vy > 1.0f);
    assert(std::abs(arc.ageTicks - 2.0f) < 0.01f);

    // Wave shot oscillates perpendicularly.
    protocol::MapProjectile wave;
    wave.free = true;
    wave.px = 0.0f;
    wave.py = 0.0f;
    wave.vx = 4.0f;
    wave.vy = 0.0f;
    wave.remainingPixels = 500.0f;
    wave.waveAmp = 3.0f;
    wave.waveFreq = 0.5f;
    assert(state::stepFreeProjectileLocal(wave, 0.05f, 20)); // 1 tick
    assert(std::abs(wave.py) > 1.0f);
}
