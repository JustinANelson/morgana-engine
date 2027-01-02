#include "test_harness.hpp"

#include <iostream>

void runSimInventoryEventScriptTests(morgana::test::TestContext& ctx);
void runSimPhysicsSwarmReplayTests(morgana::test::TestContext& ctx);
void runSystemsCombatTests(morgana::test::TestContext& ctx);
void runSystemsWorldTests(morgana::test::TestContext& ctx);
void runSystemsRuntimeTests(morgana::test::TestContext& ctx);
void runScriptBindingsTests(morgana::test::TestContext& ctx);
void runScriptRuntimeTests(morgana::test::TestContext& ctx);
void runProtocolFoundationsTests(morgana::test::TestContext& ctx);
void runProtocolPacketsTests(morgana::test::TestContext& ctx);
void runPersistenceTests(morgana::test::TestContext& ctx);
void runServerServicesTests(morgana::test::TestContext& ctx);
void runCoordinatorTests(morgana::test::TestContext& ctx);
void runAdminToolsTests(morgana::test::TestContext& ctx);
void runNetworkRuntimeTests(morgana::test::TestContext& ctx);

int main() {
    morgana::test::TestContext ctx;
    std::cout << "Running formula tests...\n";
    runFormulaTests(ctx);
    std::cout << "Running schema tests...\n";
    runSchemaTests(ctx);
    std::cout << "Running Lua 5.5.1 sandbox tests...\n";
    runLuaSandboxTests(ctx);
    std::cout << "Running spatial & RNG tests...\n";
    runSpatialTests(ctx);
    std::cout << "Running foundations tests (access, stats, chat, social, exploration)...\n";
    runFoundationsTests(ctx);
    std::cout << "Running item, inventory, equipment & paperdoll tests...\n";
    runItemTests(ctx);
    std::cout << "Running economy, social & world-map layout tests...\n";
    runEconomySocialTests(ctx);
    std::cout << "Running content, action combat, events & runtime entity tests...\n";
    runContentEventTests(ctx);
    std::cout << "Running map, tileset, autotile, patch & summary tests...\n";
    runMapTests(ctx);
    std::cout << "Running procedural floor generation tests...\n";
    runFloorGenTests(ctx);
    std::cout << "Running game rules, presentation, UI & appearance tests...\n";
    runGameRulesTests(ctx);
    std::cout << "Running time, weather, farming, schedule & onboarding tests...\n";
    runTimeFarmingOnboardingTests(ctx);
    std::cout << "Running GameDefinitionValidator tests...\n";
    runGameValidatorTests(ctx);
    std::cout << "Running ActionCombatRules & validation tests...\n";
    runCombatValidationTests(ctx);
    std::cout << "Running script & replay model tests...\n";
    runScriptReplayTests(ctx);
    std::cout << "Running sim modules, rules, events & seams tests...\n";
    runSimFoundationsTests(ctx);
    std::cout << "Running WorldSimulation core kernel tests...\n";
    runSimKernelTests(ctx);
    std::cout << "Running combat, spells, NPC AI & ActionCombat tests...\n";
    runSimCombatAiTests(ctx);
    std::cout << "Running inventory, economy, events, admin & script view tests...\n";
    runSimInventoryEventScriptTests(ctx);
    std::cout << "Running lifeskill, training, physics, swarm, catalog & replay tests...\n";
    runSimPhysicsSwarmReplayTests(ctx);
    std::cout << "Running built-in combat, progression & encounter systems tests...\n";
    runSystemsCombatTests(ctx);
    std::cout << "Running built-in world, guild, social & villager systems tests...\n";
    runSystemsWorldTests(ctx);
    std::cout << "Running built-in runtime, instancing, scheduler, turn & Lua bridge systems tests...\n";
    runSystemsRuntimeTests(ctx);
    std::cout << "Running Lua 5.5.1 pattern check & world.* binding tests...\n";
    runScriptBindingsTests(ctx);
    std::cout << "Running Lua 5.5.1 validator, runtime & registrar hook tests...\n";
    runScriptRuntimeTests(ctx);
    std::cout << "Running protocol foundations, crypto, CBOR, PackedMap, TLS & DTO tests...\n";
    runProtocolFoundationsTests(ctx);
    std::cout << "Running protocol packets & PacketCodec tests...\n";
    runProtocolPacketsTests(ctx);
    std::cout << "Running persistence, SQLite, loaders, Tiled & WorldPack tests...\n";
    runPersistenceTests(ctx);
    std::cout << "Running server services, gate, moderation, worlds & Lua plugin tests...\n";
    runServerServicesTests(ctx);
    std::cout << "Running MorganaWorldCoordinator, GameAssets, ArtCheck & hooks tests...\n";
    runCoordinatorTests(ctx);
    std::cout << "Running AdminApi, AdminToken, Console, GameWiki, Tiled & CLI tool tests...\n";
    runAdminToolsTests(ctx);
    std::cout << "Running Slice 4B networking, TLS, HTTP/WS, Runtime & ServerMain tests...\n";
    runNetworkRuntimeTests(ctx);

    std::cout << "\nSummary: " << ctx.passed << " passed, " << ctx.failed << " failed\n";
    return ctx.failed == 0 ? 0 : 1;
}
