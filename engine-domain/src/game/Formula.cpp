#include "morgana/domain/game/Formula.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <limits>
#include <map>
#include <set>
#include <variant>

namespace morgana::domain::game {

namespace {

enum class Op { Add, Sub, Mul, Div, Mod, Lt, Le, Gt, Ge, Eq, Ne, And, Or };

enum class Fn { Min, Max, Clamp, Abs, MulDiv, Pow, Isqrt };

struct FnInfo {
    std::string_view label;
    Fn fn;
    size_t minArgs;
    size_t maxArgs;
};

constexpr FnInfo kFunctions[] = {
    {"min", Fn::Min, 1, std::numeric_limits<size_t>::max()},
    {"max", Fn::Max, 1, std::numeric_limits<size_t>::max()},
    {"clamp", Fn::Clamp, 3, 3},
    {"abs", Fn::Abs, 1, 1},
    {"mulDiv", Fn::MulDiv, 3, 3},
    {"pow", Fn::Pow, 2, 2},
    {"isqrt", Fn::Isqrt, 1, 1},
};

const FnInfo* findFunction(std::string_view name) noexcept {
    for (const auto& info : kFunctions) {
        if (info.label == name) return &info;
    }
    return nullptr;
}

enum class TokenKind {
    Number, Name, Plus, Minus, Star, Slash, Percent,
    Lt, Le, Gt, Ge, Eq, Ne, And, Or, Bang,
    LParen, RParen, Comma, Question, Colon, Semi, Assign, End
};

struct Token {
    TokenKind kind;
    std::string text;
    int position;
};

bool isAsciiSpace(unsigned char c) noexcept {
    return std::isspace(c) != 0;
}

bool isAsciiDigit(unsigned char c) noexcept {
    return c >= '0' && c <= '9';
}

bool isAsciiLetter(unsigned char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isIdentStart(unsigned char c) noexcept {
    return isAsciiLetter(c) || c == '_';
}

bool isIdentPart(unsigned char c) noexcept {
    return isAsciiLetter(c) || isAsciiDigit(c) || c == '_';
}

std::vector<Token> tokenize(std::string_view source) {
    std::vector<Token> out;
    size_t i = 0;
    const size_t n = source.size();
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(source[i]);
        if (isAsciiSpace(c)) {
            ++i;
            continue;
        }
        if (isAsciiDigit(c)) {
            const size_t start = i;
            while (i < n && isAsciiDigit(static_cast<unsigned char>(source[i]))) ++i;
            if (i < n && isIdentStart(static_cast<unsigned char>(source[i]))) {
                throw FormulaException("a number cannot be followed directly by letters", static_cast<int>(start));
            }
            out.push_back({TokenKind::Number, std::string(source.substr(start, i - start)), static_cast<int>(start)});
            continue;
        }
        if (isIdentStart(c)) {
            const size_t start = i;
            auto consumeWord = [&]() {
                while (i < n && isIdentPart(static_cast<unsigned char>(source[i]))) ++i;
            };
            consumeWord();
            if (i < n && source[i] == '.') {
                ++i;
                if (i >= n || !isIdentStart(static_cast<unsigned char>(source[i]))) {
                    throw FormulaException("expected a name after '.'", static_cast<int>(i));
                }
                consumeWord();
                if (i < n && source[i] == '.') {
                    throw FormulaException("a name can have only one '.'", static_cast<int>(i));
                }
            }
            out.push_back({TokenKind::Name, std::string(source.substr(start, i - start)), static_cast<int>(start)});
            continue;
        }
        if (i + 1 < n) {
            const std::string_view two = source.substr(i, 2);
            std::optional<TokenKind> twoKind;
            if (two == "<=") twoKind = TokenKind::Le;
            else if (two == ">=") twoKind = TokenKind::Ge;
            else if (two == "==") twoKind = TokenKind::Eq;
            else if (two == "!=") twoKind = TokenKind::Ne;
            else if (two == "&&") twoKind = TokenKind::And;
            else if (two == "||") twoKind = TokenKind::Or;
            if (twoKind.has_value()) {
                out.push_back({*twoKind, std::string(two), static_cast<int>(i)});
                i += 2;
                continue;
            }
        }
        TokenKind kind;
        switch (source[i]) {
            case '+': kind = TokenKind::Plus; break;
            case '-': kind = TokenKind::Minus; break;
            case '*': kind = TokenKind::Star; break;
            case '/': kind = TokenKind::Slash; break;
            case '%': kind = TokenKind::Percent; break;
            case '<': kind = TokenKind::Lt; break;
            case '>': kind = TokenKind::Gt; break;
            case '!': kind = TokenKind::Bang; break;
            case '(': kind = TokenKind::LParen; break;
            case ')': kind = TokenKind::RParen; break;
            case ',': kind = TokenKind::Comma; break;
            case '?': kind = TokenKind::Question; break;
            case ':': kind = TokenKind::Colon; break;
            case ';': kind = TokenKind::Semi; break;
            case '=': kind = TokenKind::Assign; break;
            default:
                throw FormulaException(std::string("unexpected character '") + source[i] + "'", static_cast<int>(i));
        }
        out.push_back({kind, std::string(1, source[i]), static_cast<int>(i)});
        ++i;
    }
    out.push_back({TokenKind::End, "", static_cast<int>(n)});
    return out;
}

[[noreturn]] void throwOverflow(std::string_view source) {
    throw FormulaEvaluationException("arithmetic overflow in '" + std::string(source) + "'");
}

int64_t checkedNeg(int64_t v, std::string_view source) {
    if (v == std::numeric_limits<int64_t>::min()) throwOverflow(source);
    return -v;
}

int64_t checkedAdd(int64_t a, int64_t b, std::string_view source) {
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if ((b > 0 && a > kMax - b) || (b < 0 && a < kMin - b)) throwOverflow(source);
    return a + b;
}

int64_t checkedSub(int64_t a, int64_t b, std::string_view source) {
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if ((b < 0 && a > kMax + b) || (b > 0 && a < kMin + b)) throwOverflow(source);
    return a - b;
}

int64_t checkedMul(int64_t a, int64_t b, std::string_view source) {
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
    if (a == 0 || b == 0) return 0;
    if (a == -1 && b == kMin) throwOverflow(source);
    if (b == -1 && a == kMin) throwOverflow(source);
    if (a > 0) {
        if (b > 0 ? a > kMax / b : b < kMin / a) throwOverflow(source);
    } else {
        if (b > 0 ? a < kMin / b : a < kMax / b) throwOverflow(source);
    }
    return a * b;
}

struct UInt128 {
    uint64_t hi = 0;
    uint64_t lo = 0;
};

UInt128 mulU64(uint64_t a, uint64_t b) noexcept {
    const uint64_t aLo = a & 0xffffffffULL;
    const uint64_t aHi = a >> 32;
    const uint64_t bLo = b & 0xffffffffULL;
    const uint64_t bHi = b >> 32;

    const uint64_t p0 = aLo * bLo;
    const uint64_t p1 = aLo * bHi;
    const uint64_t p2 = aHi * bLo;
    const uint64_t p3 = aHi * bHi;

    const uint64_t mid1 = (p0 >> 32) + (p1 & 0xffffffffULL) + (p2 & 0xffffffffULL);
    const uint64_t lo = (p0 & 0xffffffffULL) | (mid1 << 32);
    const uint64_t hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid1 >> 32);
    return {hi, lo};
}

// Divides 128-bit unsigned value by nonzero 64-bit unsigned divisor.
std::pair<UInt128, uint64_t> divModU128(UInt128 num, uint64_t den) noexcept {
    UInt128 q{0, 0};
    uint64_t rem = 0;
    for (int bit = 127; bit >= 0; --bit) {
        const uint64_t carry = (rem >> 63) & 1ULL;
        const uint64_t nextBit = (bit >= 64)
            ? ((num.hi >> (bit - 64)) & 1ULL)
            : ((num.lo >> bit) & 1ULL);
        rem = (rem << 1) | nextBit;
        if (carry != 0 || rem >= den) {
            rem -= den;
            if (bit >= 64) q.hi |= (1ULL << (bit - 64));
            else q.lo |= (1ULL << bit);
        }
    }
    return {q, rem};
}

uint64_t absToU64(int64_t v) noexcept {
    if (v >= 0) return static_cast<uint64_t>(v);
    return static_cast<uint64_t>(0) - static_cast<uint64_t>(v);
}

int64_t evalMulDiv(int64_t a, int64_t b, int64_t c, std::string_view source) {
    if (c == 0) {
        throw FormulaEvaluationException("division by zero in mulDiv in '" + std::string(source) + "'");
    }
    const bool neg = ((a < 0) ^ (b < 0)) ^ (c < 0);
    const UInt128 prod = mulU64(absToU64(a), absToU64(b));
    const auto [q, rem] = divModU128(prod, absToU64(c));
    (void)rem;
    if (q.hi != 0) throwOverflow(source);
    if (!neg) {
        if (q.lo > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) throwOverflow(source);
        return static_cast<int64_t>(q.lo);
    }
    const uint64_t kAbsMin = static_cast<uint64_t>(1) << 63;
    if (q.lo > kAbsMin) throwOverflow(source);
    if (q.lo == kAbsMin) return std::numeric_limits<int64_t>::min();
    return -static_cast<int64_t>(q.lo);
}

int64_t integerSquareRoot(int64_t x) noexcept {
    int64_t lo = 0;
    int64_t hi = 3037000499LL; // floor(sqrt(INT64_MAX))
    while (lo < hi) {
        const int64_t mid = static_cast<int64_t>((static_cast<uint64_t>(lo) + static_cast<uint64_t>(hi) + 1ULL) >> 1);
        if (mid * mid <= x) lo = mid;
        else hi = mid - 1;
    }
    return lo;
}

} // namespace

