#include "morgana/server/ServerMain.hpp"
#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/server/AdminApi.hpp"
#include "morgana/server/AdminHttpServer.hpp"
#include "morgana/server/AdminToken.hpp"
#include "morgana/server/CoordinatorAdminBackend.hpp"
#include "morgana/server/DevTickets.hpp"
#include "morgana/server/MorganaServerRuntime.hpp"
#include "morgana/server/ServerGuiInfo.hpp"
#include "morgana/server/ServerLogBuffer.hpp"
#include "morgana/server/WebClientHttpHandler.hpp"

#include <atomic>
#include <charconv>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>

namespace morgana::server {

namespace {

namespace fs = std::filesystem;

std::atomic<bool>* gShutdownFlag = nullptr;
std::condition_variable* gShutdownCv = nullptr;

void signalHandler(int) {
    if (gShutdownFlag) gShutdownFlag->store(true);
    if (gShutdownCv) gShutdownCv->notify_all();
}

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto* begin = s.data();
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(begin, end, v);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return v;
}

std::optional<std::string> getEnvOpt(const char* name) {
    const char* raw = std::getenv(name);
    if (!raw || raw[0] == '\0') return std::nullopt;
    return std::string(raw);
}

void startStdinEofWatcher(std::function<void()> onEof) {
    std::thread([onEof = std::move(onEof)]() {
        char buf[64];
        while (std::cin.read(buf, sizeof(buf)) || std::cin.gcount() > 0) {
            if (std::cin.eof() || std::cin.bad()) break;
        }
        onEof();
    }).detach();
}

class SupervisorLifecycle final : public ServerLifecycle {
public:
    using StartFn = std::function<std::unique_ptr<MorganaServerRuntime>()>;

    SupervisorLifecycle(
        StartFn startFn,
        std::unique_ptr<MorganaServerRuntime> initial,
        std::function<void()> onExit
    ) : startFn_(std::move(startFn)),
        active_(std::move(initial)),
        backend_(active_ ? std::make_unique<admin::CoordinatorAdminBackend>(active_->coordinator()) : nullptr),
        info_(active_ ? serverGuiInfoFromRuntime(*active_) : ServerGuiInfo{}),
        onExit_(std::move(onExit)) {}

    void setAdminPort(int port) {
        std::lock_guard<std::mutex> lock(mu_);
        adminPort_ = port;
        if (active_) info_ = serverGuiInfoFromRuntime(*active_, adminPort_);
    }

    bool isRunning() const override {
        std::lock_guard<std::mutex> lock(mu_);
        return active_ != nullptr;
    }

    ServerGuiInfo currentInfo() const override {
        std::lock_guard<std::mutex> lock(mu_);
        return info_;
    }

    admin::AdminBackend* currentBackend() const override {
        std::lock_guard<std::mutex> lock(mu_);
        return backend_.get();
    }

    bool saveWorld() override {
        std::lock_guard<std::mutex> lock(mu_);
        if (!active_) return false;
        active_->coordinator().saveServerState();
        return true;
    }

    ServerGuiInfo startServer() override {
        std::lock_guard<std::mutex> lock(mu_);
        if (active_) return info_;
        active_ = startFn_();
        backend_ = std::make_unique<admin::CoordinatorAdminBackend>(active_->coordinator());
        info_ = serverGuiInfoFromRuntime(*active_, adminPort_);
        return info_;
    }

    void stopServer() override {
        std::unique_ptr<MorganaServerRuntime> rt;
        {
            std::lock_guard<std::mutex> lock(mu_);
            if (!active_) return;
            backend_.reset();
            rt = std::move(active_);
        }
        rt->close();
    }

    void exitApplication() override {
        stopServer();
        if (onExit_) onExit_();
    }

private:
    StartFn startFn_;
    mutable std::mutex mu_;
    std::unique_ptr<MorganaServerRuntime> active_;
    std::unique_ptr<admin::CoordinatorAdminBackend> backend_;
    std::optional<int> adminPort_;
    ServerGuiInfo info_;
    std::function<void()> onExit_;
};

} // namespace

