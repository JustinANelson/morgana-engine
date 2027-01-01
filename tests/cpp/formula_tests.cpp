#include "test_harness.hpp"

#include "morgana/domain/Fnv1a.hpp"
#include "morgana/domain/game/Formula.hpp"
#include "morgana/domain/game/GameDefinitionCore.hpp"

#include <fstream>
#include <limits>
#include <map>
#include <string>

using morgana::domain::fnv1a64Hex;
using morgana::domain::game::BlankGameCore;
using morgana::domain::game::CompiledGameCore;
using morgana::domain::game::Formula;
using morgana::domain::game::FormulaEvaluationException;
using morgana::domain::game::FormulaException;
using morgana::domain::game::GameDefinitionCore;

namespace {

Formula::EnvFn mapEnv(std::map<std::string, int64_t> values) {
    return [values = std::move(values)](std::string_view name) -> std::optional<int64_t> {
        auto it = values.find(std::string(name));
        return it == values.end() ? std::nullopt : std::optional<int64_t>(it->second);
    };
}

} // namespace

void runFormulaTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "precedence_and_steps", []() {
        auto f = Formula::parse(
            "raw = a.str*2 + weapon + a.agi/3; "
            "mit = d.def + armor/2 + d.vit/4; "
            "base = max(1, raw - mit); "
            "crit ? max(2, (3*base + 1)/2) : base"
        );
        MORGANA_CHECK_EQ(f.stepNames().size(), size_t(3));
        MORGANA_CHECK_EQ(f.variables().size(), size_t(7));
        auto v = f.evaluate(mapEnv({
            {"a.str", 12}, {"weapon", 10}, {"a.agi", 9},
            {"d.def", 5}, {"armor", 8}, {"d.vit", 4}, {"crit", 1}
        }));
        // raw = 24 + 10 + 3 = 37; mit = 5 + 4 + 1 = 10; base = 27; crit = (81 + 1)/2 = 41
        MORGANA_CHECK_EQ(v, int64_t(41));
    });

    morgana::test::runTest(ctx, "short_circuit_operators", []() {
        auto f1 = Formula::parse("x != 0 && 10 / x > 2");
        MORGANA_CHECK_EQ(f1.evaluate(mapEnv({{"x", 0}})), int64_t(0));
        MORGANA_CHECK_EQ(f1.evaluate(mapEnv({{"x", 3}})), int64_t(1));

        auto f2 = Formula::parse("x == 0 || 10 / x > 2");
        MORGANA_CHECK_EQ(f2.evaluate(mapEnv({{"x", 0}})), int64_t(1));

        auto f3 = Formula::parse("x ? 10 / x : 99");
        MORGANA_CHECK_EQ(f3.evaluate(mapEnv({{"x", 0}})), int64_t(99));
        MORGANA_CHECK_EQ(f3.evaluate(mapEnv({{"x", 2}})), int64_t(5));
    });

    morgana::test::runTest(ctx, "builtin_functions", []() {
        auto env = mapEnv({});
        MORGANA_CHECK_EQ(Formula::parse("min(5, -2, 3)").evaluate(env), int64_t(-2));
        MORGANA_CHECK_EQ(Formula::parse("max(5, -2, 3)").evaluate(env), int64_t(5));
        MORGANA_CHECK_EQ(Formula::parse("clamp(15, 0, 10)").evaluate(env), int64_t(10));
        MORGANA_CHECK_EQ(Formula::parse("abs(-42)").evaluate(env), int64_t(42));
        MORGANA_CHECK_EQ(Formula::parse("pow(3, 5)").evaluate(env), int64_t(243));
        MORGANA_CHECK_EQ(Formula::parse("isqrt(0)").evaluate(env), int64_t(0));
        MORGANA_CHECK_EQ(Formula::parse("isqrt(143)").evaluate(env), int64_t(11));
        MORGANA_CHECK_EQ(Formula::parse("isqrt(144)").evaluate(env), int64_t(12));
        MORGANA_CHECK_EQ(Formula::parse("mulDiv(9000000000000000000, 3, 9)").evaluate(env), int64_t(3000000000000000000));
    });

    morgana::test::runTest(ctx, "overflow_and_ub_safety", []() {
        const int64_t maxI = std::numeric_limits<int64_t>::max();
        const int64_t minI = std::numeric_limits<int64_t>::min();

        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("x + 1").evaluate(mapEnv({{"x", maxI}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("x - 1").evaluate(mapEnv({{"x", minI}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("-x").evaluate(mapEnv({{"x", minI}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("abs(x)").evaluate(mapEnv({{"x", minI}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("x / -1").evaluate(mapEnv({{"x", minI}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("x / 0").evaluate(mapEnv({{"x", 1}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("x % 0").evaluate(mapEnv({{"x", 1}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("isqrt(-1)").evaluate(mapEnv({})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("pow(2, 17)").evaluate(mapEnv({})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("mulDiv(x, 2, 1)").evaluate(mapEnv({{"x", maxI}})));
        MORGANA_CHECK_THROWS(FormulaEvaluationException, Formula::parse("clamp(5, 10, 1)").evaluate(mapEnv({})));
        // Matches JVM Long.MIN_VALUE % -1L == 0L with zero C++ UB.
        MORGANA_CHECK_EQ(Formula::parse("x % -1").evaluate(mapEnv({{"x", minI}})), int64_t(0));
    });

    morgana::test::runTest(ctx, "parse_limits", []() {
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse("   "));
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse(std::string(Formula::kMaxSourceLength + 1, '1')));
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse("12abc"));
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse("a.b.c"));
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse("min = 1; min"));
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse("a = 1; a = 2; a"));
        std::string deep = std::string(Formula::kMaxDepth + 2, '(') + "1" + std::string(Formula::kMaxDepth + 2, ')');
        MORGANA_CHECK_THROWS(FormulaException, Formula::parse(deep));
    });

    morgana::test::runTest(ctx, "fnv1a64_vectors", []() {
        MORGANA_CHECK_EQ(fnv1a64Hex(""), std::string("cbf29ce484222325"));
        MORGANA_CHECK_EQ(fnv1a64Hex("morgana"), std::string("79428df0384fe570"));
    });

    morgana::test::runTest(ctx, "blank_game_and_file_load", []() {
        auto compiled = CompiledGameCore::compile(BlankGameCore::definition());
        const std::map<std::string, int> attrs{{"str", 10}, {"agi", 10}, {"int", 10}, {"vit", 10}};
        MORGANA_CHECK_EQ(compiled.lifeVitalId(), std::string("hp"));
        MORGANA_CHECK_EQ(compiled.vitalMax("hp", 1, attrs, 0), int64_t(215));
        MORGANA_CHECK_EQ(compiled.vitalMax("mp", 1, attrs, 0), int64_t(108));
        MORGANA_CHECK_EQ(compiled.xpToNext(1).value(), int64_t(100));
        MORGANA_CHECK_EQ(compiled.meleeDamage(attrs, attrs, 5, 0, false), int64_t(15));
        MORGANA_CHECK_EQ(compiled.critChanceBp(attrs), int64_t(500));
        MORGANA_CHECK_EQ(compiled.dodgeChanceBp(attrs, attrs), int64_t(500));

        const std::string gamePath = std::string(MORGANA_REPO_ROOT) + "/games/blank/game.json";
        std::ifstream ifs(gamePath);
        MORGANA_CHECK(ifs.good());
        auto parsedJson = nlohmann::json::parse(ifs);
        auto loaded = morgana::domain::schema::fromJson<GameDefinitionCore>(parsedJson);
        auto loadedCompiled = CompiledGameCore::compile(loaded);
        MORGANA_CHECK_EQ(loadedCompiled.definition().id, std::string("blank"));
        MORGANA_CHECK_EQ(loadedCompiled.vitalMax("hp", 1, attrs, 0), int64_t(215));
    });
}
