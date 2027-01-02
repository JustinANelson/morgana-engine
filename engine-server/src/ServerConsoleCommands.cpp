#include "morgana/server/ServerConsoleCommands.hpp"
#include "morgana/server/ModerationService.hpp"
#include "morgana/server/ServerGuiInfo.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>

namespace morgana::server {

namespace {

std::string toLower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string joinFrom(const std::vector<std::string>& args, size_t start) {
    std::string out;
    for (size_t i = start; i < args.size(); ++i) {
        if (i > start) out.push_back(' ');
        out += args[i];
    }
    return out;
}

std::optional<int> parseInt(std::string_view s) {
    if (s.empty()) return std::nullopt;
    int v = 0;
    const auto* begin = s.data();
    const auto* end = s.data() + s.size();
    auto [ptr, ec] = std::from_chars(begin, end, v);
    if (ec != std::errc{} || ptr != end) return std::nullopt;
    return v;
}

std::string fmt2(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2f", v);
    return buf;
}

} // namespace

ServerConsoleCommands::ServerConsoleCommands(
    admin::AdminBackend& backend,
    std::function<void()> onSave,
    std::function<void()> onStop,
    std::function<void()> onRestart,
    std::string actor
) : backend_(backend),
    onSave_(std::move(onSave)),
    onStop_(std::move(onStop)),
    onRestart_(std::move(onRestart)),
    actor_(std::move(actor)) {}

std::vector<std::string> ServerConsoleCommands::tokenize(std::string_view input) {
    std::vector<std::string> out;
    std::string current;
    bool inQuotes = false;
    char quoteChar = '"';
    bool hasToken = false;

    const std::string trimmed = trim(input);
    for (char ch : trimmed) {
        if (inQuotes) {
            if (ch == quoteChar) {
                inQuotes = false;
            } else {
                current.push_back(ch);
            }
        } else if (ch == '"' || ch == '\'') {
            inQuotes = true;
            quoteChar = ch;
            hasToken = true;
        } else if (std::isspace(static_cast<unsigned char>(ch))) {
            if (hasToken) {
                out.push_back(std::move(current));
                current.clear();
                hasToken = false;
            }
        } else {
            current.push_back(ch);
            hasToken = true;
        }
    }
    if (hasToken) {
        out.push_back(std::move(current));
    }
    return out;
}

CommandOutput ServerConsoleCommands::execute(std::string_view rawInput) {
    const auto tokens = tokenize(rawInput);
    if (tokens.empty()) return CommandOutput{true, {}};
    const std::string cmd = toLower(tokens[0]);
    std::vector<std::string> args(tokens.begin() + 1, tokens.end());

    if (cmd == "help" || cmd == "?") {
        return CommandOutput{true, {
            "Commands:",
            "  help                                      Show this list",
            "  status                                    Show server tick, uptime, players, heap",
            "  players                                   List online players",
            "  broadcast <message> (or say <message>)    Send a global server announcement",
            "  reload                                    Hot-reload content and scripts",
            "  save                                      Persist server state now",
            "  kick <player> [reason]                    Disconnect an online player",
            "  kickall [reason]                          Disconnect all online players",
            "  mute <player> <duration> [reason]         Mute a player (e.g. 30m, 12h, 7d, perm)",
            "  unmute <player>                           Remove an active mute",
            "  ban <player> [duration] [reason]          Ban a player (default permanent, or 30m/7d/perm)",
            "  unban <player>                            Remove an active ban",
            "  accounts                                  List all accounts",
            "  delaccount <username>                     Permanently delete an account and its characters",
            "  passwd <username> <newPassword>           Reset an account password",
            "  setaccess <username> <level>              Set account access level",
            "  characters [account]                      List characters (optionally for one account)",
            "  delchar <name>                            Permanently delete a character",
            "  warp <player> <mapId> <x> <y>             Move an online player",
            "  give <player> <itemId> [amount]           Grant items to an online player",
            "  start                                     Start the server (when stopped)",
            "  restart                                   Restart the server gracefully",
            "  stop (or shutdown)                        Stop the server gracefully"
        }};
    }
    if (cmd == "status") {
        const auto s = backend_.status();
        return CommandOutput{true, {
            "Tick " + std::to_string(s.serverTick) + " | Uptime " + formatUptime(s.uptimeSeconds) +
                " | Players " + std::to_string(s.playersOnline) + " | Maps " + std::to_string(s.maps),
            "Tick avg " + fmt2(s.tickAvgMs) + " ms (max " + fmt2(s.tickMaxMs) + " ms) | Heap " +
                std::to_string(s.heapUsedMb) + "/" + std::to_string(s.heapMaxMb) + " MB",
            "Accounts " + std::to_string(s.accounts) + " | Characters " + std::to_string(s.characters) +
                " | Open reports " + std::to_string(s.openReports) + " | Bans " + std::to_string(s.activeBans) +
                " | Mutes " + std::to_string(s.activeMutes)
        }};
    }
    if (cmd == "players") {
        const auto list = backend_.players();
        if (list.empty()) return CommandOutput{true, {"No players online."}};
        std::vector<std::string> lines;
        lines.push_back("Online players (" + std::to_string(list.size()) + "):");
        for (const auto& p : list) {
            lines.push_back("  " + p.name + " (Lv " + std::to_string(p.level) + ", " + p.access +
                            ") at map " + std::to_string(p.mapId) + " (" + std::to_string(p.tileX) + ", " +
                            std::to_string(p.tileY) + ")");
        }
        return CommandOutput{true, std::move(lines)};
    }
    if (cmd == "broadcast" || cmd == "say") {
        const std::string msg = trim(joinFrom(args, 0));
        if (msg.empty()) return CommandOutput{false, {"Usage: " + cmd + " <message>"}};
        const auto res = backend_.broadcast(msg, actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "reload") {
        const auto res = backend_.reloadContent(actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "save") {
        if (onSave_) onSave_();
        return CommandOutput{true, {"Saved server state."}};
    }
    if (cmd == "kick") {
        if (args.empty()) return CommandOutput{false, {"Usage: kick <player> [reason]"}};
        const auto res = backend_.kick(args[0], joinFrom(args, 1), actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "kickall") {
        std::string reason = trim(joinFrom(args, 0));
        if (reason.empty()) reason = "Server kick all.";
        const auto online = backend_.players();
        if (online.empty()) return CommandOutput{true, {"No players online."}};
        int kicked = 0;
        for (const auto& p : online) {
            if (backend_.kick(p.name, reason, kActor).ok) ++kicked;
        }
        return CommandOutput{true, {"Kicked " + std::to_string(kicked) + " player(s)."}};
    }
    if (cmd == "accounts") {
        const auto list = backend_.accounts();
        if (list.empty()) return CommandOutput{true, {"No accounts."}};
        std::vector<std::string> lines;
        lines.push_back("Accounts (" + std::to_string(list.size()) + "):");
        for (const auto& a : list) {
            lines.push_back("  " + a.username + " (" + a.access + ", " + std::to_string(a.characters) +
                            " char(s)" + (a.banned ? ", BANNED" : "") + ")");
        }
        return CommandOutput{true, std::move(lines)};
    }
    if (cmd == "delaccount") {
        if (args.empty()) return CommandOutput{false, {"Usage: delaccount <username>"}};
        const auto res = backend_.deleteAccount(args[0], kActor);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "passwd") {
        if (args.size() < 2) return CommandOutput{false, {"Usage: passwd <username> <newPassword>"}};
        const auto res = backend_.resetPassword(args[0], args[1], kActor);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "setaccess") {
        if (args.size() < 2) return CommandOutput{false, {"Usage: setaccess <username> <level>"}};
        const auto res = backend_.setAccess(args[0], args[1], kActor);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "characters") {
        std::optional<std::string> filter = args.empty() ? std::nullopt : std::optional<std::string>(args[0]);
        const auto list = backend_.characters(filter);
        if (list.empty()) return CommandOutput{true, {"No characters."}};
        std::vector<std::string> lines;
        lines.push_back("Characters (" + std::to_string(list.size()) + "):");
        for (const auto& c : list) {
            lines.push_back("  " + c.name + " (Lv " + std::to_string(c.level) + ", acc " + c.accountId +
                            ") at map " + std::to_string(c.mapId) + " (" + std::to_string(c.tileX) + ", " +
                            std::to_string(c.tileY) + ")" + (c.online ? " [ONLINE]" : ""));
        }
        return CommandOutput{true, std::move(lines)};
    }
    if (cmd == "delchar") {
        if (args.empty()) return CommandOutput{false, {"Usage: delchar <name>"}};
        const auto res = backend_.deleteCharacter(args[0], kActor);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "mute") {
        if (args.size() < 2) return CommandOutput{false, {"Usage: mute <player> <duration> [reason]"}};
        const auto duration = ModerationService::parseDuration(args[1]);
        if (!duration.has_value()) {
            return CommandOutput{false, {"Invalid duration '" + args[1] + "'. Use e.g. 30m, 12h, 7d, or perm."}};
        }
        const auto res = backend_.sanction(SanctionKind::MUTE, args[0], *duration, joinFrom(args, 2), actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "unmute") {
        if (args.empty()) return CommandOutput{false, {"Usage: unmute <player>"}};
        const auto res = backend_.lift(SanctionKind::MUTE, args[0], actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "ban") {
        if (args.empty()) return CommandOutput{false, {"Usage: ban <player> [duration] [reason]"}};
        std::optional<int64_t> parsedDuration;
        if (args.size() >= 2) parsedDuration = ModerationService::parseDuration(args[1]);
        const int64_t duration = parsedDuration.value_or(0);
        const size_t reasonStart = parsedDuration.has_value() ? 2 : 1;
        const auto res = backend_.sanction(SanctionKind::BAN, args[0], duration, joinFrom(args, reasonStart), actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "unban") {
        if (args.empty()) return CommandOutput{false, {"Usage: unban <player>"}};
        const auto res = backend_.lift(SanctionKind::BAN, args[0], actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "warp") {
        if (args.size() < 4) return CommandOutput{false, {"Usage: warp <player> <mapId> <x> <y>"}};
        const auto mapId = parseInt(args[1]);
        if (!mapId.has_value()) return CommandOutput{false, {"Invalid mapId '" + args[1] + "'."}};
        const auto x = parseInt(args[2]);
        if (!x.has_value()) return CommandOutput{false, {"Invalid x '" + args[2] + "'."}};
        const auto y = parseInt(args[3]);
        if (!y.has_value()) return CommandOutput{false, {"Invalid y '" + args[3] + "'."}};
        const auto res = backend_.warp(args[0], *mapId, *x, *y, actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "give") {
        if (args.size() < 2) return CommandOutput{false, {"Usage: give <player> <itemId> [amount]"}};
        const auto itemId = parseInt(args[1]);
        if (!itemId.has_value()) return CommandOutput{false, {"Invalid itemId '" + args[1] + "'."}};
        int amount = 1;
        if (args.size() >= 3) {
            const auto parsed = parseInt(args[2]);
            if (!parsed.has_value()) return CommandOutput{false, {"Invalid amount '" + args[2] + "'."}};
            amount = *parsed;
        }
        const auto res = backend_.give(args[0], *itemId, amount, actor_);
        return CommandOutput{res.ok, {res.message}};
    }
    if (cmd == "restart") {
        if (!onRestart_) return CommandOutput{false, {"Restart is not configured."}};
        onRestart_();
        return CommandOutput{true, {"Restarting server..."}};
    }
    if (cmd == "stop" || cmd == "shutdown") {
        if (onStop_) onStop_();
        return CommandOutput{true, {"Stopping server..."}};
    }
    return CommandOutput{false, {"Unknown command '" + cmd + "'. Type 'help' for a list of commands."}};
}

} // namespace morgana::server
