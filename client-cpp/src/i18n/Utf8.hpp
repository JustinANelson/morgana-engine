#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// UTF-8 helpers for text that may hold any language. Every string in the client is UTF-8; these walk it by code point
// so drawing, measuring and editing never split a character in half. Malformed bytes decode as U+FFFD, one byte each.
namespace morgana::i18n::utf8 {

inline constexpr char32_t kReplacement = 0xFFFD;

/** Decodes the code point starting at [pos] and moves [pos] past it. [pos] must be below text.size(). */
char32_t next(std::string_view text, std::size_t& pos);

/** Appends [cp] to [out] as UTF-8 (invalid code points become U+FFFD). */
void append(std::string& out, char32_t cp);

/** Number of code points in [text]. */
std::size_t length(std::string_view text);

/** Removes the last whole code point of [text]; does nothing on an empty string. */
void popBack(std::string& text);

/** The longest prefix of [text] that is at most [maxBytes] bytes and does not end inside a code point. */
std::string_view truncateBytes(std::string_view text, std::size_t maxBytes);

/** The first [count] code points of [text]. */
std::string_view prefixCodePoints(std::string_view text, std::size_t count);

/** True when [text] is valid UTF-8. */
bool isValid(std::string_view text);

} // namespace morgana::i18n::utf8
