#pragma once

#include "morgana/server/AssetHttpHandler.hpp"
#include "morgana/server/MorganaTcpServer.hpp"
#include "morgana/server/TlsSocketStream.hpp"
#include "morgana/server/WebClientHttpHandler.hpp"
#include "morgana/server/WebSocketCodec.hpp"

#include <asio.hpp>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace morgana::server {

struct MorganaTcpServer::Impl {
    MorganaWorldCoordinator& coordinator;
    Options opts;
    assets::AssetHttpHandler assetHandler;
    web::WebClientHttpHandler webClientHandler;

    asio::io_context io;
    asio::ip::tcp::acceptor tcpAcceptor;
    asio::ip::tcp::acceptor wsAcceptor;
    std::atomic<int> actualPort{0};
    std::atomic<int> actualWsPort{0};
    std::atomic<bool> hasWsPort{false};

    std::vector<std::thread> ioThreads;
    std::thread tickThread;
    std::atomic<bool> started{false};
    std::atomic<bool> stopping{false};
    std::atomic<uint64_t> nextSessionSeq{1};

    Impl(MorganaWorldCoordinator& c, Options o);
    void bindAcceptor(asio::ip::tcp::acceptor& acceptor, int port, int& outPort);
    void acceptNext(asio::ip::tcp::acceptor& acceptor, bool webSocket);
    void startSession(asio::ip::tcp::socket sock, bool webSocket);
    void runTickLoop();
};

class TcpClientSession final : public ClientSession, public std::enable_shared_from_this<TcpClientSession> {
public:
    TcpClientSession(
        MorganaTcpServer::Impl& server,
        asio::ip::tcp::socket socket,
        bool webSocket,
        std::string sessionId,
        std::string peerAddress,
        bool peerLoopback,
        net::StreamTlsMode tlsMode,
        bool gateAdmitted
    );

    void start();

    const std::string& sessionId() const override { return sessionId_; }
    std::optional<std::string> characterId() const override;
    void setCharacterId(std::optional<std::string> id) override;
    bool isLoopback() const noexcept override { return isLoopback_; }
    std::optional<std::string> remoteAddress() const override { return peerAddress_; }
    bool isEncrypted() const noexcept override;

    void send(const protocol::ServerPacket& packet) override;
    void sendEncoded(const protocol::ServerPacket& packet, const std::function<std::string()>& encoded) override;
    void sendFrame(SharedFrame& frame) override;
    void useBinaryFrames(bool on) override;
    void close(std::string_view reason = "") override;

private:
    void armIdleTimer();
    void armPreLoginTimer();
    void readLoop();
    void onPlainBytes(const uint8_t* data, size_t len);
    void handleRawTcpBytes(const uint8_t* data, size_t len);
    void handleHttpBytes(const uint8_t* data, size_t len);
    void handleWsBytes(const uint8_t* data, size_t len);
    void onClientJson(const std::string& json);
    void activateCoordinatorSession();
    void closeFlooder(const std::string& reason);
    void sendHttpAndClose(http::HttpResponse resp);
    void queueWireWrite(std::vector<uint8_t> bytes, bool closeAfter = false);
    void queuePacketJson(std::string json);
    void drainWriteQueue();
    void doClose();

    struct PendingWrite {
        std::vector<uint8_t> bytes;
        bool closeAfter = false;
    };

    MorganaTcpServer::Impl& server_;
    asio::strand<asio::io_context::executor_type> strand_;
    std::shared_ptr<net::TlsSocketStream> stream_;
    asio::steady_timer idleTimer_;
    asio::steady_timer preLoginTimer_;

    bool webSocket_;
    std::string sessionId_;
    std::string peerAddress_;
    bool isLoopback_;
    std::atomic<bool> gateAdmitted_{false};
    std::atomic<bool> binary_{false};
    std::atomic<bool> closed_{false};
    std::atomic<bool> coordinatorAttached_{false};
    std::atomic<bool> encrypted_{false};

    mutable std::mutex charMu_;
    std::optional<std::string> characterId_;

    bool wsUpgraded_ = false;
    bool wsDeflate_ = false;
    bool preLoginArmed_ = false;
    bool writeInFlight_ = false;
    bool closeAfterDrain_ = false;
    std::deque<PendingWrite> writeQueue_;

    std::vector<uint8_t> readScratch_;
    std::vector<uint8_t> tcpBuf_;
    std::string httpBuf_;
    ws::WebSocketFrameParser wsParser_;
    RawFloodGuard rawGuard_;
};

} // namespace morgana::server
