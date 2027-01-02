#include "morgana/protocol/CryptoSha256.hpp"

#include <algorithm>
#include <array>
#include <cstring>

namespace morgana::protocol {

namespace {

constexpr std::array<uint32_t, 64> kRoundConstants = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

constexpr char kHexDigits[] = "0123456789abcdef";
constexpr char kBase64UrlAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

inline uint32_t rotr(uint32_t x, uint32_t n) noexcept {
    return (x >> n) | (x << (32u - n));
}

struct Sha256Ctx {
    std::array<uint32_t, 8> state = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
    };
    uint64_t bitLen = 0;
    std::array<uint8_t, 64> block{};
    size_t blockLen = 0;

    void transform(const uint8_t* data) noexcept {
        uint32_t w[64];
        for (size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(data[i * 4]) << 24) |
                   (static_cast<uint32_t>(data[i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(data[i * 4 + 2]) << 8) |
                   static_cast<uint32_t>(data[i * 4 + 3]);
        }
        for (size_t i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (size_t i = 0; i < 64; ++i) {
            const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const uint32_t ch = (e & f) ^ ((~e) & g);
            const uint32_t temp1 = h + s1 + ch + kRoundConstants[i] + w[i];
            const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const uint32_t temp2 = s0 + maj;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }

    void update(const uint8_t* data, size_t len) noexcept {
        for (size_t i = 0; i < len; ++i) {
            block[blockLen++] = data[i];
            if (blockLen == 64) {
                transform(block.data());
                bitLen += 512;
                blockLen = 0;
            }
        }
    }

    std::array<uint8_t, 32> finalize() noexcept {
        bitLen += static_cast<uint64_t>(blockLen) * 8u;
        block[blockLen++] = 0x80u;
        if (blockLen > 56) {
            while (blockLen < 64) block[blockLen++] = 0;
            transform(block.data());
            blockLen = 0;
        }
        while (blockLen < 56) block[blockLen++] = 0;
        for (int i = 7; i >= 0; --i) {
            block[blockLen++] = static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFu);
        }
        transform(block.data());
        std::array<uint8_t, 32> out{};
        for (size_t i = 0; i < 8; ++i) {
            out[i * 4] = static_cast<uint8_t>((state[i] >> 24) & 0xFFu);
            out[i * 4 + 1] = static_cast<uint8_t>((state[i] >> 16) & 0xFFu);
            out[i * 4 + 2] = static_cast<uint8_t>((state[i] >> 8) & 0xFFu);
            out[i * 4 + 3] = static_cast<uint8_t>(state[i] & 0xFFu);
        }
        return out;
    }
};

int decodeBase64UrlChar(unsigned char c) noexcept {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return 26 + (c - 'a');
    if (c >= '0' && c <= '9') return 52 + (c - '0');
    if (c == '-') return 62;
    if (c == '_') return 63;
    return -1;
}

} // namespace

std::array<uint8_t, 32> CryptoSha256::sha256(const uint8_t* data, size_t len) {
    Sha256Ctx ctx;
    if (len > 0 && data != nullptr) ctx.update(data, len);
    return ctx.finalize();
}

std::array<uint8_t, 32> CryptoSha256::sha256(std::string_view text) {
    return sha256(reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

std::array<uint8_t, 32> CryptoSha256::sha256(const std::vector<uint8_t>& bytes) {
    return sha256(bytes.data(), bytes.size());
}

std::string CryptoSha256::sha256Hex(const uint8_t* data, size_t len) {
    const auto d = sha256(data, len);
    std::string out;
    out.resize(64);
    for (size_t i = 0; i < 32; ++i) {
        out[i * 2] = kHexDigits[(d[i] >> 4) & 0xFu];
        out[i * 2 + 1] = kHexDigits[d[i] & 0xFu];
    }
    return out;
}

std::string CryptoSha256::sha256Hex(std::string_view text) {
    return sha256Hex(reinterpret_cast<const uint8_t*>(text.data()), text.size());
}

std::string CryptoSha256::sha256Hex(const std::vector<uint8_t>& bytes) {
    return sha256Hex(bytes.data(), bytes.size());
}

std::array<uint8_t, 32> CryptoSha256::hmacSha256(
    const uint8_t* key, size_t keyLen,
    const uint8_t* msg, size_t msgLen
) {
    std::array<uint8_t, 64> keyBlock{};
    if (keyLen > 64) {
        const auto hk = sha256(key, keyLen);
        std::memcpy(keyBlock.data(), hk.data(), 32);
    } else if (keyLen > 0 && key != nullptr) {
        std::memcpy(keyBlock.data(), key, keyLen);
    }
    std::array<uint8_t, 64> ipad{};
    std::array<uint8_t, 64> opad{};
    for (size_t i = 0; i < 64; ++i) {
        ipad[i] = static_cast<uint8_t>(keyBlock[i] ^ 0x36u);
        opad[i] = static_cast<uint8_t>(keyBlock[i] ^ 0x5cu);
    }
    Sha256Ctx inner;
    inner.update(ipad.data(), 64);
    if (msgLen > 0 && msg != nullptr) inner.update(msg, msgLen);
    const auto innerHash = inner.finalize();

    Sha256Ctx outer;
    outer.update(opad.data(), 64);
    outer.update(innerHash.data(), 32);
    return outer.finalize();
}

std::vector<uint8_t> CryptoSha256::pbkdf2HmacSha256(
    std::string_view password,
    const uint8_t* salt, size_t saltLen,
    int iterations,
    size_t dkLen
) {
    if (iterations <= 0 || dkLen == 0) return {};
    const auto* pwdBytes = reinterpret_cast<const uint8_t*>(password.data());
    const size_t pwdLen = password.size();

    const size_t blocks = (dkLen + 31) / 32;
    std::vector<uint8_t> out;
    out.reserve(blocks * 32);

    std::vector<uint8_t> saltBlock(saltLen + 4, 0);
    if (saltLen > 0 && salt != nullptr) {
        std::memcpy(saltBlock.data(), salt, saltLen);
    }

    for (size_t b = 1; b <= blocks; ++b) {
        saltBlock[saltLen] = static_cast<uint8_t>((b >> 24) & 0xFFu);
        saltBlock[saltLen + 1] = static_cast<uint8_t>((b >> 16) & 0xFFu);
        saltBlock[saltLen + 2] = static_cast<uint8_t>((b >> 8) & 0xFFu);
        saltBlock[saltLen + 3] = static_cast<uint8_t>(b & 0xFFu);

        auto u = hmacSha256(pwdBytes, pwdLen, saltBlock.data(), saltBlock.size());
        auto t = u;
        for (int i = 1; i < iterations; ++i) {
            u = hmacSha256(pwdBytes, pwdLen, u.data(), u.size());
            for (size_t k = 0; k < 32; ++k) t[k] = static_cast<uint8_t>(t[k] ^ u[k]);
        }
        out.insert(out.end(), t.begin(), t.end());
    }
    out.resize(dkLen);
    return out;
}

bool CryptoSha256::constantTimeEquals(
    const uint8_t* a, size_t aLen,
    const uint8_t* b, size_t bLen
) noexcept {
    if (aLen != bLen) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < aLen; ++i) {
        diff = static_cast<uint8_t>(diff | (a[i] ^ b[i]));
    }
    return diff == 0;
}

std::string CryptoSha256::base64UrlEncode(const uint8_t* data, size_t len) {
    if (len == 0 || data == nullptr) return {};
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    size_t i = 0;
    while (i < len) {
        const uint32_t b0 = data[i];
        const bool has1 = (i + 1) < len;
        const bool has2 = (i + 2) < len;
        const uint32_t b1 = has1 ? data[i + 1] : 0u;
        const uint32_t b2 = has2 ? data[i + 2] : 0u;
        const uint32_t triplet = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kBase64UrlAlphabet[(triplet >> 18) & 0x3Fu]);
        out.push_back(kBase64UrlAlphabet[(triplet >> 12) & 0x3Fu]);
        if (has1) out.push_back(kBase64UrlAlphabet[(triplet >> 6) & 0x3Fu]);
        if (has2) out.push_back(kBase64UrlAlphabet[triplet & 0x3Fu]);
        i += 3;
    }
    return out;
}

std::string CryptoSha256::base64UrlEncode(const std::vector<uint8_t>& bytes) {
    return base64UrlEncode(bytes.data(), bytes.size());
}

std::optional<std::vector<uint8_t>> CryptoSha256::base64UrlDecodeOrNull(std::string_view input) {
    if (input.empty()) return std::vector<uint8_t>{};
    while (!input.empty() && input.back() == '=') input.remove_suffix(1);
    const size_t rem = input.size() % 4;
    if (rem == 1) return std::nullopt;
    std::string padded(input);
    if (rem == 2) padded.append("==");
    else if (rem == 3) padded.push_back('=');

    const size_t len = padded.size();
    size_t pad = 0;
    if (len >= 2 && padded[len - 2] == '=' && padded[len - 1] == '=') pad = 2;
    else if (len >= 1 && padded[len - 1] == '=') pad = 1;

    std::vector<uint8_t> out;
    out.reserve((len / 4) * 3 - pad);
    for (size_t i = 0; i < len; i += 4) {
        const int c0 = decodeBase64UrlChar(static_cast<unsigned char>(padded[i]));
        const int c1 = decodeBase64UrlChar(static_cast<unsigned char>(padded[i + 1]));
        if (c0 < 0 || c1 < 0) return std::nullopt;
        const bool isLast = (i + 4 == len);
        const char ch2 = padded[i + 2];
        const char ch3 = padded[i + 3];
        if (!isLast && (ch2 == '=' || ch3 == '=')) return std::nullopt;
        if (ch2 == '=' && ch3 != '=') return std::nullopt;
        const int c2 = (ch2 == '=') ? 0 : decodeBase64UrlChar(static_cast<unsigned char>(ch2));
        const int c3 = (ch3 == '=') ? 0 : decodeBase64UrlChar(static_cast<unsigned char>(ch3));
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
