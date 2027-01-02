#include "test_harness.hpp"

#include "morgana/domain/SchemaReflect.hpp"
#include "morgana/protocol/AssetBundle.hpp"
#include "morgana/protocol/Base64Codec.hpp"
#include "morgana/protocol/CharacterNames.hpp"
#include "morgana/protocol/CryptoSha256.hpp"
#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/PackedMap.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/protocol/ProtocolDtos.hpp"
#include "morgana/protocol/RealmsModels.hpp"
#include "morgana/protocol/ServerIdentity.hpp"

#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

using namespace morgana::domain;
using namespace morgana::protocol;
using namespace morgana::protocol::tls;
using namespace morgana::protocol::realms;

void testCryptoAndBase64(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "CryptoSha256 NIST vectors, HMAC, PBKDF2, Base64 & Base64URL", [] {
        MORGANA_CHECK_EQ(
            CryptoSha256::sha256Hex(""),
            std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")
        );
        MORGANA_CHECK_EQ(
            CryptoSha256::sha256Hex("abc"),
            std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
        );
        // RFC 4231 test case 2 ("Jefe", "what do ya want for nothing?")
        const std::string key = "Jefe";
        const std::string msg = "what do ya want for nothing?";
        const auto mac = CryptoSha256::hmacSha256(
            reinterpret_cast<const uint8_t*>(key.data()), key.size(),
            reinterpret_cast<const uint8_t*>(msg.data()), msg.size()
        );
        const std::string macHex = [&] {
            static constexpr char kH[] = "0123456789abcdef";
            std::string s;
            for (uint8_t b : mac) { s.push_back(kH[b >> 4]); s.push_back(kH[b & 0xF]); }
            return s;
        }();
        MORGANA_CHECK_EQ(macHex, std::string("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));

        // RFC 6070-equivalent PBKDF2-HMAC-SHA256 vector ("password", "salt", c=1, dkLen=32)
        const std::string salt = "salt";
        const auto dk = CryptoSha256::pbkdf2HmacSha256(
            "password", reinterpret_cast<const uint8_t*>(salt.data()), salt.size(), 1, 32
        );
        const std::string dkHex = [&] {
            static constexpr char kH[] = "0123456789abcdef";
            std::string s;
            for (uint8_t b : dk) { s.push_back(kH[b >> 4]); s.push_back(kH[b & 0xF]); }
            return s;
        }();
        MORGANA_CHECK_EQ(dkHex, std::string("120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b"));

        const std::vector<uint8_t> raw = {'f', 'o', 'o', 'b', 'a'};
        const std::string b64 = Base64Codec::encode(raw);
        MORGANA_CHECK_EQ(b64, std::string("Zm9vYmE="));
        MORGANA_CHECK(Base64Codec::decodeOrNull(b64) == raw);
        MORGANA_CHECK(!Base64Codec::decodeOrNull("Zm=9").has_value());

        const std::vector<uint8_t> urlRaw = {0xFB, 0xFF, 0xFE, 0x01};
        const std::string b64u = CryptoSha256::base64UrlEncode(urlRaw);
        MORGANA_CHECK(b64u.find('=') == std::string::npos);
        MORGANA_CHECK(CryptoSha256::base64UrlDecodeOrNull(b64u) == urlRaw);
    });
}

void testCharacterNamesAndCapabilities(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "CharacterNames and ProtocolCapabilities match Kotlin", [] {
        MORGANA_CHECK(!CharacterNames::problem("Aria").has_value());
        MORGANA_CHECK(!CharacterNames::problem(" Sir O'Neil-2 ").has_value());
        MORGANA_CHECK_EQ(CharacterNames::clean("  Aria  "), std::string("Aria"));
        MORGANA_CHECK(CharacterNames::problem("A").has_value());
        MORGANA_CHECK(CharacterNames::problem("A  B").has_value());
        MORGANA_CHECK(CharacterNames::problem("---").has_value());
        MORGANA_CHECK(CharacterNames::problem("Aria!").has_value());

        MORGANA_CHECK_EQ(kProtocolVersion, 4);
        const auto caps = ProtocolCapabilities::defaultClientCapabilities();
        MORGANA_CHECK_EQ(caps.size(), static_cast<size_t>(10));
        MORGANA_CHECK_EQ(caps.front(), std::string("soft_seams"));
        MORGANA_CHECK_EQ(caps.back(), std::string("tile_edits"));
    });
}

void testJsonCbor(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "JsonCbor encode, decode, transcode & error handling", [] {
        const std::string sample = R"({"a":1,"b":-42,"c":3.5,"d":true,"e":false,"f":null,"g":[0,24,1000,"hi\n\u2603"],"h":"\uD83D\uDE00"})";
        const auto parsed = nlohmann::json::parse(sample);

        const auto definite = JsonCbor::encode(parsed);
        const auto round1 = JsonCbor::decode(definite);
        MORGANA_CHECK(round1 == parsed);

        const auto indef = JsonCbor::transcode(sample);
        MORGANA_CHECK(indef.front() == 0xBFu && indef.back() == 0xFFu);
        const auto round2 = JsonCbor::decode(indef);
        MORGANA_CHECK(round2 == parsed);

        // IEEE-754 half-float 1.5 (0xF9 0x3E 0x00)
        const std::vector<uint8_t> half = {0xF9u, 0x3Eu, 0x00u};
        MORGANA_CHECK_EQ(JsonCbor::decode(half).get<double>(), 1.5);

        bool threw = false;
        try {
            (void)JsonCbor::decode(std::vector<uint8_t>{0xF9u, 0x3Eu});
        } catch (const std::exception&) {
            threw = true;
        }
        MORGANA_CHECK(threw);
    });
}

