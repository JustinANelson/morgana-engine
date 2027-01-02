#include "morgana/protocol/PacketCodec.hpp"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
using namespace morgana::protocol;

namespace {

std::string toHex(const std::vector<uint8_t>& bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (uint8_t b : bytes) {
        out.push_back(kHex[(b >> 4) & 0x0F]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

} // namespace

json runPhase3a2Oracle(const json& req) {
    json out = json::object();

    json clientOut = json::array();
    if (req.contains("clientPackets")) {
        for (const auto& raw : req["clientPackets"]) {
            const auto pkt = PacketCodec::decodeClientJson(raw.get<std::string>());
            const std::string reencoded = PacketCodec::encodeClientJson(pkt);
            const auto cbor = PacketCodec::encodeClientCbor(pkt);
            const auto fromCbor = PacketCodec::decodeClientCbor(cbor);
            const std::string cborReencoded = PacketCodec::encodeClientJson(fromCbor);
            clientOut.push_back(json{
                {"json", reencoded},
                {"cborRoundTripOk", cborReencoded == reencoded},
                {"pktType", json::parse(reencoded).value("pkt", std::string())}
            });
        }
    }
    out["clientPackets"] = std::move(clientOut);

    json serverOut = json::array();
    if (req.contains("serverPackets")) {
        for (const auto& raw : req["serverPackets"]) {
            const auto pkt = PacketCodec::decodeServerJson(raw.get<std::string>());
            const std::string reencoded = PacketCodec::encodeServerJson(pkt);
            const auto frame = PacketCodec::encodeServerCborFrame(pkt);
            const auto fromFrame = PacketCodec::decodeServerCborFrame(frame);
            const std::string frameReencoded = PacketCodec::encodeServerJson(fromFrame);
            serverOut.push_back(json{
                {"json", reencoded},
                {"cborFrameHex", toHex(frame)},
                {"cborFrameRoundTripOk", frameReencoded == reencoded},
                {"keepsDefaults", PacketCodec::keepsDefaults(pkt)}
            });
        }
    }
    out["serverPackets"] = std::move(serverOut);

    return out;
}
