#pragma once

#include "morgana/server/MorganaTcpServer.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../MorganaServerMain.kt.
constexpr int kDefaultWebPort = 7002;

struct ServerCliOptions {
    int port = MorganaTcpServer::kDefaultPort;
    std::filesystem::path dataDir = "server-data";
    std::optional<std::filesystem::path> gameDir = std::nullopt;
    bool web = false;
    std::optional<std::filesystem::path> webDir = std::nullopt;
    std::optional<int> wsPort = std::nullopt;
    bool devLogin = false;
    std::optional<int> adminPort = std::nullopt;
    bool gui = false;
    bool exitOnStdinEof = false;
};

ServerCliOptions parseServerArgs(
    const std::vector<std::string>& args,
    std::optional<int> envWsPort = std::nullopt,
    bool envDevLogin = false,
    bool readProcessEnv = true
);

std::filesystem::path resolveServerGameDir(
    const std::filesystem::path& dataDir,
    const std::optional<std::filesystem::path>& gameArg,
    const std::optional<std::string>& gameEnv
);

int runServerMain(int argc, char** argv);

} // namespace morgana::server
