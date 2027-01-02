#include "morgana/server/WebSocketCodec.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/server/HttpCodec.hpp"

#include <mbedtls/sha1.h>
#include <miniz.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace morgana::server::ws {

namespace {

constexpr std::string_view kWsGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
constexpr uint8_t kDeflateTrailer[4] = {0x00, 0x00, 0xFF, 0xFF};

bool rawDeflate(const uint8_t* data, size_t len, std::vector<uint8_t>& out) {
    mz_stream zs{};
    if (mz_deflateInit2(&zs, MZ_DEFAULT_COMPRESSION, MZ_DEFLATED, -MZ_DEFAULT_WINDOW_BITS, 8, MZ_DEFAULT_STRATEGY) != MZ_OK) {
        return false;
    }
    zs.next_in = data;
    zs.avail_in = static_cast<unsigned int>(len);
    std::array<uint8_t, 16384> tmp{};
    int rc = MZ_OK;
    out.clear();
    do {
        zs.next_out = tmp.data();
        zs.avail_out = static_cast<unsigned int>(tmp.size());
        rc = mz_deflate(&zs, MZ_SYNC_FLUSH);
        if (rc != MZ_OK && rc != MZ_STREAM_END) {
            mz_deflateEnd(&zs);
            return false;
        }
        const size_t produced = tmp.size() - zs.avail_out;
        out.insert(out.end(), tmp.data(), tmp.data() + produced);
    } while (zs.avail_out == 0);
    mz_deflateEnd(&zs);
    if (out.size() >= 4 && std::memcmp(out.data() + out.size() - 4, kDeflateTrailer, 4) == 0) {
        out.resize(out.size() - 4);
    }
    return true;
}

} // namespace

std::string computeWebSocketAccept(std::string_view secWebSocketKey) {
    std::string combined;
    combined.reserve(secWebSocketKey.size() + kWsGuid.size());
    combined.append(secWebSocketKey);
    combined.append(kWsGuid);
    std::array<uint8_t, 20> digest{};
    mbedtls_sha1(reinterpret_cast<const unsigned char*>(combined.data()), combined.size(), digest.data());
    return protocol::Base64Codec::encode(digest.data(), digest.size());
}

bool clientOffersDeflate(const std::map<std::string, std::string>& lowerHeaders) {
    auto it = lowerHeaders.find("sec-websocket-extensions");
    if (it == lowerHeaders.end()) return false;
    const std::string lower = http::toLowerAscii(it->second);
    return lower.find("permessage-deflate") != std::string::npos;
}

std::vector<uint8_t> buildUpgradeResponse(std::string_view secWebSocketKey, bool useDeflate) {
    std::string resp =
        "HTTP/1.1 101 Switching Protocols\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Accept: " + computeWebSocketAccept(secWebSocketKey) + "\r\n";
    if (useDeflate) {
        resp += "Sec-WebSocket-Extensions: permessage-deflate; server_no_context_takeover; client_no_context_takeover\r\n";
    }
    resp += "\r\n";
    return std::vector<uint8_t>(resp.begin(), resp.end());
}

