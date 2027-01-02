#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace morgana::persistence {

// Exact port of server-persistence/.../AddressRange.kt.
// Numeric-only IPv4/IPv6 CIDR parser and matcher (never performs DNS lookups).
class AddressRange {
public:
    static std::optional<AddressRange> parse(std::string_view text);
    static std::optional<std::vector<uint8_t>> parseLiteralBytes(std::string_view text);

    bool contains(const std::vector<uint8_t>& addressBytes) const noexcept;
    bool containsLiteral(std::string_view literalAddress) const;

    const std::vector<uint8_t>& network() const noexcept { return network_; }
    int prefixBits() const noexcept { return prefixBits_; }

private:
    AddressRange(std::vector<uint8_t> network, int prefixBits)
        : network_(std::move(network)), prefixBits_(prefixBits) {}

    std::vector<uint8_t> network_;
    int prefixBits_ = 0;
};

} // namespace morgana::persistence