ServerCliOptions parseServerArgs(
    const std::vector<std::string>& args,
    std::optional<int> envWsPort,
    bool envDevLogin,
    bool readProcessEnv
) {
    ServerCliOptions opts;
    if (readProcessEnv) {
        if (!envWsPort.has_value()) envWsPort = parseIntStrict(getEnvOpt(MorganaTcpServer::kWebSocketPortEnv).value_or(""));
        if (!envDevLogin) envDevLogin = DevTickets::enabledByEnvironment();
    }
    opts.wsPort = envWsPort;
    opts.devLogin = envDevLogin;

    size_t i = 0;
    while (i < args.size()) {
        const std::string& arg = args[i];
        if (arg == "--port" || arg == "-p") {
            if (i + 1 < args.size()) {
                if (const auto p = parseIntStrict(args[i + 1]); p.has_value()) opts.port = *p;
            }
            i += 2;
        } else if (arg == "--data" || arg == "-d") {
            if (i + 1 < args.size()) opts.dataDir = fs::path(args[i + 1]);
            i += 2;
        } else if (arg == "--game" || arg == "-g") {
            if (i + 1 < args.size()) opts.gameDir = fs::path(args[i + 1]);
            i += 2;
        } else if (arg == "--web") {
            opts.web = true;
            if (i + 1 < args.size() && !args[i + 1].empty() && args[i + 1][0] != '-') {
                opts.webDir = fs::path(args[i + 1]);
                i += 2;
            } else {
                ++i;
            }
        } else if (arg == "--admin-port") {
            if (i + 1 < args.size()) {
                if (const auto p = parseIntStrict(args[i + 1]); p.has_value()) opts.adminPort = *p;
            }
            i += 2;
        } else if (arg == "--agent") {
            opts.devLogin = true;
            if (!opts.adminPort.has_value()) opts.adminPort = persistence::AdminConfig::kDefaultPort;
            ++i;
        } else if (arg == "--dev-login") {
            opts.devLogin = true;
            ++i;
        } else if (arg == "--ws-port") {
            if (i + 1 < args.size()) {
                if (const auto p = parseIntStrict(args[i + 1]); p.has_value()) opts.wsPort = *p;
            }
            i += 2;
        } else if (arg == "--gui") {
            opts.gui = true;
            ++i;
        } else if (arg == "--exit-on-stdin-eof") {
            opts.exitOnStdinEof = true;
            ++i;
        } else {
            if (const auto p = parseIntStrict(arg); p.has_value()) opts.port = *p;
            ++i;
        }
    }
    return opts;
}

fs::path resolveServerGameDir(
    const fs::path& dataDir,
    const std::optional<fs::path>& gameArg,
    const std::optional<std::string>& gameEnv
) {
    if (gameArg.has_value()) return *gameArg;
    if (gameEnv.has_value() && !gameEnv->empty()) return fs::path(*gameEnv);
    std::error_code ec;
    if (fs::exists(dataDir / "game.json", ec)) return dataDir;
    const fs::path blank = fs::path("games") / "blank";
    if (fs::exists(blank / "game.json", ec)) return blank;
    return dataDir;
}

