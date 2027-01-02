#include "test_harness.hpp"

#include "morgana/domain/combat/CombatModule.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"
#include "morgana/domain/sim/SimAuxModels.hpp"
#include "morgana/domain/sim/SimRules.hpp"
#include "morgana/domain/sim/SystemSeams.hpp"
#include "morgana/domain/sim/WorldEvents.hpp"

#include <cmath>
#include <string>
#include <vector>

using namespace morgana::domain;
using namespace morgana::domain::sim;

void runSimFoundationsTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "OptionalModules catalog, flags, registry IDs, and SystemGroups", [] {
        MORGANA_CHECK_EQ(allOptionalModules().size(), 49u);
        MORGANA_CHECK(optionalModuleFromConfigKey("parties") == OptionalModule::PARTIES);
        MORGANA_CHECK(!optionalModuleFromConfigKey("nope").has_value());

        const auto unmet = optionalModuleUnmetRequirements({"mail", "worldState"});
        MORGANA_CHECK(unmet.size() >= 3u);

        const auto flags = ModuleFlags::fromDisabledKeys({"parties", "my-mod:feature", "bad:id:extra"});
        MORGANA_CHECK(!flags.isEnabled(OptionalModule::PARTIES));
        MORGANA_CHECK(!flags.isEnabled("my-mod:feature"));
        MORGANA_CHECK(flags.isEnabled(OptionalModule::GUILDS));
        MORGANA_CHECK_EQ(flags.disabledKeys().size(), 2u);

        MORGANA_CHECK(ModuleRegistry::isCustomId("ab:x"));
        MORGANA_CHECK(ModuleRegistry::isCustomId("my-plug_1:cool.Mod-2"));
        MORGANA_CHECK(!ModuleRegistry::isCustomId("a:x"));
        MORGANA_CHECK(!ModuleRegistry::isCustomId("Bad:x"));
        MORGANA_CHECK(!ModuleRegistry::isCustomId("ab:Bad"));

        ModuleRegistry reg;
        const auto& desc = reg.registerModule("myplug", "custom", "Custom", "desc");
        MORGANA_CHECK_EQ(desc.id, "myplug:custom");
        MORGANA_CHECK(reg.get("myplug:custom") != nullptr);
        MORGANA_CHECK(!reg.unregisterModule("parties"));
        MORGANA_CHECK(reg.unregisterModule("myplug:custom"));

        const auto groups = SystemGroups::grouped();
        MORGANA_CHECK(!groups.empty());
        MORGANA_CHECK_EQ(groups.back().tag, std::string(SystemGroups::kGeneral));
        const auto disabledForAction = SystemGroups::disabledKeysFor("action");
        MORGANA_CHECK(disabledForAction.contains("farming"));
        MORGANA_CHECK(!disabledForAction.contains("kinematicPhysics"));
        MORGANA_CHECK_THROWS(std::invalid_argument, SystemGroups::disabledKeysFor("invalid_genre"));
    });

    morgana::test::runTest(ctx, "LevelOffsetRules tiers, XP scaling, and damage clamps", [] {
        MORGANA_CHECK(LevelOffsetRules::tier(10, 7) == EnemyLevelTier::GREEN);
        MORGANA_CHECK(LevelOffsetRules::tier(10, 10) == EnemyLevelTier::WHITE);
        MORGANA_CHECK(LevelOffsetRules::tier(10, 13) == EnemyLevelTier::RED);
        MORGANA_CHECK(LevelOffsetRules::tier(10, 20) == EnemyLevelTier::BLACK);
        MORGANA_CHECK_EQ(LevelOffsetRules::xpPercent(10, 10), 200);
        MORGANA_CHECK_EQ(LevelOffsetRules::scaleXp(100, 10, 7), 20);
        MORGANA_CHECK_EQ(LevelOffsetRules::scaleXp(100, 10, 10), 200);
        MORGANA_CHECK_EQ(LevelOffsetRules::scaleXp(100, 10, 13), 150);
        MORGANA_CHECK_EQ(LevelOffsetRules::scalePlayerDamageToNpc(100, 10, 13), 100);
        MORGANA_CHECK_EQ(LevelOffsetRules::scalePlayerDamageToNpc(100, 10, 14), 92);
        MORGANA_CHECK_EQ(LevelOffsetRules::scalePlayerDamageToNpc(100, 10, 30), 15);
        MORGANA_CHECK_EQ(LevelOffsetRules::scaleNpcDamageToPlayer(100, 10, 14), 115);
        MORGANA_CHECK_EQ(LevelOffsetRules::scaleNpcDamageToPlayer(100, 10, 30), 300);
    });

    morgana::test::runTest(ctx, "MovementRules, projectile kinematics, SwarmEntity, and status helpers", [] {
        MORGANA_CHECK_EQ(MovementRules::normalStepPixels(20), 8.0f);
        MORGANA_CHECK_EQ(MovementRules::maxStepPixels(20), 16.0f);
        MORGANA_CHECK_EQ(MovementRules::minStepTicks(spatial::MovementMode::GRID_LOCKED, 20), 2);
        MORGANA_CHECK_EQ(MovementRules::minStepTicks(spatial::MovementMode::SUB_TILE, 20), 1);
        MORGANA_CHECK(MovementRules::isTooSoon(10, 11, spatial::MovementMode::GRID_LOCKED, 20));
        MORGANA_CHECK(!MovementRules::isTooSoon(10, 12, spatial::MovementMode::GRID_LOCKED, 20));

        const auto sp = MovementRules::limitStep(12.0f, 0.0f, 150, true, 100, 20);
        MORGANA_CHECK(sp.sprinting);
        MORGANA_CHECK(std::fabs(sp.dx - 12.0f) < 1e-4f);
        const auto capped = MovementRules::limitStep(12.0f, 0.0f, 150, false, 100, 20);
        MORGANA_CHECK(!capped.sprinting);
        MORGANA_CHECK(std::fabs(capped.dx - 8.0f) < 1e-4f);

        entity::MapProjectile p;
        p.px = 10.0f;
        p.py = 20.0f;
        p.vx = 4.0f;
        p.vy = 0.0f;
        const auto lin = advanceFreeProjectileKinematics(p, std::nullopt);
        MORGANA_CHECK_EQ(lin.nx, 14.0f);
        MORGANA_CHECK_EQ(lin.nextAgeTicks, 0);

        p.accel = 1.0f;
        p.homingTargetId = "p1";
        p.homingTurnRad = 0.25f;
        const auto hom = advanceFreeProjectileKinematics(p, std::make_pair(10.0f, 100.0f));
        MORGANA_CHECK_EQ(hom.nextAgeTicks, 1);
        MORGANA_CHECK(hom.nvy > 0.0f);

        const SwarmEntity se{1, "bat", 2, 3.0f, 4.0f, 10, 10, 2.5f, 3, 0.35f, 0};
        MORGANA_CHECK(schema::fromJson<SwarmEntity>(schema::toJson(se)) == se);

        entity::CharacterState ch;
        ch.statusEffects.push_back(stats::ActiveStatusEffect{"fly", stats::StatusEffectType::FLY, "", 1, {}, 10, 20, 20});
        ch.statusEffects.push_back(stats::ActiveStatusEffect{"ref1", stats::StatusEffectType::REFLECT, "", 25, {}, 10, 20, 20});
        ch.statusEffects.push_back(stats::ActiveStatusEffect{"ref2", stats::StatusEffectType::REFLECT, "", 120, {}, 10, 20, 20});
        MORGANA_CHECK(characterIsFlying(ch));
        MORGANA_CHECK_EQ(characterReflectPercent(ch), 100);
    });
}
