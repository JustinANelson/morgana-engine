#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server::http {

struct HttpRequest {
    std::string method;
    std::string uri;
    std::map<std::string, std::string> headers; // lowercase header names
    std::string body;

    std::optional<std::string> header(std::string_view lowerName) const;
};

struct HttpResponse {
    int status = 200;
    std::string contentType = "text/plain; charset=utf-8";
    std::vector<uint8_t> body;
    std::map<std::string, std::string> headers;
    bool headOnly = false;
    size_t declaredLength = 0; // used when headOnly == true (body empty)

    static HttpResponse make(
        int status,
        std::string contentType,
        std::vector<uint8_t> body,
        std::map<std::string, std::string> headers = {}
    );
    static HttpResponse text(
        int status,
        std::string_view msg,
        std::string contentType = "text/plain; charset=utf-8",
        std::map<std::string, std::string> headers = {}
    );
};

enum class HttpParseStatus {
    Incomplete,
    Complete,
    TooLarge,
    BadRequest,
};

struct HttpParseResult {
    HttpParseStatus status = HttpParseStatus::Incomplete;
    HttpRequest request;
    size_t bytesConsumed = 0;
    std::string error;
};

std::string httpReasonPhrase(int status) noexcept;
std::string toLowerAscii(std::string_view s);
bool equalsIgnoreCaseAscii(std::string_view a, std::string_view b) noexcept;
std::string urlDecodeComponent(std::string_view s, bool plusAsSpace = true);
std::vector<std::pair<std::string, std::string>> parseQueryParams(std::string_view uri);
std::string stripQueryAndFragment(std::string_view uri);

HttpParseResult parseHttpRequest(std::string_view buffer, size_t maxBodyBytes);
std::vector<uint8_t> serializeHttpResponse(const HttpResponse& resp, bool closeConnection = true);

} // namespace morgana::server::http
