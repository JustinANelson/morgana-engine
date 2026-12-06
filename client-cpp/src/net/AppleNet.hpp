#pragma once

#include <cstddef>
#include <functional>
#include <string>

namespace morgana::net {

class WebSocketClient;

void* appleWsConnect(const std::string& url, WebSocketClient* owner);
void appleWsSendText(void* handle, const std::string& text);
void appleWsClose(void* handle);

void appleHttpGet(const std::string& url, std::size_t maxBytes, std::function<void(bool ok, std::string body)> done);

} // namespace morgana::net