void testPackedMap(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "PackedMap lossless round-trip and untrusted bounds rejection", [] {
        map::MapDefinition m;
        m.id = 7;
        m.name = "Meadow";
        m.width = 8;
        m.height = 6;
        m.cells.resize(48);
        m.cells[10].attribute = map::tile_attr::Blocked{};
        m.cells[11].attribute = map::tile_attr::Blocked{};
        m.worldX = 1;
        m.worldY = -2;

        const auto packed = PackedMap::pack(m);
        MORGANA_CHECK_EQ(packed["palette"].size(), static_cast<size_t>(2));
        MORGANA_CHECK(packed["runs"].size() < m.cells.size());

        const auto unpacked = PackedMap::unpack(packed);
        MORGANA_CHECK_EQ(unpacked.id, 7);
        MORGANA_CHECK_EQ(unpacked.cells.size(), static_cast<size_t>(48));
        MORGANA_CHECK(unpacked.cells[10].attribute.is<map::tile_attr::Blocked>());
        MORGANA_CHECK(unpacked.worldX == 1 && unpacked.worldY == -2);

        auto badSize = packed;
        badSize["width"] = 4;
        bool rejected = false;
        try { (void)PackedMap::unpack(badSize); } catch (const std::exception&) { rejected = true; }
        MORGANA_CHECK(rejected);

        auto badSum = packed;
        badSum["runs"][0] = 999;
        rejected = false;
        try { (void)PackedMap::unpack(badSum); } catch (const std::exception&) { rejected = true; }
        MORGANA_CHECK(rejected);
    });
}

void testIdentityAssetBundleAndDtos(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "ServerIdentity, FileKnownHosts, AssetBundle, RealmsModels & PluginWindowDto", [] {
        const std::vector<uint8_t> cert = {'C', 'E', 'R', 'T', '1'};
        const std::string fp = Fingerprint::ofDer(cert);
        MORGANA_CHECK_EQ(fp.size(), static_cast<size_t>(64));
        MORGANA_CHECK_EQ(Fingerprint::normalize(Fingerprint::display(fp)).value_or(""), fp);

        const auto inv = InviteCode::parse("morgana://[2001:db8::1]:7443#fp=" + Fingerprint::display(fp));
        MORGANA_CHECK(inv.has_value());
        MORGANA_CHECK_EQ(inv->host, std::string("2001:db8::1"));
        MORGANA_CHECK_EQ(inv->port, 7443);
        MORGANA_CHECK(inv->fingerprint == fp);
        MORGANA_CHECK(InviteCode::hasExplicitPort("host:7001"));
        MORGANA_CHECK(!InviteCode::hasExplicitPort("[::1]"));

        const auto tmpFile = std::filesystem::temp_directory_path() / "morgana_test_known_hosts.txt";
        std::filesystem::remove(tmpFile);
        {
            FileKnownHosts store(tmpFile.string());
            store.remember("Example.COM", 7001, fp);
            MORGANA_CHECK_EQ(store.fingerprintFor("example.com", 7001).value_or(""), fp);
        }
        {
            FileKnownHosts reloaded(tmpFile.string());
            MORGANA_CHECK(IdentityTrustPolicy::verify("example.com", 7001, std::nullopt, reloaded, cert, false).decision == TrustDecision::Trusted);
            const std::vector<uint8_t> other = {'B', 'A', 'D'};
            MORGANA_CHECK(IdentityTrustPolicy::verify("example.com", 7001, std::nullopt, reloaded, other, false).decision == TrustDecision::IdentityChanged);
            MORGANA_CHECK(IdentityTrustPolicy::verify("example.com", 7001, fp, reloaded, other, true).decision == TrustDecision::InviteMismatch);
            MORGANA_CHECK(IdentityTrustPolicy::verify("new.org", 7001, std::nullopt, reloaded, other, false).decision == TrustDecision::UnknownServer);
        }
        std::filesystem::remove(tmpFile);

        const std::vector<std::optional<std::vector<uint8_t>>> files = {
            std::vector<uint8_t>{1, 2, 3},
            std::nullopt,
            std::vector<uint8_t>{}
        };
        const auto bundle = AssetBundle::encode(files);
        const auto decoded = AssetBundle::decode(bundle, 3);
        MORGANA_CHECK(decoded[0].has_value() && decoded[0]->size() == 3);
        MORGANA_CHECK(!decoded[1].has_value());
        MORGANA_CHECK(decoded[2].has_value() && decoded[2]->empty());
        MORGANA_CHECK_EQ(AssetBundle::encodeQueryValue("sprites/a b.png"), std::string("sprites/a%20b.png"));

        const auto rs = RealmSummary::fromInviteCode("morgana://play.example.com:7001#fp=" + fp);
        MORGANA_CHECK(rs.has_value() && rs->tls);
        MORGANA_CHECK_EQ(rs->toInviteCode(), std::string("morgana://play.example.com:7001#fp=" + fp));

        PluginWindowDto win;
        win.id = "demo:shop";
        win.title = "Shop";
        win.buttons.push_back(PluginWindowButton{"buy", "Buy", true, "#22c55e", 0});
        MORGANA_CHECK(!win.problem().has_value());
        win.buttons.push_back(PluginWindowButton{"buy", "Dup", true, "", 0});
        MORGANA_CHECK_EQ(win.problem().value_or(""), std::string("button ids must be unique"));
    });
}

} // namespace

void runProtocolFoundationsTests(morgana::test::TestContext& ctx) {
    testCryptoAndBase64(ctx);
    testCharacterNamesAndCapabilities(ctx);
    testJsonCbor(ctx);
    testPackedMap(ctx);
    testIdentityAssetBundleAndDtos(ctx);
}
