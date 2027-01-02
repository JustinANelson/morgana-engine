#include "morgana/server/HttpCodec.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace morgana::server::http {

namespace {

int hexValue(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string trimAscii(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return std::string(s.substr(a, b - a));
}

bool parseSizeT(std::string_view s, size_t& out) noexcept {
    if (s.empty()) return false;
    size_t val = 0;
    const auto* begin = s.data();
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(begin, end, val);
    if (ec != std::errc{} || ptr != end) return false;
    out = val;
    return true;
}

} // namespace

std::optional<std::string> HttpRequest::header(std::string_view lowerName) const {
    auto it = headers.find(std::string(lowerName));
    if (it == headers.end()) return std::nullopt;
    return it->second;
}

HttpResponse HttpResponse::make(
    int status,
    std::string contentType,
    std::vector<uint8_t> body,
    std::map<std::string, std::string> headers
) {
    HttpResponse r;
    r.status = status;
    r.contentType = std::move(contentType);
    r.declaredLength = body.size();
    r.body = std::move(body);
    r.headers = std::move(headers);
    return r;
}

HttpResponse HttpResponse::text(
    int status,
    std::string_view msg,
    std::string contentType,
    std::map<std::string, std::string> headers
) {
    std::vector<uint8_t> body(msg.begin(), msg.end());
    return make(status, std::move(contentType), std::move(body), std::move(headers));
}

std::string httpReasonPhrase(int status) noexcept {
    switch (status) {
        case 101: return "Switching Protocols";
        case 200: return "OK";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 413: return "Payload Too Large";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        default: return "OK";
    }
}

std::string toLowerAscii(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool equalsIgnoreCaseAscii(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string urlDecodeComponent(std::string_view s, bool plusAsSpace) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (plusAsSpace && s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            const int hi = hexValue(s[i + 1]);
            const int lo = hexValue(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
            } else {
                out.push_back(s[i]);
            }
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

std::string stripQueryAndFragment(std::string_view uri) {
    const size_t q = uri.find('?');
    const size_t h = uri.find('#');
    const size_t cut = std::min(q, h);
    return (cut == std::string_view::npos) ? std::string(uri) : std::string(uri.substr(0, cut));
}

std::vector<std::pair<std::string, std::string>> parseQueryParams(std::string_view uri) {
    std::vector<std::pair<std::string, std::string>> out;
    const size_t q = uri.find('?');
    if (q == std::string_view::npos) return out;
    std::string_view raw = uri.substr(q + 1);
    const size_t h = raw.find('#');
    if (h != std::string_view::npos) raw = raw.substr(0, h);
    size_t pos = 0;
    while (pos < raw.size()) {
        const size_t amp = raw.find('&', pos);
        const std::string_view part = (amp == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, amp - pos);
        if (!part.empty()) {
            const size_t eq = part.find('=');
            if (eq == std::string_view::npos) {
                out.emplace_back(urlDecodeComponent(part, true), "");
            } else {
                out.emplace_back(urlDecodeComponent(part.substr(0, eq), true),
                                 urlDecodeComponent(part.substr(eq + 1), true));
            }
        }
        if (amp == std::string_view::npos) break;
        pos = amp + 1;
    }
    return out;
}

HttpParseResult parseHttpRequest(std::string_view buffer, size_t maxBodyBytes) {
    constexpr size_t kMaxHeaderBytes = 64 * 1024;
    const size_t hdrEnd = buffer.find("\r\n\r\n");
    if (hdrEnd == std::string_view::npos) {
        if (buffer.size() > kMaxHeaderBytes) {
            return HttpParseResult{HttpParseStatus::TooLarge, {}, 0, "HTTP headers too large"};
        }
        return HttpParseResult{HttpParseStatus::Incomplete, {}, 0, {}};
    }
    if (hdrEnd > kMaxHeaderBytes) {
        return HttpParseResult{HttpParseStatus::TooLarge, {}, 0, "HTTP headers too large"};
    }

    const std::string_view head = buffer.substr(0, hdrEnd);
    const size_t firstLineEnd = head.find("\r\n");
    const std::string_view requestLine = (firstLineEnd == std::string_view::npos) ? head : head.substr(0, firstLineEnd);
    const size_t sp1 = requestLine.find(' ');
    if (sp1 == std::string_view::npos) {
        return HttpParseResult{HttpParseStatus::BadRequest, {}, 0, "Malformed request line"};
    }
    const size_t sp2 = requestLine.find(' ', sp1 + 1);
    if (sp2 == std::string_view::npos || sp2 <= sp1 + 1) {
        return HttpParseResult{HttpParseStatus::BadRequest, {}, 0, "Malformed request line"};
    }

    HttpRequest req;
    req.method = std::string(requestLine.substr(0, sp1));
    req.uri = std::string(requestLine.substr(sp1 + 1, sp2 - sp1 - 1));

    if (firstLineEnd != std::string_view::npos) {
        size_t pos = firstLineEnd + 2;
        while (pos < head.size()) {
            const size_t nl = head.find("\r\n", pos);
            const std::string_view line = (nl == std::string_view::npos) ? head.substr(pos) : head.substr(pos, nl - pos);
            const size_t colon = line.find(':');
            if (colon == std::string_view::npos) {
                return HttpParseResult{HttpParseStatus::BadRequest, {}, 0, "Malformed header"};
            }
            const std::string key = toLowerAscii(trimAscii(line.substr(0, colon)));
            const std::string val = trimAscii(line.substr(colon + 1));
            auto it = req.headers.find(key);
            if (it == req.headers.end()) {
                req.headers.emplace(key, val);
            } else {
                it->second += ", " + val;
            }
            if (nl == std::string_view::npos) break;
            pos = nl + 2;
        }
    }

    size_t contentLength = 0;
    if (const auto cl = req.header("content-length"); cl.has_value()) {
        if (!parseSizeT(*cl, contentLength)) {
            return HttpParseResult{HttpParseStatus::BadRequest, {}, 0, "Invalid Content-Length"};
        }
        if (contentLength > maxBodyBytes) {
            return HttpParseResult{HttpParseStatus::TooLarge, {}, 0, "Request body too large"};
        }
    }

    const size_t bodyStart = hdrEnd + 4;
    if (buffer.size() - bodyStart < contentLength) {
        return HttpParseResult{HttpParseStatus::Incomplete, {}, 0, {}};
    }
    req.body.assign(buffer.data() + bodyStart, contentLength);
    return HttpParseResult{HttpParseStatus::Complete, std::move(req), bodyStart + contentLength, {}};
}

std::vector<uint8_t> serializeHttpResponse(const HttpResponse& resp, bool closeConnection) {
    const size_t contentLen = resp.headOnly ? resp.declaredLength : resp.body.size();
    std::string head = "HTTP/1.1 " + std::to_string(resp.status) + " " + httpReasonPhrase(resp.status) + "\r\n";
    head += "Content-Type: " + resp.contentType + "\r\n";
    head += "Content-Length: " + std::to_string(contentLen) + "\r\n";
    if (closeConnection) head += "Connection: close\r\n";
    for (const auto& [k, v] : resp.headers) {
        if (equalsIgnoreCaseAscii(k, "Content-Type") ||
            equalsIgnoreCaseAscii(k, "Content-Length") ||
            equalsIgnoreCaseAscii(k, "Connection")) {
            continue;
        }
        head += k + ": " + v + "\r\n";
    }
    head += "\r\n";
    std::vector<uint8_t> out;
    out.reserve(head.size() + (resp.headOnly ? 0 : resp.body.size()));
    out.insert(out.end(), head.begin(), head.end());
    if (!resp.headOnly && !resp.body.empty()) {
        out.insert(out.end(), resp.body.begin(), resp.body.end());
    }
    return out;
}

} // namespace morgana::server::http
