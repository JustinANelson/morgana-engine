#include "core_tests_decls.hpp"
#include "render/LightShadow2D.hpp"

void testLightingAndShadows() {
    // parseGameMetadata defaults and clamps lighting fields.
    const auto defMeta = world::parseGameMetadata(nlohmann::json::object());
    assert(!defMeta.lighting.dynamicShadows);
    assert(std::abs(defMeta.lighting.shadowSoftness - 0.35f) < 0.01f);
    assert(std::abs(defMeta.lighting.bloomIntensity - 0.0f) < 0.01f);
    assert(!defMeta.lighting.waterReflections);
    assert(!defMeta.lighting.gpuPreferred);

    const auto lit = world::parseGameMetadata(nlohmann::json{
        {"lighting", {
            {"dynamicShadows", true},
            {"shadowSoftness", 2.0},
            {"bloomIntensity", -0.5},
            {"waterReflections", true},
            {"gpuPreferred", true}
        }}
    });
    assert(lit.lighting.dynamicShadows);
    assert(std::abs(lit.lighting.shadowSoftness - 1.0f) < 0.01f);
    assert(std::abs(lit.lighting.bloomIntensity - 0.0f) < 0.01f);
    assert(lit.lighting.waterReflections);
    assert(lit.lighting.gpuPreferred);

    // Open room: all rays reach full radius.
    const auto openFan = render::castLightFan(160.0f, 160.0f, 96.0f, 32.0f, 12, 12, [](int, int) { return false; }, 64);
    assert(openFan.rim.size() == 64);
    for (const auto& pt : openFan.rim) {
        assert(std::abs(pt.normDist - 1.0f) < 0.01f);
    }

    // Wall directly east at tile (6, 5) clips ray index 0 (+X) while ray index 32 (-X) stays unclipped.
    const auto wallAt6_5 = [](int tx, int ty) { return tx == 6 && ty == 5; };
    const auto clippedA = render::castLightFan(5.5f * 32.0f, 5.5f * 32.0f, 128.0f, 32.0f, 12, 12, wallAt6_5, 64);
    const auto clippedB = render::castLightFan(5.5f * 32.0f, 5.5f * 32.0f, 128.0f, 32.0f, 12, 12, wallAt6_5, 64);
    assert(clippedA.rim[0].normDist < 0.35f);
    assert(std::abs(clippedA.rim[32].normDist - 1.0f) < 0.01f);
    // Deterministic across runs.
    for (std::size_t i = 0; i < clippedA.rim.size(); ++i) {
        assert(std::abs(clippedA.rim[i].wx - clippedB.rim[i].wx) < 0.001f);
        assert(std::abs(clippedA.rim[i].wy - clippedB.rim[i].wy) < 0.001f);
    }
}