struct Formula::Node {
    struct Num { int64_t value; };
    struct Name { std::string name; };
    struct Neg { std::shared_ptr<const Node> operand; };
    struct Not { std::shared_ptr<const Node> operand; };
    struct Bin { Op op; std::shared_ptr<const Node> left; std::shared_ptr<const Node> right; };
    struct Cond { std::shared_ptr<const Node> test; std::shared_ptr<const Node> yes; std::shared_ptr<const Node> no; };
    struct Call { Fn fn; std::vector<std::shared_ptr<const Node>> args; };

    std::variant<Num, Name, Neg, Not, Bin, Cond, Call> data;
};

namespace {

int64_t evalNode(const Formula::Node& node,
                 const std::map<std::string, int64_t>& locals,
                 const Formula::EnvFn& env,
                 std::string_view source) {
    if (const auto* num = std::get_if<Formula::Node::Num>(&node.data)) {
        return num->value;
    }
    if (const auto* nm = std::get_if<Formula::Node::Name>(&node.data)) {
        auto it = locals.find(nm->name);
        if (it != locals.end()) return it->second;
        if (auto v = env(nm->name); v.has_value()) return *v;
        throw FormulaEvaluationException("unknown variable '" + nm->name + "' in '" + std::string(source) + "'");
    }
    if (const auto* neg = std::get_if<Formula::Node::Neg>(&node.data)) {
        return checkedNeg(evalNode(*neg->operand, locals, env, source), source);
    }
    if (const auto* nt = std::get_if<Formula::Node::Not>(&node.data)) {
        return evalNode(*nt->operand, locals, env, source) == 0 ? 1 : 0;
    }
    if (const auto* cond = std::get_if<Formula::Node::Cond>(&node.data)) {
        return evalNode(*cond->test, locals, env, source) != 0
            ? evalNode(*cond->yes, locals, env, source)
            : evalNode(*cond->no, locals, env, source);
    }
    if (const auto* bin = std::get_if<Formula::Node::Bin>(&node.data)) {
        if (bin->op == Op::And) {
            return (evalNode(*bin->left, locals, env, source) != 0 &&
                    evalNode(*bin->right, locals, env, source) != 0) ? 1 : 0;
        }
        if (bin->op == Op::Or) {
            return (evalNode(*bin->left, locals, env, source) != 0 ||
                    evalNode(*bin->right, locals, env, source) != 0) ? 1 : 0;
        }
        const int64_t l = evalNode(*bin->left, locals, env, source);
        const int64_t r = evalNode(*bin->right, locals, env, source);
        switch (bin->op) {
            case Op::Add: return checkedAdd(l, r, source);
            case Op::Sub: return checkedSub(l, r, source);
            case Op::Mul: return checkedMul(l, r, source);
            case Op::Div:
                if (r == 0) throw FormulaEvaluationException("division by zero in '" + std::string(source) + "'");
                if (l == std::numeric_limits<int64_t>::min() && r == -1) throwOverflow(source);
                return l / r;
            case Op::Mod:
                if (r == 0) throw FormulaEvaluationException("remainder by zero in '" + std::string(source) + "'");
                if (l == std::numeric_limits<int64_t>::min() && r == -1) return 0; // Avoid UB; matches JVM.
                return l % r;
            case Op::Lt: return l < r ? 1 : 0;
            case Op::Le: return l <= r ? 1 : 0;
            case Op::Gt: return l > r ? 1 : 0;
            case Op::Ge: return l >= r ? 1 : 0;
            case Op::Eq: return l == r ? 1 : 0;
            case Op::Ne: return l != r ? 1 : 0;
            case Op::And:
            case Op::Or:
                break;
        }
    }
    if (const auto* call = std::get_if<Formula::Node::Call>(&node.data)) {
        std::vector<int64_t> args;
        args.reserve(call->args.size());
        for (const auto& a : call->args) {
            args.push_back(evalNode(*a, locals, env, source));
        }
        switch (call->fn) {
            case Fn::Min:
                return *std::min_element(args.begin(), args.end());
            case Fn::Max:
                return *std::max_element(args.begin(), args.end());
            case Fn::Clamp:
                if (args[1] > args[2]) {
                    throw FormulaEvaluationException("clamp with lo > hi in '" + std::string(source) + "'");
                }
                return std::clamp(args[0], args[1], args[2]);
            case Fn::Abs:
                if (args[0] == std::numeric_limits<int64_t>::min()) throwOverflow(source);
                return args[0] < 0 ? -args[0] : args[0];
            case Fn::MulDiv:
                return evalMulDiv(args[0], args[1], args[2], source);
            case Fn::Pow: {
                if (args[1] < 0 || args[1] > Formula::kMaxPowExponent) {
                    throw FormulaEvaluationException("pow exponent must be 0..16 in '" + std::string(source) + "'");
                }
                int64_t out = 1;
                for (int64_t k = 0; k < args[1]; ++k) {
                    out = checkedMul(out, args[0], source);
                }
                return out;
            }
            case Fn::Isqrt:
                if (args[0] < 0) {
                    throw FormulaEvaluationException("isqrt of a negative number in '" + std::string(source) + "'");
                }
                return integerSquareRoot(args[0]);
        }
    }
    throw FormulaEvaluationException("invalid formula node");
}

class Parser {
public:
    explicit Parser(std::string_view source) : tokens_(tokenize(source)) {}

