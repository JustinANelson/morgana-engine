#pragma once

#include "morgana/server/AdminApi.hpp"

#include <memory>
#include <stdexcept>
#include <string>

namespace morgana::server::admin {

class BindFailedException : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Exact port of server-app/.../admin/AdminHttpServer.kt using Standalone Asio.
// Runs AdminApi calls on a dedicated 2-thread worker pool so world-lock waits never stall I/O.
class AdminHttpServer {
public:
    static constexpr int kReadTimeoutSeconds = 30;
    static constexpr size_t kWorkerThreads = 2;

    AdminHttpServer(AdminApi& api, std::string bindAddress, int port);
    ~AdminHttpServer();

    AdminHttpServer(const AdminHttpServer&) = delete;
    AdminHttpServer& operator=(const AdminHttpServer&) = delete;

    void start();
    void close();
    int boundPort() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace morgana::server::admin
