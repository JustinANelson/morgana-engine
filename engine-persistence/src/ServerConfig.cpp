#include "morgana/persistence/ServerConfig.hpp"
#include "morgana/persistence/AddressRange.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace morgana::persistence {

namespace {

using namespace morgana::domain;

std::string toLowerTrim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string firstLine(std::string_view s) {
    const size_t nl = s.find('\n');
    return std::string(nl == std::string_view::npos ? s : s.substr(0, nl));
}

bool isBlank(std::string_view s) noexcept {
    for (char c : s) if (!std::isspace(static_cast<unsigned char>(c))) return false;
    return true;
}

} // namespace

std::string_view playerDataBackendKey(PlayerDataBackend b) noexcept {
    return (b == PlayerDataBackend::SQLITE) ? "sqlite" : "json";
}

std::optional<PlayerDataBackend> playerDataBackendFromKey(std::string_view key) noexcept {
    if (key == "json") return PlayerDataBackend::JSON;
    if (key == "sqlite") return PlayerDataBackend::SQLITE;
    return std::nullopt;
}

std::string_view tlsModeKey(TlsMode m) noexcept {
    switch (m) {
        case TlsMode::OFF: return "off";
        case TlsMode::OPTIONAL: return "optional";
        case TlsMode::REQUIRED: return "required";
        case TlsMode::REMOTE: return "remote";
    }
    return "off";
}

std::optional<TlsMode> tlsModeFromKey(std::string_view key) noexcept {
    if (key == "off") return TlsMode::OFF;
    if (key == "optional") return TlsMode::OPTIONAL;
    if (key == "required") return TlsMode::REQUIRED;
    if (key == "remote") return TlsMode::REMOTE;
    return std::nullopt;
}

bool AdminConfig::isLoopback(std::string_view address) {
    const std::string a = toLowerTrim(address);
    return a == "localhost" || a == "::1" || a == "[::1]" || a.rfind("127.", 0) == 0;
}

PlayerDataBackend ServerConfig::playerDataBackend() const noexcept {
    return playerDataBackendFromKey(storage.playerData).value_or(PlayerDataBackend::JSON);
}

ServerConfig ServerConfig::withPlayerData(PlayerDataBackend backend) const {
    ServerConfig copy = *this;
    copy.storage.playerData = std::string(playerDataBackendKey(backend));
    return copy;
}

sim::ModuleFlags ServerConfig::moduleFlags() const {
    std::vector<std::string> disabled;
    for (const auto& [k, enabled] : modules) {
        if (!enabled) disabled.push_back(k);
    }
    return sim::ModuleFlags::fromDisabledKeys(disabled);
}

ServerConfig ServerConfig::withModules(
    const std::vector<sim::OptionalModule>& enable,
    const std::vector<sim::OptionalModule>& disable
) const {
    ServerConfig copy = *this;
    for (auto m : enable) copy.modules[std::string(sim::optionalModuleKey(m))] = true;
    for (auto m : disable) copy.modules[std::string(sim::optionalModuleKey(m))] = false;
    return copy;
}

std::filesystem::path ServerConfig::fileIn(const std::filesystem::path& dataDir) {
    return dataDir / kFileName;
}