    std::pair<std::vector<Formula::Step>, std::shared_ptr<const Formula::Node>> parseProgram() {
        std::vector<Formula::Step> steps;
        while (peek().kind == TokenKind::Name && tokens_[index_ + 1].kind == TokenKind::Assign) {
            const Token nameToken = advance();
            advance(); // '='
            if (nameToken.text.find('.') != std::string::npos) {
                fail("a step name cannot contain '.'", nameToken);
            }
            if (findFunction(nameToken.text) != nullptr) {
                fail("'" + nameToken.text + "' is a function name", nameToken);
            }
            if (!defined_.insert(nameToken.text).second) {
                fail("'" + nameToken.text + "' is defined twice", nameToken);
            }
            if (steps.size() >= Formula::kMaxSteps) {
                fail("more than " + std::to_string(Formula::kMaxSteps) + " steps", nameToken);
            }
            auto expr = parseExpression();
            expect(TokenKind::Semi, "';' after the step '" + nameToken.text + "'");
            steps.push_back({nameToken.text, std::move(expr)});
            stepNames_.push_back(nameToken.text);
        }
        auto result = parseExpression();
        if (peek().kind != TokenKind::End) {
            fail("unexpected " + describe(peek()));
        }
        return {std::move(steps), std::move(result)};
    }