int runServerMain(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(argc > 1 ? static_cast<size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    const auto opts = parseServerArgs(args);
    const fs::path resolvedGameDir = resolveServerGameDir(
        opts.dataDir, opts.gameDir, getEnvOpt(MorganaServerRuntime::kGameEnv)
    );
    std::optional<fs::path> exeDir;
    if (argc > 0 && argv[0] && argv[0][0] != '\0') {
        std::error_code ec;
        exeDir = fs::absolute(fs::path(argv[0]), ec).parent_path();
    }

    std::optional<fs::path> webClientDir;
    if (opts.web) {
        webClientDir = opts.webDir.has_value() ? opts.webDir : web::WebClientHttpHandler::findBuilt();
        std::error_code ec;
        if (!webClientDir.has_value() || !fs::is_regular_file(*webClientDir / "index.html", ec)) {
            if (opts.webDir.has_value()) {
                std::cerr << "--web: no index.html in " << opts.webDir->string() << "\n";
            } else {
                std::cerr << "--web: no built browser client found (web/ in the SDK, or build client-cpp/dist/itch)\n";
            }
            return 2;
        }
    }
    const std::optional<int> wsPort = (opts.web && !opts.wsPort.has_value())
        ? std::optional<int>(kDefaultWebPort)
        : opts.wsPort;

    try {
        const auto serverConfig = persistence::ServerConfig::load(opts.dataDir);
        std::optional<persistence::AdminConfig> explicitAdmin;
        if (serverConfig.admin.has_value() && serverConfig.admin->enabled) {
            explicitAdmin = serverConfig.admin;
        } else if (opts.adminPort.has_value()) {
            persistence::AdminConfig ac;
            ac.enabled = true;
            ac.port = *opts.adminPort;
            explicitAdmin = ac;
        }
        const bool wantSupervisor = opts.gui || explicitAdmin.has_value();

        auto startRuntime = [&](bool startAdmin) {
            auto ro = MorganaServerRuntime::Options::withEnvDefaults(opts.dataDir, opts.port);
            ro.gameDir = resolvedGameDir;
            ro.pluginsDir = opts.dataDir / "plugins";
            ro.webSocketPort = wsPort;
            ro.webClientDir = webClientDir;
            ro.devLogin = opts.devLogin;
            ro.adminPort = startAdmin ? opts.adminPort : std::nullopt;
            ro.startAdminServer = startAdmin;
            ro.executableDir = exeDir;
            return MorganaServerRuntime::start(ro);
        };

        std::atomic<bool> shutdownRequested{false};
        std::mutex shutdownMu;
        std::condition_variable shutdownCv;
        gShutdownFlag = &shutdownRequested;
        gShutdownCv = &shutdownCv;
        std::signal(SIGINT, signalHandler);
        std::signal(SIGTERM, signalHandler);

        auto triggerShutdown = [&]() {
            shutdownRequested.store(true);
            shutdownCv.notify_all();
        };

        if (opts.exitOnStdinEof) {
            startStdinEofWatcher(triggerShutdown);
        }

        if (wantSupervisor) {
            ServerLogBuffer logBuffer;
            auto initial = startRuntime(false);
            SupervisorLifecycle lifecycle([&]() { return startRuntime(false); }, std::move(initial), triggerShutdown);
            admin::AdminApi adminApi(
                [&lifecycle]() { return lifecycle.currentBackend(); },
                admin::AdminToken::loadOrCreate(opts.dataDir),
                admin::AdminApi::ClockFn{},
                MorganaServerRuntime::defaultAdminResourceLoader(exeDir),
                &logBuffer,
                &lifecycle
            );
            std::unique_ptr<admin::AdminHttpServer> adminServer;
            if (explicitAdmin.has_value()) {
                adminServer = std::make_unique<admin::AdminHttpServer>(
                    adminApi, explicitAdmin->bindAddress, explicitAdmin->port
                );
                adminServer->start();
            } else {
                persistence::AdminConfig defaultAdmin;
                defaultAdmin.enabled = true;
                defaultAdmin.port = persistence::AdminConfig::kDefaultPort;
                try {
                    adminServer = std::make_unique<admin::AdminHttpServer>(
                        adminApi, defaultAdmin.bindAddress, defaultAdmin.port
                    );
                    adminServer->start();
                } catch (const admin::BindFailedException&) {
                    std::cerr << "[AdminPanel] Default Workbench port " << defaultAdmin.port
                              << " is busy; binding an available loopback port instead.\n";
                    adminServer = std::make_unique<admin::AdminHttpServer>(
                        adminApi, defaultAdmin.bindAddress, 0
                    );
                    adminServer->start();
                }
            }
            lifecycle.setAdminPort(adminServer->boundPort());
            std::cout << "[AdminPanel] Admin panel on http://127.0.0.1:" << adminServer->boundPort()
                      << "/ (token in " << admin::AdminToken::kFileName << ")\n";
            if (opts.gui) {
                std::cout << "[AdminPanel] Admin Workbench is available at http://127.0.0.1:"
                          << adminServer->boundPort() << "/studio/\n";
            }

            std::unique_lock<std::mutex> lock(shutdownMu);
            shutdownCv.wait(lock, [&]() { return shutdownRequested.load(); });
            lifecycle.stopServer();
            adminServer->close();
        } else {
            auto runtime = startRuntime(true);
            std::unique_lock<std::mutex> lock(shutdownMu);
            shutdownCv.wait(lock, [&]() { return shutdownRequested.load(); });
            runtime->close();
        }

        gShutdownFlag = nullptr;
        gShutdownCv = nullptr;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal server error: " << e.what() << "\n";
        return 1;
    }
}

} // namespace morgana::server
