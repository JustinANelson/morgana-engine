#include "morgana/server/OwnerPolicy.hpp"
#include "morgana/persistence/DocumentStore.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace morgana::server {

namespace {

std::string trimLower(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string stripCommentTrim(std::string_view line) {
    const size_t hash = line.find('#');
    if (hash != std::string_view::npos) line = line.substr(0, hash);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
    while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);
    return std::string(line);
}

std::optional<std::string> readOwnersEnv() {
    if (const char* v = std::getenv("MORGANA_OWNERS")) {
        return std::string(v);
    }
    return std::nullopt;
}

} // namespace

OwnerPolicy::OwnerPolicy(
    std::filesystem::path dataDir,
    std::function<std::optional<std::string>()> environment
) : dataDir_(std::move(dataDir)),
    env_(environment ? std::move(environment) : std::function<std::optional<std::string>()>(readOwnersEnv)) {}

std::set<std::string> OwnerPolicy::configuredOwners() const {
    std::set<std::string> out;
    if (const auto envVal = env_(); envVal.has_value()) {
        size_t pos = 0;
        while (pos <= envVal->size()) {
            const size_t comma = envVal->find(',', pos);
            const std::string_view part = (comma == std::string::npos)
                ? std::string_view(*envVal).substr(pos)
                : std::string_view(*envVal).substr(pos, comma - pos);
            const std::string clean = trimLower(stripCommentTrim(part));
            if (!clean.empty()) out.insert(clean);
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
    }
    const auto file = dataDir_ / kOwnersFile;
    if (std::filesystem::is_regular_file(file)) {
        std::ifstream ifs(file);
        std::string line;
        while (std::getline(ifs, line)) {
            const std::string clean = trimLower(stripCommentTrim(line));
            if (!clean.empty()) out.insert(clean);
        }
    }
    return out;
}

bool OwnerPolicy::isConfiguredOwner(std::string_view username) const {
    return configuredOwners().contains(trimLower(username));
}

bool OwnerPolicy::grantsOwnerOnRegistration(
    std::string_view username,
    bool firstAccount,
    bool loopbackConnection
) const {
    const auto owners = configuredOwners();
    if (!owners.empty()) return owners.contains(trimLower(username));
    return firstAccount && loopbackConnection;
}

bool OwnerPolicy::grant(const std::filesystem::path& dataDir, std::string_view username) {
    while (!username.empty() && std::isspace(static_cast<unsigned char>(username.front()))) username.remove_prefix(1);
    while (!username.empty() && std::isspace(static_cast<unsigned char>(username.back()))) username.remove_suffix(1);
    if (username.size() < 2 || username.size() > 20) {
        throw std::invalid_argument("Username must be 2-20 characters");
    }
    std::filesystem::create_directories(dataDir);
    const auto file = dataDir / kOwnersFile;
    std::vector<std::string> lines;
    const std::string targetLower = trimLower(username);
    if (std::filesystem::is_regular_file(file)) {
        std::ifstream ifs(file);
        std::string line;
        while (std::getline(ifs, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (trimLower(stripCommentTrim(line)) == targetLower) return false;
            lines.push_back(std::move(line));
        }
    }
    lines.emplace_back(username);
    std::ostringstream oss;
    for (const auto& l : lines) oss << l << '\n';
    persistence::detail::atomicWriteText(file, oss.str());
    return true;
}

} // namespace morgana::server
