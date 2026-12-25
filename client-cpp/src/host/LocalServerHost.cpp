#include "host/LocalServerHost.hpp"

#include <algorithm>
#include <fstream>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
#define MORGANA_LOCAL_HOST_DESKTOP 1
#else
#define MORGANA_LOCAL_HOST_DESKTOP 0
#endif

#if MORGANA_LOCAL_HOST_DESKTOP
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#endif

namespace morgana::host {

namespace fs = std::filesystem;

namespace {

constexpr std::uint64_t kProbeIntervalMs = 350ULL;
constexpr std::uint64_t kStartupTimeoutMs = 60000ULL;
constexpr int kGracefulStopWaitMs = 3000;

std::string tailLastLine(const fs::path& logFile) {
    std::ifstream in(logFile, std::ios::binary | std::ios::ate);
    if (!in) return {};
    const std::streamoff size = in.tellg();
    if (size <= 0) return {};
    const std::streamoff readLen = std::min<std::streamoff>(size, 4096);
    in.seekg(size - readLen, std::ios::beg);
    std::string buf(static_cast<std::size_t>(readLen), '\0');
    in.read(buf.data(), readLen);
    std::string lastLine;
    std::size_t end = buf.size();
    while (end > 0) {
        while (end > 0 && (buf[end - 1] == '\n' || buf[end - 1] == '\r' || buf[end - 1] == ' ' || buf[end - 1] == '\t')) {
            --end;
        }
        if (end == 0) break;
        std::size_t start = end;
        while (start > 0 && buf[start - 1] != '\n' && buf[start - 1] != '\r') {
            --start;
        }
        lastLine = buf.substr(start, end - start);
        if (!lastLine.empty()) break;
        end = start;
    }
    if (lastLine.size() > 140) lastLine = lastLine.substr(0, 137) + "...";
    return lastLine;
}

#if MORGANA_LOCAL_HOST_DESKTOP
#ifdef _WIN32

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string quoteWinArg(const std::string& arg) {
    if (!arg.empty() && arg.find_first_of(" \t\"") == std::string::npos) {
        return arg;
    }
    std::string out = "\"";
    std::size_t backslashes = 0;
    for (char ch : arg) {
        if (ch == '\\') {
            ++backslashes;
        } else if (ch == '"') {
            out.append(backslashes * 2 + 1, '\\');
            out.push_back('"');
            backslashes = 0;
        } else {
            out.append(backslashes, '\\');
            backslashes = 0;
            out.push_back(ch);
        }
    }
    out.append(backslashes * 2, '\\');
    out.push_back('"');
    return out;
}

bool endsWithInsensitive(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    const std::size_t off = s.size() - suffix.size();
    for (std::size_t i = 0; i < suffix.size(); ++i) {
        char a = s[off + i];
        char b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

void ensureWinsock() {
    static bool initialized = false;
    if (!initialized) {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
            initialized = true;
        }
    }
}

bool probeLoopbackTcp(int port) {
    if (port <= 0 || port > 65535) return false;
    ensureWinsock();
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return false;
    u_long nonBlocking = 1;
    ioctlsocket(sock, FIONBIO, &nonBlocking);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int rc = connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    bool ready = false;
    if (rc == 0) {
        ready = true;
    } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(sock, &wfds);
        timeval tv{};
        tv.tv_usec = 20000;
        if (select(0, nullptr, &wfds, nullptr, &tv) > 0) {
            int err = 0;
            int errLen = sizeof(err);
            if (getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &errLen) == 0 && err == 0) {
                ready = true;
            }
        }
    }
    closesocket(sock);
    return ready;
}

#else

bool probeLoopbackTcp(int port) {
    if (port <= 0 || port > 65535) return false;
    const int sock = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) return false;
    const int flags = ::fcntl(sock, F_GETFL, 0);
    ::fcntl(sock, F_SETFL, flags | O_NONBLOCK);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    const int rc = ::connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    bool ready = false;
    if (rc == 0) {
        ready = true;
    } else if (errno == EINPROGRESS) {
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(sock, &wfds);
        timeval tv{};
        tv.tv_usec = 20000;
        if (::select(sock + 1, nullptr, &wfds, nullptr, &tv) > 0) {
            int err = 0;
            socklen_t errLen = sizeof(err);
            if (::getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &errLen) == 0 && err == 0) {
                ready = true;
            }
        }
    }
    ::close(sock);
    return ready;
}

#endif
#endif // MORGANA_LOCAL_HOST_DESKTOP

} // namespace

LocalServerHost::~LocalServerHost() {
    stop();
}

bool LocalServerHost::isSupported() {
    return MORGANA_LOCAL_HOST_DESKTOP != 0;
}

