#include "morgana/server/TlsSocketStream.hpp"
#include "morgana/server/ServerTlsInternal.hpp"

#include <mbedtls/error.h>
#include <mbedtls/ssl.h>

#include <algorithm>
#include <cstring>
#include <iostream>

namespace morgana::server::net {

namespace {
constexpr size_t kIoScratchBytes = 16384;
constexpr size_t kMaxTlsInBuffer = 256 * 1024;
} // namespace

TlsSocketStream::TlsSocketStream(
    asio::ip::tcp::socket socket,
    asio::strand<asio::io_context::executor_type> strand,
    std::shared_ptr<tls::ServerTls> tls,
    StreamTlsMode mode
) : socket_(std::move(socket)),
    strand_(std::move(strand)),
    tls_(std::move(tls)),
    mode_(mode),
    readScratch_(kIoScratchBytes) {
    if (!tls_) mode_ = StreamTlsMode::Plain;
}

TlsSocketStream::~TlsSocketStream() {
    if (ssl_) {
        mbedtls_ssl_free(ssl_.get());
        ssl_.reset();
    }
}

void TlsSocketStream::close() noexcept {
    asio::error_code ec;
    if (socket_.is_open()) {
        socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
        socket_.close(ec);
    }
}

int TlsSocketStream::bioSend(void* ctx, const unsigned char* buf, size_t len) {
    auto* self = static_cast<TlsSocketStream*>(ctx);
    self->tlsOutBuf_.insert(self->tlsOutBuf_.end(), buf, buf + len);
    return static_cast<int>(len);
}

int TlsSocketStream::bioRecv(void* ctx, unsigned char* buf, size_t len) {
    auto* self = static_cast<TlsSocketStream*>(ctx);
    if (self->tlsInBuf_.empty()) return MBEDTLS_ERR_SSL_WANT_READ;
    const size_t n = std::min(len, self->tlsInBuf_.size());
    std::memcpy(buf, self->tlsInBuf_.data(), n);
    self->tlsInBuf_.erase(self->tlsInBuf_.begin(), self->tlsInBuf_.begin() + static_cast<ptrdiff_t>(n));
    return static_cast<int>(n);
}

void TlsSocketStream::initTlsContext() {
    ssl_ = std::make_unique<mbedtls_ssl_context>();
    mbedtls_ssl_init(ssl_.get());
    const int rc = mbedtls_ssl_setup(ssl_.get(), &tls_->impl()->conf);
    if (rc != 0) {
        mbedtls_ssl_free(ssl_.get());
        ssl_.reset();
        return;
    }
    mbedtls_ssl_set_bio(ssl_.get(), this, &TlsSocketStream::bioSend, &TlsSocketStream::bioRecv, nullptr);
    tlsActive_ = true;
}

void TlsSocketStream::asyncStart(DoneCb cb) {
    if (started_) {
        cb({});
        return;
    }
    started_ = true;
    if (mode_ == StreamTlsMode::Plain || !tls_) {
        cb({});
        return;
    }
    if (mode_ == StreamTlsMode::RequiredTls) {
        beginHandshake(std::move(cb));
        return;
    }
    auto self = shared_from_this();
    asio::async_read(
        socket_,
        asio::buffer(&firstByte_, 1),
        asio::bind_executor(strand_, [self, cb = std::move(cb)](const asio::error_code& ec, size_t n) mutable {
            if (ec || n == 0) {
                cb(ec ? ec : asio::error::eof);
                return;
            }
            if (self->firstByte_ == 0x16) {
                self->tlsInBuf_.push_back(self->firstByte_);
                self->beginHandshake(std::move(cb));
            } else {
                self->plainPrefix_.push_back(self->firstByte_);
                self->encrypted_ = false;
                cb({});
            }
        })
    );
}

void TlsSocketStream::beginHandshake(DoneCb cb) {
    initTlsContext();
    if (!tlsActive_) {
        cb(asio::error::operation_aborted);
        return;
    }
    stepHandshake(std::move(cb));
}

void TlsSocketStream::stepHandshake(DoneCb cb) {
    const int rc = mbedtls_ssl_handshake(ssl_.get());
    if (rc == 0) {
        encrypted_ = true;
        auto self = shared_from_this();
        flushTlsOut([self, cb = std::move(cb)](const asio::error_code& ec) mutable {
            cb(ec);
        });
        return;
    }
    if (rc == MBEDTLS_ERR_SSL_WANT_READ) {
        auto self = shared_from_this();
        flushTlsOut([self, cb = std::move(cb)](const asio::error_code& wec) mutable {
            if (wec) { cb(wec); return; }
            self->refillTlsIn([self, cb = std::move(cb)](const asio::error_code& rec) mutable {
                if (rec) { cb(rec); return; }
                self->stepHandshake(std::move(cb));
            });
        });
        return;
    }
    if (rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
        auto self = shared_from_this();
        flushTlsOut([self, cb = std::move(cb)](const asio::error_code& wec) mutable {
            if (wec) { cb(wec); return; }
            self->stepHandshake(std::move(cb));
        });
        return;
    }
    char errBuf[256] = {};
    mbedtls_strerror(rc, errBuf, sizeof(errBuf));
    std::cerr << "[TLS] Handshake failed: " << errBuf << " (" << rc << ")\n";
    auto self = shared_from_this();
    flushTlsOut([self, cb = std::move(cb)](const asio::error_code&) mutable {
        cb(asio::error::connection_reset);
    });
}

void TlsSocketStream::flushTlsOut(DoneCb after) {
    if (flushInFlight_) {
        flushWaiters_.push_back(std::move(after));
        return;
    }
    if (tlsOutBuf_.empty()) {
        after({});
        return;
    }
    flushInFlight_ = true;
    flushWaiters_.push_back(std::move(after));
    auto chunk = std::make_shared<std::vector<uint8_t>>(std::move(tlsOutBuf_));
    tlsOutBuf_.clear();
    auto self = shared_from_this();
    asio::async_write(
        socket_,
        asio::buffer(*chunk),
        asio::bind_executor(strand_, [self, chunk](const asio::error_code& ec, size_t) mutable {
            if (ec) {
                self->flushInFlight_ = false;
                auto waiters = std::move(self->flushWaiters_);
                self->flushWaiters_.clear();
                for (auto& w : waiters) w(ec);
                return;
            }
            if (!self->tlsOutBuf_.empty()) {
                auto next = std::make_shared<std::vector<uint8_t>>(std::move(self->tlsOutBuf_));
                self->tlsOutBuf_.clear();
                self->flushInFlight_ = false;
                auto waiters = std::move(self->flushWaiters_);
                self->flushWaiters_.clear();
                self->tlsOutBuf_ = std::move(*next);
                self->flushTlsOut([waiters = std::move(waiters)](const asio::error_code& nec) mutable {
                    for (auto& w : waiters) w(nec);
                });
                return;
            }
            self->flushInFlight_ = false;
            auto waiters = std::move(self->flushWaiters_);
            self->flushWaiters_.clear();
            for (auto& w : waiters) w({});
        })
    );
}

void TlsSocketStream::refillTlsIn(DoneCb after) {
    if (tlsInBuf_.size() >= kMaxTlsInBuffer) {
        after(asio::error::no_buffer_space);
        return;
    }
    auto self = shared_from_this();
    socket_.async_read_some(
        asio::buffer(readScratch_),
        asio::bind_executor(strand_, [self, after = std::move(after)](const asio::error_code& ec, size_t n) mutable {
            if (ec) { after(ec); return; }
            self->tlsInBuf_.insert(self->tlsInBuf_.end(), self->readScratch_.data(), self->readScratch_.data() + n);
            after({});
        })
    );
}

void TlsSocketStream::asyncReadSome(uint8_t* dst, size_t maxLen, ReadCb cb) {
    if (!tlsActive_) {
        if (!plainPrefix_.empty()) {
            const size_t n = std::min(maxLen, plainPrefix_.size());
            std::memcpy(dst, plainPrefix_.data(), n);
            plainPrefix_.erase(plainPrefix_.begin(), plainPrefix_.begin() + static_cast<ptrdiff_t>(n));
            cb({}, n);
            return;
        }
        socket_.async_read_some(asio::buffer(dst, maxLen), asio::bind_executor(strand_, std::move(cb)));
        return;
    }
    doTlsRead(dst, maxLen, std::move(cb));
}

void TlsSocketStream::doTlsRead(uint8_t* dst, size_t maxLen, ReadCb cb) {
    const int rc = mbedtls_ssl_read(ssl_.get(), dst, maxLen);
    if (rc > 0) {
        auto self = shared_from_this();
        if (!tlsOutBuf_.empty()) {
            flushTlsOut([self, rc, cb = std::move(cb)](const asio::error_code& wec) mutable {
                if (wec) cb(wec, 0);
                else cb({}, static_cast<size_t>(rc));
            });
            return;
        }
        cb({}, static_cast<size_t>(rc));
        return;
    }
    if (rc == 0 || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
        cb(asio::error::eof, 0);
        return;
    }
    if (rc == MBEDTLS_ERR_SSL_WANT_READ) {
        auto self = shared_from_this();
        flushTlsOut([self, dst, maxLen, cb = std::move(cb)](const asio::error_code& wec) mutable {
            if (wec) { cb(wec, 0); return; }
            self->refillTlsIn([self, dst, maxLen, cb = std::move(cb)](const asio::error_code& rec) mutable {
                if (rec) { cb(rec, 0); return; }
                self->doTlsRead(dst, maxLen, std::move(cb));
            });
        });
        return;
    }
    if (rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
        auto self = shared_from_this();
        flushTlsOut([self, dst, maxLen, cb = std::move(cb)](const asio::error_code& wec) mutable {
            if (wec) { cb(wec, 0); return; }
            self->doTlsRead(dst, maxLen, std::move(cb));
        });
        return;
    }
    cb(asio::error::connection_reset, 0);
}

void TlsSocketStream::asyncWriteAll(std::vector<uint8_t> data, DoneCb cb) {
    auto buf = std::make_shared<std::vector<uint8_t>>(std::move(data));
    if (!tlsActive_) {
        auto self = shared_from_this();
        asio::async_write(socket_, asio::buffer(*buf),
                          asio::bind_executor(strand_, [self, buf, cb = std::move(cb)](const asio::error_code& ec, size_t) mutable {
                              cb(ec);
                          }));
        return;
    }
    doTlsWriteStep(std::move(buf), 0, std::move(cb));
}

void TlsSocketStream::doTlsWriteStep(std::shared_ptr<std::vector<uint8_t>> data, size_t offset, DoneCb cb) {
    while (offset < data->size()) {
        const int rc = mbedtls_ssl_write(ssl_.get(), data->data() + offset, data->size() - offset);
        if (rc > 0) {
            offset += static_cast<size_t>(rc);
            continue;
        }
        if (rc == MBEDTLS_ERR_SSL_WANT_WRITE) {
            auto self = shared_from_this();
            flushTlsOut([self, data, offset, cb = std::move(cb)](const asio::error_code& wec) mutable {
                if (wec) { cb(wec); return; }
                self->doTlsWriteStep(std::move(data), offset, std::move(cb));
            });
            return;
        }
        if (rc == MBEDTLS_ERR_SSL_WANT_READ) {
            auto self = shared_from_this();
            flushTlsOut([self, data, offset, cb = std::move(cb)](const asio::error_code& wec) mutable {
                if (wec) { cb(wec); return; }
                self->refillTlsIn([self, data, offset, cb = std::move(cb)](const asio::error_code& rec) mutable {
                    if (rec) { cb(rec); return; }
                    self->doTlsWriteStep(std::move(data), offset, std::move(cb));
                });
            });
            return;
        }
        cb(asio::error::connection_reset);
        return;
    }
    flushTlsOut(std::move(cb));
}

} // namespace morgana::server::net
