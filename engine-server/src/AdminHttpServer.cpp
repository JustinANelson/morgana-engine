#include "morgana/server/AdminHttpServer.hpp"
#include "morgana/server/HttpCodec.hpp"

#include <asio.hpp>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace morgana::server::admin {

struct AdminHttpServer::Impl {
    AdminApi& api;
    std::string bindAddress;
    int requestedPort;
    std::atomic<int> actualPort{0};

    asio::io_context io;
    asio::ip::tcp::acceptor acceptor;
    std::thread ioThread;

    std::mutex queueMu;
    std::condition_variable queueCv;
    std::deque<std::function<void()>> jobs;
    bool stopping = false;
    std::vector<std::thread> workers;
    std::atomic<bool> started{false};
    std::atomic<bool> closed{false};

    Impl(AdminApi& a, std::string addr, int p)
        : api(a), bindAddress(std::move(addr)), requestedPort(p), actualPort(p), acceptor(io) {}

    void enqueue(std::function<void()> fn) {
        {
            std::lock_guard<std::mutex> lock(queueMu);
            if (stopping) return;
            jobs.push_back(std::move(fn));
        }
        queueCv.notify_one();
    }

    void workerLoop() {
        while (true) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lock(queueMu);
                queueCv.wait(lock, [this]() { return stopping || !jobs.empty(); });
                if (stopping && jobs.empty()) return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }
            if (job) job();
        }
    }

    void acceptNext() {
        acceptor.async_accept([this](const asio::error_code& ec, asio::ip::tcp::socket sock) {
            if (ec) {
                if (!closed.load()) acceptNext();
                return;
            }
            startConn(std::move(sock));
            acceptNext();
        });
    }

    struct Conn : std::enable_shared_from_this<Conn> {
        Impl* parent;
        asio::ip::tcp::socket socket;
        asio::steady_timer timer;
        std::string buffer;
        std::string remote = "unknown";
        std::vector<char> scratch;
        bool finished = false;

        Conn(Impl* p, asio::ip::tcp::socket s)
            : parent(p), socket(std::move(s)), timer(parent->io), scratch(16384) {
            asio::error_code ec;
            const auto ep = socket.remote_endpoint(ec);
            if (!ec) remote = ep.address().to_string();
        }

        void start() {
            timer.expires_after(std::chrono::seconds(kReadTimeoutSeconds));
            auto self = shared_from_this();
            timer.async_wait([self](const asio::error_code& ec) {
                if (!ec && !self->finished) {
                    self->finished = true;
                    asio::error_code ce;
                    self->socket.close(ce);
                }
            });
            readMore();
        }

        void readMore() {
            auto self = shared_from_this();
            socket.async_read_some(asio::buffer(scratch), [self](const asio::error_code& ec, size_t n) {
                if (self->finished) return;
                if (ec) {
                    self->finishClose();
                    return;
                }
                self->buffer.append(self->scratch.data(), n);
                const size_t maxBody = AdminApi::kMaxContentBody + 2048;
                auto parsed = http::parseHttpRequest(self->buffer, maxBody);
                if (parsed.status == http::HttpParseStatus::Incomplete) {
                    self->readMore();
                    return;
                }
                self->timer.cancel();
                if (parsed.status == http::HttpParseStatus::TooLarge) {
                    self->sendBytes(http::serializeHttpResponse(
                        http::HttpResponse::text(413, "{\"error\":\"Request too large\"}", "application/json; charset=utf-8")
                    ));
                    return;
                }
                if (parsed.status == http::HttpParseStatus::BadRequest) {
                    self->sendBytes(http::serializeHttpResponse(
                        http::HttpResponse::text(400, "{\"error\":\"Bad request\"}", "application/json; charset=utf-8")
                    ));
                    return;
                }
                auto req = std::move(parsed.request);
                self->parent->enqueue([self, req = std::move(req)]() mutable {
                    AdminResponse resp;
                    try {
                        resp = self->parent->api.handle(
                            req.method, req.uri, req.body, req.header("authorization"), self->remote
                        );
                    } catch (...) {
                        const std::string err = "{\"error\":\"Internal error\"}";
                        resp = AdminResponse{500, "application/json; charset=utf-8",
                                             std::vector<uint8_t>(err.begin(), err.end()), {}};
                    }
                    http::HttpResponse hr = http::HttpResponse::make(
                        resp.status, std::move(resp.contentType), std::move(resp.body), std::move(resp.headers)
                    );
                    auto wire = http::serializeHttpResponse(hr, true);
                    asio::post(self->parent->io, [self, wire = std::move(wire)]() mutable {
                        self->sendBytes(std::move(wire));
                    });
                });
            });
        }

        void sendBytes(std::vector<uint8_t> wire) {
            if (finished) return;
            finished = true;
            auto buf = std::make_shared<std::vector<uint8_t>>(std::move(wire));
            auto self = shared_from_this();
            asio::async_write(socket, asio::buffer(*buf), [self, buf](const asio::error_code&, size_t) {
                asio::error_code ce;
                self->socket.shutdown(asio::ip::tcp::socket::shutdown_both, ce);
                self->socket.close(ce);
            });
        }

        void finishClose() {
            if (finished) return;
            finished = true;
            timer.cancel();
            asio::error_code ce;
            socket.close(ce);
        }
    };

    void startConn(asio::ip::tcp::socket sock) {
        std::make_shared<Conn>(this, std::move(sock))->start();
    }
};

