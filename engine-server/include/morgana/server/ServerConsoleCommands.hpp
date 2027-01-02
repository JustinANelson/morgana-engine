#pragma once

#include "morgana/server/AdminBackend.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace morgana::server {

// Exact port of server-app/.../gui/ServerConsoleCommands.kt.
struct CommandOutput {
    bool ok = true;
    std::vector<std::string> lines;
    bool operator==(const CommandOutput&) const = default;
};

class ServerConsoleCommands {
public:
    static constexpr const char* kActor = "server-gui";

    ServerConsoleCommands(
        admin::AdminBackend& backend,
        std::function<void()> onSave,
        std::function<void()> onStop,
        std::function<void()> onRestart = {},
        std::string actor = kActor
    );

    CommandOutput execute(std::string_view rawInput);
    static std::vector<std::string> tokenize(std::string_view input);

private:
    admin::AdminBackend& backend_;
    std::function<void()> onSave_;
    std::function<void()> onStop_;
    std::function<void()> onRestart_;
    std::string actor_;
};

} // namespace morgana::server
