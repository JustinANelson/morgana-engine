#include "morgana/persistence/ServerState.hpp"

#include <fstream>
#include <sstream>

namespace morgana::persistence {

ServerState ServerState::load(const std::filesystem::path& rootDir) {
    const auto file = rootDir / kFileName;
    if (!std::filesystem::is_regular_file(file)) return ServerState{};
    try {
        std::ifstream ifs(file);
        if (!ifs) return ServerState{};
        std::ostringstream oss;
        oss << ifs.rdbuf();
        return domain::schema::fromJson<ServerState>(nlohmann::json::parse(oss.str()));
    } catch (...) {
        return ServerState{};
    }
}

void ServerState::save(const std::filesystem::path& rootDir, const ServerState& state) {
    std::filesystem::create_directories(rootDir);
    const auto file = rootDir / kFileName;
    const auto temp = rootDir / (std::string(kFileName) + ".tmp");
    {
        std::ofstream ofs(temp, std::ios::binary | std::ios::trunc);
        ofs << domain::schema::toJson(state).dump(2);
    }
    std::error_code ec;
    std::filesystem::rename(temp, file, ec);
    if (ec) {
        std::filesystem::remove(file, ec);
        ec.clear();
        std::filesystem::rename(temp, file, ec);
    }
}

} // namespace morgana::persistence