bool LocalServerHost::start(
    const ServerLaunchPlan& plan,
    const std::string& worldName,
    const std::string& worldId,
    std::uint64_t nowMs
) {
    stop();
    worldName_ = worldName;
    worldId_ = worldId;
    tcpPort_ = plan.tcpPort;
    wsPort_ = plan.wsPort;
    logFile_ = plan.logFile;
    lastError_.clear();

#if !MORGANA_LOCAL_HOST_DESKTOP
    (void)nowMs;
    state_ = HostState::FAILED;
    lastError_ = "Local hosting is only supported on desktop builds.";
    return false;
#else
    if (!plan.valid) {
        state_ = HostState::FAILED;
        lastError_ = plan.error.empty() ? "Invalid server launch plan." : plan.error;
        return false;
    }

    std::error_code ec;
    if (!logFile_.parent_path().empty()) {
        fs::create_directories(logFile_.parent_path(), ec);
    }

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE childStdinRead = nullptr;
    HANDLE parentStdinWrite = nullptr;
    if (!CreatePipe(&childStdinRead, &parentStdinWrite, &sa, 0)) {
        state_ = HostState::FAILED;
        lastError_ = "Failed to create server stdin pipe.";
        return false;
    }
    SetHandleInformation(parentStdinWrite, HANDLE_FLAG_INHERIT, 0);

    const std::wstring wLog = toWide(logFile_.string());
    HANDLE logHandle = CreateFileW(
        wLog.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        &sa,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (logHandle == INVALID_HANDLE_VALUE) {
        CloseHandle(childStdinRead);
        CloseHandle(parentStdinWrite);
        state_ = HostState::FAILED;
        lastError_ = "Failed to open local server log file.";
        return false;
    }

    std::string innerCmd = quoteWinArg(plan.executable);
    for (const auto& a : plan.args) {
        innerCmd.push_back(' ');
        innerCmd += quoteWinArg(a);
    }
    const bool isBatch = endsWithInsensitive(plan.executable, ".bat") || endsWithInsensitive(plan.executable, ".cmd");
    std::string fullCmd = isBatch ? ("cmd.exe /c \"" + innerCmd + "\"") : innerCmd;
    std::wstring wCmd = toWide(fullCmd);
    std::wstring wCwd = toWide(plan.workingDir.string());

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = childStdinRead;
    si.hStdOutput = logHandle;
    si.hStdError = logHandle;

    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(
        nullptr,
        wCmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED,
        nullptr,
        wCwd.empty() ? nullptr : wCwd.c_str(),
        &si,
        &pi
    );

    CloseHandle(childStdinRead);
    CloseHandle(logHandle);

    if (!ok) {
        const DWORD err = GetLastError();
        if (job) CloseHandle(job);
        CloseHandle(parentStdinWrite);
        state_ = HostState::FAILED;
        lastError_ = "Failed to spawn local server (Windows error " + std::to_string(err) + ").";
        return false;
    }

    if (job) {
        AssignProcessToJobObject(job, pi.hProcess);
    }
    ResumeThread(pi.hThread);

    processHandle_ = pi.hProcess;
    threadHandle_ = pi.hThread;
    stdinWriteHandle_ = parentStdinWrite;
    jobHandle_ = job;
#else
    int pipeFds[2] = {-1, -1};
    if (::pipe(pipeFds) != 0) {
        state_ = HostState::FAILED;
        lastError_ = "Failed to create server stdin pipe.";
        return false;
    }
    const int logFd = ::open(logFile_.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (logFd < 0) {
        ::close(pipeFds[0]);
        ::close(pipeFds[1]);
        state_ = HostState::FAILED;
        lastError_ = "Failed to open local server log file.";
        return false;
    }

    std::vector<std::string> argvStorage;
    argvStorage.push_back(plan.executable);
    for (const auto& a : plan.args) argvStorage.push_back(a);
    std::vector<char*> argv;
    argv.reserve(argvStorage.size() + 1);
    for (auto& s : argvStorage) argv.push_back(s.data());
    argv.push_back(nullptr);

    const pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipeFds[0]);
        ::close(pipeFds[1]);
        ::close(logFd);
        state_ = HostState::FAILED;
        lastError_ = "Failed to fork local server process.";
        return false;
    }
    if (pid == 0) {
        ::setsid();
        ::dup2(pipeFds[0], STDIN_FILENO);
        ::dup2(logFd, STDOUT_FILENO);
        ::dup2(logFd, STDERR_FILENO);
        ::close(pipeFds[0]);
        ::close(pipeFds[1]);
        ::close(logFd);
        if (!plan.workingDir.empty()) {
            (void)::chdir(plan.workingDir.c_str());
        }
        ::execvp(argv[0], argv.data());
        _exit(127);
    }

    ::close(pipeFds[0]);
    ::close(logFd);
    childPid_ = static_cast<int>(pid);
    stdinWriteFd_ = pipeFds[1];
#endif

    state_ = HostState::STARTING;
    startedMs_ = nowMs;
    nextProbeMs_ = nowMs + kProbeIntervalMs;
    return true;
#endif // MORGANA_LOCAL_HOST_DESKTOP
}

