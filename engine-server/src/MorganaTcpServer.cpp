#include "morgana/server/MorganaTcpServerInternal.hpp"
#include "morgana/protocol/ServerIdentity.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <set>
#include <stdexcept>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#ifdef OPTIONAL
#undef OPTIONAL
#endif
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <unistd.h>
#endif

namespace morgana::server {

namespace {

std::string trimEnv(const char* name) {
    const char* raw = std::getenv(name);
    if (!raw) return {};
    std::string s(raw);
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool isTailscaleIpv4(std::string_view ip) {
    int parts[4] = {};
    int idx = 0;
    int cur = 0;
    bool hasDigit = false;
    for (char c : ip) {
        if (c >= '0' && c <= '9') {
            cur = cur * 10 + (c - '0');
            if (cur > 255) return false;
            hasDigit = true;
        } else if (c == '.') {
            if (!hasDigit || idx >= 3) return false;
            parts[idx++] = cur;
            cur = 0;
            hasDigit = false;
        } else {
            return false;
        }
    }
    if (!hasDigit || idx != 3) return false;
    parts[3] = cur;
    return parts[0] == 100 && parts[1] >= 64 && parts[1] <= 127;
}

std::string formatSessionId(uint64_t seq) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(8, '0');
    for (int i = 7; i >= 0; --i) {
        out[static_cast<size_t>(i)] = kHex[seq & 0xFU];
        seq >>= 4;
    }
    return out;
}

} // namespace

bool RawFloodGuard::allow(int64_t nowNanos) noexcept {
    if (nowNanos - windowStartNanos_ >= 1'000'000'000LL) {
        windowStartNanos_ = nowNanos;
        count_ = 0;
    }
    return ++count_ <= kMaxPerSecond;
}

MorganaTcpServer::Impl::Impl(MorganaWorldCoordinator& c, Options o)
    : coordinator(c),
      opts(std::move(o)),
      assetHandler([&c]() { return c.gameAssets(); }),
      webClientHandler(opts.webClientDir, opts.wikiSource),
      tcpAcceptor(io),
      wsAcceptor(io) {}

void MorganaTcpServer::Impl::bindAcceptor(asio::ip::tcp::acceptor& acceptor, int port, int& outPort) {
    const std::string bindHost = trimEnv(kBindHostEnv);
    asio::error_code ec;
    const auto p = static_cast<unsigned short>(port);

    if (!bindHost.empty()) {
        const auto addr = asio::ip::make_address(bindHost, ec);
        if (ec) {
            throw std::runtime_error("Invalid " + std::string(kBindHostEnv) + " '" + bindHost + "': " + ec.message());
        }
        const asio::ip::tcp::endpoint ep(addr, p);
        acceptor.open(ep.protocol(), ec);
        if (ec) throw std::runtime_error("Socket open failed: " + ec.message());
        acceptor.set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
        acceptor.bind(ep, ec);
        if (ec) throw std::runtime_error("Bind failed on " + bindHost + ":" + std::to_string(port) + ": " + ec.message());
    } else {
        // Prefer dual-stack IPv6 so both 127.0.0.1 and ::1 work, falling back to IPv4 if disabled.
        asio::ip::tcp::endpoint v6ep(asio::ip::tcp::v6(), p);
        acceptor.open(v6ep.protocol(), ec);
        bool bound = false;
        if (!ec) {
            acceptor.set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
            acceptor.set_option(asio::ip::v6_only(false), ec);
            acceptor.bind(v6ep, ec);
            if (!ec) bound = true;
            else acceptor.close(ec);
        }
        if (!bound) {
            const asio::ip::tcp::endpoint v4ep(asio::ip::tcp::v4(), p);
            acceptor.open(v4ep.protocol(), ec);
            if (ec) throw std::runtime_error("Socket open failed: " + ec.message());
            acceptor.set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
            acceptor.bind(v4ep, ec);
            if (ec) throw std::runtime_error("Bind failed on port " + std::to_string(port) + ": " + ec.message());
        }
    }
    acceptor.listen(asio::socket_base::max_listen_connections, ec);
    if (ec) throw std::runtime_error("Listen failed on port " + std::to_string(port) + ": " + ec.message());
    outPort = acceptor.local_endpoint().port();
}

void MorganaTcpServer::Impl::acceptNext(asio::ip::tcp::acceptor& acceptor, bool webSocket) {
    acceptor.async_accept([this, &acceptor, webSocket](const asio::error_code& ec, asio::ip::tcp::socket sock) {
        if (ec) {
            if (!stopping.load()) acceptNext(acceptor, webSocket);
            return;
        }
        asio::error_code optEc;
        sock.set_option(asio::ip::tcp::no_delay(true), optEc);
        sock.set_option(asio::socket_base::keep_alive(true), optEc);
        startSession(std::move(sock), webSocket);
        acceptNext(acceptor, webSocket);
    });
}

void MorganaTcpServer::Impl::startSession(asio::ip::tcp::socket sock, bool webSocket) {
    asio::error_code ec;
    const auto ep = sock.remote_endpoint(ec);
    const std::string peer = ec ? "unknown" : ep.address().to_string();
    const bool loopback = !ec && ConnectionGate::isLoopback(peer);

    bool admitted = false;
    if (webSocket && opts.gate) {
        // Only refuse banned peers before HTTP; full admission runs at WebSocket upgrade.
        if (opts.gate->isBanned(peer)) {
            sock.close(ec);
            return;
        }
    } else if (opts.gate) {
        if (opts.gate->admit(peer) != GateVerdict::ALLOW) {
            sock.close(ec);
            return;
        }
        admitted = true;
    }

    net::StreamTlsMode tlsMode = net::StreamTlsMode::Plain;
    if (opts.tls) {
        switch (opts.tls->mode()) {
            case persistence::TlsMode::REQUIRED: tlsMode = net::StreamTlsMode::RequiredTls; break;
            case persistence::TlsMode::OPTIONAL: tlsMode = net::StreamTlsMode::OptionalTls; break;
            case persistence::TlsMode::REMOTE:
                tlsMode = loopback ? net::StreamTlsMode::OptionalTls : net::StreamTlsMode::RequiredTls;
                break;
            case persistence::TlsMode::OFF:
                tlsMode = net::StreamTlsMode::Plain;
                break;
        }
    }

    const std::string sid = formatSessionId(nextSessionSeq.fetch_add(1));
    auto sess = std::make_shared<TcpClientSession>(
        *this, std::move(sock), webSocket, sid, peer, loopback, tlsMode, admitted
    );
    sess->start();
}

void MorganaTcpServer::Impl::runTickLoop() {
    const int rateHz = std::max(1, coordinator.tickRateHz());
    const int deltaMs = coordinator.tickDeltaMs();
    const auto period = std::chrono::nanoseconds(1'000'000'000LL / rateHz);
    auto next = std::chrono::steady_clock::now() + period;

    while (!stopping.load()) {
        std::this_thread::sleep_until(next);
        if (stopping.load()) break;
        try {
            coordinator.stepServerTick(deltaMs);
        } catch (const std::exception& e) {
            std::cerr << "[TickLoop] Error in " << rateHz << " TPS tick: " << e.what() << "\n";
        } catch (...) {
            std::cerr << "[TickLoop] Unknown error in " << rateHz << " TPS tick\n";
        }
        next += period;
        const auto now = std::chrono::steady_clock::now();
        if (next + period < now) {
            next = now + period;
        }
    }
}

MorganaTcpServer::MorganaTcpServer(MorganaWorldCoordinator& coordinator)
    : MorganaTcpServer(coordinator, Options{}) {}

MorganaTcpServer::MorganaTcpServer(MorganaWorldCoordinator& coordinator, Options options)
    : impl_(std::make_unique<Impl>(coordinator, std::move(options))) {}

MorganaTcpServer::~MorganaTcpServer() {
    close();
}

void MorganaTcpServer::start() {
    if (impl_->started.exchange(true)) return;
    int tcpPort = 0;
    impl_->bindAcceptor(impl_->tcpAcceptor, impl_->opts.port, tcpPort);
    impl_->actualPort.store(tcpPort);

    if (impl_->opts.webSocketPort.has_value()) {
        int wsPort = 0;
        impl_->bindAcceptor(impl_->wsAcceptor, *impl_->opts.webSocketPort, wsPort);
        impl_->actualWsPort.store(wsPort);
        impl_->hasWsPort.store(true);
    }

    impl_->acceptNext(impl_->tcpAcceptor, false);
    if (impl_->hasWsPort.load()) {
        impl_->acceptNext(impl_->wsAcceptor, true);
    }

    const size_t ioCount = std::max<size_t>(2, std::min<size_t>(4, std::thread::hardware_concurrency()));
    for (size_t i = 0; i < ioCount; ++i) {
        impl_->ioThreads.emplace_back([this]() { impl_->io.run(); });
    }
    impl_->tickThread = std::thread([this]() { impl_->runTickLoop(); });
}

void MorganaTcpServer::close() {
    if (!impl_->started.load()) return;
    if (impl_->stopping.exchange(true)) return;
    if (impl_->tickThread.joinable()) impl_->tickThread.join();
    asio::error_code ec;
    if (impl_->tcpAcceptor.is_open()) impl_->tcpAcceptor.close(ec);
    if (impl_->wsAcceptor.is_open()) impl_->wsAcceptor.close(ec);
    impl_->io.stop();
    for (auto& t : impl_->ioThreads) {
        if (t.joinable()) t.join();
    }
    impl_->ioThreads.clear();
}

int MorganaTcpServer::boundPort() const noexcept {
    return impl_->actualPort.load();
}

std::optional<int> MorganaTcpServer::boundWebSocketPort() const noexcept {
    return impl_->hasWsPort.load() ? std::optional<int>(impl_->actualWsPort.load()) : std::nullopt;
}

ConnectionGate* MorganaTcpServer::gate() const noexcept {
    return impl_->opts.gate;
}

std::shared_ptr<tls::ServerTls> MorganaTcpServer::tls() const noexcept {
    return impl_->opts.tls;
}

std::vector<std::pair<std::string, std::string>> MorganaTcpServer::browserAddresses() {
    const std::string hostEnv = trimEnv(kBindHostEnv);
    if (!hostEnv.empty()) {
        return {{hostEnv, ""}};
    }
    std::set<std::string> found;
#ifdef _WIN32
    WSADATA wsa{};
    const bool wsaOk = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    char host[256] = {};
    if (::gethostname(host, sizeof(host)) == 0) {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        addrinfo* res = nullptr;
        if (::getaddrinfo(host, nullptr, &hints, &res) == 0) {
            for (auto* p = res; p != nullptr; p = p->ai_next) {
                char ip[INET_ADDRSTRLEN] = {};
                const auto* sin = reinterpret_cast<const sockaddr_in*>(p->ai_addr);
                if (::inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) {
                    const std::string s(ip);
                    if (s != "127.0.0.1" && s.rfind("127.", 0) != 0) found.insert(s);
                }
            }
            ::freeaddrinfo(res);
        }
    }
    if (wsaOk) WSACleanup();
#else
    ifaddrs* list = nullptr;
    if (::getifaddrs(&list) == 0) {
        for (auto* ifa = list; ifa != nullptr; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) continue;
            char ip[INET_ADDRSTRLEN] = {};
            const auto* sin = reinterpret_cast<const sockaddr_in*>(ifa->ifa_addr);
            if (::inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) {
                found.insert(std::string(ip));
            }
        }
        ::freeifaddrs(list);
    }
#endif
    std::vector<std::string> sorted(found.begin(), found.end());
    std::stable_sort(sorted.begin(), sorted.end(), [](const std::string& a, const std::string& b) {
        return isTailscaleIpv4(a) && !isTailscaleIpv4(b);
    });
    std::vector<std::pair<std::string, std::string>> out;
    out.emplace_back("localhost", "  (this computer)");
    for (const auto& ip : sorted) {
        out.emplace_back(ip, isTailscaleIpv4(ip)
            ? "  (Tailscale: use this, or this machine's MagicDNS name, from your phone)"
            : "");
    }
    return out;
}

} // namespace morgana::server
