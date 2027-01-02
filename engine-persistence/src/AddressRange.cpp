#include "morgana/persistence/AddressRange.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <string>

namespace morgana::persistence {

namespace {

std::string_view trimWs(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

std::optional<std::array<uint8_t, 4>> parseIpv4(std::string_view s) noexcept {
    std::array<uint8_t, 4> out{};
    size_t start = 0;
    for (size_t i = 0; i < 4; ++i) {
        size_t dot = (i < 3) ? s.find('.', start) : std::string_view::npos;
        if (i < 3 && dot == std::string_view::npos) return std::nullopt;
        if (i == 3 && s.find('.', start) != std::string_view::npos) return std::nullopt;
        std::string_view part = (i < 3) ? s.substr(start, dot - start) : s.substr(start);
        if (part.empty() || part.size() > 3) return std::nullopt;
        int val = 0;
        for (char c : part) {
            if (c < '0' || c > '9') return std::nullopt;
            val = val * 10 + (c - '0');
        }
        if (val > 255) return std::nullopt;
        out[i] = static_cast<uint8_t>(val);
        start = dot + 1;
    }
    return out;
}

std::optional<uint16_t> parseHexGroup(std::string_view s) noexcept {
    if (s.empty() || s.size() > 4) return std::nullopt;
    uint16_t val = 0;
    for (char c : s) {
        uint16_t d = 0;
        if (c >= '0' && c <= '9') d = static_cast<uint16_t>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<uint16_t>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = static_cast<uint16_t>(c - 'A' + 10);
        else return std::nullopt;
        val = static_cast<uint16_t>((val << 4) | d);
    }
    return val;
}

std::optional<std::vector<uint8_t>> parseIpv6(std::string_view s) {
    if (s.empty() || s.find(':') == std::string_view::npos) return std::nullopt;
    for (char c : s) {
        const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                        (c >= 'A' && c <= 'F') || c == ':' || c == '.';
        if (!ok) return std::nullopt;
    }

    auto parseSide = [](std::string_view side, std::vector<uint16_t>& groups, bool allowIpv4Tail) -> bool {
        if (side.empty()) return true;
        size_t pos = 0;
        while (pos <= side.size()) {
            size_t colon = side.find(':', pos);
            std::string_view token = (colon == std::string_view::npos) ? side.substr(pos) : side.substr(pos, colon - pos);
            if (token.empty()) return false;
            if (token.find('.') != std::string_view::npos) {
                if (!allowIpv4Tail || colon != std::string_view::npos) return false;
                auto v4 = parseIpv4(token);
                if (!v4.has_value()) return false;
                groups.push_back(static_cast<uint16_t>(((*v4)[0] << 8) | (*v4)[1]));
                groups.push_back(static_cast<uint16_t>(((*v4)[2] << 8) | (*v4)[3]));
                return true;
            }
            auto g = parseHexGroup(token);
            if (!g.has_value()) return false;
            groups.push_back(*g);
            if (colon == std::string_view::npos) break;
            pos = colon + 1;
        }
        return true;
    };

    const size_t dbl = s.find("::");
    std::vector<uint16_t> head, tail;
    if (dbl != std::string_view::npos) {
        if (s.find("::", dbl + 2) != std::string_view::npos) return std::nullopt;
        if (!parseSide(s.substr(0, dbl), head, false)) return std::nullopt;
        if (!parseSide(s.substr(dbl + 2), tail, true)) return std::nullopt;
        if (head.size() + tail.size() >= 8) return std::nullopt;
    } else {
        if (!parseSide(s, head, true)) return std::nullopt;
        if (head.size() != 8) return std::nullopt;
    }

    std::array<uint16_t, 8> words{};
    for (size_t i = 0; i < head.size(); ++i) words[i] = head[i];
    for (size_t i = 0; i < tail.size(); ++i) words[8 - tail.size() + i] = tail[i];

    // Match InetAddress.getByName for IPv4-mapped IPv6 (::ffff:a.b.c.d -> 4-byte IPv4).
    const bool isV4Mapped = words[0] == 0 && words[1] == 0 && words[2] == 0 &&
                            words[3] == 0 && words[4] == 0 && words[5] == 0xFFFF;
    if (isV4Mapped) {
        return std::vector<uint8_t>{
            static_cast<uint8_t>(words[6] >> 8), static_cast<uint8_t>(words[6] & 0xFF),
            static_cast<uint8_t>(words[7] >> 8), static_cast<uint8_t>(words[7] & 0xFF),
        };
    }

    std::vector<uint8_t> out(16);
    for (size_t i = 0; i < 8; ++i) {
        out[i * 2] = static_cast<uint8_t>(words[i] >> 8);
        out[i * 2 + 1] = static_cast<uint8_t>(words[i] & 0xFF);
    }
    return out;
}

} // namespace

std::optional<std::vector<uint8_t>> AddressRange::parseLiteralBytes(std::string_view text) {
    std::string_view t = trimWs(text);
    if (t.size() >= 2 && t.front() == '[' && t.back() == ']') {
        t.remove_prefix(1);
        t.remove_suffix(1);
    }
    if (t.find(':') != std::string_view::npos) {
        return parseIpv6(t);
    }
    if (auto v4 = parseIpv4(t); v4.has_value()) {
        return std::vector<uint8_t>{(*v4)[0], (*v4)[1], (*v4)[2], (*v4)[3]};
    }
    return std::nullopt;
}

std::optional<AddressRange> AddressRange::parse(std::string_view text) {
    std::string_view trimmed = trimWs(text);
    const size_t slash = trimmed.find('/');
    std::string_view addrPart = (slash == std::string_view::npos) ? trimmed : trimmed.substr(0, slash);
    auto addr = parseLiteralBytes(addrPart);
    if (!addr.has_value()) return std::nullopt;
    const int maxBits = static_cast<int>(addr->size() * 8);
    int prefix = maxBits;
    if (slash != std::string_view::npos) {
        std::string_view p = trimmed.substr(slash + 1);
        if (p.empty()) return std::nullopt;
        const auto [ptr, ec] = std::from_chars(p.data(), p.data() + p.size(), prefix);
        if (ec != std::errc{} || ptr != p.data() + p.size()) return std::nullopt;
    }
    if (prefix < 0 || prefix > maxBits) return std::nullopt;
    return AddressRange(std::move(*addr), prefix);
}

bool AddressRange::contains(const std::vector<uint8_t>& addressBytes) const noexcept {
    if (addressBytes.size() != network_.size()) return false;
    int remaining = prefixBits_;
    size_t i = 0;
    while (remaining > 0) {
        const uint8_t mask = (remaining >= 8)
            ? static_cast<uint8_t>(0xFF)
            : static_cast<uint8_t>((0xFFu << (8 - remaining)) & 0xFFu);
        if ((addressBytes[i] & mask) != (network_[i] & mask)) return false;
        remaining -= 8;
        ++i;
    }
    return true;
}

bool AddressRange::containsLiteral(std::string_view literalAddress) const {
    auto bytes = parseLiteralBytes(literalAddress);
    return bytes.has_value() && contains(*bytes);
}

} // namespace morgana::persistence
