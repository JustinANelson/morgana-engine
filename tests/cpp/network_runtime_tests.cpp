#include "test_harness.hpp"

#include "morgana/persistence/GameScaffolder.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/protocol/AssetBundle.hpp"
#include "morgana/protocol/ClientPackets.hpp"
#include "morgana/protocol/PacketCodec.hpp"
#include "morgana/protocol/ProtocolCapabilities.hpp"
#include "morgana/protocol/ServerIdentity.hpp"
#include "morgana/protocol/ServerPackets.hpp"
#include "morgana/server/AdminHttpServer.hpp"
#include "morgana/server/AdminToken.hpp"
#include "morgana/server/AssetHttpHandler.hpp"
#include "morgana/server/ContentTool.hpp"
#include "morgana/server/EmbeddedAdminAssets.hpp"
#include "morgana/server/HttpCodec.hpp"
#include "morgana/server/MorganaServerRuntime.hpp"
#include "morgana/server/MorganaTcpServer.hpp"
#include "morgana/server/ServerGuiInfo.hpp"
#include "morgana/server/ServerMain.hpp"
#include "morgana/server/ServerTls.hpp"
#include "morgana/server/WebClientHttpHandler.hpp"
#include "morgana/server/WebSocketCodec.hpp"

#include <asio.hpp>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace morgana::server;
using namespace morgana::server::tls;
using namespace morgana::server::http;
using namespace morgana::server::ws;
using namespace morgana::persistence;
using namespace morgana::protocol;

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& tag) {
        const auto ns = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("morgana_4b_" + tag + "_" + std::to_string(ns));
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path, ec);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void writeText(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
}

std::string httpExchange(int port, const std::string& rawRequest) {
    asio::io_context io;
    asio::ip::tcp::socket sock(io);
    sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(port)));
    asio::write(sock, asio::buffer(rawRequest));
    std::string resp;
    char buf[4096];
    asio::error_code ec;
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
    out.push_back(static_cast<uint8_t>((len >> 24) & 0xFF));
    out.push_back(static_cast<uint8_t>((len >> 16) & 0xFF));
    out.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
    out.push_back(static_cast<uint8_t>(len & 0xFF));
    out.insert(out.end(), json.begin(), json.end());
    return out;
}

std::vector<uint8_t> maskClientWsFrame(WsOpcode op, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> out;
    out.push_back(static_cast<uint8_t>(0x80 | static_cast<uint8_t>(op)));
    const uint8_t mask[4] = {0x12, 0x34, 0x56, 0x78};
    if (payload.size() < 126) {
        out.push_back(static_cast<uint8_t>(0x80 | payload.size()));
    } else {
        out.push_back(static_cast<uint8_t>(0x80 | 126));
        out.push_back(static_cast<uint8_t>((payload.size() >> 8) & 0xFF));
        out.push_back(static_cast<uint8_t>(payload.size() & 0xFF));
    }
    out.insert(out.end(), mask, mask + 4);
    for (size_t i = 0; i < payload.size(); ++i) {
        out.push_back(static_cast<uint8_t>(payload[i] ^ mask[i & 3]));
    }
    return out;
}

std::string readFramedTcp(asio::ip::tcp::socket& sock) {
    uint8_t hdr[4] = {};
    asio::read(sock, asio::buffer(hdr, 4));
    const uint32_t len =
        (static_cast<uint32_t>(hdr[0]) << 24) |
        (static_cast<uint32_t>(hdr[1]) << 16) |
        (static_cast<uint32_t>(hdr[2]) << 8) |
        static_cast<uint32_t>(hdr[3]);
    std::string body(len, '\0');
    asio::read(sock, asio::buffer(body.data(), len));
    return body;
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

} // namespace

