#pragma once

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace morgana::net {

/**
 * Lightweight native WebSocket client (ws:// and wss://) backed by Windows WinHTTP.
 * Thread-safe: reads complete UTF-8 JSON frames on a background thread and queues them
 * for consumption on the main game loop.
 */
class WebSocketClient {
public:
    WebSocketClient() = default;
    ~WebSocketClient();

    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    using LoopbackSendFn = std::function<bool(std::string_view)>;
    using LoopbackPollFn = std::function<void(std::vector<std::string>&)>;

    bool connect(const std::string& host, int port, bool useTls, const std::string& path = "/");
    void attachLoopback(LoopbackSendFn onSend, LoopbackPollFn onPoll);
    void disconnect();

    bool isLoopback() const { return loopback_.load(); }
    bool isConnected() const { return loopback_.load() || connected_.load(); }
    bool isActive() const {
        if (loopback_.load()) return true;
#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__APPLE__)
        return connected_.load() || opening_.load();
#else
        return connected_.load();
#endif
    }
    const std::string& lastError() const { return lastError_; }

    bool sendText(const std::string& text);
    void pollMessages(std::vector<std::string>& out);

private:
    void readerLoop();
    void disconnectPlatform();
    bool sendTextPlatform(const std::string& text);

#if defined(__EMSCRIPTEN__) || defined(__ANDROID__) || defined(__APPLE__)
public:
    void handleAsyncOpen();
    void handleAsyncMessage(const char* data, std::size_t len, bool isText);
    void handleAsyncClose(const char* reason);
    // Legacy Emscripten aliases
    void handleEmOpen() { handleAsyncOpen(); }
    void handleEmMessage(const char* data, std::size_t len, bool isText) { handleAsyncMessage(data, len, isText); }
    void handleEmClose(const char* reason) { handleAsyncClose(reason); }

private:
    int emSocket_ = 0;
    void* nativeHandle_ = nullptr;
    std::atomic<bool> opening_{false};
    std::deque<std::string> pendingOutbox_;
#else
    void* session_ = nullptr;
    void* connection_ = nullptr;
    void* websocket_ = nullptr;
    std::thread readerThread_;
#endif

    std::atomic<bool> connected_{false};
    std::atomic<bool> stopping_{false};
    std::atomic<bool> loopback_{false};
    std::string lastError_;

    std::mutex sendMutex_;
    std::mutex queueMutex_;
    std::deque<std::string> inbox_;
    LoopbackSendFn loopbackSend_;
    LoopbackPollFn loopbackPoll_;
};

} // namespace morgana::net