std::vector<uint8_t> encodeWebSocketFrame(
    WsOpcode opcode,
    const uint8_t* data,
    size_t len,
    bool compressWithDeflate
) {
    const bool isData = (opcode == WsOpcode::Text || opcode == WsOpcode::Binary);
    std::vector<uint8_t> compressed;
    const uint8_t* payload = data;
    size_t payloadLen = len;
    bool rsv1 = false;
    if (compressWithDeflate && isData && len > 0) {
        if (rawDeflate(data, len, compressed)) {
            payload = compressed.data();
            payloadLen = compressed.size();
            rsv1 = true;
        }
    }

    std::vector<uint8_t> out;
    out.reserve(10 + payloadLen);
    out.push_back(static_cast<uint8_t>(0x80 | (rsv1 ? 0x40 : 0x00) | static_cast<uint8_t>(opcode)));
    if (payloadLen < 126) {
        out.push_back(static_cast<uint8_t>(payloadLen));
    } else if (payloadLen <= 0xFFFF) {
        out.push_back(126);
        out.push_back(static_cast<uint8_t>((payloadLen >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(payloadLen & 0xFF));
    } else {
        out.push_back(127);
        const uint64_t n = static_cast<uint64_t>(payloadLen);
        for (int shift = 56; shift >= 0; shift -= 8) {
            out.push_back(static_cast<uint8_t>((n >> shift) & 0xFF));
        }
    }
    if (payloadLen > 0) {
        out.insert(out.end(), payload, payload + payloadLen);
    }
    return out;
}

std::vector<uint8_t> encodeWebSocketText(std::string_view text, bool compressWithDeflate) {
    return encodeWebSocketFrame(WsOpcode::Text, reinterpret_cast<const uint8_t*>(text.data()), text.size(), compressWithDeflate);
}

std::vector<uint8_t> encodeWebSocketBinary(const std::vector<uint8_t>& bytes, bool compressWithDeflate) {
    return encodeWebSocketFrame(WsOpcode::Binary, bytes.data(), bytes.size(), compressWithDeflate);
}

WebSocketFrameParser::WebSocketFrameParser(size_t maxPayloadBytes)
    : maxPayloadBytes_(maxPayloadBytes) {}

bool WebSocketFrameParser::inflatePayload(const std::vector<uint8_t>& in, std::vector<uint8_t>& out) {
    std::vector<uint8_t> src = in;
    src.insert(src.end(), std::begin(kDeflateTrailer), std::end(kDeflateTrailer));
    mz_stream zs{};
    if (mz_inflateInit2(&zs, -MZ_DEFAULT_WINDOW_BITS) != MZ_OK) return false;
    zs.next_in = src.data();
    zs.avail_in = static_cast<unsigned int>(src.size());
    std::array<uint8_t, 16384> tmp{};
    out.clear();
    while (true) {
        zs.next_out = tmp.data();
        zs.avail_out = static_cast<unsigned int>(tmp.size());
        const int rc = mz_inflate(&zs, MZ_SYNC_FLUSH);
        if (rc != MZ_OK && rc != MZ_STREAM_END && rc != MZ_BUF_ERROR) {
            mz_inflateEnd(&zs);
            return false;
        }
        const size_t produced = tmp.size() - zs.avail_out;
        if (out.size() + produced > maxPayloadBytes_) {
            mz_inflateEnd(&zs);
            return false;
        }
        out.insert(out.end(), tmp.data(), tmp.data() + produced);
        if (rc == MZ_STREAM_END || zs.avail_in == 0 || (rc == MZ_BUF_ERROR && produced == 0)) break;
    }
    mz_inflateEnd(&zs);
    return true;
}

bool WebSocketFrameParser::feed(const uint8_t* data, size_t len, std::vector<WsFrameEvent>& out) {
    if (len > 0) buf_.insert(buf_.end(), data, data + len);
    size_t offset = 0;

    while (buf_.size() - offset >= 2) {
        const uint8_t b0 = buf_[offset];
        const uint8_t b1 = buf_[offset + 1];
        const bool fin = (b0 & 0x80) != 0;
        const bool rsv1 = (b0 & 0x40) != 0;
        const auto opcode = static_cast<WsOpcode>(b0 & 0x0F);
        const bool masked = (b1 & 0x80) != 0;
        uint64_t payloadLen = static_cast<uint64_t>(b1 & 0x7F);
        size_t pos = offset + 2;

        if (payloadLen == 126) {
            if (buf_.size() - pos < 2) break;
            payloadLen = (static_cast<uint64_t>(buf_[pos]) << 8) | static_cast<uint64_t>(buf_[pos + 1]);
            pos += 2;
        } else if (payloadLen == 127) {
            if (buf_.size() - pos < 8) break;
            payloadLen = 0;
            for (int i = 0; i < 8; ++i) {
                payloadLen = (payloadLen << 8) | static_cast<uint64_t>(buf_[pos + static_cast<size_t>(i)]);
            }
            pos += 8;
        }

        if (payloadLen > maxPayloadBytes_) {
            out.push_back(WsFrameEvent{WsFrameEvent::Kind::Error, {}, "WebSocket frame exceeds max size"});
            return false;
        }

        uint8_t maskKey[4] = {};
        if (masked) {
            if (buf_.size() - pos < 4) break;
            std::memcpy(maskKey, buf_.data() + pos, 4);
            pos += 4;
        }

        if (buf_.size() - pos < payloadLen) break;

        std::vector<uint8_t> payload(buf_.data() + pos, buf_.data() + pos + static_cast<size_t>(payloadLen));
        if (masked) {
            for (size_t i = 0; i < payload.size(); ++i) payload[i] ^= maskKey[i & 3];
        }
        offset = pos + static_cast<size_t>(payloadLen);

        if (opcode == WsOpcode::Close) {
            out.push_back(WsFrameEvent{WsFrameEvent::Kind::Close, std::move(payload), {}});
            continue;
        }
        if (opcode == WsOpcode::Ping) {
            out.push_back(WsFrameEvent{WsFrameEvent::Kind::Ping, std::move(payload), {}});
            continue;
        }
        if (opcode == WsOpcode::Pong) {
            out.push_back(WsFrameEvent{WsFrameEvent::Kind::Pong, std::move(payload), {}});
            continue;
        }

        if (opcode == WsOpcode::Continuation) {
            if (!inFragment_) {
                out.push_back(WsFrameEvent{WsFrameEvent::Kind::Error, {}, "Unexpected continuation frame"});
                return false;
            }
            if (fragmentBuf_.size() + payload.size() > maxPayloadBytes_) {
                out.push_back(WsFrameEvent{WsFrameEvent::Kind::Error, {}, "Fragmented WebSocket message too large"});
                return false;
            }
            fragmentBuf_.insert(fragmentBuf_.end(), payload.begin(), payload.end());
            if (!fin) continue;
            std::vector<uint8_t> assembled = std::move(fragmentBuf_);
            fragmentBuf_.clear();
            const bool compressed = fragmentCompressed_;
            const WsOpcode kindOp = fragmentOpcode_;
            inFragment_ = false;
            fragmentCompressed_ = false;
            if (compressed) {
                std::vector<uint8_t> inflated;
                if (!inflatePayload(assembled, inflated)) {
                    out.push_back(WsFrameEvent{WsFrameEvent::Kind::Error, {}, "Invalid compressed WebSocket message"});
                    return false;
                }
                assembled = std::move(inflated);
            }
            out.push_back(WsFrameEvent{
                kindOp == WsOpcode::Binary ? WsFrameEvent::Kind::Binary : WsFrameEvent::Kind::Text,
                std::move(assembled), {}
            });
            continue;
        }

        if (opcode != WsOpcode::Text && opcode != WsOpcode::Binary) {
            out.push_back(WsFrameEvent{WsFrameEvent::Kind::Error, {}, "Unsupported WebSocket opcode"});
            return false;
        }

        if (!fin) {
            inFragment_ = true;
            fragmentCompressed_ = rsv1;
            fragmentOpcode_ = opcode;
            fragmentBuf_ = std::move(payload);
            continue;
        }

        if (rsv1) {
            std::vector<uint8_t> inflated;
            if (!inflatePayload(payload, inflated)) {
                out.push_back(WsFrameEvent{WsFrameEvent::Kind::Error, {}, "Invalid compressed WebSocket frame"});
                return false;
            }
            payload = std::move(inflated);
        }
        out.push_back(WsFrameEvent{
            opcode == WsOpcode::Binary ? WsFrameEvent::Kind::Binary : WsFrameEvent::Kind::Text,
            std::move(payload), {}
        });
    }

    if (offset > 0) {
        buf_.erase(buf_.begin(), buf_.begin() + static_cast<ptrdiff_t>(offset));
    }
    return true;
}

} // namespace morgana::server::ws
