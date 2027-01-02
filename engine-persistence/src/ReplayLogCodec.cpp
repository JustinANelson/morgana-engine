#include "morgana/persistence/ReplayLogCodec.hpp"
#include "morgana/domain/SchemaReflect.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace morgana::persistence {

std::string ReplayLogCodec::encode(const domain::replay::ReplayLog& log) {
    return domain::schema::toJson(log).dump(2);
}

domain::replay::ReplayLog ReplayLogCodec::decode(std::string_view text) {
    return domain::schema::fromJson<domain::replay::ReplayLog>(nlohmann::json::parse(text));
}

void ReplayLogCodec::write(const std::filesystem::path& path, const domain::replay::ReplayLog& log) {
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path());
    }
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) throw std::runtime_error("Failed to open replay log for writing: " + path.string());
    ofs << encode(log) << "\n";
}

domain::replay::ReplayLog ReplayLogCodec::read(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) throw std::runtime_error("Failed to open replay log for reading: " + path.string());
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return decode(oss.str());
}

} // namespace morgana::persistence