void LocalServerHost::poll(std::uint64_t nowMs) {
#if !MORGANA_LOCAL_HOST_DESKTOP
    (void)nowMs;
    return;
#else
    if (state_ != HostState::STARTING && state_ != HostState::READY) return;

#ifdef _WIN32
    if (processHandle_) {
        const DWORD waitRes = WaitForSingleObject(static_cast<HANDLE>(processHandle_), 0);
        if (waitRes == WAIT_OBJECT_0) {
            DWORD code = 0;
            GetExitCodeProcess(static_cast<HANDLE>(processHandle_), &code);
            stop();
            state_ = HostState::FAILED;
            const std::string tail = tailLastLine(logFile_);
            lastError_ = "Local server exited (code " + std::to_string(code) + ")" +
                         (tail.empty() ? "." : (": " + tail));
            return;
        }
    }
#else
    if (childPid_ > 0) {
        int status = 0;
        const pid_t r = ::waitpid(static_cast<pid_t>(childPid_), &status, WNOHANG);
        if (r == static_cast<pid_t>(childPid_)) {
            const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            childPid_ = -1;
            if (stdinWriteFd_ >= 0) {
                ::close(stdinWriteFd_);
                stdinWriteFd_ = -1;
            }
            state_ = HostState::FAILED;
            const std::string tail = tailLastLine(logFile_);
            lastError_ = "Local server exited (code " + std::to_string(code) + ")" +
                         (tail.empty() ? "." : (": " + tail));
            return;
        }
    }
#endif

    if (state_ == HostState::STARTING) {
        if (nowMs >= nextProbeMs_) {
            nextProbeMs_ = nowMs + kProbeIntervalMs;
            if (probeLoopbackTcp(wsPort_)) {
                state_ = HostState::READY;
                return;
            }
        }
        if (nowMs - startedMs_ >= kStartupTimeoutMs) {
            const std::string tail = tailLastLine(logFile_);
            stop();
            state_ = HostState::FAILED;
            lastError_ = "Timed out waiting for local server on port " + std::to_string(wsPort_) +
                         (tail.empty() ? "." : (": " + tail));
        }
    }
#endif
}

void LocalServerHost::stop() {
#if MORGANA_LOCAL_HOST_DESKTOP
#ifdef _WIN32
    if (stdinWriteHandle_) {
        CloseHandle(static_cast<HANDLE>(stdinWriteHandle_));
        stdinWriteHandle_ = nullptr;
    }
    if (processHandle_) {
        const DWORD waitRes = WaitForSingleObject(static_cast<HANDLE>(processHandle_), static_cast<DWORD>(kGracefulStopWaitMs));
        if (waitRes != WAIT_OBJECT_0) {
            if (jobHandle_) {
                TerminateJobObject(static_cast<HANDLE>(jobHandle_), 0);
            } else {
                TerminateProcess(static_cast<HANDLE>(processHandle_), 0);
            }
            WaitForSingleObject(static_cast<HANDLE>(processHandle_), 1000);
        }
        CloseHandle(static_cast<HANDLE>(processHandle_));
        processHandle_ = nullptr;
    }
    if (threadHandle_) {
        CloseHandle(static_cast<HANDLE>(threadHandle_));
        threadHandle_ = nullptr;
    }
    if (jobHandle_) {
        CloseHandle(static_cast<HANDLE>(jobHandle_));
        jobHandle_ = nullptr;
    }
#else
    if (stdinWriteFd_ >= 0) {
        ::close(stdinWriteFd_);
        stdinWriteFd_ = -1;
    }
    if (childPid_ > 0) {
        ::kill(static_cast<pid_t>(childPid_), SIGTERM);
        int elapsed = 0;
        bool reaped = false;
        while (elapsed < kGracefulStopWaitMs) {
            int status = 0;
            const pid_t r = ::waitpid(static_cast<pid_t>(childPid_), &status, WNOHANG);
            if (r == static_cast<pid_t>(childPid_) || r < 0) {
                reaped = true;
                break;
            }
            ::usleep(50000);
            elapsed += 50;
        }
        if (!reaped) {
            ::kill(static_cast<pid_t>(childPid_), SIGKILL);
            int status = 0;
            (void)::waitpid(static_cast<pid_t>(childPid_), &status, 0);
        }
        childPid_ = -1;
    }
#endif
#endif
    state_ = HostState::IDLE;
}

} // namespace morgana::host
