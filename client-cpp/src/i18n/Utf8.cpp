#include "i18n/Utf8.hpp"

namespace morgana::i18n::utf8 {

namespace {
bool isCont(unsigned char c) { return (c & 0xC0) == 0x80; }
}

char32_t next(std::string_view text, std::size_t& pos) {
    const auto c0 = static_cast<unsigned char>(text[pos]);
    if (c0 < 0x80) { ++pos; return c0; }
    int extra = 0;
    char32_t cp = 0;
    char32_t min = 0;
    if ((c0 & 0xE0) == 0xC0) { extra = 1; cp = c0 & 0x1F; min = 0x80; }
    else if ((c0 & 0xF0) == 0xE0) { extra = 2; cp = c0 & 0x0F; min = 0x800; }
    else if ((c0 & 0xF8) == 0xF0) { extra = 3; cp = c0 & 0x07; min = 0x10000; }
    else { ++pos; return kReplacement; }
    if (pos + static_cast<std::size_t>(extra) >= text.size()) {
        ++pos;
        return kReplacement;
    }
    for (int i = 1; i <= extra; ++i) {
        const auto c = static_cast<unsigned char>(text[pos + static_cast<std::size_t>(i)]);
        if (!isCont(c)) { ++pos; return kReplacement; }
        cp = (cp << 6) | (c & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { ++pos; return kReplacement; }
    pos += static_cast<std::size_t>(extra) + 1;
    return cp;
}

void append(std::string& out, char32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = kReplacement;
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::size_t length(std::string_view text) {
    std::size_t n = 0;
    for (std::size_t pos = 0; pos < text.size(); ++n) next(text, pos);
    return n;
}

void popBack(std::string& text) {
    if (text.empty()) return;
    std::size_t start = text.size() - 1;
    // Step back over at most three continuation bytes to the lead byte.
    int steps = 0;
    while (start > 0 && steps < 3 && isCont(static_cast<unsigned char>(text[start]))) { --start; ++steps; }
    std::size_t pos = start;
    next(text, pos);
    // If the lead byte does not own all the bytes to the end, the tail was malformed: drop only the last byte.
    if (pos != text.size()) start = text.size() - 1;
    text.erase(start);
}

std::string_view truncateBytes(std::string_view text, std::size_t maxBytes) {
    if (text.size() <= maxBytes) return text;
    std::size_t pos = 0;
    std::size_t lastGood = 0;
    while (pos < text.size()) {
        std::size_t p = pos;
        next(text, p);
        if (p > maxBytes) break;
        pos = p;
        lastGood = p;
    }
    return text.substr(0, lastGood);
}

std::string_view prefixCodePoints(std::string_view text, std::size_t count) {
    std::size_t pos = 0;
    for (std::size_t i = 0; i < count && pos < text.size(); ++i) next(text, pos);
    return text.substr(0, pos);
}

bool isValid(std::string_view text) {
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t before = pos;
        const char32_t cp = next(text, pos);
        if (cp == kReplacement) {
            // A literal U+FFFD is three bytes; a malformed byte advances by one.
            if (pos - before != 3) return false;
        }
    }
    return true;
}

} // namespace morgana::i18n::utf8
