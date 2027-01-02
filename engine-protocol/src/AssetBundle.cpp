#include "morgana/protocol/AssetBundle.hpp"

#include <cstring>
#include <stdexcept>

namespace morgana::protocol::realms {

namespace {

constexpr char kMagic[4] = {'M', 'A', 'B', '1'};
constexpr char kHex[] = "0123456789ABCDEF";

void putBe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

int32_t readBe32(const uint8_t* bytes, size_t len, size_t& at) {
    if (at + 4 > len) throw std::invalid_argument("asset bundle is truncated");
    const uint32_t u = (static_cast<uint32_t>(bytes[at]) << 24) |
                       (static_cast<uint32_t>(bytes[at + 1]) << 16) |
                       (static_cast<uint32_t>(bytes[at + 2]) << 8) |
                       static_cast<uint32_t>(bytes[at + 3]);
    at += 4;
    return static_cast<int32_t>(u);
}

} // namespace

std::vector<uint8_t> AssetBundle::encode(const std::vector<std::optional<std::vector<uint8_t>>>& files) {
    size_t total = 8;
    for (const auto& f : files) {
        total += 4 + (f.has_value() ? f->size() : 0);
    }
    std::vector<uint8_t> out;
    out.reserve(total);
    for (char c : kMagic) out.push_back(static_cast<uint8_t>(c));
    putBe32(out, static_cast<uint32_t>(files.size()));
    for (const auto& f : files) {
        if (!f.has_value()) {
            putBe32(out, static_cast<uint32_t>(kNotIncluded));
            continue;
        }
        putBe32(out, static_cast<uint32_t>(f->size()));
        out.insert(out.end(), f->begin(), f->end());
    }
    return out;
}

std::vector<std::optional<std::vector<uint8_t>>> AssetBundle::decode(const uint8_t* bytes, size_t len, size_t expected) {
    if (len < 8 || bytes == nullptr || std::memcmp(bytes, kMagic, 4) != 0) {
        throw std::invalid_argument("not an asset bundle");
    }
    size_t at = 4;
    const int32_t count = readBe32(bytes, len, at);
    if (count < 0 || static_cast<size_t>(count) != expected) {
        throw std::invalid_argument(
            "asset bundle holds " + std::to_string(count) + " files, expected " + std::to_string(expected)
        );
    }
    std::vector<std::optional<std::vector<uint8_t>>> out;
    out.reserve(static_cast<size_t>(count));
    for (int32_t i = 0; i < count; ++i) {
        const int32_t entryLen = readBe32(bytes, len, at);
        if (entryLen == kNotIncluded) {
            out.emplace_back(std::nullopt);
            continue;
        }
        if (entryLen < 0 || static_cast<size_t>(entryLen) > len - at) {
            throw std::invalid_argument("asset bundle entry " + std::to_string(i) + " is truncated");
        }
        std::vector<uint8_t> data(bytes + at, bytes + at + static_cast<size_t>(entryLen));
        at += static_cast<size_t>(entryLen);
        out.emplace_back(std::move(data));
    }
    return out;
}

std::vector<std::optional<std::vector<uint8_t>>> AssetBundle::decode(const std::vector<uint8_t>& bytes, size_t expected) {
    return decode(bytes.data(), bytes.size(), expected);
}

std::string AssetBundle::encodeQueryValue(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        const bool safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                          c == '-' || c == '_' || c == '.' || c == '~' || c == '/';
        if (safe) {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xFu]);
            out.push_back(kHex[c & 0xFu]);
        }
    }
    return out;
}

} // namespace morgana::protocol::realms
