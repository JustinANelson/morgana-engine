#include "test_harness.hpp"

#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/protocol/AssetBundle.hpp"
#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/protocol/JsonCbor.hpp"
#include "morgana/protocol/PacketCodec.hpp"
#include "morgana/protocol/PackedMap.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/protocol/ServerIdentity.hpp"
#include "morgana/server/AdminToken.hpp"
#include "morgana/server/HttpCodec.hpp"
#include "morgana/server/MorganaServerRuntime.hpp"
#include "morgana/server/WebSocketCodec.hpp"

#include <asio.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace morgana::protocol;
using namespace morgana::server;
using namespace morgana::server::http;
using namespace morgana::server::ws;
using namespace morgana::persistence;

struct SplitMix64 {
    uint64_t state;
    explicit SplitMix64(uint64_t seed) : state(seed) {}
    uint64_t next() noexcept {
        uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    uint8_t nextByte() noexcept { return static_cast<uint8_t>(next() & 0xFFu); }
    size_t nextRange(size_t maxExcl) noexcept {
        return maxExcl == 0 ? 0 : static_cast<size_t>(next() % maxExcl);
    }
};

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag) {
        const auto ns = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("morgana_5c_" + tag + "_" + std::to_string(ns));
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path, ec);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::string httpExchange(int port, const std::string& req) {
    asio::io_context io;
    asio::ip::tcp::socket sock(io);
    asio::error_code ec;
    sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(port)), ec);
    if (ec) return {};
    asio::write(sock, asio::buffer(req), ec);
    if (ec) return {};
    std::string resp;
    char buf[4096];
    while (true) {
        const size_t n = sock.read_some(asio::buffer(buf), ec);
        if (n > 0) resp.append(buf, n);
        if (ec) break;
    }
    return resp;
}