void runNetworkRuntimeTests(morgana::test::TestContext& ctx) {
    morgana::test::runTest(ctx, "ServerTls generate, persist, reload, errors & tls CLI command", []() {
        TempDir tmp("tls");
        MORGANA_CHECK(ServerTls::load(tmp.path, std::nullopt, TlsMode::OFF) == nullptr);

        const auto id1 = SelfSignedCertificates::loadOrCreate(tmp.path / "tls");
        MORGANA_CHECK(id1.fingerprint.size() == 64);
        MORGANA_CHECK(!id1.notAfterUtc.empty());
        const auto id2 = SelfSignedCertificates::loadOrCreate(tmp.path / "tls");
        MORGANA_CHECK_EQ(id1.fingerprint, id2.fingerprint);

        MORGANA_CHECK_THROWS(TlsSetupException, (void)SelfSignedCertificates::load(tmp.path / "missing.pem"));

        std::ostringstream out, err;
        const int rc = tools::runContentTool(
            {"tls", "--dir", tmp.path.string(), "--host", "play.example.com", "--port", "7001"},
            out, err
        );
        MORGANA_CHECK_EQ(rc, 0);
        MORGANA_CHECK(out.str().find(id1.fingerprint) != std::string::npos);
        MORGANA_CHECK(out.str().find("morgana://play.example.com:7001#fp=" + id1.fingerprint) != std::string::npos);
    });

    morgana::test::runTest(ctx, "HttpCodec & WebSocketCodec RFC 6455 + permessage-deflate round-trip", []() {
        const std::string rawReq =
            "GET /api/status?a=1&b=hello%20world HTTP/1.1\r\n"
            "Host: 127.0.0.1\r\n"
            "Content-Length: 4\r\n\r\ntest";
        const auto parsed = parseHttpRequest(rawReq, 1024);
        MORGANA_CHECK(parsed.status == HttpParseStatus::Complete);
        MORGANA_CHECK_EQ(parsed.request.method, std::string("GET"));
        MORGANA_CHECK_EQ(parsed.request.body, std::string("test"));
        MORGANA_CHECK_EQ(parsed.request.header("host").value_or(""), std::string("127.0.0.1"));

        const std::string accept = computeWebSocketAccept("dGhlIHNhbXBsZSBub25jZQ==");
        MORGANA_CHECK_EQ(accept, std::string("s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));

        const std::string sample = std::string(64, 'M') + "Morgana WebSocket deflate test!";
        const auto wire = encodeWebSocketText(sample, true);
        MORGANA_CHECK((wire[0] & 0x40) != 0);
        WebSocketFrameParser parser;
        std::vector<WsFrameEvent> events;
        MORGANA_CHECK(parser.feed(wire.data(), wire.size(), events));
        MORGANA_CHECK_EQ(static_cast<int>(events.size()), 1);
        MORGANA_CHECK_EQ(std::string(events[0].payload.begin(), events[0].payload.end()), sample);
    });

    morgana::test::runTest(ctx, "WebClientHttpHandler & AssetHttpHandler security, ETag & batch", []() {
        TempDir tmp("web");
        const fs::path web = tmp.path / "web";
        writeText(web / "index.html", "<html>Morgana</html>");
        writeText(web / "app.js", "console.log('ok')");
        writeText(tmp.path / "secret.txt", "nope");

        web::WebClientHttpHandler wh(web, []() {
            const std::string h = "<h1>Wiki</h1>";
            return std::map<std::string, std::vector<uint8_t>>{
                {"index.html", std::vector<uint8_t>(h.begin(), h.end())}
            };
        });
        MORGANA_CHECK(wh.resolve("/").has_value());
        MORGANA_CHECK(!wh.resolve("/../secret.txt").has_value());
        MORGANA_CHECK(!wh.resolve("/%2e%2e/secret.txt").has_value());
        MORGANA_CHECK(!wh.resolve("/..%5csecret.txt").has_value());
        MORGANA_CHECK(!wh.resolve("/C:/Windows/win.ini").has_value());
        const auto redir = wh.tryHandle("GET", "/wiki", {});
        MORGANA_CHECK(redir.has_value() && redir->status == 301);
        const auto wp = wh.tryHandle("GET", "/wiki/index.html", {});
        MORGANA_CHECK(wp.has_value() && wp->status == 200);

        const fs::path game = tmp.path / "game";
        writeText(game / "assets" / "lang" / "fr.json", R"({"language":"fr","ok":"oui"})");
        auto ga = std::make_shared<GameAssets>(GameAssets::scan(game, "test-game"));
        assets::AssetHttpHandler ah(ga);
        const auto batch = ah.tryHandle("GET", "/assets/_batch?p=lang%2Ffr.json&p=missing.png", {});
        MORGANA_CHECK(batch.has_value() && batch->status == 200);
        const auto decoded = realms::AssetBundle::decode(batch->body, 2);
        MORGANA_CHECK(decoded[0].has_value());
        MORGANA_CHECK(!decoded[1].has_value());
    });

    morgana::test::runTest(ctx, "MorganaServerRuntime live TCP, TLS, WS CBOR, HTTP & AdminHttpServer", []() {
        TempDir tmp("rt");
        const fs::path dataDir = tmp.path / "data";
        const fs::path webDir = tmp.path / "web";
        GameScaffolder::scaffold(dataDir, "NetTest");
        writeText(webDir / "index.html", "<html><body>LiveWeb</body></html>");
        ServerConfig cfg;
        cfg.tls = TlsConfig{"optional", "", ""};
        cfg.admin = AdminConfig{true, 0, "127.0.0.1", false};
        ServerConfig::save(dataDir, cfg);

        auto opts = MorganaServerRuntime::Options::withEnvDefaults(dataDir, 0);
        opts.watchContent = false;
        opts.webSocketPort = 0;
        opts.webClientDir = webDir;
        opts.adminPort = 0;
        auto runtime = MorganaServerRuntime::start(opts);
        MORGANA_CHECK(runtime->port() > 0);
        MORGANA_CHECK(runtime->webSocketPort().has_value() && *runtime->webSocketPort() > 0);
        MORGANA_CHECK(runtime->adminPort().has_value() && *runtime->adminPort() > 0);
        MORGANA_CHECK(runtime->tlsFingerprint().has_value());

        const auto guiInfo = serverGuiInfoFromRuntime(*runtime);
        MORGANA_CHECK_EQ(guiInfo.tcpPort, runtime->port());
        MORGANA_CHECK_EQ(guiInfo.tlsMode, std::string("optional"));

        // 1. Admin HTTP endpoint + embedded Admin Workbench static assets
        const auto embeddedNames = admin::embeddedAdminAssetNames();
        MORGANA_CHECK_EQ(static_cast<int>(embeddedNames.size()), 9);
        for (const auto& [route, entry] : admin::AdminApi::panelFiles()) {
            const auto assetBytes = admin::embeddedAdminAsset(entry.first);
            MORGANA_CHECK(assetBytes.has_value() && !assetBytes->empty());
        }
        const std::string panelIndex = httpExchange(*runtime->adminPort(), "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        MORGANA_CHECK(panelIndex.find("200 OK") != std::string::npos);
        MORGANA_CHECK(panelIndex.find("Content-Security-Policy:") != std::string::npos);
        const std::string panelJs = httpExchange(*runtime->adminPort(), "GET /app.js HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        MORGANA_CHECK(panelJs.find("200 OK") != std::string::npos);
        const std::string panelCss = httpExchange(*runtime->adminPort(), "GET /admin.css HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        MORGANA_CHECK(panelCss.find("200 OK") != std::string::npos);

        const std::string token = admin::AdminToken::loadOrCreate(dataDir);
        const std::string unauth = httpExchange(*runtime->adminPort(), "GET /api/status HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        MORGANA_CHECK(unauth.find("401 ") != std::string::npos);
        const std::string authed = httpExchange(
            *runtime->adminPort(),
            "GET /api/status HTTP/1.1\r\nHost: 127.0.0.1\r\nAuthorization: Bearer " + token + "\r\n\r\n"
        );
        MORGANA_CHECK(authed.find("200 ") != std::string::npos && authed.find("protocolVersion") != std::string::npos);

        // 2. Hosted web page & /wiki/ on WS port
        const std::string webResp = httpExchange(*runtime->webSocketPort(), "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        MORGANA_CHECK(webResp.find("LiveWeb") != std::string::npos);
        const std::string wikiResp = httpExchange(*runtime->webSocketPort(), "GET /wiki/index.html HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
        MORGANA_CHECK(wikiResp.find("200 OK") != std::string::npos);

        // 3. Plain TCP login
        {
            asio::io_context io;
            asio::ip::tcp::socket sock(io);
            sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(runtime->port())));
            client_pkt::Authenticate auth;
            auth.username = "TcpUser";
            auth.password = "pw1234";
            auth.registerIfNew = true;
            auth.requestedClassId = 1;
            auth.protocolVersion = kProtocolVersion;
            const auto wire = frameTcp(PacketCodec::encodeClientJson(ClientPacket(auth)));
            asio::write(sock, asio::buffer(wire));
            bool gotAuthOk = false;
            for (int i = 0; i < 8 && !gotAuthOk; ++i) {
                const auto reply = PacketCodec::decodeServerJson(readFramedTcp(sock));
                if (const auto* ar = std::get_if<server_pkt::AuthResult>(&reply)) {
                    gotAuthOk = ar->success;
                }
            }
            MORGANA_CHECK(gotAuthOk);
        }

        // 4. WebSocket with permessage-deflate + CBOR binary frames
        {
            asio::io_context io;
            asio::ip::tcp::socket sock(io);
            sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(*runtime->webSocketPort())));
            const std::string upgrade =
                "GET / HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n"
                "Sec-WebSocket-Extensions: permessage-deflate\r\n\r\n";
            asio::write(sock, asio::buffer(upgrade));
            std::string head;
            char ch = 0;
            while (head.find("\r\n\r\n") == std::string::npos) {
                asio::read(sock, asio::buffer(&ch, 1));
                head.push_back(ch);
            }
            MORGANA_CHECK(head.find("101 ") != std::string::npos);
            MORGANA_CHECK(head.find("permessage-deflate") != std::string::npos);

            client_pkt::Authenticate auth;
            auth.username = "WsUser";
            auth.password = "pw1234";
            auth.registerIfNew = true;
            auth.requestedClassId = 1;
            auth.protocolVersion = kProtocolVersion;
            auth.capabilities = ProtocolCapabilities::defaultClientCapabilities();
            auth.capabilities.push_back(std::string(ProtocolCapabilities::kCborFrames));
            const std::string json = PacketCodec::encodeClientJson(ClientPacket(auth));
            const auto frame = maskClientWsFrame(WsOpcode::Text, std::vector<uint8_t>(json.begin(), json.end()));
            asio::write(sock, asio::buffer(frame));

            WebSocketFrameParser parser;
            bool gotCborAuth = false;
            uint8_t buf[8192];
            for (int iter = 0; iter < 16 && !gotCborAuth; ++iter) {
                asio::error_code ec;
                const size_t n = sock.read_some(asio::buffer(buf), ec);
                if (ec || n == 0) break;
                std::vector<WsFrameEvent> events;
                MORGANA_CHECK(parser.feed(buf, n, events));
                for (const auto& ev : events) {
                    if (ev.kind == WsFrameEvent::Kind::Binary) {
                        const auto pkt = PacketCodec::decodeServerCborFrame(ev.payload);
                        if (const auto* ar = std::get_if<server_pkt::AuthResult>(&pkt)) {
                            gotCborAuth = ar->success;
                        }
                    }
                }
            }
            MORGANA_CHECK(gotCborAuth);
        }

        // 5. Real Mbed TLS client handshake verifying server X.509 SHA-256 fingerprint
        {
            asio::io_context io;
            asio::ip::tcp::socket sock(io);
            sock.connect(asio::ip::tcp::endpoint(asio::ip::make_address("127.0.0.1"), static_cast<unsigned short>(runtime->port())));
            MbedBioSock bio{&sock};

            mbedtls_entropy_context entropy;
            mbedtls_ctr_drbg_context drbg;
            mbedtls_ssl_context ssl;
            mbedtls_ssl_config conf;
            mbedtls_entropy_init(&entropy);
            mbedtls_ctr_drbg_init(&drbg);
            mbedtls_ssl_init(&ssl);
            mbedtls_ssl_config_init(&conf);
            const char* pers = "test_tls_client";
            mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
                                  reinterpret_cast<const unsigned char*>(pers), std::strlen(pers));
            mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
            mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
            mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
            mbedtls_ssl_setup(&ssl, &conf);
            mbedtls_ssl_set_bio(&ssl, &bio, &mbedBioSend, &mbedBioRecv, nullptr);

            const int hs = mbedtls_ssl_handshake(&ssl);
            MORGANA_CHECK_EQ(hs, 0);
            const mbedtls_x509_crt* peerCert = mbedtls_ssl_get_peer_cert(&ssl);
            MORGANA_CHECK(peerCert != nullptr);
            const std::string observedFp = morgana::protocol::tls::Fingerprint::ofDer(peerCert->raw.p, peerCert->raw.len);
            MORGANA_CHECK_EQ(observedFp, *runtime->tlsFingerprint());

            client_pkt::Authenticate auth;
            auth.username = "TlsUser";
            auth.password = "pw1234";
            auth.registerIfNew = true;
            auth.requestedClassId = 1;
            auth.protocolVersion = kProtocolVersion;
            const auto wire = frameTcp(PacketCodec::encodeClientJson(ClientPacket(auth)));
            mbedtls_ssl_write(&ssl, wire.data(), wire.size());

            auto readExactTls = [&](uint8_t* dst, size_t need) {
                size_t got = 0;
                while (got < need) {
                    const int r = mbedtls_ssl_read(&ssl, dst + got, need - got);
                    MORGANA_CHECK(r > 0);
                    got += static_cast<size_t>(r);
                }
            };
            bool gotTlsAuth = false;
            for (int i = 0; i < 8 && !gotTlsAuth; ++i) {
                uint8_t hdr[4] = {};
                readExactTls(hdr, 4);
                const uint32_t len = (static_cast<uint32_t>(hdr[0]) << 24) | (static_cast<uint32_t>(hdr[1]) << 16) |
                                     (static_cast<uint32_t>(hdr[2]) << 8) | static_cast<uint32_t>(hdr[3]);
                std::string body(len, '\0');
                readExactTls(reinterpret_cast<uint8_t*>(body.data()), len);
                const auto pkt = PacketCodec::decodeServerJson(body);
                if (const auto* ar = std::get_if<server_pkt::AuthResult>(&pkt)) {
                    gotTlsAuth = ar->success;
                }
            }
            MORGANA_CHECK(gotTlsAuth);

            mbedtls_ssl_free(&ssl);
            mbedtls_ssl_config_free(&conf);
            mbedtls_ctr_drbg_free(&drbg);
            mbedtls_entropy_free(&entropy);
        }

        runtime->close();
    });

    morgana::test::runTest(ctx, "ServerMain args, game dir, asset URL, flood guard & browserAddresses", []() {
        const auto opts = parseServerArgs({"--port", "7123", "--web", "--agent", "--exit-on-stdin-eof"}, std::nullopt, false, false);
        MORGANA_CHECK_EQ(opts.port, 7123);
        MORGANA_CHECK(opts.web);
        MORGANA_CHECK(opts.devLogin);
        MORGANA_CHECK_EQ(opts.adminPort.value_or(0), 7003);
        MORGANA_CHECK(opts.exitOnStdinEof);

        MORGANA_CHECK(!MorganaServerRuntime::resolveAssetBaseUrl(std::nullopt, std::nullopt, nullptr).has_value());
        AssetsConfig ac;
        ac.baseUrl = "https://cdn.example.com/game/";
        MORGANA_CHECK_EQ(MorganaServerRuntime::resolveAssetBaseUrl(ac, 8081, nullptr).value_or(""), std::string("https://cdn.example.com/game"));
        MORGANA_CHECK_EQ(MorganaServerRuntime::resolveAssetBaseUrl(std::nullopt, 8081, nullptr).value_or(""), std::string("http://{host}:8081/assets"));

        RawFloodGuard guard;
        bool allAllowed = true;
        for (int i = 0; i < RawFloodGuard::kMaxPerSecond; ++i) allAllowed = allAllowed && guard.allow(1'000'000'000LL);
        MORGANA_CHECK(allAllowed);
        MORGANA_CHECK(!guard.allow(1'000'000'000LL));
        MORGANA_CHECK(guard.allow(2'100'000'000LL));

        const auto addrs = MorganaTcpServer::browserAddresses();
        MORGANA_CHECK(!addrs.empty() && addrs[0].first == "localhost");
    });
}