AdminHttpServer::AdminHttpServer(AdminApi& api, std::string bindAddress, int port)
    : impl_(std::make_unique<Impl>(api, std::move(bindAddress), port)) {}

AdminHttpServer::~AdminHttpServer() {
    close();
}

void AdminHttpServer::start() {
    if (impl_->started.exchange(true)) return;
    asio::error_code ec;
    const auto addr = asio::ip::make_address(impl_->bindAddress, ec);
    if (ec) {
        throw BindFailedException("Invalid admin bind address '" + impl_->bindAddress + "': " + ec.message());
    }
    const asio::ip::tcp::endpoint ep(addr, static_cast<unsigned short>(impl_->requestedPort));
    impl_->acceptor.open(ep.protocol(), ec);
    if (ec) throw BindFailedException("Failed opening admin socket: " + ec.message());
    impl_->acceptor.set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
    impl_->acceptor.bind(ep, ec);
    if (ec) {
        throw BindFailedException("Cannot bind admin panel on " + impl_->bindAddress + ":" +
                                  std::to_string(impl_->requestedPort) + ": " + ec.message());
    }
    impl_->acceptor.listen(asio::socket_base::max_listen_connections, ec);
    if (ec) throw BindFailedException("Failed listening on admin socket: " + ec.message());
    impl_->actualPort.store(impl_->acceptor.local_endpoint().port());

    for (size_t i = 0; i < kWorkerThreads; ++i) {
        impl_->workers.emplace_back([this]() { impl_->workerLoop(); });
    }
    impl_->acceptNext();
    impl_->ioThread = std::thread([this]() { impl_->io.run(); });
}

void AdminHttpServer::close() {
    if (impl_->closed.exchange(true)) return;
    asio::error_code ec;
    impl_->acceptor.close(ec);
    impl_->io.stop();
    if (impl_->ioThread.joinable()) impl_->ioThread.join();
    {
        std::lock_guard<std::mutex> lock(impl_->queueMu);
        impl_->stopping = true;
    }
    impl_->queueCv.notify_all();
    for (auto& w : impl_->workers) {
        if (w.joinable()) w.join();
    }
    impl_->workers.clear();
}

int AdminHttpServer::boundPort() const noexcept {
    return impl_->actualPort.load();
}

} // namespace morgana::server::admin
