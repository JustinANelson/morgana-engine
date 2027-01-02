#include "morgana/server/MorganaServerRuntime.hpp"
#include "morgana/persistence/GameDefinitionLoader.hpp"
#include "morgana/persistence/ReplayLogCodec.hpp"
#include "morgana/protocol/ServerIdentity.hpp"
#include "morgana/server/AdminToken.hpp"
#include "morgana/server/EmbeddedAdminAssets.hpp"
#include "morgana/server/GameAssets.hpp"
#include "morgana/server/LuaPluginLoader.hpp"
#include "morgana/server/WebClientHttpHandler.hpp"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iostream>

namespace morgana::server {

namespace {

namespace fs = std::filesystem;

std::optional<std::string> getEnvOpt(const char* name) {
    const char* raw = std::getenv(name);
    if (!raw || raw[0] == '\0') return std::nullopt;
    return std::string(raw);
}

std::optional<int> parseIntOpt(const std::optional<std::string>& s) {
    if (!s.has_value() || s->empty()) return std::nullopt;
    int v = 0;
    const auto* begin = s->data();
    const auto* end = s->data() + s->size();
    auto [ptr, ec] = std::from_chars(begin, end, v);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return v;
}

bool endsWith(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::optional<std::vector<uint8_t>> readFileBytes(const fs::path& file) {
    std::ifstream ifs(file, std::ios::binary | std::ios::ate);
    if (!ifs) return std::nullopt;
    const auto sz = ifs.tellg();
    if (sz < 0) return std::nullopt;
    std::vector<uint8_t> out(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    if (sz > 0 && !ifs.read(reinterpret_cast<char*>(out.data()), sz)) return std::nullopt;
    return out;
}

} // namespace

MorganaServerRuntime::Options MorganaServerRuntime::Options::withEnvDefaults(fs::path dataDir, int port) {
    Options o;
    o.dataDir = std::move(dataDir);
    o.port = port;
    o.watchContent = (getEnvOpt(kWatchEnv).value_or("") != "off");
    if (const auto rep = getEnvOpt(kRecordReplayEnv); rep.has_value()) {
        o.recordReplayTo = fs::path(*rep);
    }
    o.webSocketPort = parseIntOpt(getEnvOpt(MorganaTcpServer::kWebSocketPortEnv));
    o.devLogin = DevTickets::enabledByEnvironment();
    return o;
}

MorganaServerRuntime::~MorganaServerRuntime() {
    close();
}

std::optional<std::string> MorganaServerRuntime::resolveAssetBaseUrl(
    const std::optional<persistence::AssetsConfig>& config,
    std::optional<int> webSocketPort,
    const std::shared_ptr<tls::ServerTls>& tls
) {
    if (config.has_value() && !config->baseUrl.empty()) {
        std::string url = config->baseUrl;
        while (!url.empty() && url.back() == '/') url.pop_back();
        if (!url.empty()) return url;
    }
    if (!webSocketPort.has_value()) return std::nullopt;
    const std::string scheme = (tls && tls->mode() == persistence::TlsMode::REQUIRED) ? "https" : "http";
    return scheme + "://{host}:" + std::to_string(*webSocketPort) + "/assets";
}

fs::path MorganaServerRuntime::resolveDefaultGameDir(const fs::path& dataDir) {
    if (const auto env = getEnvOpt(kGameEnv); env.has_value()) {
        return fs::path(*env);
    }
    return dataDir;
}

admin::AdminApi::ResourceFn MorganaServerRuntime::defaultAdminResourceLoader(
    const std::optional<fs::path>& executableDir
) {
    std::vector<fs::path> roots;
    std::error_code ec;
    const fs::path cwd = fs::current_path(ec);
    if (!ec) {
        roots.push_back(cwd / "admin");
        roots.push_back(cwd / "server-app" / "src" / "main" / "resources" / "admin");
    }
    if (executableDir.has_value() && !executableDir->empty()) {
        roots.push_back(*executableDir / "admin");
        roots.push_back(*executableDir / ".." / "admin");
    }
    return [roots = std::move(roots)](const std::string& name) -> std::optional<std::vector<uint8_t>> {
        if (name.empty() || name.find("..") != std::string::npos ||
            name.find('/') != std::string::npos || name.find('\\') != std::string::npos) {
            return std::nullopt;
        }
        std::error_code fe;
        for (const auto& root : roots) {
            const fs::path candidate = root / name;
            if (fs::is_regular_file(candidate, fe)) {
                return readFileBytes(candidate);
            }
        }
        return admin::embeddedAdminAsset(name);
    };
}

std::unique_ptr<MorganaServerRuntime> MorganaServerRuntime::start(const Options& options) {
    const fs::path effectiveGameDir = options.gameDir.has_value()
        ? *options.gameDir
        : resolveDefaultGameDir(options.dataDir);

    // Resolve TLS first: a broken certificate setup must stop startup, never fall back to plaintext.
    const auto serverConfig = persistence::ServerConfig::load(options.dataDir);
    auto tls = tls::ServerTls::load(options.dataDir, serverConfig.tls, options.defaultTlsMode);

    auto rt = std::unique_ptr<MorganaServerRuntime>(new MorganaServerRuntime());
    rt->replayFile_ = options.recordReplayTo;
    rt->devLogin_ = options.devLogin;

    rt->dataStore_ = std::make_unique<persistence::MorganaDataStore>(
        options.dataDir, serverConfig.playerDataBackend(), effectiveGameDir
    );
    rt->coordinator_ = std::make_unique<MorganaWorldCoordinator>(*rt->dataStore_);

    if (options.devLogin) {
        rt->devTickets_ = std::make_unique<DevTickets>(options.dataDir);
        rt->coordinator_->setDevTickets(rt->devTickets_.get());
        std::cerr << "[Security] Dev login is ON: one-time tickets from '"
                  << (options.dataDir / DevTickets::kDir).string()
                  << "' are accepted in place of a password. Do not leave this on for a public server.\n";
    }

    rt->gate_ = std::make_unique<ConnectionGate>(
        ConnectionGateSettings::from(serverConfig.connections),
        std::function<int64_t()>{},
        options.dataDir / "ip-bans.json"
    );
    rt->coordinator_->setConnectionGate(rt->gate_.get());
    auto* coordRaw = rt->coordinator_.get();
    rt->gate_->setOnBan([coordRaw](const std::string& key) {
        coordRaw->disconnectBanned(key);
    });

    if (options.recordReplayTo.has_value()) {
        rt->coordinator_->startRecording();
    }

    if (options.pluginsDir.has_value()) {
        auto discovery = LuaPluginLoader::discover(*options.pluginsDir);
        for (const auto& e : discovery.errors) {
            std::cerr << "[Plugins] Skipped '" << e.pluginId << "': " << e.reason << "\n";
        }
        rt->coordinator_->setLuaPlugins(std::move(discovery));
    }

    std::optional<persistence::AdminConfig> adminConfig;
    if (options.startAdminServer) {
        if (serverConfig.admin.has_value() && serverConfig.admin->enabled) {
            adminConfig = serverConfig.admin;
        } else if (options.adminPort.has_value()) {
            persistence::AdminConfig ac;
            ac.enabled = true;
            ac.port = *options.adminPort;
            adminConfig = ac;
        }
    }
    if (adminConfig.has_value()) {
        rt->adminBackend_ = std::make_unique<admin::CoordinatorAdminBackend>(*rt->coordinator_);
        rt->adminApi_ = std::make_unique<admin::AdminApi>(
            *rt->adminBackend_,
            admin::AdminToken::loadOrCreate(options.dataDir),
            admin::AdminApi::ClockFn{},
            defaultAdminResourceLoader(options.executableDir)
        );
        rt->adminServer_ = std::make_unique<admin::AdminHttpServer>(
            *rt->adminApi_, adminConfig->bindAddress, adminConfig->port
        );
        rt->adminServer_->start();
        std::cout << "[AdminPanel] Admin panel on http://" << adminConfig->bindAddress
                  << ":" << rt->adminServer_->boundPort() << "/ (token in "
                  << admin::AdminToken::kFileName << ")\n";
    }

    MorganaTcpServer::Options netOpts;
    netOpts.port = options.port;
    netOpts.tls = tls;
    netOpts.gate = rt->gate_.get();
    netOpts.webSocketPort = options.webSocketPort;
    netOpts.idleTimeoutSeconds = rt->coordinator_->sessionConfig().idleSeconds;
    netOpts.webClientDir = options.webClientDir;
    if (!serverConfig.wiki.has_value() || serverConfig.wiki->enabled) {
        netOpts.wikiSource = [coordRaw]() { return coordRaw->gameWikiPages(); };
    }
    rt->server_ = std::make_unique<MorganaTcpServer>(*rt->coordinator_, std::move(netOpts));
    rt->server_->start();

    rt->coordinator_->setAssetBaseUrl(
        resolveAssetBaseUrl(serverConfig.assets, rt->server_->boundWebSocketPort(), tls)
    );

    std::cout << "[MorganaServer] Authoritative Server listening on port " << rt->server_->boundPort()
              << " (WebSocket: "
              << (rt->server_->boundWebSocketPort().has_value()
                      ? std::to_string(*rt->server_->boundWebSocketPort())
                      : std::string("off"))
              << ", " << rt->coordinator_->tickRateHz() << " TPS, TLS: "
              << (tls ? std::string(persistence::tlsModeKey(tls->mode())) : std::string("off"))
              << ")\n";

    if (options.webClientDir.has_value() && rt->server_->boundWebSocketPort().has_value()) {
        const std::string scheme = (tls && tls->mode() != persistence::TlsMode::OFF) ? "https" : "http";
        const int wsPort = *rt->server_->boundWebSocketPort();
        std::cout << "[MorganaServer] Browser client served from " << options.webClientDir->string() << ":\n";
        for (const auto& [addr, note] : MorganaTcpServer::browserAddresses()) {
            std::cout << "  " << scheme << "://" << addr << ":" << wsPort << "/" << note << "\n";
        }
    }
    if (tls) {
        std::cout << "[MorganaServer] Server certificate fingerprint (SHA-256): "
                  << protocol::tls::Fingerprint::display(tls->fingerprint()) << "\n";
    }

    if (options.watchContent) {
        std::vector<WatchedTree> trees;
        trees.push_back(WatchedTree{
            ChangeKind::kContent, rt->dataStore_->contentDir(), false,
            [](const std::string& name) { return endsWith(name, ".json"); }
        });
        trees.push_back(WatchedTree{
            ChangeKind::kScripts, rt->dataStore_->gameDir() / "scripts", true,
            [](const std::string& name) { return endsWith(name, ".lua"); }
        });
        trees.push_back(WatchedTree{
            ChangeKind::kAssets, rt->dataStore_->gameDir() / GameAssets::kFolder, true,
            [](const std::string&) { return true; }
        });
        trees.push_back(WatchedTree{
            ChangeKind::kGame, rt->dataStore_->gameDir(), false,
            [](const std::string& name) { return name == persistence::GameDefinitionLoader::kFileName; }
        });
        rt->watcher_ = std::make_unique<ContentWatcher>(
            std::move(trees),
            400,
            [coordRaw](const std::set<std::string>& kinds) {
                if (kinds.contains(ChangeKind::kContent) || kinds.contains(ChangeKind::kScripts)) {
                    const auto res = coordRaw->reloadContent();
                    std::cout << "[ContentReload] " << res.summary << "\n";
                }
                if (kinds.contains(ChangeKind::kAssets)) {
                    const auto sent = coordRaw->refreshAssets();
                    std::cout << "[ContentReload] Game art refreshed: " << sent.size() << " file(s) sent to players.\n";
                }
                if (kinds.contains(ChangeKind::kGame) && coordRaw->noteGameFileChanged()) {
                    std::cerr << "[ContentReload] game.json changed on disk; the new rules take effect after a restart.\n";
                }
            }
        );
        rt->watcher_->start();
    }

    return rt;
}

std::optional<int> MorganaServerRuntime::adminPort() const noexcept {
    return adminServer_ ? std::optional<int>(adminServer_->boundPort()) : std::nullopt;
}

std::optional<std::string> MorganaServerRuntime::tlsFingerprint() const {
    auto t = server_ ? server_->tls() : nullptr;
    return t ? std::optional<std::string>(t->fingerprint()) : std::nullopt;
}

persistence::TlsMode MorganaServerRuntime::tlsMode() const noexcept {
    auto t = server_ ? server_->tls() : nullptr;
    return t ? t->mode() : persistence::TlsMode::OFF;
}

void MorganaServerRuntime::close() {
    if (closed_) return;
    closed_ = true;
    if (adminServer_) adminServer_->close();
    if (watcher_) watcher_->close();
    if (server_) server_->close();
    if (coordinator_) coordinator_->close();
    if (dataStore_) dataStore_->close();
    if (replayFile_.has_value() && coordinator_) {
        if (const auto log = coordinator_->stopRecording(); log.has_value()) {
            persistence::ReplayLogCodec::write(*replayFile_, *log);
            std::cout << "[Replay] Wrote replay log with " << log->inputs.size()
                      << " inputs to " << replayFile_->string() << "\n";
        }
    }
    adminServer_.reset();
    adminApi_.reset();
    adminBackend_.reset();
    watcher_.reset();
    server_.reset();
    coordinator_.reset();
    gate_.reset();
    devTickets_.reset();
    dataStore_.reset();
}

} // namespace morgana::server
