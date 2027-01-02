#pragma once

#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/protocol/ServerPackets.hpp"

#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::protocol {

// Exact port of shared-protocol/.../PacketCodec.kt.
// JSON uses `pkt` class discriminator; server gameplay packets omit fields holding defaults
// except AuthResult and ContentCatalogUpdated (which keep all fields for older clients).
struct PacketCodec {
    static std::string encodeClientJson(const ClientPacket& packet);
    static ClientPacket decodeClientJson(std::string_view payload);

    static std::string encodeServerJson(const ServerPacket& packet);
    static ServerPacket decodeServerJson(std::string_view payload);

    // Compact CBOR frames for ProtocolCapabilities::kCborFrames:
    // the exact JSON wire tree transcoded into RFC 8949 CBOR.
    static std::vector<uint8_t> encodeServerCborFrame(const ServerPacket& packet);
    static std::vector<uint8_t> cborFrameOf(std::string_view jsonText);
    static ServerPacket decodeServerCborFrame(const uint8_t* bytes, size_t len);
    static ServerPacket decodeServerCborFrame(const std::vector<uint8_t>& bytes);

    // Deterministic CBOR helpers mirroring encodeClientCbor / encodeServerCbor.
    static std::vector<uint8_t> encodeClientCbor(const ClientPacket& packet);
    static ClientPacket decodeClientCbor(const std::vector<uint8_t>& bytes);
    static std::vector<uint8_t> encodeServerCbor(const ServerPacket& packet);
    static ServerPacket decodeServerCbor(const std::vector<uint8_t>& bytes);

    // True for packets carrying content definitions (always encoded with all defaults).
    static bool keepsDefaults(const ServerPacket& packet) noexcept;

    // Rewrites nested polymorphic "_type" discriminators to wire "pkt" in-place.
    static void rewriteTypeDiscriminatorToPkt(nlohmann::json& node);
};

} // namespace morgana::protocol
