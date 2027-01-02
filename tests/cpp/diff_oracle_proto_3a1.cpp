#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/protocol/AssetBundle.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/CharacterNames.hpp"
#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/PackedMap.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/ServerIdentity.hpp"

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using nlohmann::json;
using namespace morgana::domain;
using namespace morgana::protocol;
using namespace morgana::protocol::tls;
using namespace morgana::protocol::realms;

namespace {

std::string toHex(const std::vector<uint8_t>& bytes) {
    static constexpr char kH[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (uint8_t b : bytes) {
        out.push_back(kH[(b >> 4) & 0xFu]);
        out.push_back(kH[b & 0xFu]);
    }
    return out;
}

} // namespace

json runPhase3a1Oracle(const json& req) {
    json out = json::object();

    if (req.contains("base64")) {
        json arr = json::array();
        for (const auto& s : req["base64"]) {
            const std::string str = s.get<std::string>();
            const std::vector<uint8_t> bytes(str.begin(), str.end());
            arr.push_back(Base64Codec::encode(bytes));
        }
        out["base64"] = std::move(arr);
    }

    if (req.contains("names")) {
        json arr = json::array();
        for (const auto& s : req["names"]) {
            const auto p = CharacterNames::problem(s.get<std::string>());
            arr.push_back(p.has_value() ? json(*p) : json(nullptr));
        }
        out["names"] = std::move(arr);
    }

    if (req.contains("cborJson")) {
        const std::string jtxt = req["cborJson"].get<std::string>();
        const auto transcoded = JsonCbor::transcode(jtxt);
        const auto decoded = JsonCbor::decode(transcoded);
        out["cbor"] = json{
            {"decoded", decoded},
            {"transcodedHex", toHex(transcoded)}
        };
    }

    if (req.contains("packedMap")) {
        const auto unpacked = PackedMap::unpack(req["packedMap"]);
        const auto repacked = PackedMap::pack(unpacked);
        out["packedMap"] = json{
            {"paletteSize", repacked["palette"].size()},
            {"runs", repacked["runs"]}
        };
    }

    if (req.contains("invites")) {
        json arr = json::array();
        for (const auto& s : req["invites"]) {
            const auto inv = InviteCode::parse(s.get<std::string>());
            arr.push_back(inv.has_value() ? json(inv->format()) : json(nullptr));
        }
        out["invites"] = std::move(arr);
    }

    if (req.contains("assetBundle")) {
        std::vector<std::optional<std::vector<uint8_t>>> files;
        for (const auto& e : req["assetBundle"]) {
            if (e.is_null()) {
                files.emplace_back(std::nullopt);
            } else {
                const std::string s = e.get<std::string>();
                files.emplace_back(std::vector<uint8_t>(s.begin(), s.end()));
            }
        }
        const auto encoded = AssetBundle::encode(files);
        out["assetBundleHex"] = toHex(encoded);
        out["queryEncoded"] = AssetBundle::encodeQueryValue("sprites/my hero.png");
    }

    if (req.contains("windows")) {
        json arr = json::array();
        for (const auto& wj : req["windows"]) {
            const auto w = schema::fromJson<PluginWindowDto>(wj);
            const auto p = w.problem();
            arr.push_back(p.has_value() ? json(*p) : json(nullptr));
        }
        out["windows"] = std::move(arr);
    }

    return out;
}
