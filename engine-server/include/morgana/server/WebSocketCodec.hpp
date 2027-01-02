#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server::ws {

enum class WsOpcode : uint8_t {
    Continuation = 0x0,
    Text = 0x1,
    Binary = 0x2,
    Close = 0x8,
    Ping = 0x9,
    Pong = 0xA,
};

struct WsFrameEvent {
    enum class Kind { Text, Binary, Ping, Pong, Close, Error };
    Kind kind = Kind::Text;
    std::vector<uint8_t> payload;
    std::string error;
};

std::string computeWebSocketAccept(std::string_view secWebSocketKey);
bool clientOffersDeflate(const std::map<std::string, std::string>& lowerHeaders);
std::vector<uint8_t> buildUpgradeResponse(std::string_view secWebSocketKey, bool useDeflate);

// Unmasked server-to-client frame encoder; supports RFC 7692 permessage-deflate (RSV1).
std::vector<uint8_t> encodeWebSocketFrame(
    WsOpcode opcode,
    const uint8_t* data,
    size_t len,
    bool compressWithDeflate = false
);
std::vector<uint8_t> encodeWebSocketText(std::string_view text, bool compressWithDeflate = false);
std::vector<uint8_t> encodeWebSocketBinary(const std::vector<uint8_t>& bytes, bool compressWithDeflate = false);

// Incremental RFC 6455 + RFC 7692 (no_context_takeover) frame decoder.
class WebSocketFrameParser {
public:
    static constexpr size_t kDefaultMaxPayload = 2 * 1024 * 1024;

    explicit WebSocketFrameParser(size_t maxPayloadBytes = kDefaultMaxPayload);

    // Appends raw wire bytes and outputs any completed messages/control frames.
    // Returns false on protocol error (with an Error event appended).
    bool feed(const uint8_t* data, size_t len, std::vector<WsFrameEvent>& out);

private:
    bool inflatePayload(const std::vector<uint8_t>& in, std::vector<uint8_t>& out);

    size_t maxPayloadBytes_;
    std::vector<uint8_t> buf_;
    bool inFragment_ = false;
    bool fragmentCompressed_ = false;
    WsOpcode fragmentOpcode_ = WsOpcode::Text;
    std::vector<uint8_t> fragmentBuf_;
};

} // namespace morgana::server::ws