ServerConfig ServerConfig::load(const std::filesystem::path& dataDir) {
    const auto file = fileIn(dataDir);
    if (!std::filesystem::exists(file)) return ServerConfig{};

    ServerConfig config;
    try {
        config = schema::fromJsonStrict<ServerConfig>(nlohmann::json::parse(detail::readAllText(file)));
    } catch (const std::exception& e) {
        throw ServerConfigException("Invalid " + file.string() + ": " + firstLine(e.what()));
    }

    if (config.schemaVersion != kSchemaVersion) {
        throw ServerConfigException(file.string() + " has schemaVersion " + std::to_string(config.schemaVersion) +
                                    "; this build reads " + std::to_string(kSchemaVersion));
    }

    std::vector<std::string> unknown;
    for (const auto& [k, _] : config.modules) {
        if (!sim::optionalModuleFromConfigKey(k).has_value() && !sim::ModuleRegistry::isCustomId(k)) {
            unknown.push_back(k);
        }
    }
    if (!unknown.empty()) {
        std::ostringstream oss;
        oss << file.string() << " lists unknown module(s) ";
        for (size_t i = 0; i < unknown.size(); ++i) { if (i) oss << ", "; oss << unknown[i]; }
        oss << "; valid: ";
        const auto& all = sim::allOptionalModules();
        for (size_t i = 0; i < all.size(); ++i) { if (i) oss << ", "; oss << all[i].configKey; }
        oss << ", or a plugin module written plugin:module";
        throw ServerConfigException(oss.str());
    }

    if (!playerDataBackendFromKey(config.storage.playerData).has_value()) {
        throw ServerConfigException(file.string() + " has unknown storage.playerData '" +
                                    config.storage.playerData + "'; valid: json, sqlite");
    }

    if (config.connections.has_value()) {
        const auto& c = *config.connections;
        auto check = [&](const char* name, int val, int lo, int hi) {
            if (val < lo || val > hi) {
                throw ServerConfigException(file.string() + " has connections." + name + " " + std::to_string(val) +
                                            "; it must be between " + std::to_string(lo) + " and " + std::to_string(hi));
            }
        };
        check("maxPerIp", c.maxPerIp, 1, 1000);
        check("maxTotal", c.maxTotal, 1, 100'000);
        check("burst", c.burst, 1, 1000);
        check("newPerMinute", c.newPerMinute, 1, 100'000);
        check("strikesToBan", c.strikesToBan, 1, 1000);
        check("banMinutes", c.banMinutes, 1, 10'080);
        check("maxBanMinutes", c.maxBanMinutes, c.banMinutes, 43'200);
        check("preLoginSeconds", c.preLoginSeconds, 5, 600);
        for (const auto& entry : c.allow) {
            if (!AddressRange::parse(entry).has_value()) {
                throw ServerConfigException(file.string() + " has connections.allow entry '" + entry +
                                            "'; use an IP address or CIDR block such as 10.0.0.0/8");
            }
        }
    }

    if (config.limits.has_value()) {
        const double sc = config.limits->scale;
        if (!(sc >= 0.1 && sc <= 100.0)) {
            throw ServerConfigException(file.string() + " has limits.scale " + std::to_string(sc) +
                                        "; it must be between 0.1 and 100");
        }
    }

    if (config.tls.has_value()) {
        const auto& t = *config.tls;
        if (!tlsModeFromKey(t.mode).has_value()) {
            throw ServerConfigException(file.string() + " has unknown tls.mode '" + t.mode +
                                        "'; valid: off, optional, required, remote");
        }
        if (!isBlank(t.keystore) && isBlank(t.passwordEnv)) {
            throw ServerConfigException(file.string() +
                                        " sets tls.keystore but not tls.passwordEnv (the environment variable holding the keystore password)");
        }
    }

    if (config.session.has_value()) {
        const auto& s = *config.session;
        if (s.graceMinutes < 1 || s.graceMinutes > 1440) {
            throw ServerConfigException(file.string() + " has session.graceMinutes " + std::to_string(s.graceMinutes) + "; it must be between 1 and 1440");
        }
        if (s.idleSeconds < 10 || s.idleSeconds > 3600) {
            throw ServerConfigException(file.string() + " has session.idleSeconds " + std::to_string(s.idleSeconds) + "; it must be between 10 and 3600");
        }
        if (s.maxCharacters < 1 || s.maxCharacters > 10) {
            throw ServerConfigException(file.string() + " has session.maxCharacters " + std::to_string(s.maxCharacters) + "; it must be between 1 and 10");
        }
        if (s.combatLogSeconds < 0 || s.combatLogSeconds > 300) {
            throw ServerConfigException(file.string() + " has session.combatLogSeconds " + std::to_string(s.combatLogSeconds) + "; it must be between 0 and 300");
        }
    }

    if (config.instances.has_value()) {
        const auto& ins = *config.instances;
        if (ins.emptySeconds < 0 || ins.emptySeconds > 3600) {
            throw ServerConfigException(file.string() + " has instances.emptySeconds " + std::to_string(ins.emptySeconds) + "; it must be between 0 and 3600");
        }
        if (ins.max < 1 || ins.max > 10'000) {
            throw ServerConfigException(file.string() + " has instances.max " + std::to_string(ins.max) + "; it must be between 1 and 10000");
        }
    }

    if (config.roleplay.has_value()) {
        const auto& r = *config.roleplay;
        const int maxR = chat::RolePlayChatSettings::kMaxRadius;
        if (r.sayRadius < 0 || r.sayRadius > maxR) {
            throw ServerConfigException(file.string() + " has roleplay.sayRadius " + std::to_string(r.sayRadius) + "; it must be between 0 (whole map) and " + std::to_string(maxR));
        }
        if (r.quietRadius < 1 || r.quietRadius > maxR) {
            throw ServerConfigException(file.string() + " has roleplay.quietRadius " + std::to_string(r.quietRadius) + "; it must be between 1 and " + std::to_string(maxR));
        }
    }

    if (config.areaOfInterest.has_value()) {
        const auto& a = *config.areaOfInterest;
        if (a.cellTiles < 8 || a.cellTiles > 200) {
            throw ServerConfigException(file.string() + " has areaOfInterest.cellTiles " + std::to_string(a.cellTiles) + "; it must be between 8 and 200");
        }
        if (a.radiusCells < 1 || a.radiusCells > 5) {
            throw ServerConfigException(file.string() + " has areaOfInterest.radiusCells " + std::to_string(a.radiusCells) + "; it must be between 1 and 5");
        }
        if (a.maxVisiblePlayers != 0 && (a.maxVisiblePlayers < 8 || a.maxVisiblePlayers > 1000)) {
            throw ServerConfigException(file.string() + " has areaOfInterest.maxVisiblePlayers " + std::to_string(a.maxVisiblePlayers) + "; it must be 0 (no cap) or between 8 and 1000");
        }
    }

    if (config.admin.has_value()) {
        const auto& a = *config.admin;
        if (a.port < 0 || a.port > 65535) {
            throw ServerConfigException(file.string() + " has admin.port " + std::to_string(a.port) + "; it must be between 0 and 65535");
        }
        if (isBlank(a.bindAddress)) {
            throw ServerConfigException(file.string() + " has an empty admin.bindAddress");
        }
        if (a.enabled && !AdminConfig::isLoopback(a.bindAddress) && !a.allowRemote) {
            throw ServerConfigException(
                file.string() + " has admin.bindAddress '" + a.bindAddress +
                "', which is not this machine. The panel is plain HTTP; use an SSH tunnel or a TLS reverse proxy, or set admin.allowRemote to true if you accept sending the token unencrypted"
            );
        }
    }

    if (config.assets.has_value()) {
        const auto& url = config.assets->baseUrl;
        if (!isBlank(url) && url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
            throw ServerConfigException(file.string() + " has assets.baseUrl '" + url + "'; it must be blank or start with http:// or https://");
        }
    }

    return config;
}

void ServerConfig::save(const std::filesystem::path& dataDir, const ServerConfig& config) {
    std::filesystem::create_directories(dataDir);
    detail::atomicWriteText(fileIn(dataDir), schema::toJson(config).dump(2) + "\n");
}

} // namespace morgana::persistence