    std::vector<std::string> freeVariables;
    std::vector<std::string> stepNames_;
    int nodes = 0;

private:
    const Token& peek() const noexcept { return tokens_[index_]; }
    const Token& advance() noexcept { return tokens_[index_++]; }

    static std::string describe(const Token& t) {
        return t.kind == TokenKind::End ? "the end of the formula" : ("'" + t.text + "'");
    }

    [[noreturn]] void fail(const std::string& message, const Token& token) const {
        throw FormulaException(message, token.position);
    }

    [[noreturn]] void fail(const std::string& message) const {
        fail(message, peek());
    }

    const Token& expect(TokenKind kind, const std::string& what) {
        if (peek().kind != kind) fail("expected " + what + " but found " + describe(peek()));
        return advance();
    }

    std::shared_ptr<const Formula::Node> makeNode(Formula::Node node) {
        if (++nodes > Formula::kMaxNodes) {
            throw FormulaException("formula is too large (more than " + std::to_string(Formula::kMaxNodes) + " parts)");
        }
        return std::make_shared<Formula::Node>(std::move(node));
    }

    std::shared_ptr<const Formula::Node> parseExpression() {
        if (++depth_ > Formula::kMaxDepth) fail("formula is nested too deeply");
        auto test = parseOr();
        std::shared_ptr<const Formula::Node> result;
        if (peek().kind == TokenKind::Question) {
            advance();
            auto yes = parseExpression();
            expect(TokenKind::Colon, "':' in a '?:' expression");
            auto no = parseExpression();
            result = makeNode({Formula::Node::Cond{std::move(test), std::move(yes), std::move(no)}});
        } else {
            result = std::move(test);
        }
        --depth_;
        return result;
    }

