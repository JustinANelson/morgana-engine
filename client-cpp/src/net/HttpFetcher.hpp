#pragma once

#include <memory>
#include <string>

namespace morgana::net {

/** One HTTP GET at a time, without blocking the main loop: WinHTTP on a thread on Windows, fetch in the browser. */
class HttpFetcher {
public:
    /** The state of one request, shared with whatever finishes it, so an abandoned request can outlive us. */
    struct Request;

    void get(const std::string& url);
    /** True once, when the request has finished; [ok] means a 2xx response whose body is in [body]. */
    bool poll(bool& ok, std::string& body);
    bool busy() const { return request_ != nullptr; }
    void cancel() { request_.reset(); }

private:
    std::shared_ptr<Request> request_;
};

} // namespace morgana::net
