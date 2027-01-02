#include "morgana/protocol/Base64Codec.hpp"

#include <array>

namespace morgana::protocol {

namespace {

constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

const std::array<int, 256>& decodeTable() noexcept {
    static const std::array<int, 256> kTable = [] {
        std::array<int, 256> t{};
        t.fill(-1);
        for (size_t i = 0; i < kAlphabet.size(); ++i) {
            t[static_cast<unsigned char>(kAlphabet[i])] = static_cast<int>(i);
        }
        return t;
    }();
    return kTable;
}

int decodeChar(unsigned char c) noexcept {
    return decodeTable()[c];
}

} // namespace

std::string Base64Codec::encode(const uint8_t* bytes, size_t len) {
    if (len == 0 || bytes == nullptr) return {};
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    size_t i = 0;
    while (i < len) {
        const uint32_t b0 = bytes[i];
        const bool has1 = (i + 1) < len;
        const bool has2 = (i + 2) < len;
        const uint32_t b1 = has1 ? bytes[i + 1] : 0u;
        const uint32_t b2 = has2 ? bytes[i + 2] : 0u;
        const uint32_t triplet = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kAlphabet[(triplet >> 18) & 0x3Fu]);
        out.push_back(kAlphabet[(triplet >> 12) & 0x3Fu]);
        out.push_back(has1 ? kAlphabet[(triplet >> 6) & 0x3Fu] : '=');
        out.push_back(has2 ? kAlphabet[triplet & 0x3Fu] : '=');
        i += 3;
    }
    return out;
}

std::string Base64Codec::encode(const std::vector<uint8_t>& bytes) {
    return encode(bytes.data(), bytes.size());
}

std::optional<std::vector<uint8_t>> Base64Codec::decodeOrNull(std::string_view input) {
    if (input.empty()) return std::vector<uint8_t>{};
    if (input.size() % 4 != 0) return std::nullopt;
    const size_t len = input.size();
    size_t pad = 0;
    if (len >= 2 && input[len - 2] == '=' && input[len - 1] == '=') pad = 2;
    else if (input[len - 1] == '=') pad = 1;

    std::vector<uint8_t> out;
    out.reserve((len / 4) * 3 - pad);
    for (size_t i = 0; i < len; i += 4) {
        const int c0 = decodeChar(static_cast<unsigned char>(input[i]));
        const int c1 = decodeChar(static_cast<unsigned char>(input[i + 1]));
        if (c0 < 0 || c1 < 0) return std::nullopt;
        const bool isLast = (i + 4 == len);
        const char ch2 = input[i + 2];
        const char ch3 = input[i + 3];
        if (!isLast && (ch2 == '=' || ch3 == '=')) return std::nullopt;
        if (ch2 == '=' && ch3 != '=') return std::nullopt;
        const int c2 = (ch2 == '=') ? 0 : decodeChar(static_cast<unsigned char>(ch2));
        const int c3 = (ch3 == '=') ? 0 : decodeChar(static_cast<unsigned char>(ch3));
        if (c2 < 0 || c3 < 0) return std::nullopt;
        const uint32_t triplet = (static_cast<uint32_t>(c0) << 18) |
                                 (static_cast<uint32_t>(c1) << 12) |
                                 (static_cast<uint32_t>(c2) << 6) |
                                 static_cast<uint32_t>(c3);
        out.push_back(static_cast<uint8_t>((triplet >> 16) & 0xFFu));
        if (ch2 != '=') out.push_back(static_cast<uint8_t>((triplet >> 8) & 0xFFu));
        if (ch3 != '=') out.push_back(static_cast<uint8_t>(triplet & 0xFFu));
    }
    return out;
}

} // namespace morgana::protocol
