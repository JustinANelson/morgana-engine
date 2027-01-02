#include "morgana/protocol/PacketCodec.hpp"
#include "morgana/protocol/JsonCbor.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <variant>

namespace morgana::protocol {

using nlohmann::json;

void PacketCodec::rewriteTypeDiscriminatorToPkt(json& node) {
    if (node.is_array()) {
        for (auto& el : node) rewriteTypeDiscriminatorToPkt(el);
        return;
    }
    if (!node.is_object()) return;
    for (auto it = node.begin(); it != node.end(); ++it) {
        rewriteTypeDiscriminatorToPkt(it.value());
    }
    auto typeIt = node.find("_type");
    if (typeIt != node.end() && typeIt->is_string() && !node.contains("pkt")) {
        json val = std::move(*typeIt);
        node.erase(typeIt);
        node["pkt"] = std::move(val);
    }
}

bool PacketCodec::keepsDefaults(const ServerPacket& packet) noexcept {
    return std::holds_alternative<server_pkt::AuthResult>(packet) ||
           std::holds_alternative<server_pkt::ContentCatalogUpdated>(packet);
}

std::string PacketCodec::encodeClientJson(const ClientPacket& packet) {
    json j = clientPacketToJson(packet);
    rewriteTypeDiscriminatorToPkt(j);
    return j.dump();
}

ClientPacket PacketCodec::decodeClientJson(std::string_view payload) {
    json j = json::parse(payload);
    return clientPacketFromJson(j);
}

std::string PacketCodec::encodeServerJson(const ServerPacket& packet) {
    const bool omit = !keepsDefaults(packet);
    json j = serverPacketToJson(packet, omit);
    rewriteTypeDiscriminatorToPkt(j);
    return j.dump();
}

ServerPacket PacketCodec::decodeServerJson(std::string_view payload) {
    json j = json::parse(payload);
    return serverPacketFromJson(j);
}

std::vector<uint8_t> PacketCodec::encodeServerCborFrame(const ServerPacket& packet) {
    return JsonCbor::transcode(encodeServerJson(packet));
}

std::vector<uint8_t> PacketCodec::cborFrameOf(std::string_view jsonText) {
    return JsonCbor::transcode(jsonText);
}

ServerPacket PacketCodec::decodeServerCborFrame(const uint8_t* bytes, size_t len) {
    json j = JsonCbor::decode(bytes, len);
    return serverPacketFromJson(j);
}

ServerPacket PacketCodec::decodeServerCborFrame(const std::vector<uint8_t>& bytes) {
    return decodeServerCborFrame(bytes.data(), bytes.size());
}

std::vector<uint8_t> PacketCodec::encodeClientCbor(const ClientPacket& packet) {
    json j = clientPacketToJson(packet);
    rewriteTypeDiscriminatorToPkt(j);
    return JsonCbor::encode(j);
}

ClientPacket PacketCodec::decodeClientCbor(const std::vector<uint8_t>& bytes) {
    json j = JsonCbor::decode(bytes);
    return clientPacketFromJson(j);
}

std::vector<uint8_t> PacketCodec::encodeServerCbor(const ServerPacket& packet) {
    json j = serverPacketToJson(packet, false);
    rewriteTypeDiscriminatorToPkt(j);
    return JsonCbor::encode(j);
}

ServerPacket PacketCodec::decodeServerCbor(const std::vector<uint8_t>& bytes) {
    json j = JsonCbor::decode(bytes);
    return serverPacketFromJson(j);
}

} // namespace morgana::protocol