    std::shared_ptr<const Formula::Node> parseOr() {
        auto left = parseAnd();
        while (peek().kind == TokenKind::Or) {
            advance();
            auto right = parseAnd();
            left = makeNode({Formula::Node::Bin{Op::Or, std::move(left), std::move(right)}});
        }
        return left;
    }

    std::shared_ptr<const Formula::Node> parseAnd() {
        auto left = parseEquality();
        while (peek().kind == TokenKind::And) {
            advance();
            auto right = parseEquality();
            left = makeNode({Formula::Node::Bin{Op::And, std::move(left), std::move(right)}});
        }
        return left;
    }

    std::shared_ptr<const Formula::Node> parseEquality() {
        auto left = parseRelational();
        while (peek().kind == TokenKind::Eq || peek().kind == TokenKind::Ne) {
            const Op op = advance().kind == TokenKind::Eq ? Op::Eq : Op::Ne;
            auto right = parseRelational();
            left = makeNode({Formula::Node::Bin{op, std::move(left), std::move(right)}});
        }
        return left;
    }

    std::shared_ptr<const Formula::Node> parseRelational() {
        auto left = parseAdditive();
        while (peek().kind == TokenKind::Lt || peek().kind == TokenKind::Le ||
               peek().kind == TokenKind::Gt || peek().kind == TokenKind::Ge) {
            const TokenKind k = advance().kind;
            const Op op = k == TokenKind::Lt ? Op::Lt
                        : k == TokenKind::Le ? Op::Le
                        : k == TokenKind::Gt ? Op::Gt
                        : Op::Ge;
            auto right = parseAdditive();
            left = makeNode({Formula::Node::Bin{op, std::move(left), std::move(right)}});
        }
        return left;
    }

    std::shared_ptr<const Formula::Node> parseAdditive() {
        auto left = parseMultiplicative();
        while (peek().kind == TokenKind::Plus || peek().kind == TokenKind::Minus) {
            const Op op = advance().kind == TokenKind::Plus ? Op::Add : Op::Sub;
            auto right = parseMultiplicative();
            left = makeNode({Formula::Node::Bin{op, std::move(left), std::move(right)}});
        }
        return left;
    }

    std::shared_ptr<const Formula::Node> parseMultiplicative() {
        auto left = parseUnary();
        while (peek().kind == TokenKind::Star || peek().kind == TokenKind::Slash || peek().kind == TokenKind::Percent) {
            const TokenKind k = advance().kind;
            const Op op = k == TokenKind::Star ? Op::Mul
                        : k == TokenKind::Slash ? Op::Div
                        : Op::Mod;
            auto right = parseUnary();
            left = makeNode({Formula::Node::Bin{op, std::move(left), std::move(right)}});
        }
        return left;
    }

