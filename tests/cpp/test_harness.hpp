#pragma once

#include <exception>
#include <iostream>
#include <sstream>
#include <string>

namespace morgana::test {

struct TestContext {
    int passed = 0;
    int failed = 0;
};

class AssertionFailure : public std::exception {
public:
    explicit AssertionFailure(std::string msg) : msg_(std::move(msg)) {}
    const char* what() const noexcept override { return msg_.c_str(); }
private:
    std::string msg_;
};

inline void checkTrue(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::ostringstream oss;
        oss << file << ":" << line << ": assertion failed: " << expr;
        throw AssertionFailure(oss.str());
    }
}

template <typename A, typename B>
void checkEq(const A& actual, const B& expected, const char* aExpr, const char* bExpr, const char* file, int line) {
    if (!(actual == expected)) {
        std::ostringstream oss;
        oss << file << ":" << line << ": expected " << aExpr << " == " << bExpr;
        if constexpr (requires(std::ostream& os, const A& x) { os << x; } &&
                      requires(std::ostream& os, const B& y) { os << y; }) {
            oss << " (actual=" << actual << ", expected=" << expected << ")";
        }
        throw AssertionFailure(oss.str());
    }
}

template <typename Fn>
void runTest(TestContext& ctx, const char* name, Fn&& fn) {
    try {
        fn();
        ++ctx.passed;
        std::cout << "  [PASS] " << name << "\n";
    } catch (const std::exception& e) {
        ++ctx.failed;
        std::cerr << "  [FAIL] " << name << " -> " << e.what() << "\n";
    }
}

} // namespace morgana::test

#define MORGANA_CHECK(expr) ::morgana::test::checkTrue((expr), #expr, __FILE__, __LINE__)
#define MORGANA_CHECK_EQ(actual, expected) ::morgana::test::checkEq((actual), (expected), #actual, #expected, __FILE__, __LINE__)
#define MORGANA_CHECK_THROWS(ExType, stmt)                                            \
    do {                                                                              \
        bool morgana_caught_ = false;                                                 \
        try {                                                                         \
            (void)([&]() { stmt; }());                                                \
        } catch (const ExType&) {                                                     \
            morgana_caught_ = true;                                                   \
        }                                                                             \
        ::morgana::test::checkTrue(morgana_caught_, "throws " #ExType ": " #stmt, __FILE__, __LINE__); \
    } while (false)

void runFormulaTests(morgana::test::TestContext& ctx);
void runSchemaTests(morgana::test::TestContext& ctx);
void runLuaSandboxTests(morgana::test::TestContext& ctx);
void runSpatialTests(morgana::test::TestContext& ctx);
void runFoundationsTests(morgana::test::TestContext& ctx);
void runItemTests(morgana::test::TestContext& ctx);
void runEconomySocialTests(morgana::test::TestContext& ctx);
void runContentEventTests(morgana::test::TestContext& ctx);
void runMapTests(morgana::test::TestContext& ctx);
void runFloorGenTests(morgana::test::TestContext& ctx);
void runGameRulesTests(morgana::test::TestContext& ctx);
void runTimeFarmingOnboardingTests(morgana::test::TestContext& ctx);
void runGameValidatorTests(morgana::test::TestContext& ctx);
void runCombatValidationTests(morgana::test::TestContext& ctx);
void runScriptReplayTests(morgana::test::TestContext& ctx);
void runSimFoundationsTests(morgana::test::TestContext& ctx);
void runSimKernelTests(morgana::test::TestContext& ctx);
void runSimCombatAiTests(morgana::test::TestContext& ctx);
