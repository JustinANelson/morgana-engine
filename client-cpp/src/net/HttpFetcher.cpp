#include "net/HttpFetcher.hpp"

#include "assets/AssetSync.hpp"

#include <atomic>
#include <cstring>

#ifdef __EMSCRIPTEN__
#include <emscripten/fetch.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <thread>
#include <vector>
#include <windows.h>
#include <winhttp.h>
#elif defined(__ANDROID__)
#include <SDL3/SDL_system.h>
#include <jni.h>
#include <thread>
#elif defined(__APPLE__)
#include "net/AppleNet.hpp"
#elif defined(MORGANA_USE_IXWEBSOCKET)
#include <ixwebsocket/IXHttpClient.h>
#include <ixwebsocket/IXNetSystem.h>
#include <thread>
#endif

namespace morgana::net {

struct HttpFetcher::Request {
    std::atomic<bool> finished{false};
    bool ok = false;
    std::string body;
};

namespace {

// A batch response holds at most 4 MB of files plus its lengths; nothing a server sends should be larger than this.
constexpr std::size_t kMaxResponse = static_cast<std::size_t>(assets::kMaxAssetBytes) + 4096;

void finish(HttpFetcher::Request& request, bool ok) {
    request.ok = ok;
    request.finished.store(true);
}

#ifdef __EMSCRIPTEN__

void finishFetch(emscripten_fetch_t* fetch, bool ok) {
    auto* holder = static_cast<std::shared_ptr<HttpFetcher::Request>*>(fetch->userData);
    const auto size = static_cast<std::size_t>(fetch->numBytes);
    if (ok && size <= kMaxResponse) (*holder)->body.assign(fetch->data, size);
    finish(**holder, ok && size <= kMaxResponse);
    delete holder;
    emscripten_fetch_close(fetch);
}

void send(const std::string& url, const std::shared_ptr<HttpFetcher::Request>& request) {
    emscripten_fetch_attr_t attr;
    emscripten_fetch_attr_init(&attr);
    std::strcpy(attr.requestMethod, "GET");
    attr.attributes = EMSCRIPTEN_FETCH_LOAD_TO_MEMORY;
    attr.userData = new std::shared_ptr<HttpFetcher::Request>(request);
    attr.onsuccess = [](emscripten_fetch_t* f) { finishFetch(f, true); };
    attr.onerror = [](emscripten_fetch_t* f) { finishFetch(f, false); };
    emscripten_fetch(&attr, url.c_str());
}

#elif defined(_WIN32)

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

bool download(const std::string& url, std::string& body) {
    const std::wstring wide = widen(url);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts)) return false;
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

    HINTERNET session = WinHttpOpen(L"MorganaRealmsClientpp/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host.c_str(), parts.nPort, 0) : nullptr;
    HINTERNET request = connection
        ? WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, nullptr, nullptr,
                             parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
        : nullptr;
    bool ok = false;
    if (request) {
        WinHttpSetTimeouts(request, 5000, 5000, 15000, 15000);
        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr) &&
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &statusSize, nullptr) &&
            status >= 200 && status < 300) {
            std::vector<char> chunk(64 * 1024);
            DWORD read = 0;
            while (true) {
                if (!WinHttpReadData(request, chunk.data(), static_cast<DWORD>(chunk.size()), &read)) break;
                if (read == 0) { ok = true; break; }
                if (body.size() + read > kMaxResponse) break;
                body.append(chunk.data(), read);
            }
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return ok;
}

void send(const std::string& url, const std::shared_ptr<HttpFetcher::Request>& request) {
    std::thread([url, request] { finish(*request, download(url, request->body)); }).detach();
}

#elif defined(__ANDROID__)

void send(const std::string& url, const std::shared_ptr<HttpFetcher::Request>& request) {
    JNIEnv* mainEnv = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    JavaVM* vm = nullptr;
    jclass localCls = mainEnv ? mainEnv->FindClass("com/morgana/client/MorganaNetBridge") : nullptr;
    jclass globalCls = (mainEnv && localCls) ? static_cast<jclass>(mainEnv->NewGlobalRef(localCls)) : nullptr;
    if (localCls) mainEnv->DeleteLocalRef(localCls);
    if (mainEnv) mainEnv->GetJavaVM(&vm);
    if (!vm || !globalCls) {
        if (globalCls && mainEnv) mainEnv->DeleteGlobalRef(globalCls);
        finish(*request, false);
        return;
    }
    std::thread([vm, globalCls, url, request] {
        JNIEnv* env = nullptr;
        bool attached = false;
        if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
            if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) attached = true;
        }
        bool ok = false;
        if (env) {
            jmethodID mid = env->GetStaticMethodID(globalCls, "httpGet", "(Ljava/lang/String;)[B");
            if (mid) {
                jstring jurl = env->NewStringUTF(url.c_str());
                jbyteArray arr = static_cast<jbyteArray>(env->CallStaticObjectMethod(globalCls, mid, jurl));
                env->DeleteLocalRef(jurl);
                if (arr) {
                    const jsize len = env->GetArrayLength(arr);
                    if (len >= 0 && static_cast<std::size_t>(len) <= kMaxResponse) {
                        request->body.resize(static_cast<std::size_t>(len));
                        env->GetByteArrayRegion(arr, 0, len, reinterpret_cast<jbyte*>(request->body.data()));
                        ok = true;
                    }
                    env->DeleteLocalRef(arr);
                }
            }
            env->DeleteGlobalRef(globalCls);
        }
        if (attached) vm->DetachCurrentThread();
        finish(*request, ok);
    }).detach();
}

#elif defined(__APPLE__)

void send(const std::string& url, const std::shared_ptr<HttpFetcher::Request>& request) {
    appleHttpGet(url, kMaxResponse, [request](bool ok, std::string body) {
        if (ok) request->body = std::move(body);
        finish(*request, ok);
    });
}

#elif defined(MORGANA_USE_IXWEBSOCKET)

void send(const std::string& url, const std::shared_ptr<HttpFetcher::Request>& request) {
    std::thread([url, request] {
        ix::initNetSystem();
        ix::HttpClient client;
        auto args = client.createRequest();
        args->connectTimeout = 10;
        args->transferTimeout = 20;
        auto resp = client.get(url, args);
        const bool ok = resp && resp->statusCode >= 200 && resp->statusCode < 300 && resp->body.size() <= kMaxResponse;
        if (ok) request->body = std::move(resp->body);
        finish(*request, ok);
    }).detach();
}

#else

void send(const std::string&, const std::shared_ptr<HttpFetcher::Request>& request) {
    finish(*request, false);  // no HTTP client on this platform yet
}

#endif

} // namespace

void HttpFetcher::get(const std::string& url) {
    request_ = std::make_shared<Request>();
    send(url, request_);
}

bool HttpFetcher::poll(bool& ok, std::string& body) {
    if (!request_ || !request_->finished.load()) return false;
    ok = request_->ok;
    body = std::move(request_->body);
    request_.reset();
    return true;
}

} // namespace morgana::net
