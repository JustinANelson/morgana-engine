#include "net/WebSocketClient.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten/websocket.h>
#elif defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <jni.h>
#elif defined(__APPLE__)
#include "net/AppleNet.hpp"
#elif defined(MORGANA_USE_IXWEBSOCKET)
#include <ixwebsocket/IXWebSocket.h>
#include <ixwebsocket/IXNetSystem.h>
#endif

#include <vector>

namespace morgana::net {

WebSocketClient::~WebSocketClient() {
    disconnect();
}

#ifdef _WIN32

static std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

bool WebSocketClient::connect(const std::string& host, int port, bool useTls, const std::string& path) {
    disconnect();
    stopping_.store(false);
    lastError_.clear();

    HINTERNET hSession = WinHttpOpen(L"MorganaRealmsClientpp/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
    if (!hSession) {
        lastError_ = "WinHttpOpen failed";
        return false;
    }

    const std::wstring wHost = toWide(host);
    HINTERNET hConnect = WinHttpConnect(hSession, wHost.c_str(), static_cast<INTERNET_PORT>(port), 0);
    if (!hConnect) {
        lastError_ = "WinHttpConnect failed";
        WinHttpCloseHandle(hSession);
        return false;
    }

    const std::wstring wPath = toWide(path.empty() ? "/" : path);
    const DWORD flags = useTls ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", wPath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hRequest) {
        lastError_ = "WinHttpOpenRequest failed";
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    if (!WinHttpSetOption(hRequest, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) {
        lastError_ = "WinHttpSetOption(UPGRADE_TO_WEB_SOCKET) failed";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(hRequest, nullptr)) {
        lastError_ = "WebSocket handshake failed";
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    HINTERNET hWebSocket = WinHttpWebSocketCompleteUpgrade(hRequest, 0);
    WinHttpCloseHandle(hRequest);
    if (!hWebSocket) {
        lastError_ = "WinHttpWebSocketCompleteUpgrade failed";
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return false;
    }

    session_ = hSession;
    connection_ = hConnect;
    websocket_ = hWebSocket;
    connected_.store(true);
    readerThread_ = std::thread(&WebSocketClient::readerLoop, this);
    return true;
}

void WebSocketClient::disconnectPlatform() {
    stopping_.store(true);
    connected_.store(false);

    if (websocket_) {
        WinHttpWebSocketClose(static_cast<HINTERNET>(websocket_), WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        WinHttpCloseHandle(static_cast<HINTERNET>(websocket_));
        websocket_ = nullptr;
    }
    if (connection_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(connection_));
        connection_ = nullptr;
    }
    if (session_) {
        WinHttpCloseHandle(static_cast<HINTERNET>(session_));
        session_ = nullptr;
    }
    if (readerThread_.joinable()) {
        readerThread_.join();
    }
}

bool WebSocketClient::sendTextPlatform(const std::string& text) {
    if (!connected_.load() || !websocket_) return false;
    std::lock_guard<std::mutex> lock(sendMutex_);
    const DWORD err = WinHttpWebSocketSend(
        static_cast<HINTERNET>(websocket_),
        WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
        const_cast<char*>(text.data()),
        static_cast<DWORD>(text.size())
    );
    if (err != NO_ERROR) {
        connected_.store(false);
        return false;
    }
    return true;
}

void WebSocketClient::readerLoop() {
    std::vector<char> chunk(16384);
    std::string accum;
    while (!stopping_.load() && connected_.load()) {
        DWORD bytesRead = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE bufType = WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE;
        const DWORD err = WinHttpWebSocketReceive(
            static_cast<HINTERNET>(websocket_),
            chunk.data(),
            static_cast<DWORD>(chunk.size()),
            &bytesRead,
            &bufType
        );
        if (err != NO_ERROR) {
            connected_.store(false);
            break;
        }
        if (bufType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            connected_.store(false);
            break;
        }
        if (bytesRead > 0) {
            accum.append(chunk.data(), bytesRead);
        }
        if (bufType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE || bufType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
            std::lock_guard<std::mutex> lock(queueMutex_);
            inbox_.push_back(std::move(accum));
            accum.clear();
        }
    }
}

#elif defined(__EMSCRIPTEN__)

namespace {

EM_BOOL onEmOpen(int /*eventType*/, const EmscriptenWebSocketOpenEvent* /*e*/, void* userData) {
    if (auto* self = static_cast<WebSocketClient*>(userData)) {
        self->handleEmOpen();
    }
    return EM_TRUE;
}

EM_BOOL onEmMessage(int /*eventType*/, const EmscriptenWebSocketMessageEvent* e, void* userData) {
    if (auto* self = static_cast<WebSocketClient*>(userData); self && e) {
        self->handleEmMessage(reinterpret_cast<const char*>(e->data), static_cast<std::size_t>(e->numBytes), e->isText != 0);
    }
    return EM_TRUE;
}

EM_BOOL onEmError(int /*eventType*/, const EmscriptenWebSocketErrorEvent* /*e*/, void* userData) {
    if (auto* self = static_cast<WebSocketClient*>(userData)) {
        self->handleEmClose("WebSocket error");
    }
    return EM_TRUE;
}

EM_BOOL onEmClose(int /*eventType*/, const EmscriptenWebSocketCloseEvent* /*e*/, void* userData) {
    if (auto* self = static_cast<WebSocketClient*>(userData)) {
        self->handleEmClose("WebSocket closed");
    }
    return EM_TRUE;
}

} // namespace

void WebSocketClient::handleAsyncOpen() {
    opening_.store(false);
    connected_.store(true);
    std::lock_guard<std::mutex> lock(sendMutex_);
    while (!pendingOutbox_.empty() && emSocket_ > 0) {
        const std::string& msg = pendingOutbox_.front();
        emscripten_websocket_send_utf8_text(emSocket_, msg.c_str());
        pendingOutbox_.pop_front();
    }
}

void WebSocketClient::handleAsyncMessage(const char* data, std::size_t len, bool isText) {
    if (!data || len == 0) return;
    if (isText && data[len - 1] == '\0') --len;
    if (len == 0) return;
    std::lock_guard<std::mutex> lock(queueMutex_);
    inbox_.emplace_back(data, len);
}

void WebSocketClient::handleAsyncClose(const char* reason) {
    opening_.store(false);
    connected_.store(false);
    if (reason && lastError_.empty()) {
        lastError_ = reason;
    }
}

bool WebSocketClient::connect(const std::string& host, int port, bool useTls, const std::string& path) {
    disconnect();
    stopping_.store(false);
    lastError_.clear();

    if (!emscripten_websocket_is_supported()) {
        lastError_ = "Browser WebSockets are not supported";
        return false;
    }

    const std::string p = path.empty() ? "/" : path;
    const std::string url = std::string(useTls ? "wss://" : "ws://") + host + ":" + std::to_string(port) + p;

    EmscriptenWebSocketCreateAttributes attrs;
    emscripten_websocket_init_create_attributes(&attrs);
    attrs.url = url.c_str();
    attrs.protocols = nullptr;
    attrs.createOnMainThread = EM_TRUE;

    EMSCRIPTEN_WEBSOCKET_T sock = emscripten_websocket_new(&attrs);
    if (sock <= 0) {
        lastError_ = "emscripten_websocket_new failed";
        return false;
    }

    emSocket_ = static_cast<int>(sock);
    opening_.store(true);
    connected_.store(false);

    emscripten_websocket_set_onopen_callback(sock, this, onEmOpen);
    emscripten_websocket_set_onmessage_callback(sock, this, onEmMessage);
    emscripten_websocket_set_onerror_callback(sock, this, onEmError);
    emscripten_websocket_set_onclose_callback(sock, this, onEmClose);
    return true;
}

void WebSocketClient::disconnectPlatform() {
    stopping_.store(true);
    opening_.store(false);
    connected_.store(false);
    {
        std::lock_guard<std::mutex> lock(sendMutex_);
        pendingOutbox_.clear();
    }
    if (emSocket_ > 0) {
        emscripten_websocket_close(static_cast<EMSCRIPTEN_WEBSOCKET_T>(emSocket_), 1000, "disconnect");
        emscripten_websocket_delete(static_cast<EMSCRIPTEN_WEBSOCKET_T>(emSocket_));
        emSocket_ = 0;
    }
}

bool WebSocketClient::sendTextPlatform(const std::string& text) {
    if (emSocket_ <= 0) return false;
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (connected_.load()) {
        const EMSCRIPTEN_RESULT res = emscripten_websocket_send_utf8_text(
            static_cast<EMSCRIPTEN_WEBSOCKET_T>(emSocket_),
            text.c_str()
        );
        return res == EMSCRIPTEN_RESULT_SUCCESS;
    }
    if (opening_.load()) {
        pendingOutbox_.push_back(text);
        return true;
    }
    return false;
}

void WebSocketClient::readerLoop() {}

#elif defined(__ANDROID__)

namespace {
std::mutex gAndroidWsMutex;
std::mutex gBridgeClassMutex;
WebSocketClient* gActiveAndroidWs = nullptr;
jclass gBridgeClass = nullptr;

jclass getBridgeClass(JNIEnv* env) {
    if (!env) return nullptr;
    std::lock_guard<std::mutex> lock(gBridgeClassMutex);
    if (!gBridgeClass) {
        jclass local = env->FindClass("com/morgana/client/MorganaNetBridge");
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            local = nullptr;
        }
        if (local) {
            gBridgeClass = static_cast<jclass>(env->NewGlobalRef(local));
            env->DeleteLocalRef(local);
        }
    }
    return gBridgeClass;
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_com_morgana_client_MorganaNetBridge_onNativeOpen(JNIEnv*, jclass, jlong ptr) {
    std::lock_guard<std::mutex> lock(gAndroidWsMutex);
    auto* client = reinterpret_cast<WebSocketClient*>(static_cast<intptr_t>(ptr));
    if (client && client == gActiveAndroidWs) {
        client->handleAsyncOpen();
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_morgana_client_MorganaNetBridge_onNativeMessage(JNIEnv* env, jclass, jlong ptr, jstring msg) {
    if (!msg) return;
    const char* utf = env->GetStringUTFChars(msg, nullptr);
    const jsize len = env->GetStringUTFLength(msg);
    {
        std::lock_guard<std::mutex> lock(gAndroidWsMutex);
        auto* client = reinterpret_cast<WebSocketClient*>(static_cast<intptr_t>(ptr));
        if (client && client == gActiveAndroidWs && utf && len > 0) {
            client->handleAsyncMessage(utf, static_cast<std::size_t>(len), true);
        }
    }
    if (utf) env->ReleaseStringUTFChars(msg, utf);
}

extern "C" JNIEXPORT void JNICALL
Java_com_morgana_client_MorganaNetBridge_onNativeClose(JNIEnv* env, jclass, jlong ptr, jstring reason) {
    const char* utf = reason ? env->GetStringUTFChars(reason, nullptr) : nullptr;
    {
        std::lock_guard<std::mutex> lock(gAndroidWsMutex);
        auto* client = reinterpret_cast<WebSocketClient*>(static_cast<intptr_t>(ptr));
        if (client && client == gActiveAndroidWs) {
            client->handleAsyncClose(utf ? utf : "WebSocket closed");
        }
    }
    if (utf && reason) env->ReleaseStringUTFChars(reason, utf);
}

void WebSocketClient::handleAsyncOpen() {
    opening_.store(false);
    connected_.store(true);
    std::lock_guard<std::mutex> lock(sendMutex_);
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = getBridgeClass(env);
    jmethodID mid = cls ? env->GetStaticMethodID(cls, "wsSendText", "(Ljava/lang/String;)Z") : nullptr;
    while (!pendingOutbox_.empty() && env && cls && mid) {
        jstring jmsg = env->NewStringUTF(pendingOutbox_.front().c_str());
        env->CallStaticBooleanMethod(cls, mid, jmsg);
        env->DeleteLocalRef(jmsg);
        pendingOutbox_.pop_front();
    }
}

void WebSocketClient::handleAsyncMessage(const char* data, std::size_t len, bool isText) {
    if (!isText || !data || len == 0) return;
    std::lock_guard<std::mutex> lock(queueMutex_);
    inbox_.emplace_back(data, len);
}

void WebSocketClient::handleAsyncClose(const char* reason) {
    opening_.store(false);
    connected_.store(false);
    if (reason && lastError_.empty()) lastError_ = reason;
}

bool WebSocketClient::connect(const std::string& host, int port, bool useTls, const std::string& path) {
    disconnect();
    stopping_.store(false);
    lastError_.clear();

    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = getBridgeClass(env);
    if (!env || !cls) {
        lastError_ = "MorganaNetBridge class not found";
        return false;
    }
    jmethodID mid = env->GetStaticMethodID(cls, "wsConnect", "(JLjava/lang/String;)Z");
    if (!mid) {
        lastError_ = "MorganaNetBridge.wsConnect missing";
        return false;
    }

    const std::string p = path.empty() ? "/" : path;
    const std::string url = std::string(useTls ? "wss://" : "ws://") + host + ":" + std::to_string(port) + p;
    {
        std::lock_guard<std::mutex> lock(gAndroidWsMutex);
        gActiveAndroidWs = this;
    }
    opening_.store(true);
    connected_.store(false);
    jstring jurl = env->NewStringUTF(url.c_str());
    const jboolean ok = env->CallStaticBooleanMethod(cls, mid, static_cast<jlong>(reinterpret_cast<intptr_t>(this)), jurl);
    env->DeleteLocalRef(jurl);
    if (!ok) {
        opening_.store(false);
        lastError_ = "Android wsConnect failed";
        return false;
    }
    return true;
}

void WebSocketClient::disconnectPlatform() {
    stopping_.store(true);
    opening_.store(false);
    connected_.store(false);
    {
        std::lock_guard<std::mutex> lock(gAndroidWsMutex);
        if (gActiveAndroidWs == this) gActiveAndroidWs = nullptr;
    }
    {
        std::lock_guard<std::mutex> lock(sendMutex_);
        pendingOutbox_.clear();
    }
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jclass cls = getBridgeClass(env);
    if (env && cls) {
        jmethodID mid = env->GetStaticMethodID(cls, "wsClose", "()V");
        if (mid) env->CallStaticVoidMethod(cls, mid);
    }
}

bool WebSocketClient::sendTextPlatform(const std::string& text) {
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (connected_.load()) {
        JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
        jclass cls = getBridgeClass(env);
        jmethodID mid = cls ? env->GetStaticMethodID(cls, "wsSendText", "(Ljava/lang/String;)Z") : nullptr;
        if (!env || !cls || !mid) {
            return false;
        }
        jstring jmsg = env->NewStringUTF(text.c_str());
        const jboolean ok = env->CallStaticBooleanMethod(cls, mid, jmsg);
        env->DeleteLocalRef(jmsg);
        return ok == JNI_TRUE;
    }
    if (opening_.load()) {
        pendingOutbox_.push_back(text);
        return true;
    }
    return false;
}

void WebSocketClient::readerLoop() {}

#elif defined(__APPLE__)

void WebSocketClient::handleAsyncOpen() {
    opening_.store(false);
    connected_.store(true);
    std::lock_guard<std::mutex> lock(sendMutex_);
    while (!pendingOutbox_.empty() && nativeHandle_) {
        appleWsSendText(nativeHandle_, pendingOutbox_.front());
        pendingOutbox_.pop_front();
    }
}

void WebSocketClient::handleAsyncMessage(const char* data, std::size_t len, bool isText) {
    if (!isText || !data || len == 0) return;
    std::lock_guard<std::mutex> lock(queueMutex_);
    inbox_.emplace_back(data, len);
}

void WebSocketClient::handleAsyncClose(const char* reason) {
    opening_.store(false);
    connected_.store(false);
    if (reason && lastError_.empty()) lastError_ = reason;
}

bool WebSocketClient::connect(const std::string& host, int port, bool useTls, const std::string& path) {
    disconnect();
    stopping_.store(false);
    lastError_.clear();
    const std::string p = path.empty() ? "/" : path;
    const std::string url = std::string(useTls ? "wss://" : "ws://") + host + ":" + std::to_string(port) + p;
    opening_.store(true);
    connected_.store(false);
    nativeHandle_ = appleWsConnect(url, this);
    if (!nativeHandle_) {
        opening_.store(false);
        lastError_ = "Apple NSURLSessionWebSocketTask failed";
        return false;
    }
    return true;
}

void WebSocketClient::disconnectPlatform() {
    stopping_.store(true);
    opening_.store(false);
    connected_.store(false);
    {
        std::lock_guard<std::mutex> lock(sendMutex_);
        pendingOutbox_.clear();
    }
    if (nativeHandle_) {
        appleWsClose(nativeHandle_);
        nativeHandle_ = nullptr;
    }
}

bool WebSocketClient::sendTextPlatform(const std::string& text) {
    if (!nativeHandle_) return false;
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (connected_.load()) {
        appleWsSendText(nativeHandle_, text);
        return true;
    }
    if (opening_.load()) {
        pendingOutbox_.push_back(text);
        return true;
    }
    return false;
}

void WebSocketClient::readerLoop() {}

#elif defined(MORGANA_USE_IXWEBSOCKET)

bool WebSocketClient::connect(const std::string& host, int port, bool useTls, const std::string& path) {
    disconnect();
    stopping_.store(false);
    lastError_.clear();
    ix::initNetSystem();

    const std::string p = path.empty() ? "/" : path;
    const std::string url = std::string(useTls ? "wss://" : "ws://") + host + ":" + std::to_string(port) + p;
    auto* ws = new ix::WebSocket();
    ws->setUrl(url);
    ws->disableAutomaticReconnection();
    ws->setOnMessageCallback([this](const ix::WebSocketMessagePtr& msg) {
        if (msg->type == ix::WebSocketMessageType::Open) {
            connected_.store(true);
        } else if (msg->type == ix::WebSocketMessageType::Close) {
            connected_.store(false);
        } else if (msg->type == ix::WebSocketMessageType::Error) {
            connected_.store(false);
            if (lastError_.empty()) lastError_ = msg->errorInfo.reason;
        } else if (msg->type == ix::WebSocketMessageType::Message && !msg->str.empty()) {
            std::lock_guard<std::mutex> lock(queueMutex_);
            inbox_.push_back(msg->str);
        }
    });
    websocket_ = ws;
    ws->start();
    // Wait briefly for initial handshake so synchronous callers see connected state if reachable.
    for (int i = 0; i < 50 && !connected_.load() && lastError_.empty(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    }
    if (!connected_.load() && !lastError_.empty()) {
        disconnect();
        return false;
    }
    return connected_.load();
}

void WebSocketClient::disconnectPlatform() {
    stopping_.store(true);
    connected_.store(false);
    if (websocket_) {
        auto* ws = static_cast<ix::WebSocket*>(websocket_);
        ws->stop();
        delete ws;
        websocket_ = nullptr;
    }
}

bool WebSocketClient::sendTextPlatform(const std::string& text) {
    if (!connected_.load() || !websocket_) return false;
    std::lock_guard<std::mutex> lock(sendMutex_);
    auto* ws = static_cast<ix::WebSocket*>(websocket_);
    return ws->send(text).success;
}

void WebSocketClient::readerLoop() {}

#else

bool WebSocketClient::connect(const std::string&, int, bool, const std::string&) {
    lastError_ = "WebSocketClient not implemented on this platform yet";
    return false;
}
void WebSocketClient::disconnectPlatform() { connected_.store(false); }
bool WebSocketClient::sendTextPlatform(const std::string&) { return false; }
void WebSocketClient::readerLoop() {}

#endif

void WebSocketClient::attachLoopback(LoopbackSendFn onSend, LoopbackPollFn onPoll) {
    disconnect();
    lastError_.clear();
    {
        std::scoped_lock lock(sendMutex_, queueMutex_);
        inbox_.clear();
        loopbackSend_ = std::move(onSend);
        loopbackPoll_ = std::move(onPoll);
        loopback_.store(true);
        connected_.store(true);
    }
}

void WebSocketClient::disconnect() {
    loopback_.store(false);
    {
        std::scoped_lock lock(sendMutex_, queueMutex_);
        loopbackSend_ = nullptr;
        loopbackPoll_ = nullptr;
    }
    disconnectPlatform();
}

bool WebSocketClient::sendText(const std::string& text) {
    if (loopback_.load()) {
        std::lock_guard<std::mutex> lock(sendMutex_);
        return loopbackSend_ ? loopbackSend_(text) : false;
    }
    return sendTextPlatform(text);
}

void WebSocketClient::pollMessages(std::vector<std::string>& out) {
    if (loopback_.load()) {
        LoopbackPollFn pollFn;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            pollFn = loopbackPoll_;
        }
        if (pollFn) pollFn(out);
        return;
    }
    std::lock_guard<std::mutex> lock(queueMutex_);
    while (!inbox_.empty()) {
        out.push_back(std::move(inbox_.front()));
        inbox_.pop_front();
    }
}

} // namespace morgana::net