std::vector<uint8_t> frameTcp(const std::string& json) {
    const uint32_t len = static_cast<uint32_t>(json.size());
    std::vector<uint8_t> out;
    out.reserve(4 + json.size());
    out.push_back(static_cast<uint8_t>((len >> 24) & 0xFFu));
    out.push_back(static_cast<uint8_t>((len >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>(len & 0xFFu));
    out.insert(out.end(), json.begin(), json.end());
    return out;
}

std::vector<uint8_t> maskClientWsFrame(WsOpcode op, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> out;
    out.push_back(static_cast<uint8_t>(0x80u | static_cast<uint8_t>(op)));
    const uint8_t mask[4] = {0x31, 0x41, 0x59, 0x26};
    if (payload.size() < 126) {
        out.push_back(static_cast<uint8_t>(0x80u | payload.size()));
    } else {
        out.push_back(static_cast<uint8_t>(0x80u | 126u));
        out.push_back(static_cast<uint8_t>((payload.size() >> 8) & 0xFFu));
        out.push_back(static_cast<uint8_t>(payload.size() & 0xFFu));
    }
    out.insert(out.end(), mask, mask + 4);
    for (size_t i = 0; i < payload.size(); ++i) out.push_back(static_cast<uint8_t>(payload[i] ^ mask[i & 3]));
    return out;
}

struct MbedBioSock {
    asio::ip::tcp::socket* sock = nullptr;
};

int mbedBioSend(void* ctx, const unsigned char* buf, size_t len) {
    auto* s = static_cast<MbedBioSock*>(ctx);
    asio::error_code ec;
    const size_t n = asio::write(*s->sock, asio::buffer(buf, len), ec);
    return ec ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : static_cast<int>(n);
}

int mbedBioRecv(void* ctx, unsigned char* buf, size_t len) {
    auto* s = static_cast<MbedBioSock*>(ctx);
    asio::error_code ec;
    const size_t n = s->sock->read_some(asio::buffer(buf, len), ec);
    return ec ? MBEDTLS_ERR_SSL_INTERNAL_ERROR : static_cast<int>(n);
}

void tryDecodeAll(const uint8_t* data, size_t len) {
    const std::string_view sv(reinterpret_cast<const char*>(data), len);
    (void)parseHttpRequest(sv, 64 * 1024);
    (void)parseQueryParams(sv);
    (void)urlDecodeComponent(sv, true);
    (void)stripQueryAndFragment(sv);

    {
        WebSocketFrameParser parser(4096);
        std::vector<WsFrameEvent> events;
        (void)parser.feed(data, len, events);
    }
    try { (void)PacketCodec::decodeClientJson(sv); } catch (...) {}
    try { (void)PacketCodec::decodeServerJson(sv); } catch (...) {}
    try { (void)PacketCodec::decodeServerCborFrame(data, len); } catch (...) {}
    try { (void)JsonCbor::transcode(sv); } catch (...) {}
    try { (void)JsonCbor::decode(data, len); } catch (...) {}
    try { (void)realms::AssetBundle::decode(data, len, 2); } catch (...) {}
    try {
        const auto j = nlohmann::json::parse(sv.begin(), sv.end());
        (void)PackedMap::unpack(j);
    } catch (...) {}
}

} // namespace

void runFuzzSecurityTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "Parser hardening: depth limits, integer overflow & hostile frames", []() {
        // 1. Deeply nested JSON -> CBOR transcode
        std::string deepArr(500, '[');
        deepArr.append(500, ']');
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)JsonCbor::transcode(deepArr));

        std::string deepObj;
        for (int i = 0; i < 500; ++i) deepObj += "{\"a\":";
        deepObj += "1";
        deepObj.append(500, '}');
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)JsonCbor::transcode(deepObj));

        // 2. Deeply nested CBOR decode (indefinite arrays and maps)
        std::vector<uint8_t> deepCborArr(500, 0x9Fu);
        deepCborArr.insert(deepCborArr.end(), 500, 0xFFu);
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)JsonCbor::decode(deepCborArr));

        std::vector<uint8_t> deepCborMap;
        for (int i = 0; i < 500; ++i) {
            deepCborMap.push_back(0xBFu);
            deepCborMap.push_back(0x61u);
            deepCborMap.push_back('k');
        }
        deepCborMap.push_back(0x01u);
        deepCborMap.insert(deepCborMap.end(), 500, 0xFFu);
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)JsonCbor::decode(deepCborMap));

        // 3. CBOR negative integer out of int64 range (UINT64_MAX)
        const std::vector<uint8_t> hugeNeg = {0x3Bu, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)JsonCbor::decode(hugeNeg));

        // 4. HttpCodec Content-Length wrap-around safety with SIZE_MAX cap
        const std::string bigCl =
            "POST /x HTTP/1.1\r\nHost: h\r\nContent-Length: 18446744073709551615\r\n\r\n";
        const auto hr = parseHttpRequest(bigCl, std::numeric_limits<size_t>::max());
        MORGANA_CHECK(hr.status == HttpParseStatus::Incomplete || hr.status == HttpParseStatus::BadRequest ||
                      hr.status == HttpParseStatus::TooLarge);

        // 5. WebSocketFrameParser hostile frames
        auto wsRejects = [](const std::vector<uint8_t>& frame, size_t maxPayload = 1024) {
            WebSocketFrameParser parser(maxPayload);
            std::vector<WsFrameEvent> events;
            return !parser.feed(frame.data(), frame.size(), events);
        };
        MORGANA_CHECK(wsRejects({0x82, 0x7E, 0x05, 0x00})); // > 1024 max
        MORGANA_CHECK(wsRejects({0x82, 0x7F, 0x7F, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF})); // huge 64-bit len
        MORGANA_CHECK(wsRejects({0xC1, 0x05, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF})); // corrupt RSV1 deflate
        MORGANA_CHECK(wsRejects({0x80, 0x01, 'x'})); // unexpected continuation

        // 6. AssetBundle & PackedMap hostile payloads
        MORGANA_CHECK_THROWS(std::invalid_argument, (void)realms::AssetBundle::decode({'M', 'A', 'B', '1', 0, 0, 0, 1, 0x7F, 0, 0, 0}, 1));
        MORGANA_CHECK_THROWS(std::runtime_error, (void)PackedMap::unpack(nlohmann::json::parse(R"({"id":1,"width":999,"height":5,"palette":[],"runs":[]})")));
        MORGANA_CHECK_THROWS(std::runtime_error, (void)PackedMap::unpack(nlohmann::json::parse(R"({"id":1,"width":5,"height":5,"palette":[{}],"runs":[100,0]})")));
    });

    morgana::test::runTest(ctx, "Deterministic mutation fuzz loop over wire/protocol parsers", []() {
        const std::vector<std::string> seeds = {
            "GET /api/status?a=1&b=%2e%2e HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Length: 2\r\n\r\nhi",
            "{\"pkt\":\"c_auth\",\"username\":\"u\",\"password\":\"p\",\"protocolVersion\":4}",
            "{\"pkt\":\"s_pong\",\"clientTimestampMs\":123}",
            "{\"id\":1,\"width\":5,\"height\":5,\"palette\":[{}],\"runs\":[25,0]}",
            std::string("\x81\x82\x12\x34\x56\x78\x79\x5d", 8),
            std::string("MAB1\x00\x00\x00\x02\xFF\xFF\xFF\xFF\x00\x00\x00\x01x", 17),
            std::string("\xBF\x63pkt\x66s_pong\xFF", 14),
        };
        SplitMix64 rng(0x5EED5C00CAFEBABEULL);
        for (int i = 0; i < 1200; ++i) {
            std::vector<uint8_t> buf;
            if (i % 3 == 0) {
                const auto& s = seeds[rng.nextRange(seeds.size())];
                buf.assign(s.begin(), s.end());
                const size_t flips = 1 + rng.nextRange(6);
                for (size_t f = 0; f < flips && !buf.empty(); ++f) {
                    const size_t pos = rng.nextRange(buf.size());
                    buf[pos] = static_cast<uint8_t>(buf[pos] ^ rng.nextByte());
                }
            } else {
                const size_t len = rng.nextRange(96);
                buf.resize(len);
                for (size_t k = 0; k < len; ++k) buf[k] = rng.nextByte();
            }
            tryDecodeAll(buf.data(), buf.size());

            // Also feed WebSocket parser in arbitrary 1..7-byte chunks
            if (!buf.empty() && (i % 4 == 0)) {
                WebSocketFrameParser parser(4096);
                std::vector<WsFrameEvent> events;
                size_t off = 0;
                while (off < buf.size()) {
                    const size_t chunk = std::min(buf.size() - off, 1 + rng.nextRange(7));
                    if (!parser.feed(buf.data() + off, chunk, events)) break;
                    off += chunk;
                }
            }
        }
        MORGANA_CHECK(true);
    });

    morgana::test::runTest(ctx, "Concurrent 8-thread TLS, hostile ClientHello, WS CBOR & Admin HTTP stress", []() {
        TempDir tmp("tsan");
        const fs::path dataDir = tmp.path / "data";
        GameScaffolder::scaffold(dataDir, "Stress5C");
        ServerConfig cfg;
        cfg.tls = TlsConfig{"optional", "", ""};
        cfg.admin = AdminConfig{true, 0, "127.0.0.1", false};
        ServerConfig::save(dataDir, cfg);

        auto opts = MorganaServerRuntime::Options::withEnvDefaults(dataDir, 0);
        opts.watchContent = false;
        opts.webSocketPort = 0;
        opts.adminPort = 0;
        auto runtime = MorganaServerRuntime::start(opts);
        const int tcpPort = runtime->port();
        const int wsPort = *runtime->webSocketPort();
        const int adminPort = *runtime->adminPort();
        const std::string token = admin::AdminToken::loadOrCreate(dataDir);
        const std::string expectedFp = *runtime->tlsFingerprint();

        std::atomic<int> tlsOk{0};
        std::atomic<int> wsOk{0};
        std::atomic<int> adminOk{0};
        std::vector<std::thread> threads;

        // 2 threads: full Mbed TLS handshake + TCP login + ping
        for (int t = 0; t < 2; ++t) {
            threads.emplace_back([&, t]() {
                for (int i = 0; i < 3; ++i) {
                    try {
                        asio::io_context io;
                        asio::ip::tcp::socket sock(io);
                        sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(tcpPort)));
                        MbedBioSock bio{&sock};
                        mbedtls_entropy_context entropy;
                        mbedtls_ctr_drbg_context drbg;
                        mbedtls_ssl_context ssl;
                        mbedtls_ssl_config conf;
                        mbedtls_entropy_init(&entropy);
                        mbedtls_ctr_drbg_init(&drbg);
                        mbedtls_ssl_init(&ssl);
                        mbedtls_ssl_config_init(&conf);
                        const char* pers = "stress_5c";
                        mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                              reinterpret_cast<const unsigned char*>(pers), std::strlen(pers));
                        mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
                        mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
                        mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
                        mbedtls_ssl_setup(&ssl, &conf);
                        mbedtls_ssl_set_bio(&ssl, &bio, &mbedBioSend, &mbedBioRecv, nullptr);
                        if (mbedtls_ssl_handshake(&ssl) == 0) {
                            const auto* cert = mbedtls_ssl_get_peer_cert(&ssl);
                            if (cert && morgana::protocol::tls::Fingerprint::ofDer(cert->raw.p, cert->raw.len) == expectedFp) {
                                client_pkt::Authenticate auth;
                                auth.username = "T" + std::to_string(t) + "U" + std::to_string(i);
                                auth.password = "pw1234";
                                auth.registerIfNew = true;
                                auth.requestedClassId = 1;
                                auth.protocolVersion = kProtocolVersion;
                                const auto wire = frameTcp(PacketCodec::encodeClientJson(ClientPacket(auth)));
                                mbedtls_ssl_write(&ssl, wire.data(), wire.size());
                                client_pkt::Ping ping{123};
                                const auto pwire = frameTcp(PacketCodec::encodeClientJson(ClientPacket(ping)));
                                mbedtls_ssl_write(&ssl, pwire.data(), pwire.size());
                                tlsOk.fetch_add(1);
                            }
                        }
                        mbedtls_ssl_free(&ssl);
                        mbedtls_ssl_config_free(&conf);
                        mbedtls_ctr_drbg_free(&drbg);
                        mbedtls_entropy_free(&entropy);
                    } catch (...) {}
                }
            });
        }

        // 2 threads: hostile/truncated ClientHello + plain garbage against TCP and WS ports
        for (int t = 0; t < 2; ++t) {
            threads.emplace_back([&, t]() {
                const uint8_t badHello[] = {0x16, 0x03, 0x01, 0x00, 0x05, 0xDE, 0xAD, 0xBE, 0xEF, 0x00};
                const std::string badHttp = "GET /../../etc/passwd HTTP/1.1\r\nContent-Length: nope\r\n\r\n";
                for (int i = 0; i < 6; ++i) {
                    asio::io_context io;
                    asio::error_code ec;
                    asio::ip::tcp::socket sock(io);
                    const int port = (i % 2 == 0) ? tcpPort : wsPort;
                    sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(port)), ec);
                    if (!ec) {
                        if ((t + i) % 2 == 0) asio::write(sock, asio::buffer(badHello, sizeof(badHello)), ec);
                        else asio::write(sock, asio::buffer(badHttp), ec);
                    }
                    sock.close(ec);
                }
            });
        }

        // 2 threads: WebSocket permessage-deflate + CBOR logins
        for (int t = 0; t < 2; ++t) {
            threads.emplace_back([&, t]() {
                for (int i = 0; i < 3; ++i) {
                    try {
                        asio::io_context io;
                        asio::ip::tcp::socket sock(io);
                        sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(wsPort)));
                        const std::string up =
                            "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n"
                            "Sec-WebSocket-Extensions: permessage-deflate\r\n\r\n";
                        asio::write(sock, asio::buffer(up));
                        std::string head;
                        char ch = 0;
                        while (head.find("\r\n\r\n") == std::string::npos) {
                            asio::read(sock, asio::buffer(&ch, 1));
                            head.push_back(ch);
                        }
                        if (head.find("101 ") != std::string::npos) {
                            client_pkt::Authenticate auth;
                            auth.username = "W" + std::to_string(t) + "U" + std::to_string(i);
                            auth.password = "pw1234";
                            auth.registerIfNew = true;
                            auth.requestedClassId = 1;
                            auth.protocolVersion = kProtocolVersion;
                            auth.capabilities = ProtocolCapabilities::defaultClientCapabilities();
                            auth.capabilities.push_back(std::string(ProtocolCapabilities::kCborFrames));
                            const std::string json = PacketCodec::encodeClientJson(ClientPacket(auth));
                            const auto frame = maskClientWsFrame(WsOpcode::Text, std::vector<uint8_t>(json.begin(), json.end()));
                            asio::write(sock, asio::buffer(frame));
                            wsOk.fetch_add(1);
                        }
                    } catch (...) {}
                }
            });
        }

        // 2 threads: concurrent Admin HTTP requests (embedded assets + authed/unauthed API)
        for (int t = 0; t < 2; ++t) {
            threads.emplace_back([&, t]() {
                for (int i = 0; i < 6; ++i) {
                    std::string r;
                    if (i % 3 == 0) {
                        r = httpExchange(adminPort, "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
                        if (r.find("200 OK") != std::string::npos) adminOk.fetch_add(1);
                    } else if (i % 3 == 1) {
                        r = httpExchange(adminPort, "GET /app.js HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
                        if (r.find("200 OK") != std::string::npos) adminOk.fetch_add(1);
                    } else if (t == 0) {
                        r = httpExchange(adminPort, "GET /api/status HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + token + "\r\n\r\n");
                        if (r.find("200 OK") != std::string::npos) adminOk.fetch_add(1);
                    } else {
                        r = httpExchange(adminPort, "GET /api/status HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer wrong\r\n\r\n");
                        if (r.find("401 ") != std::string::npos || r.find("429 ") != std::string::npos) adminOk.fetch_add(1);
                    }
                }
            });
        }

        for (auto& th : threads) th.join();
        runtime->close();

        MORGANA_CHECK(tlsOk.load() == 6);
        MORGANA_CHECK(wsOk.load() == 6);
        MORGANA_CHECK(adminOk.load() == 12);
    });
}
