#include "morgana/protocol/JsonCbor.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace morgana::protocol {

namespace {

constexpr int kMaxCborDepth = 64;

inline void putByte(std::vector<uint8_t>& out, uint8_t b) {
    out.push_back(b);
}

inline void putBe(std::vector<uint8_t>& out, uint64_t value, int bytes) {
    for (int k = bytes - 1; k >= 0; --k) {
        out.push_back(static_cast<uint8_t>((value >> (8 * k)) & 0xFFu));
    }
}

inline void putHead(std::vector<uint8_t>& out, uint8_t major, uint64_t value) {
    const uint8_t m = static_cast<uint8_t>(major << 5);
    if (value < 24u) {
        putByte(out, static_cast<uint8_t>(m | value));
    } else if (value <= 0xFFu) {
        putByte(out, static_cast<uint8_t>(m | 24u));
        putByte(out, static_cast<uint8_t>(value));
    } else if (value <= 0xFFFFu) {
        putByte(out, static_cast<uint8_t>(m | 25u));
        putBe(out, value, 2);
    } else if (value <= 0xFFFFFFFFu) {
        putByte(out, static_cast<uint8_t>(m | 26u));
        putBe(out, value, 4);
    } else {
        putByte(out, static_cast<uint8_t>(m | 27u));
        putBe(out, value, 8);
    }
}

inline void putSignedInt(std::vector<uint8_t>& out, int64_t v) {
    if (v >= 0) {
        putHead(out, 0, static_cast<uint64_t>(v));
    } else {
        // Avoid signed overflow for INT64_MIN: -1 - v = -(v + 1).
        putHead(out, 1, static_cast<uint64_t>(-(v + 1)));
    }
}

inline void putDouble(std::vector<uint8_t>& out, double d) {
    uint64_t bits = 0;
    std::memcpy(&bits, &d, sizeof(bits));
    putByte(out, 0xFBu);
    putBe(out, bits, 8);
}

inline void putText(std::vector<uint8_t>& out, std::string_view utf8) {
    putHead(out, 3, static_cast<uint64_t>(utf8.size()));
    const auto* p = reinterpret_cast<const uint8_t*>(utf8.data());
    out.insert(out.end(), p, p + utf8.size());
}

void appendCodepointUtf8(std::string& dst, uint32_t cp) {
    if (cp < 0x80u) {
        dst.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
        dst.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        dst.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        dst.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        dst.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

uint32_t parseHex4(std::string_view s, size_t at) {
    if (at + 4 > s.size()) throw std::invalid_argument("truncated unicode escape");
    uint32_t val = 0;
    for (size_t k = 0; k < 4; ++k) {
        const char ch = s[at + k];
        uint32_t d = 0;
        if (ch >= '0' && ch <= '9') d = static_cast<uint32_t>(ch - '0');
        else if (ch >= 'a' && ch <= 'f') d = 10u + static_cast<uint32_t>(ch - 'a');
        else if (ch >= 'A' && ch <= 'F') d = 10u + static_cast<uint32_t>(ch - 'A');
        else throw std::invalid_argument("invalid hex digit in unicode escape");
        val = (val << 4) | d;
    }
    return val;
}

class Transcoder {
public:
    explicit Transcoder(std::string_view text) : t_(text) {
        out_.reserve((t_.size() * 3) / 4 + 16);
    }

    std::vector<uint8_t> run() {
        value(0);
        ws();
        if (i_ != t_.size()) throw std::invalid_argument("trailing characters after JSON value");
        return std::move(out_);
    }

private:
    std::string_view t_;
    size_t i_ = 0;
    std::vector<uint8_t> out_;
    std::string buf_;

    void ws() noexcept {
        while (i_ < t_.size()) {
            const char c = t_[i_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++i_;
            else break;
        }
    }

    void expect(char c) {
        if (i_ >= t_.size() || t_[i_] != c) {
            throw std::invalid_argument(std::string("expected '") + c + "' at " + std::to_string(i_));
        }
        ++i_;
    }

    void value(int depth = 0) {
        if (depth > kMaxCborDepth) throw std::invalid_argument("maximum nesting depth exceeded");
        ws();
        if (i_ >= t_.size()) throw std::invalid_argument("truncated JSON");
        const char c = t_[i_];
        if (c == '{') {
            ++i_;
            putByte(out_, 0xBFu);
            ws();
            if (i_ < t_.size() && t_[i_] == '}') {
                ++i_;
            } else {
                while (true) {
                    ws();
                    stringToken();
                    ws();
                    expect(':');
                    value(depth + 1);
                    ws();
                    if (i_ < t_.size() && t_[i_] == ',') {
                        ++i_;
                        continue;
                    }
                    expect('}');
                    break;
                }
            }
            putByte(out_, 0xFFu);
        } else if (c == '[') {
            ++i_;
            putByte(out_, 0x9Fu);
            ws();
            if (i_ < t_.size() && t_[i_] == ']') {
                ++i_;
            } else {
                while (true) {
                    value(depth + 1);
                    ws();
                    if (i_ < t_.size() && t_[i_] == ',') {
                        ++i_;
                        continue;
                    }
                    expect(']');
                    break;
                }
            }
            putByte(out_, 0xFFu);
        } else if (c == '"') {
            stringToken();
        } else if (c == 't') {
            if (t_.substr(i_, 4) != "true") throw std::invalid_argument("bad literal at " + std::to_string(i_));
            i_ += 4;
            putByte(out_, 0xF5u);
        } else if (c == 'f') {
            if (t_.substr(i_, 5) != "false") throw std::invalid_argument("bad literal at " + std::to_string(i_));
            i_ += 5;
            putByte(out_, 0xF4u);
        } else if (c == 'n') {
            if (t_.substr(i_, 4) != "null") throw std::invalid_argument("bad literal at " + std::to_string(i_));
            i_ += 4;
            putByte(out_, 0xF6u);
        } else if (c == '-' || (c >= '0' && c <= '9')) {
            numberToken();
        } else {
            throw std::invalid_argument(std::string("unexpected '") + c + "' at " + std::to_string(i_));
        }
    }

    void numberToken() {
        const size_t start = i_;
        bool integral = true;
        if (t_[i_] == '-') ++i_;
        while (i_ < t_.size()) {
            const char c = t_[i_];
            if (c >= '0' && c <= '9') ++i_;
            else if (c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') {
                integral = false;
                ++i_;
            } else break;
        }
        const std::string_view sv = t_.substr(start, i_ - start);
        if (integral) {
            int64_t v = 0;
            const auto [ptr, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), v);
            if (ec == std::errc{} && ptr == sv.data() + sv.size()) {
                putSignedInt(out_, v);
                return;
            }
        }
        std::string tmp(sv);
        char* endp = nullptr;
        const double d = std::strtod(tmp.c_str(), &endp);
        if (!endp || endp != tmp.c_str() + tmp.size()) {
            throw std::invalid_argument("invalid number '" + tmp + "'");
        }
        putDouble(out_, d);
    }

    void stringToken() {
        expect('"');
        const size_t start = i_;
        bool escaped = false;
        while (true) {
            if (i_ >= t_.size()) throw std::invalid_argument("unterminated string");
            const char c = t_[i_];
            if (c == '"') break;
            if (c == '\\') {
                escaped = true;
                if (i_ + 1 >= t_.size()) throw std::invalid_argument("unterminated escape");
                i_ += 2;
            } else {
                ++i_;
            }
        }
        const size_t end = i_;
        ++i_;
        if (!escaped) {
            putText(out_, t_.substr(start, end - start));
            return;
        }
        buf_.clear();
        size_t k = start;
        while (k < end) {
            const char c = t_[k];
            if (c != '\\') {
                buf_.push_back(c);
                ++k;
                continue;
            }
            const char e = t_[k + 1];
            switch (e) {
                case 'n': buf_.push_back('\n'); k += 2; break;
                case 't': buf_.push_back('\t'); k += 2; break;
                case 'r': buf_.push_back('\r'); k += 2; break;
                case 'b': buf_.push_back('\b'); k += 2; break;
                case 'f': buf_.push_back('\f'); k += 2; break;
                case 'u': {
                    uint32_t cp = parseHex4(t_, k + 2);
                    k += 6;
                    if (cp >= 0xD800u && cp <= 0xDBFFu && k + 6 <= end && t_[k] == '\\' && t_[k + 1] == 'u') {
                        const uint32_t low = parseHex4(t_, k + 2);
                        if (low >= 0xDC00u && low <= 0xDFFFu) {
                            cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
                            k += 6;
                        }
                    }
                    appendCodepointUtf8(buf_, cp);
                    break;
                }
                default:
                    buf_.push_back(e);
                    k += 2;
                    break;
            }
        }
        putText(out_, buf_);
    }
};

void writeJsonValue(std::vector<uint8_t>& out, const nlohmann::json& el, int depth = 0) {
    if (depth > kMaxCborDepth) throw std::invalid_argument("maximum nesting depth exceeded");
    if (el.is_null()) {
        putByte(out, 0xF6u);
    } else if (el.is_boolean()) {
        putByte(out, el.get<bool>() ? 0xF5u : 0xF4u);
    } else if (el.is_number_integer()) {
        putSignedInt(out, el.get<int64_t>());
    } else if (el.is_number_unsigned()) {
        putHead(out, 0, el.get<uint64_t>());
    } else if (el.is_number_float()) {
        putDouble(out, el.get<double>());
    } else if (el.is_string()) {
        putText(out, el.get_ref<const std::string&>());
    } else if (el.is_array()) {
        putHead(out, 4, static_cast<uint64_t>(el.size()));
        for (const auto& v : el) writeJsonValue(out, v, depth + 1);
    } else if (el.is_object()) {
        putHead(out, 5, static_cast<uint64_t>(el.size()));
        for (auto it = el.begin(); it != el.end(); ++it) {
            putText(out, it.key());
            writeJsonValue(out, it.value(), depth + 1);
        }
    } else {
        putByte(out, 0xF6u);
    }
}

class Reader {
public:
    Reader(const uint8_t* bytes, size_t len) : b_(bytes), len_(len) {}

    nlohmann::json run() {
        auto val = read(0);
        if (pos_ != len_) throw std::invalid_argument("trailing bytes after CBOR value");
        return val;
    }

private:
    const uint8_t* b_ = nullptr;
    size_t len_ = 0;
    size_t pos_ = 0;

    uint8_t peek() const {
        if (pos_ >= len_) throw std::invalid_argument("truncated CBOR");
        return b_[pos_];
    }

    uint8_t byte() {
        if (pos_ >= len_) throw std::invalid_argument("truncated CBOR");
        return b_[pos_++];
    }

    uint64_t arg(uint8_t info) {
        if (info < 24u) return info;
        int nbytes = 0;
        if (info == 24u) nbytes = 1;
        else if (info == 25u) nbytes = 2;
        else if (info == 26u) nbytes = 4;
        else if (info == 27u) nbytes = 8;
        else throw std::invalid_argument("bad CBOR length " + std::to_string(info));
        uint64_t acc = 0;
        for (int i = 0; i < nbytes; ++i) {
            acc = (acc << 8) | byte();
        }
        return acc;
    }

    size_t checkedLen(uint64_t n) const {
        if (n > len_ - pos_) throw std::invalid_argument("CBOR length past the end");
        return static_cast<size_t>(n);
    }

    std::string readText(uint64_t n) {
        const size_t sz = checkedLen(n);
        std::string s(reinterpret_cast<const char*>(b_ + pos_), sz);
        pos_ += sz;
        return s;
    }

    static double halfToDouble(uint16_t h) noexcept {
        const int exp = (h >> 10) & 0x1F;
        const int mant = h & 0x3FF;
        double v = 0.0;
        if (exp == 0) v = std::ldexp(static_cast<double>(mant), -24);
        else if (exp == 31) v = (mant == 0) ? std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
        else v = std::ldexp(static_cast<double>(mant + 1024), exp - 25);
        return (h & 0x8000u) ? -v : v;
    }

    nlohmann::json read(int depth = 0) {
        if (depth > kMaxCborDepth) throw std::invalid_argument("maximum nesting depth exceeded");
        const uint8_t initial = byte();
        const uint8_t major = initial >> 5;
        const uint8_t info = initial & 0x1Fu;

        if (major == 7u) {
            if (info == 20u) return false;
            if (info == 21u) return true;
            if (info == 22u || info == 23u) return nullptr;
            if (info == 25u) return halfToDouble(static_cast<uint16_t>(arg(25u)));
            if (info == 26u) {
                const uint32_t bits = static_cast<uint32_t>(arg(26u));
                float f = 0.0f;
                std::memcpy(&f, &bits, sizeof(f));
                return static_cast<double>(f);
            }
            if (info == 27u) {
                const uint64_t bits = arg(27u);
                double d = 0.0;
                std::memcpy(&d, &bits, sizeof(d));
                return d;
            }
            throw std::invalid_argument("unsupported CBOR simple value " + std::to_string(info));
        }

        if (info == 31u) {
            if (major == 4u) {
                nlohmann::json arr = nlohmann::json::array();
                while (peek() != 0xFFu) arr.push_back(read(depth + 1));
                ++pos_;
                return arr;
            }
            if (major == 5u) {
                nlohmann::json obj = nlohmann::json::object();
                while (peek() != 0xFFu) {
                    const auto key = read(depth + 1);
                    if (!key.is_string()) throw std::invalid_argument("CBOR map key is not text");
                    obj[key.get<std::string>()] = read(depth + 1);
                }
                ++pos_;
                return obj;
            }
            throw std::invalid_argument("indefinite-length CBOR of major type " + std::to_string(major) + " is not used by this protocol");
        }

        const uint64_t n = arg(info);
        if (major == 0u) {
            if (n <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) return static_cast<int64_t>(n);
            return n;
        }
        if (major == 1u) {
            if (n > static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
                throw std::invalid_argument("CBOR negative integer out of int64 range");
            }
            return static_cast<int64_t>(-1) - static_cast<int64_t>(n);
        }
        if (major == 3u) {
            return readText(n);
        }
        if (major == 4u) {
            const size_t cnt = checkedLen(n);
            nlohmann::json arr = nlohmann::json::array();
            for (size_t i = 0; i < cnt; ++i) arr.push_back(read(depth + 1));
            return arr;
        }
        if (major == 5u) {
            const size_t cnt = checkedLen(n);
            nlohmann::json obj = nlohmann::json::object();
            for (size_t i = 0; i < cnt; ++i) {
                const auto key = read(depth + 1);
                if (!key.is_string()) throw std::invalid_argument("CBOR map key is not text");
                obj[key.get<std::string>()] = read(depth + 1);
            }
            return obj;
        }
        throw std::invalid_argument("unsupported CBOR major type " + std::to_string(major));
    }
};

} // namespace

std::vector<uint8_t> JsonCbor::transcode(std::string_view jsonText) {
    return Transcoder(jsonText).run();
}

std::vector<uint8_t> JsonCbor::encode(const nlohmann::json& element) {
    std::vector<uint8_t> out;
    out.reserve(256);
    writeJsonValue(out, element);
    return out;
}

nlohmann::json JsonCbor::decode(const uint8_t* bytes, size_t len) {
    if (len == 0 || bytes == nullptr) throw std::invalid_argument("truncated CBOR");
    return Reader(bytes, len).run();
}

nlohmann::json JsonCbor::decode(const std::vector<uint8_t>& bytes) {
    return decode(bytes.data(), bytes.size());
}

} // namespace morgana::protocol
