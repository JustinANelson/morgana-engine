#include "test_harness.hpp"

#include "morgana/script/LuaSandbox.hpp"

#include <string>

using morgana::script::LuaExecStatus;
using morgana::script::LuaSandbox;
using morgana::script::LuaSandboxConfig;

void runLuaSandboxTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "forbidden_globals_are_nil", []() {
        LuaSandbox sandbox;
        const auto res = sandbox.execute(
            "local banned = {'io','os','package','require','dofile','loadfile','load','loadstring','debug','collectgarbage'}\n"
            "for _, name in ipairs(banned) do\n"
            "  if _G[name] ~= nil then return 'LEAK:' .. name end\n"
            "end\n"
            "if math.random ~= nil or math.randomseed ~= nil then return 'LEAK:math.random' end\n"
            "return 'OK'"
        );
        MORGANA_CHECK(res.ok());
        MORGANA_CHECK_EQ(res.value, std::string("OK"));
    });

    morgana::test::runTest(ctx, "binary_bytecode_rejected", []() {
        LuaSandbox sandbox;
        const std::string bytecode("\x1bLua\x55\x00", 6);
        const auto res = sandbox.execute(bytecode, "evil");
        MORGANA_CHECK_EQ(res.status, LuaExecStatus::SyntaxError);
    });

    morgana::test::runTest(ctx, "instruction_budget_stops_infinite_loop_and_pcall_escape", []() {
        LuaSandboxConfig cfg;
        cfg.instructionBudget = 5000;
        LuaSandbox sandbox(cfg);

        const auto r1 = sandbox.execute("while true do end");
        MORGANA_CHECK_EQ(r1.status, LuaExecStatus::BudgetExceeded);

        const auto r2 = sandbox.execute(
            "for i = 1, 10 do pcall(function() while true do end end) end"
        );
        MORGANA_CHECK_EQ(r2.status, LuaExecStatus::BudgetExceeded);
    });

    morgana::test::runTest(ctx, "memory_cap_stops_allocation_bomb", []() {
        LuaSandboxConfig cfg;
        cfg.maxMemoryBytes = 1024 * 1024;
        cfg.instructionBudget = 1'000'000;
        LuaSandbox sandbox(cfg);

        const auto res = sandbox.execute(
            "local t = {}\n"
            "while true do t[#t + 1] = string.rep('a', 65536) end"
        );
        MORGANA_CHECK_EQ(res.status, LuaExecStatus::OutOfMemory);
    });

    morgana::test::runTest(ctx, "redos_pattern_limits_and_plain_find", []() {
        LuaSandbox sandbox;
        // >3 quantifiers rejected via both string.match and s:match method syntax.
        const auto r1 = sandbox.execute("return string.match('1:2:3:4', '(%d+):(%d+):(%d+):%d+')");
        MORGANA_CHECK(!r1.ok());
        const auto r2 = sandbox.execute("return ('1:2:3:4'):match('(%d+):(%d+):(%d+):%d+')");
        MORGANA_CHECK(!r2.ok());
        // Overlong pattern (>256 chars) rejected.
        const auto r3 = sandbox.execute("return string.match('abc', string.rep('a', 257))");
        MORGANA_CHECK(!r3.ok());
        // Overlong subject (>4096 chars) rejected.
        const auto r4 = sandbox.execute("return string.match(string.rep('a', 4097), 'a')");
        MORGANA_CHECK(!r4.ok());
        // string.find with plain=true bypasses pattern quantifier checks.
        const auto r5 = sandbox.execute("return string.find('a+b+c+d+e+', 'b+c+d+e+', 1, true)");
        MORGANA_CHECK(r5.ok());
        MORGANA_CHECK_EQ(r5.value, std::string("3"));
    });

    morgana::test::runTest(ctx, "address_sanitization_tostring_and_error", []() {
        LuaSandbox sandbox;
        const auto r1 = sandbox.execute("return tostring({})");
        MORGANA_CHECK(r1.ok());
        MORGANA_CHECK_EQ(r1.value, std::string("table"));

        const auto r2 = sandbox.execute("error({})");
        MORGANA_CHECK_EQ(r2.status, LuaExecStatus::RuntimeError);
        MORGANA_CHECK(r2.error.find("0x") == std::string::npos);
        MORGANA_CHECK(r2.error.find("table") != std::string::npos);
    });

    morgana::test::runTest(ctx, "deterministic_world_tick_and_random", []() {
        LuaSandbox sandbox;
        sandbox.setWorldContext({
            42,
            [](int64_t lo, int64_t hi) { return lo + ((hi - lo) / 2); }
        });
        const auto res = sandbox.execute("return world.tick .. ':' .. world.random(10, 20)");
        MORGANA_CHECK(res.ok());
        MORGANA_CHECK_EQ(res.value, std::string("42:15"));
    });
}