    std::shared_ptr<const Formula::Node> parseUnary() {
        if (++depth_ > Formula::kMaxDepth) fail("formula is nested too deeply");
        std::shared_ptr<const Formula::Node> result;
        if (peek().kind == TokenKind::Minus) {
            advance();
            result = makeNode({Formula::Node::Neg{parseUnary()}});
        } else if (peek().kind == TokenKind::Bang) {
            advance();
            result = makeNode({Formula::Node::Not{parseUnary()}});
        } else {
            result = parsePrimary();
        }
        --depth_;
        return result;
    }

    std::shared_ptr<const Formula::Node> parsePrimary() {
        const Token token = advance();
        if (token.kind == TokenKind::Number) {
            int64_t val = 0;
            const char* begin = token.text.data();
            const char* end = begin + token.text.size();
            const auto [ptr, ec] = std::from_chars(begin, end, val);
            if (ec != std::errc{} || ptr != end) {
                fail("the number " + token.text + " is too large", token);
            }
            return makeNode({Formula::Node::Num{val}});
        }
        if (token.kind == TokenKind::Name) {
            if (peek().kind == TokenKind::LParen) return parseCall(token);
            if (!defined_.count(token.text) && seenFree_.insert(token.text).second) {
                freeVariables.push_back(token.text);
            }
            return makeNode({Formula::Node::Name{token.text}});
        }
        if (token.kind == TokenKind::LParen) {
            auto inner = parseExpression();
            expect(TokenKind::RParen, "')'");
            return inner;
        }
        fail("expected a number, a name or '(' but found " + describe(token), token);
    }

    std::shared_ptr<const Formula::Node> parseCall(const Token& nameToken) {
        const FnInfo* info = findFunction(nameToken.text);
        if (!info) fail("unknown function '" + nameToken.text + "'", nameToken);
        advance(); // '('
        std::vector<std::shared_ptr<const Formula::Node>> args;
        if (peek().kind != TokenKind::RParen) {
            args.push_back(parseExpression());
            while (peek().kind == TokenKind::Comma) {
                advance();
                args.push_back(parseExpression());
            }
        }
        expect(TokenKind::RParen, std::string("')' after the arguments of ") + std::string(info->label));
        if (args.size() < info->minArgs || args.size() > info->maxArgs) {
            const std::string wanted = info->minArgs == info->maxArgs
                ? std::to_string(info->minArgs)
                : ("at least " + std::to_string(info->minArgs));
            fail(std::string(info->label) + " takes " + wanted + " argument(s) but got " + std::to_string(args.size()), nameToken);
        }
        return makeNode({Formula::Node::Call{info->fn, std::move(args)}});
    }

    std::vector<Token> tokens_;
    size_t index_ = 0;
    int depth_ = 0;
    std::set<std::string> defined_;
    std::set<std::string> seenFree_;
};

} // namespace

Formula::Formula(std::string source,
                 std::vector<Step> steps,
                 std::shared_ptr<const Node> result,
                 std::vector<std::string> variables,
                 std::vector<std::string> stepNames,
                 int nodeCount)
    : source_(std::move(source)),
      steps_(std::move(steps)),
      result_(std::move(result)),
      variables_(std::move(variables)),
      stepNames_(std::move(stepNames)),
      nodeCount_(nodeCount) {}

Formula Formula::parse(std::string_view source) {
    if (source.size() > kMaxSourceLength) {
        throw FormulaException("formula is longer than " + std::to_string(kMaxSourceLength) + " characters");
    }
    bool allSpace = true;
    for (unsigned char c : source) {
        if (!isAsciiSpace(c)) { allSpace = false; break; }
    }
    if (allSpace) {
        throw FormulaException("formula is empty");
    }
    Parser parser(source);
    auto [steps, result] = parser.parseProgram();
    return Formula(std::string(source), std::move(steps), std::move(result),
                   std::move(parser.freeVariables), std::move(parser.stepNames_), parser.nodes);
}

int64_t Formula::evaluate(const EnvFn& env) const {
    std::map<std::string, int64_t> locals;
    for (const auto& step : steps_) {
        locals[step.name] = evalNode(*step.expr, locals, env, source_);
    }
    return evalNode(*result_, locals, env, source_);
}

} // namespace morgana::domain::game
