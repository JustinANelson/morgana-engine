#include "morgana/script/LuaPatternLiteralCheck.hpp"
#include "morgana/script/LuaPatternLimits.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <variant>

namespace morgana::script {

namespace {

struct TokName {
    std::string text;
    int line = 0;
};

struct TokStr {
    std::string value;
    int line = 0;
};

struct TokPunct {
    std::string text;
    int line = 0;
};

struct TokOther {
    int line = 0;
};

using Tok = std::variant<TokName, TokStr, TokPunct, TokOther>;

bool isAsciiLetter(unsigned char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isAsciiDigit(unsigned char c) noexcept {
    return c >= '0' && c <= '9';
}

bool isAsciiSpace(unsigned char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

bool isAsciiAlnum(unsigned char c) noexcept {
    return isAsciiLetter(c) || isAsciiDigit(c);
}

bool isPatternFunc(std::string_view name) noexcept {
    for (std::string_view fn : LuaPatternLimits::kPatternFuncs) {
        if (fn == name) return true;
    }
    return false;
}

bool isPunct(const Tok* t, std::string_view text) noexcept {
    if (!t) return false;
    const auto* p = std::get_if<TokPunct>(t);
    return p != nullptr && p->text == text;
}

const Tok* tokAt(const std::vector<Tok>& toks, size_t idx) noexcept {
    return idx < toks.size() ? &toks[idx] : nullptr;
}

int parseHexByte(std::string_view sv) noexcept {
    if (sv.empty()) return -1;
    int val = 0;
    for (char ch : sv) {
        const unsigned char c = static_cast<unsigned char>(ch);
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = 10 + (c - 'a');
        else if (c >= 'A' && c <= 'F') d = 10 + (c - 'A');
        else return -1;
        val = (val << 4) | d;
    }
    return val;
}

int parseDecimalInt(std::string_view sv) noexcept {
    if (sv.empty()) return -1;
    int val = 0;
    for (char ch : sv) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (!isAsciiDigit(c)) return -1;
        val = val * 10 + (c - '0');
    }
    return val;
}

std::vector<Tok> tokenize(std::string_view src) {
    std::vector<Tok> out;
    size_t i = 0;
    int line = 1;
    const size_t n = src.size();

    auto longBracketLevel = [&](size_t at) -> int {
        size_t j = at + 1;
        int level = 0;
        while (j < n && src[j] == '=') {
            ++level;
            ++j;
        }
        return (j < n && src[j] == '[') ? level : -1;
    };

    auto readLong = [&](size_t at, int level) -> std::pair<std::string, size_t> {
        size_t j = at + static_cast<size_t>(level) + 2;
        if (j < n && src[j] == '\r') ++j;
        if (j < n && src[j] == '\n') ++j;
        std::string close = "]";
        close.append(static_cast<size_t>(level), '=');
        close.push_back(']');
        const size_t found = src.find(close, j);
        const size_t end = (found == std::string_view::npos) ? n : found;
        const size_t bodyStart = std::min(j, n);
        std::string body(src.substr(bodyStart, end - bodyStart));
        const size_t spanEnd = std::min(end + close.size(), n);
        for (size_t k = at; k < spanEnd; ++k) {
            if (src[k] == '\n') ++line;
        }
        return {std::move(body), spanEnd};
    };

    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(src[i]);
        if (c == '\n') {
            ++line;
            ++i;
        } else if (isAsciiSpace(c)) {
            ++i;
        } else if (c == '-' && i + 1 < n && src[i + 1] == '-') {
            if (i + 2 < n && src[i + 2] == '[') {
                const int level = longBracketLevel(i + 2);
                if (level >= 0) {
                    i = readLong(i + 2, level).second;
                    continue;
                }
            }
            while (i < n && src[i] != '\n') ++i;
        } else if (c == '[' && longBracketLevel(i) >= 0) {
            const int startLine = line;
            auto [body, next] = readLong(i, longBracketLevel(i));
            out.emplace_back(TokStr{std::move(body), startLine});
            i = next;
        } else if (c == '"' || c == '\'') {
            const int startLine = line;
            const char quote = static_cast<char>(c);
            std::string sb;
            ++i;
            while (i < n && src[i] != quote && src[i] != '\n') {
                if (src[i] == '\\' && i + 1 < n) {
                    const char e = src[i + 1];
                    i += 2;
                    switch (e) {
                        case 'n': sb.push_back('\n'); break;
                        case 't': sb.push_back('\t'); break;
                        case 'r': sb.push_back('\r'); break;
                        case 'a': sb.push_back('\a'); break;
                        case 'b': sb.push_back('\b'); break;
                        case 'f': sb.push_back('\f'); break;
                        case 'v': sb.push_back('\v'); break;
                        case '\n': sb.push_back('\n'); ++line; break;
                        case 'x': {
                            const size_t avail = std::min<size_t>(2, n - i);
                            const int val = parseHexByte(src.substr(i, avail));
                            if (val >= 0) sb.push_back(static_cast<char>(val));
                            i += avail;
                            break;
                        }
                        case 'z':
                            while (i < n && isAsciiSpace(static_cast<unsigned char>(src[i]))) {
                                if (src[i] == '\n') ++line;
                                ++i;
                            }
                            break;
                        default:
                            if (isAsciiDigit(static_cast<unsigned char>(e))) {
                                const size_t startDigit = i - 1;
                                size_t j = startDigit;
                                const size_t end = std::min(j + 3, n);
                                while (j < end && isAsciiDigit(static_cast<unsigned char>(src[j]))) ++j;
                                const int val = parseDecimalInt(src.substr(startDigit, j - startDigit));
                                if (val >= 0) sb.push_back(static_cast<char>(val & 0xFF));
                                i = j;
                            } else {
                                sb.push_back(e);
                            }
                            break;
                    }
                } else {
                    sb.push_back(src[i]);
                    ++i;
                }
            }
            if (i < n && src[i] == quote) ++i;
            out.emplace_back(TokStr{std::move(sb), startLine});
        } else if (isAsciiLetter(c) || c == '_') {
            const size_t s = i;
            while (i < n && (isAsciiAlnum(static_cast<unsigned char>(src[i])) || src[i] == '_')) ++i;
            out.emplace_back(TokName{std::string(src.substr(s, i - s)), line});
        } else if (isAsciiDigit(c)) {
            while (i < n) {
                const unsigned char cur = static_cast<unsigned char>(src[i]);
                const char prev = (i > 0) ? src[i - 1] : '\0';
                const bool isExpSign = (cur == '+' || cur == '-') &&
                    (prev == 'e' || prev == 'E' || prev == 'p' || prev == 'P');
                if (isAsciiAlnum(cur) || cur == '.' || isExpSign) ++i;
                else break;
            }
            out.emplace_back(TokOther{line});
        } else if (c == '.') {
            size_t j = i;
            while (j < n && src[j] == '.' && (j - i) < 3) ++j;
            out.emplace_back(TokPunct{std::string(src.substr(i, j - i)), line});
            i = j;
        } else if (c == ':' && i + 1 < n && src[i + 1] == ':') {
            out.emplace_back(TokPunct{"::", line});
            i += 2;
        } else {
            out.emplace_back(TokPunct{std::string(1, static_cast<char>(c)), line});
            ++i;
        }
    }
    return out;
}

std::vector<std::vector<Tok>> splitArgs(const std::vector<Tok>& toks, size_t start) {
    std::vector<std::vector<Tok>> args;
    std::vector<Tok> cur;
    int depth = 0;
    size_t i = start;
    while (i < toks.size()) {
        const auto& t = toks[i];
        if (const auto* p = std::get_if<TokPunct>(&t)) {
            if (p->text == "(" || p->text == "{" || p->text == "[") {
                ++depth;
            } else if (p->text == ")" || p->text == "}" || p->text == "]") {
                if (depth == 0) {
                    if (!cur.empty() || !args.empty()) args.push_back(std::move(cur));
                    return args;
                }
                --depth;
            } else if (p->text == "," && depth == 0) {
                args.push_back(std::move(cur));
                cur.clear();
                ++i;
                continue;
            }
        }
        cur.push_back(t);
        ++i;
    }
    return args;
}

void checkCall(
    std::string_view fn,
    const std::vector<std::vector<Tok>>& args,
    size_t patternIndex,
    std::vector<PatternLiteralViolation>& out
) {
    if (patternIndex >= args.size() || args[patternIndex].size() != 1) return;
    const auto* pat = std::get_if<TokStr>(&args[patternIndex][0]);
    if (!pat) return;

    if (fn == "find" && patternIndex + 2 < args.size()) {
        const auto& plain = args[patternIndex + 2];
        if (plain.size() != 1) return;
        const auto* only = std::get_if<TokName>(&plain[0]);
        if (!only || (only->text != "false" && only->text != "nil")) return;
    }

    if (auto msg = LuaPatternLimits::patternViolation(fn, pat->value)) {
        out.push_back(PatternLiteralViolation{pat->line, std::move(*msg)});
    }
}

} // namespace

std::vector<PatternLiteralViolation> LuaPatternLiteralCheck::check(std::string_view source) {
    const auto toks = tokenize(source);
    std::vector<PatternLiteralViolation> out;
    size_t i = 0;
    while (i < toks.size()) {
        const auto& t = toks[i];
        // string . NAME (
        if (const auto* nm = std::get_if<TokName>(&t);
            nm && nm->text == "string" && isPunct(tokAt(toks, i + 1), ".")) {
            const auto* fnTok = tokAt(toks, i + 2);
            if (const auto* fn = fnTok ? std::get_if<TokName>(fnTok) : nullptr;
                fn && isPatternFunc(fn->text) && isPunct(tokAt(toks, i + 3), "(")) {
                auto args = splitArgs(toks, i + 4);
                checkCall(fn->text, args, 1, out);
                i += 4;
                continue;
            }
        }
        // : NAME ( ... )  or  : NAME "literal"
        if (isPunct(&t, ":")) {
            const auto* fnTok = tokAt(toks, i + 1);
            if (const auto* fn = fnTok ? std::get_if<TokName>(fnTok) : nullptr;
                fn && isPatternFunc(fn->text)) {
                const auto* next = tokAt(toks, i + 2);
                if (isPunct(next, "(")) {
                    auto args = splitArgs(toks, i + 3);
                    checkCall(fn->text, args, 0, out);
                } else if (const auto* lit = next ? std::get_if<TokStr>(next) : nullptr) {
                    std::vector<std::vector<Tok>> oneArg;
                    oneArg.push_back({*lit});
                    checkCall(fn->text, oneArg, 0, out);
                }
                i += 2;
                continue;
            }
        }
        ++i;
    }
    return out;
}

} // namespace morgana::script
