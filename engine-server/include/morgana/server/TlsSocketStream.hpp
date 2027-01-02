#pragma once

#include "morgana/server/ServerTls.hpp"

#include <asio.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct mbedtls_ssl_context;

namespace morgana::server::net {

enum class StreamTlsMode {
    Plain,
    RequiredTls,
    OptionalTls,
};

// Async TCP stream supporting plain text, required TLS 1.3/1.2, and optional TLS
// (peeks first byte == 0x16 ClientHello) via Mbed TLS memory-BIOs.
// All methods MUST be invoked on the stream's strand/io_context thread.
class TlsSocketStream : public std::enable_shared_from_this<TlsSocketStream> {
public:
    using DoneCb = std::function<void(const asio::error_code&)>;
    using ReadCb = std::function<void(const asio::error_code&, size_t)>;

    TlsSocketStream(
        asio::ip::tcp::socket socket,
        asio::strand<asio::io_context::executor_type> strand,
        std::shared_ptr<tls::ServerTls> tls,
        StreamTlsMode mode
    );
    ~TlsSocketStream();

    TlsSocketStream(const TlsSocketStream&) = delete;
    TlsSocketStream& operator=(const TlsSocketStream&) = delete;

    asio::ip::tcp::socket& socket() noexcept { return socket_; }
    const asio::ip::tcp::socket& socket() const noexcept { return socket_; }
    bool isEncrypted() const noexcept { return encrypted_; }
    bool isOpen() const noexcept { return socket_.is_open(); }
    void close() noexcept;

    void asyncStart(DoneCb cb);
    void asyncReadSome(uint8_t* dst, size_t maxLen, ReadCb cb);
    void asyncWriteAll(std::vector<uint8_t> data, DoneCb cb);

private:
    void initTlsContext();
    void beginHandshake(DoneCb cb);
    void stepHandshake(DoneCb cb);
    void flushTlsOut(DoneCb after);
    void refillTlsIn(DoneCb after);
    void doTlsRead(uint8_t* dst, size_t maxLen, ReadCb cb);
    void doTlsWriteStep(std::shared_ptr<std::vector<uint8_t>> data, size_t offset, DoneCb cb);

    static int bioSend(void* ctx, const unsigned char* buf, size_t len);
    static int bioRecv(void* ctx, unsigned char* buf, size_t len);

    asio::ip::tcp::socket socket_;
    asio::strand<asio::io_context::executor_type> strand_;
    std::shared_ptr<tls::ServerTls> tls_;
    StreamTlsMode mode_;
    bool encrypted_ = false;
    bool tlsActive_ = false;
    bool started_ = false;

    std::unique_ptr<mbedtls_ssl_context> ssl_;
    std::vector<uint8_t> tlsInBuf_;
    std::vector<uint8_t> tlsOutBuf_;
    bool flushInFlight_ = false;
    std::vector<DoneCb> flushWaiters_;
    std::vector<uint8_t> plainPrefix_;
    uint8_t firstByte_ = 0;
    std::vector<uint8_t> readScratch_;
};

} // namespace morgana::server::net
