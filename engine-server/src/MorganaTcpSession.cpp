#include "morgana/server/MorganaTcpServerInternal.hpp"
#include "morgana/protocol/PacketCodec.hpp"

#include <chrono>
#include <cstring>
#include <iostream>

namespace morgana::server {

namespace {
constexpr size_t kReadScratchBytes = 16384;
constexpr size_t kMaxHttpHeaderAndBody = 2 * 1024 * 1024;
} // namespace

TcpClientSession::TcpClientSession(
    MorganaTcpServer::Impl& server,
    asio::ip::tcp::socket socket,
    bool webSocket,
    std::string sessionId,
    std::string peerAddress,
    bool peerLoopback,
    net::StreamTlsMode tlsMode,
    bool gateAdmitted
) : server_(server),
    strand_(asio::make_strand(server.io)),
    stream_(std::make_shared<net::TlsSocketStream>(std::move(socket), strand_, server.opts.tls, tlsMode)),
    idleTimer_(server.io),
    preLoginTimer_(server.io),
    webSocket_(webSocket),
    sessionId_(std::move(sessionId)),
    peerAddress_(std::move(peerAddress)),
    isLoopback_(peerLoopback),
    gateAdmitted_(gateAdmitted),
    readScratch_(kReadScratchBytes) {}

std::optional<std::string> TcpClientSession::characterId() const {
    std::lock_guard<std::mutex> lock(charMu_);
    return characterId_;
}

void TcpClientSession::setCharacterId(std::optional<std::string> id) {
    std::lock_guard<std::mutex> lock(charMu_);
    characterId_ = std::move(id);
}

bool TcpClientSession::isEncrypted() const noexcept {
    return encrypted_.load();
}

void TcpClientSession::useBinaryFrames(bool on) {
    binary_.store(on && webSocket_);
}

void TcpClientSession::start() {
    auto self = shared_from_this();
    asio::dispatch(strand_, [self]() {
        self->armIdleTimer();
        self->stream_->asyncStart(asio::bind_executor(self->strand_, [self](const asio::error_code& ec) {
            if (ec) {
                self->doClose();
                return;
            }
            self->encrypted_.store(self->stream_->isEncrypted());
            if (!self->webSocket_) {
                self->activateCoordinatorSession();
            }
            self->readLoop();
        }));
    });
}

void TcpClientSession::activateCoordinatorSession() {
    if (coordinatorAttached_.exchange(true)) return;
    server_.coordinator.onSessionConnected(this);
    if (!preLoginArmed_ && server_.opts.gate && server_.opts.gate->preLoginSeconds() > 0) {
        preLoginArmed_ = true;
        armPreLoginTimer();
    }
}

void TcpClientSession::armIdleTimer() {
    if (closed_.load()) return;
    const int sec = std::max(1, server_.opts.idleTimeoutSeconds);
    idleTimer_.expires_after(std::chrono::seconds(sec));
    std::weak_ptr<TcpClientSession> weak = shared_from_this();
    idleTimer_.async_wait(asio::bind_executor(strand_, [weak](const asio::error_code& ec) {
        if (ec) return;
        if (auto s = weak.lock(); s && !s->closed_.load()) {
            s->doClose();
        }
    }));
}

void TcpClientSession::armPreLoginTimer() {
    const int sec = server_.opts.gate ? server_.opts.gate->preLoginSeconds() : 0;
    if (sec <= 0) return;
    preLoginTimer_.expires_after(std::chrono::seconds(sec));
    std::weak_ptr<TcpClientSession> weak = shared_from_this();
    preLoginTimer_.async_wait(asio::bind_executor(strand_, [weak](const asio::error_code& ec) {
        if (ec) return;
        auto s = weak.lock();
        if (!s || s->closed_.load()) return;
        if (!s->server_.coordinator.isSignedIn(s.get())) {
            if (s->server_.opts.gate) {
                s->server_.opts.gate->strike(s->peerAddress_, "connection idle before login");
            }
            s->doClose();
        }
    }));
}

void TcpClientSession::readLoop() {
    if (closed_.load()) return;
    auto self = shared_from_this();
    stream_->asyncReadSome(
        readScratch_.data(),
        readScratch_.size(),
        asio::bind_executor(strand_, [self](const asio::error_code& ec, size_t n) {
            if (self->closed_.load()) return;
            if (ec || n == 0) {
                self->doClose();
                return;
            }
            self->armIdleTimer();
            self->onPlainBytes(self->readScratch_.data(), n);
            if (!self->closed_.load()) {
                self->readLoop();
            }
        })
    );
}

void TcpClientSession::onPlainBytes(const uint8_t* data, size_t len) {
    if (!webSocket_) {
        handleRawTcpBytes(data, len);
    } else if (!wsUpgraded_) {
        handleHttpBytes(data, len);
    } else {
        handleWsBytes(data, len);
    }
}

void TcpClientSession::handleRawTcpBytes(const uint8_t* data, size_t len) {
    tcpBuf_.insert(tcpBuf_.end(), data, data + len);
    size_t offset = 0;
    while (tcpBuf_.size() - offset >= 4) {
        const uint32_t frameLen =
            (static_cast<uint32_t>(tcpBuf_[offset]) << 24) |
            (static_cast<uint32_t>(tcpBuf_[offset + 1]) << 16) |
            (static_cast<uint32_t>(tcpBuf_[offset + 2]) << 8) |
            static_cast<uint32_t>(tcpBuf_[offset + 3]);
        if (frameLen > MorganaTcpServer::kMaxFrameBytes) {
            closeFlooder("oversized TCP frame");
            return;
        }
        if (tcpBuf_.size() - offset - 4 < frameLen) break;
        const std::string json(reinterpret_cast<const char*>(tcpBuf_.data() + offset + 4), frameLen);
        offset += 4 + frameLen;
        onClientJson(json);
        if (closed_.load()) return;
    }
    if (offset > 0) {
        tcpBuf_.erase(tcpBuf_.begin(), tcpBuf_.begin() + static_cast<ptrdiff_t>(offset));
    }
}

void TcpClientSession::handleHttpBytes(const uint8_t* data, size_t len) {
    httpBuf_.append(reinterpret_cast<const char*>(data), len);
    const auto parsed = http::parseHttpRequest(httpBuf_, kMaxHttpHeaderAndBody);
    if (parsed.status == http::HttpParseStatus::Incomplete) return;
    if (parsed.status == http::HttpParseStatus::TooLarge) {
        sendHttpAndClose(http::HttpResponse::text(413, "Payload too large", "text/plain"));
        return;
    }
    if (parsed.status == http::HttpParseStatus::BadRequest) {
        sendHttpAndClose(http::HttpResponse::text(400, "Bad request", "text/plain"));
        return;
    }

    const auto& req = parsed.request;
    const size_t consumed = parsed.bytesConsumed;
    if (web::WebClientHttpHandler::isWebSocketUpgrade(req.headers)) {
        const auto keyOpt = req.header("sec-websocket-key");
        if (!keyOpt.has_value() || keyOpt->empty()) {
            sendHttpAndClose(http::HttpResponse::text(400, "Missing Sec-WebSocket-Key", "text/plain"));
            return;
        }
        if (server_.opts.gate) {
            if (server_.opts.gate->admit(peerAddress_) != GateVerdict::ALLOW) {
                doClose();
                return;
            }
            gateAdmitted_.store(true);
        }
        wsDeflate_ = ws::clientOffersDeflate(req.headers);
        wsUpgraded_ = true;
        auto upgradeWire = ws::buildUpgradeResponse(*keyOpt, wsDeflate_);
        std::string leftover;
        if (httpBuf_.size() > consumed) leftover = httpBuf_.substr(consumed);
        httpBuf_.clear();
        queueWireWrite(std::move(upgradeWire), false);
        activateCoordinatorSession();
        if (!leftover.empty()) {
            handleWsBytes(reinterpret_cast<const uint8_t*>(leftover.data()), leftover.size());
        }
        return;
    }

    // 1. Game assets under /assets/
    if (auto assetResp = server_.assetHandler.tryHandle(req.method, req.uri, req.headers); assetResp.has_value()) {
        sendHttpAndClose(std::move(*assetResp));
        return;
    }
    // 2. Hosted browser client, /wiki/, or 404/405
    if (auto webResp = server_.webClientHandler.tryHandle(req.method, req.uri, req.headers); webResp.has_value()) {
        sendHttpAndClose(std::move(*webResp));
        return;
    }
    sendHttpAndClose(http::HttpResponse::text(404, "Not found", "text/plain"));
}

void TcpClientSession::handleWsBytes(const uint8_t* data, size_t len) {
    std::vector<ws::WsFrameEvent> events;
    if (!wsParser_.feed(data, len, events)) {
        doClose();
        return;
    }
    for (auto& ev : events) {
        switch (ev.kind) {
            case ws::WsFrameEvent::Kind::Text: {
                const std::string json(ev.payload.begin(), ev.payload.end());
                onClientJson(json);
                if (closed_.load()) return;
                break;
            }
            case ws::WsFrameEvent::Kind::Binary:
                break;
            case ws::WsFrameEvent::Kind::Ping:
                queueWireWrite(ws::encodeWebSocketFrame(ws::WsOpcode::Pong, ev.payload.data(), ev.payload.size(), false), false);
                break;
            case ws::WsFrameEvent::Kind::Pong:
                break;
            case ws::WsFrameEvent::Kind::Close:
                queueWireWrite(ws::encodeWebSocketFrame(ws::WsOpcode::Close, nullptr, 0, false), true);
                return;
            case ws::WsFrameEvent::Kind::Error:
                doClose();
                return;
        }
    }
}

void TcpClientSession::onClientJson(const std::string& json) {
    if (!characterId().has_value() && json.size() > RawFloodGuard::kMaxPreAuthChars) {
        closeFlooder("oversized message before login");
        return;
    }
    const int64_t nowNanos = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
    if (!rawGuard_.allow(nowNanos)) {
        closeFlooder("exceeded raw message rate limit");
        return;
    }
    try {
        const auto packet = protocol::PacketCodec::decodeClientJson(json);
        server_.coordinator.handleClientPacketOffLock(this, packet);
    } catch (const std::exception& e) {
        std::cerr << "[Security] Closing " << peerAddress_ << ": invalid packet: " << e.what() << "\n";
        doClose();
    }
}

void TcpClientSession::closeFlooder(const std::string& reason) {
    std::cerr << "[Security] Closing " << peerAddress_ << ": " << reason << "\n";
    if (server_.opts.gate) server_.opts.gate->strike(peerAddress_, "message flood");
    doClose();
}

void TcpClientSession::sendHttpAndClose(http::HttpResponse resp) {
    queueWireWrite(http::serializeHttpResponse(resp, true), true);
}

void TcpClientSession::send(const protocol::ServerPacket& packet) {
    if (closed_.load()) return;
    queuePacketJson(protocol::PacketCodec::encodeServerJson(packet));
}

void TcpClientSession::sendEncoded(const protocol::ServerPacket& /*packet*/, const std::function<std::string()>& encoded) {
    if (closed_.load()) return;
    queuePacketJson(encoded());
}

void TcpClientSession::sendFrame(SharedFrame& frame) {
    if (closed_.load()) return;
    if (binary_.load()) {
        auto cbor = frame.cbor();
        auto self = shared_from_this();
        asio::post(strand_, [self, cbor = std::move(cbor)]() mutable {
            if (self->closed_.load()) return;
            self->queueWireWrite(ws::encodeWebSocketBinary(cbor, self->wsDeflate_), false);
        });
    } else {
        queuePacketJson(frame.json());
    }
}

void TcpClientSession::queuePacketJson(std::string json) {
    auto self = shared_from_this();
    asio::post(strand_, [self, json = std::move(json)]() mutable {
        if (self->closed_.load()) return;
        if (!self->webSocket_) {
            const uint32_t len = static_cast<uint32_t>(json.size());
            std::vector<uint8_t> framed;
            framed.reserve(4 + json.size());
            framed.push_back(static_cast<uint8_t>((len >> 24) & 0xFF));
            framed.push_back(static_cast<uint8_t>((len >> 16) & 0xFF));
            framed.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
            framed.push_back(static_cast<uint8_t>(len & 0xFF));
            framed.insert(framed.end(), json.begin(), json.end());
            self->queueWireWrite(std::move(framed), false);
        } else if (self->binary_.load()) {
            const auto cbor = protocol::PacketCodec::cborFrameOf(json);
            self->queueWireWrite(ws::encodeWebSocketBinary(cbor, self->wsDeflate_), false);
        } else {
            self->queueWireWrite(ws::encodeWebSocketText(json, self->wsDeflate_), false);
        }
    });
}

void TcpClientSession::queueWireWrite(std::vector<uint8_t> bytes, bool closeAfter) {
    if (closed_.load()) return;
    writeQueue_.push_back(PendingWrite{std::move(bytes), closeAfter});
    if (!writeInFlight_) drainWriteQueue();
}

void TcpClientSession::drainWriteQueue() {
    if (writeQueue_.empty()) {
        writeInFlight_ = false;
        if (closeAfterDrain_) doClose();
        return;
    }
    writeInFlight_ = true;
    std::vector<uint8_t> batch = std::move(writeQueue_.front().bytes);
    bool closeNow = writeQueue_.front().closeAfter;
    writeQueue_.pop_front();
    // Coalesce queued writes into a single syscall/TLS record burst.
    while (!closeNow && !writeQueue_.empty()) {
        auto& next = writeQueue_.front();
        batch.insert(batch.end(), next.bytes.begin(), next.bytes.end());
        closeNow = next.closeAfter;
        writeQueue_.pop_front();
    }
    if (closeNow) closeAfterDrain_ = true;

    auto self = shared_from_this();
    stream_->asyncWriteAll(
        std::move(batch),
        asio::bind_executor(strand_, [self](const asio::error_code& ec) {
            if (ec || self->closed_.load()) {
                self->writeInFlight_ = false;
                self->doClose();
                return;
            }
            self->drainWriteQueue();
        })
    );
}

void TcpClientSession::close(std::string_view /*reason*/) {
    auto self = shared_from_this();
    asio::post(strand_, [self]() { self->doClose(); });
}

void TcpClientSession::doClose() {
    if (closed_.exchange(true)) return;
    idleTimer_.cancel();
    preLoginTimer_.cancel();
    writeQueue_.clear();
    stream_->close();
    if (gateAdmitted_.exchange(false) && server_.opts.gate) {
        server_.opts.gate->release(peerAddress_);
    }
    if (coordinatorAttached_.exchange(false)) {
        server_.coordinator.onSessionDisconnected(this);
    }
}

} // namespace morgana::server
